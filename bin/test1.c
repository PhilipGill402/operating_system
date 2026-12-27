#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <stddef.h>

int main(void) {
    if (write(10, "hello world\n", 5) < 0)
        perror("write");
}
