#ifndef INCLUDE_SYSCALLS_PROC_H_
#define INCLUDE_SYSCALLS_PROC_H_

#include <arch/exec/proc.h>
#include "exec/process.h"

pid_t sys_waitpid(pid_t pid, int32_t* status, uint32_t options);
pid_t sys_getpid(void);
pid_t sys_getppid(void);
void sys_yield(void);
_Noreturn void sys_exit(int status);
pid_t sys_fork(const arch_trapframe_t* tf);
int32_t sys_exec(arch_trapframe_t* tf, const char* path, const char* const* argv);
intptr_t sys_brk(uintptr_t new_addr);
int32_t sys_kill(pid_t pid, int32_t sig);
int32_t sys_sigprocmask(int32_t how, const sigset_t* set, sigset_t* oldset);
int32_t sys_sigaction(int32_t signo, const sigaction_t* act, sigaction_t* oldact);

#endif
