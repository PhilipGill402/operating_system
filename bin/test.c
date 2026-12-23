#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>

int main() {
    int32_t serial_fd = open("/dev/serial", O_WRONLY, 0);
    
    char buffer[512];
    
    int ret = chdir("/proc");
    if (ret < 0)
        return 0;

    char* cwd = getcwd(buffer, 512);
    if (!cwd)
        return 0;

    (void)write(serial_fd, cwd, strlen(cwd));

    close(serial_fd);
}
