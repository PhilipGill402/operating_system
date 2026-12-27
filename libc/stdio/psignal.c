#include <stdio.h>
#include <sys/signals.h>

void psignal(char* prefix, int32_t signo) {
    printf("%s: %s\n", prefix, strsignal(signo));
}
