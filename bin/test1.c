#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>

#define CHECK(condition, message) do { \
    if (!(condition)) {                \
        printf("[FAIL] %s\n", message); \
        goto cleanup;                  \
    }                                  \
    printf("[PASS] %s\n", message);    \
} while (0)

static int test_wait_options(void) {
    int32_t fd[2];

    if (pipe(fd) < 0)
        return 1;

    pid_t pid = fork();

    if (pid < 0) {
        close(fd[0]);
        close(fd[1]);
        return 1;
    }

    if (pid == 0) {
        close(fd[1]);

        char c;

        // Wait for the parent to authorize stopping.
        if (read(fd[0], &c, 1) != 1)
            exit(1);

        if (kill(getpid(), SIGSTOP) < 0)
            exit(1);

        // Wait here after being continued.
        if (read(fd[0], &c, 1) != 1)
            exit(1);

        close(fd[0]);
        exit(42);
    }

    close(fd[0]);

    int32_t status;
    int32_t result = 1;

    // Test 1: No reportable events.
    CHECK(waitpid(pid, &status, WNOHANG) == 0,
          "WNOHANG returns immediately");

    // Allow the child to stop itself.
    CHECK(write(fd[1], "S", 1) == 1,
          "Child authorized to stop");

    // Test 2: Wait for the child to stop.
    CHECK(waitpid(pid, &status, WUNTRACED) == pid,
          "WUNTRACED reports stopped child");

    CHECK(WIFSTOPPED(status),
          "WIFSTOPPED identifies stop status");

    CHECK(WSTOPSIG(status) == SIGSTOP,
          "WSTOPSIG returns SIGSTOP");

    CHECK(!WIFEXITED(status) && !WIFSIGNALED(status),
          "Stopped child is not considered terminated");

    // Test 3: Stop event must only be reported once.
    CHECK(waitpid(pid, &status, WUNTRACED | WNOHANG) == 0,
          "Stop event is consumed");

    // Test 4: Continue the stopped child.
    CHECK(kill(pid, SIGCONT) == 0,
          "SIGCONT successfully sent");

    CHECK(waitpid(pid, &status, WCONTINUED) == pid,
          "WCONTINUED reports continued child");

    CHECK(WIFCONTINUED(status),
          "WIFCONTINUED identifies continuation");

    CHECK(!WIFEXITED(status) && !WIFSIGNALED(status),
          "Continued child is not considered terminated");

    // Test 5: Continuation event is consumed.
    CHECK(waitpid(pid, &status, WCONTINUED | WNOHANG) == 0,
          "Continuation event is consumed");

    // Test 6: Child still exists and hasn't been reaped.
    CHECK(waitpid(pid, &status, WNOHANG) == 0,
          "Continued child remains alive");

    // Allow the child to exit.
    CHECK(write(fd[1], "E", 1) == 1,
          "Child authorized to exit");

    // Test 7: Normal termination.
    CHECK(waitpid(pid, &status, 0) == pid,
          "waitpid reports normal termination");

    CHECK(WIFEXITED(status),
          "WIFEXITED identifies normal termination");

    CHECK(WEXITSTATUS(status) == 42,
          "WEXITSTATUS returns correct exit code");

    // Test 8: Child has now been reaped.
    CHECK(waitpid(pid, &status, WNOHANG) < 0,
          "Cannot wait for an already reaped child");

    result = 0;

cleanup:
    close(fd[1]);

    if (result != 0) {
        kill(pid, SIGKILL);
        waitpid(pid, NULL, 0);
    }

    return result;
}

static int test_kill_stopped(void) {
    pid_t pid = fork();

    if (pid < 0)
        return 1;

    if (pid == 0) {
        kill(getpid(), SIGSTOP);

        // SIGKILL should prevent this from executing.
        printf("[FAIL] Stopped child returned to userspace\n");
        exit(1);
    }

    int32_t status;
    int32_t result = 1;

    CHECK(waitpid(pid, &status, WUNTRACED) == pid,
          "Child stop event received");

    CHECK(WIFSTOPPED(status),
          "Child is stopped");

    CHECK(waitpid(pid, &status, WNOHANG) == 0,
          "Stopped child is not a zombie");

    CHECK(kill(pid, SIGKILL) == 0,
          "SIGKILL sent to stopped child");

    CHECK(waitpid(pid, &status, WCONTINUED) == pid,
          "Termination event received");

    CHECK(!WIFCONTINUED(status),
          "SIGKILL does not generate continuation event");

    CHECK(WIFSIGNALED(status),
          "Child terminated by signal");

    CHECK(WTERMSIG(status) == SIGKILL,
          "Terminating signal is SIGKILL");

    result = 0;

cleanup:
    if (result != 0) {
        kill(pid, SIGKILL);
        waitpid(pid, NULL, 0);
    }

    return result;
}

int main(void) {
    printf("\n--- Wait option tests ---\n");
    int a = test_wait_options();

    printf("\n--- Stopped process termination tests ---\n");
    int b = test_kill_stopped();

    if (a == 0 && b == 0) {
        printf("\nAll waitpid tests passed\n");
        return 0;
    }

    printf("\nSome waitpid tests failed\n");
    return 1;
}
