#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <stddef.h>

int main() {
    int32_t serial_fd = open("/dev/serial", O_WRONLY, 0);
    int32_t input_fd = open("/dev/input", O_RDONLY, 0);
    if (input_fd < 0)
        return 0;
    
    char buffer[512];
    intptr_t bytes_read = read(input_fd, buffer, 512);
    if (bytes_read < 0) {
        strcpy(buffer, "error");
        bytes_read = 6;
    }

    (void)write(serial_fd, buffer, bytes_read);

    bytes_read = read(input_fd, buffer, 512);
    if (bytes_read < 0) {
        strcpy(buffer, "error");
        bytes_read = 6;
    }

    (void)write(serial_fd, buffer, bytes_read);

    close(serial_fd);
    close(input_fd);
}
