#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <errno.h>

// Uncomment once sigpending() is implemented.
// #define TEST_SIGPENDING

#define CHECK(condition, message) do {  \
    if (!(condition)) {                 \
        printf("[FAIL] %s\n", message); \
        return 1;                       \
    }                                   \
    printf("[PASS] %s\n", message);     \
} while (0)

static int test_mask_operations(void) {
    sigset_t set;
    sigset_t oldset;
    sigset_t current;

    sigemptyset(&set);

    CHECK(sigprocmask(SIG_SETMASK, &set, NULL) == 0,
          "Clear blocked mask");

    // SIG_BLOCK
    sigaddset(&set, SIGTERM);

    CHECK(sigprocmask(SIG_BLOCK, &set, &oldset) == 0,
          "Block SIGTERM");

    CHECK(sigismember(&oldset, SIGTERM) == 0,
          "Previous mask did not contain SIGTERM");

    CHECK(sigprocmask(SIG_SETMASK, NULL, &current) == 0,
          "Retrieve current mask");

    CHECK(sigismember(&current, SIGTERM) == 1,
          "SIGTERM is blocked");

    // Block an additional signal.
    sigemptyset(&set);
    sigaddset(&set, SIGINT);

    CHECK(sigprocmask(SIG_BLOCK, &set, NULL) == 0,
          "Block SIGINT");

    CHECK(sigprocmask(SIG_SETMASK, NULL, &current) == 0,
          "Retrieve updated mask");

    CHECK(sigismember(&current, SIGTERM) == 1 &&
          sigismember(&current, SIGINT) == 1,
          "SIG_BLOCK preserves existing blocked signals");

    // SIG_UNBLOCK
    sigemptyset(&set);
    sigaddset(&set, SIGTERM);

    CHECK(sigprocmask(SIG_UNBLOCK, &set, &oldset) == 0,
          "Unblock SIGTERM");

    CHECK(sigismember(&oldset, SIGTERM) == 1,
          "Previous mask contained SIGTERM");

    CHECK(sigprocmask(SIG_SETMASK, NULL, &current) == 0,
          "Retrieve mask after unblocking");

    CHECK(sigismember(&current, SIGTERM) == 0 &&
          sigismember(&current, SIGINT) == 1,
          "SIG_UNBLOCK only removes specified signals");

    // SIG_SETMASK
    sigemptyset(&set);
    sigaddset(&set, SIGUSR1);

    CHECK(sigprocmask(SIG_SETMASK, &set, NULL) == 0,
          "Replace blocked mask");

    CHECK(sigprocmask(SIG_SETMASK, NULL, &current) == 0,
          "Retrieve replacement mask");

    CHECK(sigismember(&current, SIGUSR1) == 1 &&
          sigismember(&current, SIGINT) == 0 &&
          sigismember(&current, SIGTERM) == 0,
          "SIG_SETMASK replaces previous mask");

    // Invalid operation.
    CHECK(sigprocmask(999, &set, NULL) == -1 &&
          errno == EINVAL,
          "Invalid how returns EINVAL");

    // how should be ignored when set is NULL.
    CHECK(sigprocmask(999, NULL, &current) == 0,
          "Ignore how when set is NULL");

    CHECK(sigismember(&current, SIGUSR1) == 1,
          "Invalid operation did not modify mask");

    // Clear mask before next test.
    sigemptyset(&set);
    sigprocmask(SIG_SETMASK, &set, NULL);

    return 0;
}

static int test_unblockable_signals(void) {
    sigset_t set;
    sigset_t current;

    sigfillset(&set);

    CHECK(sigprocmask(SIG_SETMASK, &set, NULL) == 0,
          "Attempt to block all signals");

    CHECK(sigprocmask(SIG_SETMASK, NULL, &current) == 0,
          "Retrieve full blocked mask");

    CHECK(sigismember(&current, SIGKILL) == 0,
          "SIGKILL cannot be blocked");

    CHECK(sigismember(&current, SIGSTOP) == 0,
          "SIGSTOP cannot be blocked");

    CHECK(sigismember(&current, SIGTERM) == 1,
          "Ordinary signals can still be blocked");

    sigemptyset(&set);
    sigprocmask(SIG_SETMASK, &set, NULL);

    return 0;
}

static int test_aliasing(void) {
    sigset_t set;
    sigset_t current;

    sigemptyset(&set);
    sigprocmask(SIG_SETMASK, &set, NULL);

    sigaddset(&set, SIGTERM);

    CHECK(sigprocmask(SIG_BLOCK, &set, &set) == 0,
          "Same pointer for set and oldset");

    CHECK(sigismember(&set, SIGTERM) == 0,
          "Aliased oldset contains previous mask");

    CHECK(sigprocmask(SIG_SETMASK, NULL, &current) == 0,
          "Retrieve mask after aliased operation");

    CHECK(sigismember(&current, SIGTERM) == 1,
          "Requested signal was successfully blocked");

    sigemptyset(&set);
    sigprocmask(SIG_SETMASK, &set, NULL);

    return 0;
}

static int test_signal_delivery(void) {
    sigset_t set;

    sigemptyset(&set);
    sigaddset(&set, SIGTERM);

    // Child should inherit this blocked mask.
    CHECK(sigprocmask(SIG_SETMASK, &set, NULL) == 0,
          "Parent blocks SIGTERM");

    pid_t pid = fork();

    if (pid < 0) {
        printf("[FAIL] fork failed\n");
        sigemptyset(&set);
        sigprocmask(SIG_SETMASK, &set, NULL);
        return 1;
    }

    if (pid == 0) {
        sigset_t current;

        if (sigprocmask(SIG_SETMASK, NULL, &current) < 0)
            exit(1);

        if (sigismember(&current, SIGTERM) != 1) {
            printf("[FAIL] Child did not inherit mask\n");
            exit(1);
        }

        printf("[PASS] Child inherited blocked mask\n");

        if (kill(getpid(), SIGTERM) < 0)
            exit(1);

        printf("[PASS] Child survived blocked SIGTERM\n");

#ifdef TEST_SIGPENDING
        sigset_t pending;

        if (sigpending(&pending) < 0)
            exit(1);

        if (sigismember(&pending, SIGTERM) != 1) {
            printf("[FAIL] SIGTERM is not pending\n");
            exit(1);
        }

        printf("[PASS] SIGTERM remains pending\n");
#endif

        printf("[Child] Unblocking SIGTERM\n");

        sigprocmask(SIG_UNBLOCK, &set, NULL);

        // This must never execute.
        printf("[FAIL] Child survived unblocking SIGTERM\n");
        exit(1);
    }

    // Clear parent's mask independently of child.
    sigemptyset(&set);
    sigprocmask(SIG_SETMASK, &set, NULL);

    int32_t status;

    CHECK(waitpid(pid, &status, 0) == pid,
          "Child termination received");

    CHECK(WIFSIGNALED(status),
          "Child terminated by signal");

    CHECK(WTERMSIG(status) == SIGTERM,
          "Pending SIGTERM delivered after unblocking");

    return 0;
}

int main(void) {
    printf("\n--- Signal mask operations ---\n");
    int a = test_mask_operations();

    printf("\n--- Unblockable signals ---\n");
    int b = test_unblockable_signals();

    printf("\n--- Pointer aliasing ---\n");
    int c = test_aliasing();

    printf("\n--- Signal inheritance and delivery ---\n");
    int d = test_signal_delivery();

    if (a == 0 && b == 0 && c == 0 && d == 0) {
        printf("\nAll sigprocmask tests passed\n");
        return 0;
    }

    printf("\nSome sigprocmask tests failed\n");
    return 1;
}
