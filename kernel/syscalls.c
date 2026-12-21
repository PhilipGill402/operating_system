#include "syscalls.h"
#include "memory/helpers.h"
#include <arch/exec/proc.h>
#include <log.h>

void syscall_handler(arch_trapframe_t* tf) {
    log_debug("syscall entered\n");
    arch_trapframe_debug(tf);
}
