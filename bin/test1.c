#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <stddef.h>

int main() {
    int32_t serial_fd = open("/dev/serial", O_WRONLY, 0);
    
    for (size_t i = 0; i < 10000; ++i) {
        fprintf(serial_fd, "%d\n", i);
    }
}
