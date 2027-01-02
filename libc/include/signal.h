#ifndef LIBC_INCLUDE_SIGNAL_H_
#define LIBC_INCLUDE_SIGNAL_H_

#include <stdint.h>
#include <uapi/signal.h>

char* strsignal(int32_t signo);
int sigemptyset(sigset_t* set);
int sigfillset(sigset_t* set);
int sigaddset(sigset_t* set, int signo);
int sigdelset(sigset_t* set, int signo);
int sigismember(const sigset_t* set, int signo);

int32_t sigaction(int32_t signo, const sigaction_t* act, sigaction_t* oldact);

#endif // !LIBC_SYS_SIGNALS_H_
