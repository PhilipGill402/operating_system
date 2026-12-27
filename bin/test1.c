#include <stdio.h>
#include <stdint.h>
#include <unistd.h>
#include <stdlib.h>
#include <sys/signals.h>

int main(void) {
    int32_t pipefd[2];

    if (pipe(pipefd) < 0) {
        printf("pipe failed\n");
        return 1;
    }

    int32_t pid = fork();

    if (pid < 0) {
        printf("fork failed\n");
        close(pipefd[0]);
        close(pipefd[1]);
        return 1;
    }

    if (pid == 0) {
        close(pipefd[0]);

        printf("[Child] Starting infinite loop\n");

        // Notify parent that the child is running.
        if (write(pipefd[1], "R", 1) != 1)
            exit(1);

        close(pipefd[1]);

        while (1) {
            __asm__ volatile("nop");
        }
    }

    close(pipefd[1]);

    char ready;

    if (read(pipefd[0], &ready, 1) != 1) {
        printf("[Parent] Child startup failed\n");
        close(pipefd[0]);
        waitpid(pid, NULL, 0);
        return 1;
    }

    close(pipefd[0]);

    printf("[Parent] Sending SIGKILL to PID %d\n", pid);

    if (kill(pid, SIGKILL) < 0) {
        printf("[Parent] kill failed\n");
        return 1;
    }

    printf("[Parent] Waiting for child\n");

    int32_t status;

    if (waitpid(pid, &status, 0) < 0) {
        printf("[Parent] waitpid failed\n");
        return 1;
    }

    printf("[Parent] Child wait status: %d\n", status);

    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL) {
        printf("[PASS] Child terminated by SIGKILL\n");
        return 0;
    }

    printf("[FAIL] Unexpected termination status\n");
    return 1;
}
