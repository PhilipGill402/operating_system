#ifndef INCLUDE_EXEC_SIGNAL_H_
#define INCLUDE_EXEC_SIGNAL_H_

#include <stdint.h>
#include <uapi/signal.h>
#include <arch/exec/proc.h>

// forward declaration to prevent circular dependency
typedef struct process process_t;

typedef struct process_signals {
    sigset_t pending;
    sigset_t blocked;
    sigaction_t handlers[NSIG];
} process_signals_t;

uint8_t signal_init(process_signals_t* signals);
uint8_t signal_clone(process_signals_t* dst, const process_signals_t* src);
uint8_t signal_exec_reset(process_signals_t* signals);

uint8_t signal_valid(int32_t signo);
int32_t signal_send(process_t* target, int32_t signo);

uint8_t signal_has_pending(const process_t* process);
uint8_t signal_should_interrupt(const process_t* process);
sigset_t signal_get_deliverable(const process_t* process);
int32_t signal_next_pending(const process_t* process);
void signal_clear_pending(process_t* process, int32_t signo);

void signal_deliver_pending(arch_trapframe_t* tf);
void signal_default_action(int32_t signo);

void signal_block(process_t* process, sigset_t mask);
void signal_unblock(process_t* process, sigset_t mask);
void signal_set_mask(process_t* process, sigset_t mask);

int32_t signal_get_action(const process_t* process, int32_t signo, sigaction_t* action);
int32_t signal_set_action(process_t* process, int32_t signo, const sigaction_t* action);
int32_t signal_validate_action(int32_t signo, const sigaction_t* action);

#endif
