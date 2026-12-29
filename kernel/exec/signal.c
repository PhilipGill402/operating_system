#include "exec/signal.h"
#include "exec/process.h"
#include <arch/asm/helpers.h>
#include <stdlib.h>
#include <errno.h>

uint8_t signal_init(process_signals_t* signals) {
    if (!signals)
        return 0;

    signals->pending = 0;
    signals->blocked = 0;

    return 1;
}

uint8_t signal_clone(process_signals_t* dst, const process_signals_t* src) {
    if (!dst || !src)
        return 0;

    dst->pending = 0;
    dst->blocked = src->blocked;

    return 1;
}

uint8_t signal_exec_reset(process_signals_t* signals) {
    if (!signals)
        return 0;

    return 1;
}

uint8_t signal_valid(int32_t signo) {
    return signo > 0 && signo <= SIG_MAX;
}

uint8_t signal_has_pending(const process_t* process) {
    if (!process)
        return 0;

    return process->signals.pending != 0;
}

uint8_t signal_should_interrupt(const process_t* process) {
    signal_set_t deliverable = signal_get_deliverable(process);
    signal_set_t ignored = SIGNAL_MASK(SIGCHLD) | SIGNAL_MASK(SIGURG) | SIGNAL_MASK(SIGWINCH) | SIGNAL_MASK(SIGCONT);

    return (deliverable & ~ignored) != 0;
}

signal_set_t signal_get_deliverable(const process_t* process) {
    if (!process)
        return 0;

    return process->signals.pending & ~process->signals.blocked;
}

int32_t signal_next_pending(const process_t* process) {
    if (!process)
        return -1;
    
    signal_set_t deliverable = signal_get_deliverable(process);
    if (deliverable & SIGNAL_MASK(SIGKILL))
        return SIGKILL;

    for (int32_t signo = 1; signo < NSIG; ++signo) {
        if (deliverable & SIGNAL_MASK(signo))
            return signo;
    }

    return 0;
}

void signal_clear_pending(process_t* process, int32_t signo) {
    if (!process || !signal_valid(signo))
        return;

    uintptr_t irq_state = arch_interrupt_save();

    process->signals.pending &= ~SIGNAL_MASK(signo);

    arch_interrupt_restore(irq_state);
}

int32_t signal_send(process_t* target, int32_t signo) {
    if (!target)
        return ESRCH;

    if (!signal_valid(signo))
        return EINVAL;
    
    uintptr_t irq_state = arch_interrupt_save();

    if (signo == SIGSTOP || signo == SIGTSTP || signo == SIGTTIN || signo == SIGTTOU)
        target->signals.pending &= ~SIGNAL_MASK(SIGCONT);
    else if (signo == SIGCONT)
        target->signals.pending &= ~(SIGNAL_MASK(SIGSTOP) | SIGNAL_MASK(SIGTSTP) | SIGNAL_MASK(SIGTTIN) | SIGNAL_MASK(SIGTTOU));

    target->signals.pending |= SIGNAL_MASK(signo);

    if (target->lifecycle.state == PROC_STOPPED) {
        if (signo == SIGCONT || signo == SIGKILL)
            process_continue(target, signo);
    }
    
    if (signal_should_interrupt(target))
        wait_queue_interrupt(target);
    
    arch_interrupt_restore(irq_state);

    return 0;
}

void signal_default_action(int32_t signo) {
    switch (signo) {
        // Default Action: core dump
        case SIGQUIT:
        case SIGILL:
        case SIGTRAP:
        case SIGABRT:
        case SIGBUS:
        case SIGFPE:
        case SIGSEGV:
        case SIGXCPU:
        case SIGXFSZ:
        case SIGSYS: // TODO: add core dump
        // Default Action: terminate 
        case SIGHUP:
        case SIGINT:
        case SIGKILL:
        case SIGUSR1:
        case SIGUSR2:
        case SIGPIPE:
        case SIGALRM:
        case SIGTERM:
        case SIGSTKFLT:
        case SIGVTALRM:
        case SIGPROF:
        case SIGIO:
        case SIGPWR: process_exit_signal(signo); break;

        // Default Action: ignore
        case SIGCHLD:
        case SIGURG:
        case SIGWINCH: return;
    
        // Default Action: stop
        case SIGSTOP:
        case SIGTSTP:
        case SIGTTIN:
        case SIGTTOU: process_stop_current(signo); break;

        // Default Action: continue
        // handled in signal send
        case SIGCONT: return;

        default: return;
    }
}

void signal_deliver_pending(arch_trapframe_t* tf) {
    (void)tf; 

    process_t* current_process = process_get_current();
    if (!current_process)
        panic("can't deliver signal to NULL current process\n");
    
    uintptr_t irq_state = arch_interrupt_save();
    
    int32_t signo;
    while ((signo = signal_next_pending(current_process)) > 0) {
        signal_clear_pending(current_process, signo);
        signal_default_action(signo);
    }

    arch_interrupt_restore(irq_state);
}

void signal_block(process_t* process, signal_set_t mask) {
    if (!process)
        return;
    
    process->signals.blocked |= mask & ~SIGNAL_UNBLOCKABLE;
}

void signal_unblock(process_t* process, signal_set_t mask) {
    if (!process)
        return;

    process->signals.blocked &= ~mask;
}

void signal_set_mask(process_t* process, signal_set_t mask) {
    if (!process)
        return;

    process->signals.blocked = (mask & ~SIGNAL_UNBLOCKABLE);
}
