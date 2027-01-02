#include "syscalls/proc.h"
#include "memory/helpers.h"
#include "memory/page_allocator.h"
#include "exec/scheduler.h"
#include <arch/asm/helpers.h>
#include <limits.h>
#include <uapi/signal.h>
#include <stdlib.h>
#include <helpers.h>
#include <errno.h>

pid_t sys_waitpid(pid_t pid, int32_t* status, uint32_t options) {
    int32_t child_status;
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("waitpid called with NULL current process\n");

    if (status && !memory_validate_user_range((uintptr_t)status, sizeof(int), current_process->mem.addr_space, ARCH_PAGE_WRITE))
        return EFAULT;
    
    pid_t ret = process_waitpid(pid, &child_status, options);
    if (ret == PROC_INVALID_PID)
        return ESRCH;

    if (status && !memory_copy_to_user(status, &child_status, sizeof(int), current_process->mem.addr_space))
        return EFAULT;

    return ret;
}

pid_t sys_getpid(void) {
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("getpid called with NULL current process");

    return current_process->pid;
}

pid_t sys_getppid(void) {
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("getpid called with NULL current process");

    return current_process->lifecycle.parent;
}

void sys_yield(void) {
    scheduler_yield();
}

_Noreturn void sys_exit(int status) {
    process_exit(status);
}

pid_t sys_fork(const arch_trapframe_t* tf) {
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("fork called with NULL current process");

    process_t* child = process_clone(current_process, tf);
    if (!child)
        return ENOMEM;
    
    process_register(child, current_process);
    scheduler_admit(child);

    return child->pid;
}

int32_t sys_exec(arch_trapframe_t* tf, const char* path, const char* const* argv) {
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("exec called with NULL current process");
    
    int32_t argc = 0;
    char* kargv[ARGV_MAX + 1] = { 0 };
    int32_t ret = 0;
    while (argc < ARGV_MAX) {
        const char* user_arg = NULL;
        if (!memory_copy_from_user(&user_arg, &argv[argc], sizeof(user_arg), current_process->mem.addr_space)) {
            ret = EFAULT;
            goto cleanup;
        }

        if (!user_arg)
            break;

        kargv[argc] = kzmalloc(ARGV_LENGTH_MAX);
        if (!kargv[argc]) {
            ret = ENOMEM;
            goto cleanup;
        }

        if (!memory_copy_string_from_user(kargv[argc], user_arg, ARGV_LENGTH_MAX, current_process->mem.addr_space)) {
            ret = EFAULT;
            goto cleanup;
        }

        ++argc;
    }
    
    char kpath[PATH_MAX];
    if (!memory_copy_string_from_user(kpath, path, PATH_MAX, current_process->mem.addr_space)) {
        ret = EFAULT;
        goto cleanup;
    }

    if (!process_exec(current_process, tf, kpath, argc, (const char* const*)kargv)) {
        ret = ENOMEM;
        goto cleanup;
    }

cleanup:
    for (size_t i = 0; i < ARGV_MAX; ++i) {
        if (kargv[i])
            kfree(kargv[i]);
    }

    return ret;
}

intptr_t sys_brk(uintptr_t new_addr) {
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("brk called with NULL current process\n");
    
    if (new_addr == 0)
        return current_process->mem.heap_break;

    if (new_addr > arch_user_heap_end || new_addr < current_process->mem.heap_start)
        return ENOMEM;

    if (new_addr <= current_process->mem.heap_mapped_end) {
        current_process->mem.heap_break = new_addr;
    } else {
        uintptr_t new_mapped_end = ALIGN_UP(new_addr, PAGE_SIZE);
        size_t num_pages = (new_mapped_end - current_process->mem.heap_mapped_end) / PAGE_SIZE;
        if (!memory_alloc_pages(current_process->mem.addr_space, current_process->mem.heap_mapped_end, num_pages, ARCH_PAGE_PRESENT | ARCH_PAGE_OWNED | ARCH_PAGE_USER | ARCH_PAGE_WRITE | ARCH_PAGE_READ))
            return ENOMEM;

        current_process->mem.heap_mapped_end = new_mapped_end;
        current_process->mem.heap_break = new_addr;
    }

    return current_process->mem.heap_break; 
}

int32_t sys_kill(pid_t pid, int32_t sig) {
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("kill called with NULL current process\n");
    
    uintptr_t irq_state = arch_interrupt_save();

    process_t* target = process_lookup(pid);
    if (!target) {
        arch_interrupt_restore(irq_state);
        return ESRCH;
    }
    
    // reject signals to kill kernel processes
    if (target->mem.addr_space == arch_kernel_address_space()) {
        arch_interrupt_restore(irq_state);
        return EPERM;
    }
    
    int32_t ret = signal_send(target, sig);

    arch_interrupt_restore(irq_state);
    return ret;
}

int32_t sys_sigprocmask(int32_t how, const sigset_t* set, sigset_t* oldset) {
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("sigprocmask called with NULL current process\n");
    
    if (set && how != SIG_BLOCK && how != SIG_UNBLOCK && how != SIG_SETMASK)
        return EINVAL;

    uintptr_t irq_state = arch_interrupt_save();
    

    sigset_t kset = 0;
    sigset_t koldset = current_process->signals.blocked;
    if (set) {
        if (!memory_validate_user_range((uintptr_t)set, sizeof(sigset_t), current_process->mem.addr_space, ARCH_PAGE_READ)) {
            arch_interrupt_restore(irq_state);
            return EFAULT;
        }

        if (!memory_copy_from_user(&kset, set, sizeof(sigset_t), current_process->mem.addr_space)) {
            arch_interrupt_restore(irq_state);
            return EFAULT;
        }
    }

    if (oldset) {
        if (!memory_validate_user_range((uintptr_t)oldset, sizeof(sigset_t), current_process->mem.addr_space, ARCH_PAGE_WRITE))  {
            arch_interrupt_restore(irq_state);
            return EFAULT;
        }
        
        if (!memory_copy_to_user(oldset, &koldset, sizeof(sigset_t), current_process->mem.addr_space)) {
            arch_interrupt_restore(irq_state);
            return EFAULT;
        }
    }
    
    if (!set) {
        arch_interrupt_restore(irq_state);
        return 0;
    }

    switch (how) {
        case SIG_BLOCK: {
            signal_block(current_process, kset);         
        } break;

        case SIG_UNBLOCK: {
            signal_unblock(current_process, kset);
        } break;

        case SIG_SETMASK: {
            signal_set_mask(current_process, kset);
        } break;

        default: {
            arch_interrupt_restore(irq_state);
            return EINVAL;
        }  
    }

    arch_interrupt_restore(irq_state);
    return 0; 
}

int32_t sys_sigaction(int32_t signo, const sigaction_t* act, sigaction_t* oldact) {
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("sigaction called with NULL current process\n");

    if (!signal_valid(signo))
        return EINVAL;
    
    int32_t ret = 0;
    uintptr_t irq_state = arch_interrupt_save();

    sigaction_t kaction;
    if (act) {
        if (!memory_validate_user_range((uintptr_t)act, sizeof(sigaction_t), current_process->mem.addr_space, ARCH_PAGE_READ)) {
            ret = EFAULT;
            goto cleanup;
        }

        if (!memory_copy_from_user(&kaction, act, sizeof(sigaction_t), current_process->mem.addr_space)) {
            ret = EFAULT;
            goto cleanup;
        }
        
        int32_t sig_ret = signal_validate_action(signo, &kaction);
        if (sig_ret < 0) {
            ret = sig_ret;
            goto cleanup;
        }
    }
    
    if (oldact) {
        if (!memory_validate_user_range((uintptr_t)oldact, sizeof(sigaction_t), current_process->mem.addr_space, ARCH_PAGE_WRITE)) {
            ret = EFAULT;
            goto cleanup;
        }

        sigaction_t old_kaction;
        int32_t sig_ret = signal_get_action(current_process, signo, &old_kaction);
        if (sig_ret < 0) {
            ret = sig_ret;
            goto cleanup;
        }

        if (!memory_copy_to_user(oldact, &old_kaction, sizeof(sigaction_t), current_process->mem.addr_space)) {
            ret = EFAULT;
            goto cleanup;
        }
    }

    if (act) {
        int32_t sig_ret = signal_set_action(current_process, signo, &kaction);
        if (sig_ret < 0) {
            ret = sig_ret;
            goto cleanup;
        }
    } 

cleanup:
    arch_interrupt_restore(irq_state);
    return ret;
}

