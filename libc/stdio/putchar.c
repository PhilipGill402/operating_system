#include <stdio.h>


int putchar(int ic) {
    char c = (char)ic;
    if (write(STDOUT_FILENO, &c, 1) != 1) return -1;

    return ic;
}
