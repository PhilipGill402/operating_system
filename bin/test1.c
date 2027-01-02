#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <errno.h>

// Uncomment if sigpending() is implemented.
// #define TEST_SIGPENDING

#define CHECK(condition, message) do {  \
    if (!(condition)) {                 \
        printf("[FAIL] %s\n", message); \
        exit(1);                        \
    }                                   \
    printf("[PASS] %s\n", message);     \
} while (0)

static int set_handler(int signo, sighandler_t handler) {
    sigaction_t act = {
        .sa_handler = handler,
        .sa_mask = 0,
        .sa_flags = 0
    };

    return sigaction(signo, &act, NULL);
}

static void custom_handler(int signo) {
    (void)signo;
}

static void test_dispositions(void) {
    sigaction_t act;
    sigaction_t oldact;
    sigaction_t current;

    CHECK(set_handler(SIGTERM, SIG_DFL) == 0,
          "Set default disposition");

    act.sa_handler = SIG_IGN;
    act.sa_mask = 0;
    act.sa_flags = 0;

    CHECK(sigaction(SIGTERM, &act, &oldact) == 0,
          "Install SIG_IGN");

    CHECK(oldact.sa_handler == SIG_DFL,
          "Previous disposition was SIG_DFL");

    CHECK(sigaction(SIGTERM, NULL, &current) == 0,
          "Query current disposition");

    CHECK(current.sa_handler == SIG_IGN,
          "Current disposition is SIG_IGN");

    CHECK(kill(getpid(), SIGTERM) == 0,
          "Send ignored SIGTERM to self");

    printf("[PASS] Survived ignored SIGTERM\n");

    CHECK(set_handler(SIGTERM, SIG_DFL) == 0,
          "Restore default disposition");
}

static void test_validation(void) {
    sigaction_t act = {
        .sa_handler = SIG_IGN,
        .sa_mask = 0,
        .sa_flags = 0
    };

    CHECK(sigaction(SIGKILL, &act, NULL) == -1 &&
          errno == EINVAL,
          "Cannot ignore SIGKILL");

    CHECK(sigaction(SIGSTOP, &act, NULL) == -1 &&
          errno == EINVAL,
          "Cannot ignore SIGSTOP");

    CHECK(sigaction(0, &act, NULL) == -1 &&
          errno == EINVAL,
          "Reject signal zero");

    CHECK(sigaction(NSIG, &act, NULL) == -1 &&
          errno == EINVAL,
          "Reject out-of-range signal");

    CHECK(sigaction(SIGKILL, NULL, &act) == 0 &&
          act.sa_handler == SIG_DFL,
          "Can query SIGKILL disposition");

    act.sa_handler = custom_handler;
    act.sa_mask = 0;
    act.sa_flags = 0;

    CHECK(sigaction(SIGUSR1, &act, NULL) == -1 &&
          errno == EINVAL,
          "Reject custom handlers for now");

    act.sa_handler = SIG_IGN;
    act.sa_flags = 1;

    CHECK(sigaction(SIGUSR1, &act, NULL) == -1 &&
          errno == EINVAL,
          "Reject unsupported flags");
}

static void test_aliasing(void) {
    sigaction_t act = {
        .sa_handler = SIG_IGN,
        .sa_mask = 0,
        .sa_flags = 0
    };

    sigaction_t current;

    CHECK(set_handler(SIGUSR1, SIG_DFL) == 0,
          "Initialize SIGUSR1 disposition");

    CHECK(sigaction(SIGUSR1, &act, &act) == 0,
          "Aliased act and oldact");

    CHECK(act.sa_handler == SIG_DFL,
          "Aliased output contains previous action");

    CHECK(sigaction(SIGUSR1, NULL, &current) == 0,
          "Query disposition after aliasing");

    CHECK(current.sa_handler == SIG_IGN,
          "Requested action successfully installed");

    CHECK(set_handler(SIGUSR1, SIG_DFL) == 0,
          "Restore SIGUSR1 disposition");
}

static void test_inheritance(void) {
    CHECK(set_handler(SIGTERM, SIG_IGN) == 0,
          "Parent ignores SIGTERM");

    pid_t pid = fork();
    CHECK(pid >= 0, "fork successful");

    if (pid == 0) {
        sigaction_t act;

        CHECK(sigaction(SIGTERM, NULL, &act) == 0,
              "Child queries disposition");

        CHECK(act.sa_handler == SIG_IGN,
              "Child inherited SIG_IGN");

        CHECK(kill(getpid(), SIGTERM) == 0,
              "Child sends ignored signal to self");

        exit(42);
    }

    int status;

    CHECK(waitpid(pid, &status, 0) == pid,
          "Child termination received");

    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 42,
          "Child survived inherited ignored signal");

    CHECK(set_handler(SIGTERM, SIG_DFL) == 0,
          "Parent restores SIG_DFL");

    pid = fork();
    CHECK(pid >= 0, "Second fork successful");

    if (pid == 0) {
        kill(getpid(), SIGTERM);

        printf("[FAIL] Child survived default SIGTERM\n");
        exit(1);
    }

    CHECK(waitpid(pid, &status, 0) == pid,
          "Second child termination received");

    CHECK(WIFSIGNALED(status) &&
          WTERMSIG(status) == SIGTERM,
          "Default SIGTERM terminates child");
}

static void test_pending_cancellation(void) {
    CHECK(set_handler(SIGUSR1, SIG_DFL) == 0,
          "Initialize default disposition");

    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGUSR1);

    CHECK(sigprocmask(SIG_BLOCK, &set, NULL) == 0,
          "Block SIGUSR1");

    CHECK(kill(getpid(), SIGUSR1) == 0,
          "Generate blocked SIGUSR1");

#ifdef TEST_SIGPENDING
    sigset_t pending;

    CHECK(sigpending(&pending) == 0 &&
          sigismember(&pending, SIGUSR1) == 1,
          "SIGUSR1 is pending");
#endif

    CHECK(set_handler(SIGUSR1, SIG_IGN) == 0,
          "Change pending signal to SIG_IGN");

#ifdef TEST_SIGPENDING
    CHECK(sigpending(&pending) == 0 &&
          sigismember(&pending, SIGUSR1) == 0,
          "Pending signal discarded");
#endif

    // Restore SIG_DFL before unblocking.
    // If the pending signal wasn't discarded,
    // unblocking it will terminate this process.

    CHECK(set_handler(SIGUSR1, SIG_DFL) == 0,
          "Restore default disposition");

    CHECK(sigprocmask(SIG_UNBLOCK, &set, NULL) == 0,
          "Unblock SIGUSR1");

    printf("[PASS] Previously pending signal was discarded\n");
}

static void test_ignored_sigcont(void) {
    pid_t pid = fork();
    CHECK(pid >= 0, "fork successful");

    if (pid == 0) {
        CHECK(set_handler(SIGCONT, SIG_IGN) == 0,
              "Child ignores SIGCONT");

        printf("[Child] Stopping myself\n");

        if (kill(getpid(), SIGSTOP) < 0)
            exit(1);

        printf("[Child] Resumed execution\n");

        exit(42);
    }

    int status;

    CHECK(waitpid(pid, &status, WUNTRACED) == pid,
          "Received child stop event");

    CHECK(WIFSTOPPED(status) &&
          WSTOPSIG(status) == SIGSTOP,
          "Child successfully stopped");

    CHECK(kill(pid, SIGCONT) == 0,
          "Send explicitly ignored SIGCONT");

    CHECK(waitpid(pid, &status, 0) == pid,
          "Child termination received");

    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 42,
          "Ignored SIGCONT still resumes stopped process");
}

int main(void) {
    printf("\n--- Disposition management ---\n");
    test_dispositions();

    printf("\n--- Argument validation ---\n");
    test_validation();

    printf("\n--- Pointer aliasing ---\n");
    test_aliasing();

    printf("\n--- Disposition inheritance ---\n");
    test_inheritance();

    printf("\n--- Pending signal cancellation ---\n");
    test_pending_cancellation();

    printf("\n--- Ignored SIGCONT ---\n");
    test_ignored_sigcont();

    printf("\nAll sigaction tests passed\n");

    return 0;
}
