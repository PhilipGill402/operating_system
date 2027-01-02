#include "syscalls/syscalls.h"
#include "syscalls/proc.h"
#include "syscalls/file.h"
#include <arch/exec/proc.h>
#include <arch/asm/helpers.h>
#include <log.h>

void syscall_handler(arch_trapframe_t* tf) {
    uintptr_t irq_state = arch_interrupt_save();

    uint64_t sys_num = arch_trapframe_get_arg(tf, 1);
    uint64_t arg1 = arch_trapframe_get_arg(tf, 2);
    uint64_t arg2 = arch_trapframe_get_arg(tf, 3);
    uint64_t arg3 = arch_trapframe_get_arg(tf, 4);
    uint64_t arg4 = arch_trapframe_get_arg(tf, 5);
    uint64_t arg5 = arch_trapframe_get_arg(tf, 6);
    uint64_t arg6 = arch_trapframe_get_arg(tf, 7);
    uint64_t arg7 = arch_trapframe_get_arg(tf, 8);
    uint64_t ret = 0;

    switch(sys_num) {
        case SYS_WAITPID: ret = (uint64_t)sys_waitpid(arg1, (int32_t*)arg2, arg3); break;
        case SYS_GETPID: ret = (uint64_t)sys_getpid(); break;
        case SYS_GETPPID: ret = (uint64_t)sys_getppid(); break;
        case SYS_YIELD: sys_yield(); break;
        case SYS_EXIT: sys_exit(arg1); break;
        case SYS_WRITE: ret = (uint64_t)sys_write(arg1, (const void*)arg2, arg3); break;
        case SYS_OPEN: ret = (uint64_t)sys_open((const char*)arg1, arg2, arg3); break;
        case SYS_CLOSE: ret = (uint64_t)sys_close(arg1); break;
        case SYS_GETCWD: ret = (uint64_t)sys_getcwd((char*)arg1, arg2); break;
        case SYS_CHDIR: ret = (uint64_t)sys_chdir((const char*)arg1); break;
        case SYS_READ: ret = (uint64_t)sys_read(arg1, (void*)arg2, arg3); break;
        case SYS_FORK: ret = (uint64_t)sys_fork(tf); break;
        case SYS_EXECVE: ret = (uint64_t)sys_exec(tf, (const char*)arg1, (const char* const*)arg2); break;
        case SYS_BRK: ret = (uint64_t)sys_brk(arg1); break;
        case SYS_GETDENTS: ret = (uint64_t)sys_getdents(arg1, (sys_dirent_t*)arg2, arg3); break;
        case SYS_DUP: ret = (uint64_t)sys_dup(arg1); break;
        case SYS_DUP2: ret = (uint64_t)sys_dup2(arg1, arg2); break;
        case SYS_PIPE: ret = (uint64_t)sys_pipe((int32_t*)arg1); break; 
        case SYS_KILL: ret = (uint64_t)sys_kill(arg1, arg2); break;
        case SYS_SIGPROCMASK: ret = (uint64_t)sys_sigprocmask(arg1, (const sigset_t*)arg2, (sigset_t*)arg3); break;
        case SYS_SIGACTION: ret = (uint64_t)sys_sigaction(arg1, (const sigaction_t*)arg2, (sigaction_t*)arg3); break;
    }
    
    arch_trapframe_set_ret(tf, ret);
    arch_interrupt_restore(irq_state);
}
