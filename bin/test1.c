#include <stdio.h>
#include <stdint.h>
#include <unistd.h>
#include <stdlib.h>
#include <sys/signals.h>

void f(int* x) {
    *x = 10;
}

int main(void) {
    int* x = NULL;
    
    f(x);
}
