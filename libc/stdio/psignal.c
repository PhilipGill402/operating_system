#include <stdio.h>
#include <signal.h>

void psignal(char* prefix, int32_t signo) {
    printf("%s: %s\n", prefix, strsignal(signo));
}
