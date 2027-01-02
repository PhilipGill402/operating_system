#include "exec/signal.h"
#include "exec/process.h"
#include <arch/asm/helpers.h>
#include <stdlib.h>
#include <errno.h>

static uint8_t signal_default_ignore(int32_t signo) {
    switch (signo) {
        case SIGCHLD:
        case SIGURG:
        case SIGWINCH: return 1;
        default: return 0;
    }
}

static uint8_t signal_is_ignored(const process_t* process, int32_t signo) {
    if (signo <= 0 || signo >= NSIG)
        return 0;

    if (!process)
        return 0;
    
    sighandler_t handler = process->signals.handlers[signo].sa_handler;

    if (handler == SIG_IGN)
        return 1;

    if (handler == SIG_DFL)
        return signal_default_ignore(signo);

    return 0;
}

uint8_t signal_init(process_signals_t* signals) {
    if (!signals)
        return 0;

    signals->pending = 0;
    signals->blocked = 0;
    
    for (size_t i = 1; i < NSIG; ++i)
        signals->handlers[i] = (sigaction_t) {
            .sa_handler = SIG_DFL,
            .sa_mask = 0,
            .sa_flags = 0,
        };

    return 1;
}

uint8_t signal_clone(process_signals_t* dst, const process_signals_t* src) {
    if (!dst || !src)
        return 0;

    dst->pending = 0;
    dst->blocked = src->blocked;

    for (size_t i = 1; i < NSIG; ++i)
        dst->handlers[i] = src->handlers[i];

    return 1;
}

uint8_t signal_exec_reset(process_signals_t* signals) {
    if (!signals)
        return 0;

    for (size_t i = 1; i < NSIG; ++i) {
        sighandler_t handler = signals->handlers[i].sa_handler; 
        if (handler != SIG_IGN) {
            signals->handlers[i] = (sigaction_t) {
                .sa_handler = SIG_DFL,
                .sa_mask = 0,
                .sa_flags = 0,
            };
        }
    }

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
    if (!process)
        return 0;

    sigset_t deliverable = signal_get_deliverable(process);
    for (size_t i = 1; i < NSIG; ++i) {
        if (!(deliverable & SIGNAL_MASK(i)))
            continue;

        if (signal_is_ignored(process, i))
            continue;

        if (i == SIGCONT && process->signals.handlers[i].sa_handler == SIG_DFL)
            continue;

        return 1;
    }

    return 0;
}

sigset_t signal_get_deliverable(const process_t* process) {
    if (!process)
        return 0;

    return process->signals.pending & ~process->signals.blocked;
}

int32_t signal_next_pending(const process_t* process) {
    if (!process)
        return -1;
    
    sigset_t deliverable = signal_get_deliverable(process);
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


    if (target->lifecycle.state == PROC_STOPPED) {
        if (signo == SIGCONT || signo == SIGKILL)
            process_continue(target, signo);
    }

    sighandler_t handler = target->signals.handlers[signo].sa_handler;

    if (handler == SIG_IGN)
        goto cleanup;

    if (handler == SIG_DFL && signal_default_ignore(signo) && !(target->signals.blocked & SIGNAL_MASK(signo)))
        goto cleanup;

    target->signals.pending |= SIGNAL_MASK(signo);
    
    if (signal_should_interrupt(target))
        wait_queue_interrupt(target);
    
cleanup:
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
        
        sighandler_t handler = current_process->signals.handlers[signo].sa_handler;
        
        if (handler == SIG_IGN)
            continue;

        if (handler == SIG_DFL) {
            signal_default_action(signo);
            continue;
        }

        panic("custom handlers unsupported\n");
    }

    arch_interrupt_restore(irq_state);
}

void signal_block(process_t* process, sigset_t mask) {
    if (!process)
        return;
    
    process->signals.blocked |= mask & ~SIGNAL_UNBLOCKABLE;
}

void signal_unblock(process_t* process, sigset_t mask) {
    if (!process)
        return;

    process->signals.blocked &= ~mask;
}

void signal_set_mask(process_t* process, sigset_t mask) {
    if (!process)
        return;

    process->signals.blocked = (mask & ~SIGNAL_UNBLOCKABLE);
}

int32_t signal_validate_action(int32_t signo, const sigaction_t* action) {
    if (signo <= 0 || signo >= NSIG)
        return EINVAL;

    if (!action)
        return EINVAL;

    if (signo == SIGKILL || signo == SIGSTOP)
        return EINVAL;

    // currently dont accept custom handlers
    if (action->sa_handler != SIG_DFL && action->sa_handler != SIG_IGN)
        return EINVAL;
    
    // no flags supported as of now
    if (action->sa_flags != 0)
        return EINVAL;

    return 0;
}

int32_t signal_set_action(process_t* process, int32_t signo, const sigaction_t* action) {
    if (!process || !action)
        return EINVAL;
    
    int32_t ret = signal_validate_action(signo, action);
    if (ret < 0)
        return ret;
    
    process->signals.handlers[signo] = *action;
    process->signals.handlers[signo].sa_mask &= ~SIGNAL_UNBLOCKABLE;

    if (signal_is_ignored(process, signo))
        signal_clear_pending(process, signo);

    return 0;
}

int32_t signal_get_action(const process_t* process, int32_t signo, sigaction_t* action) {
    if (signo <= 0 || signo >= NSIG)
        return EINVAL;

    if (!process || !action)
        return EINVAL;
    
    *action = process->signals.handlers[signo];

    return 0;
}




