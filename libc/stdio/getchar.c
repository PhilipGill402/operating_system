#include <stdio.h>

int getchar() {
    char c;
    if (read(STDIN_FILENO, &c, 1) != 1) return -1;

    return (int)c;
}
