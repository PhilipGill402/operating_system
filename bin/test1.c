#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <stddef.h>

#define DEBUG(x, msg) write(x, msg, strlen(msg))

int main() {
    int32_t serial_fd = open("/dev/serial", O_WRONLY, 0);
    DEBUG(serial_fd, "CHILD EXECUTED\n");
}
