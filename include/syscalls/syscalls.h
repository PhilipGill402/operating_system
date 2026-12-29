#ifndef INCLUDE_SYSCALLS_H_
#define INCLUDE_SYSCALLS_H_

#include <stdint.h>
#include <stddef.h>
#include <arch/exec/proc.h>
#include <uapi/syscall.h>

void syscall_handler(arch_trapframe_t* tf);

#endif // !INCLUDE_SYSCALLS_H_


