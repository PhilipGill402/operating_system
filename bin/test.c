#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <stddef.h>

#define DEBUG(x, msg) write(x, msg, strlen(msg))

static int32_t serial_fd;

intptr_t readline(int32_t fd, char* buffer, size_t size) {
    if (size == 0)
        return 0;

    char c; 
    intptr_t bytes_read = 0;
    
    while (bytes_read < size - 1) {
        char c;
        intptr_t ret = read(fd, &c, 1);

        if (ret < 0) {
            buffer[bytes_read] = '\0';
            return -1;
        }

        if (ret == 0)
            break;

        if (c == '\n' || c == '\r' || c == '\0')
            break;

        buffer[bytes_read++] = c;

        // echo
        write(serial_fd, &c, 1);
    }

    buffer[bytes_read] = '\0';
    
    return bytes_read;
}

void test_exec() {
    DEBUG(serial_fd, "MADE IT\n");
    int32_t child = fork();
    if (child < 0) {
        DEBUG(serial_fd, "FORK FAILED\n");
        return;
    }

    if (child == 0) {
        const char* argv[] = { "test1", NULL };
         
        if (execve("/bin/test1", argv) < 0)
            DEBUG(serial_fd, "EXEC FAILED\n");
        else
            DEBUG(serial_fd, "SHOULD NOT MAKE IT HERE\n");
    }
    
}

int main() {
    serial_fd = open("/dev/serial", O_WRONLY, 0);
    test_exec();
    
    DEBUG(serial_fd, "made it back to parent\n");
    for (;;) {}

    /* 
    int32_t input_fd = open("/dev/input", O_RDONLY, 0);
    if (input_fd < 0)
        return 0;
    
    while (1) {
        write(serial_fd, "\n>> ", 4);
        char buffer[512];
        intptr_t bytes_read = readline(input_fd, buffer, sizeof(buffer));
        if (bytes_read < 0) {
            strcpy(buffer, "error");
            bytes_read = 5;
            write(serial_fd, buffer, bytes_read);
        }

        if (strcmp(buffer, "exit") == 0)
            break;
    }
    

    close(serial_fd);
    close(input_fd);
    */
}
