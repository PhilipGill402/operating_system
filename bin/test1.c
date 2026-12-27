#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <stddef.h>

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
        // Child only needs the write endpoint.
        close(pipefd[0]);

        const char* message = "Hello from the child process!";

        printf("[Child] Writing to pipe\n");

        intptr_t written = write(
            pipefd[1], message, strlen(message));

        printf("[Child] Wrote %d bytes\n", (int)written);

        close(pipefd[1]);

        printf("[Child] Exiting\n");
        exit(written == strlen(message) ? 0 : 1);
    }

    // Parent only needs the read endpoint.
    close(pipefd[1]);

    char buffer[64];
    intptr_t received;

    printf("[Parent] Waiting for data\n");

    while ((received = read(pipefd[0], buffer,
                            sizeof(buffer) - 1)) > 0) {
        buffer[received] = '\0';

        printf("[Parent] Received %d bytes: %s\n",
               (int)received, buffer);
    }

    if (received == 0)
        printf("[Parent] EOF received\n");
    else
        printf("[Parent] Read failed\n");

    close(pipefd[0]);

    int status;
    waitpid(pid, &status, 0);

    printf("[Parent] Child exited with status %d\n", status);

    return 0;
}
