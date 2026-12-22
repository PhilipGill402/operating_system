#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>

int main() {
    int32_t serial_fd = open("/dev/serial", O_WRONLY, 0);
    
    char msg[] = "hello world\n";

    (void)write(serial_fd, msg, sizeof(msg));
}
