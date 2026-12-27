#ifndef INCLUDE_EXEC_SIGNAL_H_
#define INCLUDE_EXEC_SIGNAL_H_

#include <stdint.h>
#include <arch/exec/proc.h>

// forward declaration to prevent circular dependency
typedef struct process process_t;

typedef uint32_t signal_set_t;

#define SIGNAL_MASK(signo) (1U << ((signo) - 1))
#define SIGNAL_UNBLOCKABLE (SIGNAL_MASK(SIGKILL) | SIGNAL_MASK(SIGSTOP))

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

// Aliases
#define SIGIOT      SIGABRT
#define SIGPOLL     SIGIO
#define SIGCLD      SIGCHLD

// Signal limits
#define SIG_MAX     31
#define NSIG        32

typedef struct process_signals {
    signal_set_t pending;
    signal_set_t blocked;
} process_signals_t;

uint8_t signal_init(process_signals_t* signals);
uint8_t signal_clone(process_signals_t* dst, const process_signals_t* src);
uint8_t signal_exec_reset(process_signals_t* signals);

uint8_t signal_valid(int32_t signo);
int32_t signal_send(process_t* target, int32_t signo);

uint8_t signal_has_pending(const process_t* process);
signal_set_t signal_get_deliverable(const process_t* process);
int32_t signal_next_pending(const process_t* process);
void signal_clear_pending(process_t* process, int32_t signo);

void signal_deliver_pending(arch_trapframe_t* tf);
void signal_default_action(int32_t signo);

#endif
