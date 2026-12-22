#ifndef INCLUDE_SYSCALLS_PROC_H_
#define INCLUDE_SYSCALLS_PROC_H_

#include "exec/process.h"

pid_t sys_waitpid(pid_t pid, int* status);
pid_t sys_getpid(void);
pid_t sys_getppid(void);
void sys_yield(void);
_Noreturn void sys_exit(int status);

#endif
