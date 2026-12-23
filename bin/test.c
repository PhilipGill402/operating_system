#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <stddef.h>

int main() {
    int32_t serial_fd = open("/dev/serial", O_WRONLY, 0);
    int32_t proc_fd = open("/proc/meminfo", O_RDONLY, 0);
    if (proc_fd < 0)
        return 0;
    
    char buffer[512];
    intptr_t bytes_read = read(proc_fd, buffer, 512);
    if (bytes_read < 0) {
        strcpy(buffer, "error");
        bytes_read = 6;
    }

    (void)write(serial_fd, buffer, bytes_read);

    close(serial_fd);
    close(proc_fd);
}
