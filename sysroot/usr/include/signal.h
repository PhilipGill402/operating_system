#ifndef LIBC_INCLUDE_SIGNAL_H_
#define LIBC_INCLUDE_SIGNAL_H_

#include <stdint.h>
#include <stddef.h>

typedef uint32_t sigset_t;

#define SIGHUP      1   // Hangup
#define SIGINT      2   // Interrupt
#define SIGQUIT     3   // Quit
#define SIGILL      4   // Illegal instruction
#define SIGTRAP     5   // Trace/breakpoint trap
#define SIGABRT     6   // Abort
#define SIGBUS      7   // Bus error
#define SIGFPE      8   // Arithmetic exception
#define SIGKILL     9   // Forced termination
#define SIGUSR1     10  // User-defined signal 1
#define SIGSEGV     11  // Invalid memory access
#define SIGUSR2     12  // User-defined signal 2
#define SIGPIPE     13  // Broken pipe
#define SIGALRM     14  // Alarm timer expiration
#define SIGTERM     15  // Termination request
#define SIGSTKFLT   16  // Stack fault (legacy)
#define SIGCHLD     17  // Child state change
#define SIGCONT     18  // Continue execution
#define SIGSTOP     19  // Forced stop
#define SIGTSTP     20  // Terminal stop
#define SIGTTIN     21  // Background terminal read
#define SIGTTOU     22  // Background terminal write
#define SIGURG      23  // Urgent socket condition
#define SIGXCPU     24  // CPU time limit exceeded
#define SIGXFSZ     25  // File size limit exceeded
#define SIGVTALRM   26  // Virtual timer expiration
#define SIGPROF     27  // Profiling timer expiration
#define SIGWINCH    28  // Terminal window size change
#define SIGIO       29  // I/O event
#define SIGPWR      30  // Power failure
#define SIGSYS      31  // Bad system call
                        
#define NSIG 32

#define SIG_BLOCK   0
#define SIG_UNBLOCK 1
#define SIG_SETMASK 2

char* strsignal(int32_t signo);
int sigemptyset(sigset_t* set);
int sigfillset(sigset_t* set);
int sigaddset(sigset_t* set, int signo);
int sigdelset(sigset_t* set, int signo);
int sigismember(const sigset_t* set, int signo);

#endif // !LIBC_SYS_SIGNALS_H_
