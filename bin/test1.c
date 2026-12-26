#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <stddef.h>

int main() {
    int32_t serial_fd = open("/dev/serial", O_WRONLY, 0);
    dup2(serial_fd, STDOUT_FILENO);
    int32_t pipefd[2];
    if (pipe(pipefd) < 0)
        printf("pipe failed\n");

    write(pipefd[1], "hello", 5);
    
    char buffer[10];
    read(pipefd[0], buffer, 5);

    printf("%s\n", buffer);
}
