#include "syscalls/proc.h"
#include "memory/helpers.h"
#include "exec/scheduler.h"
#include <stdlib.h>

pid_t sys_waitpid(pid_t pid, int* status) {
    int child_status;
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("waitpid called with NULL current process\n");

    if (status && !memory_validate_user_range((uintptr_t)status, sizeof(int), current_process->mem.addr_space, ARCH_PAGE_WRITE))
        return -1;
    
    pid_t ret = process_waitpid(pid, &child_status);
    if (ret == PROC_INVALID_PID)
        return -1;

    if (status && !memory_copy_to_user(status, &child_status, sizeof(int), current_process->mem.addr_space))
        return -1;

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
        return -1;
    
    process_register(child, current_process);
    scheduler_admit(child);

    return child->pid;
}
