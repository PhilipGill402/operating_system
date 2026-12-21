#include "syscalls.h"
#include "memory/helpers.h"
#include <log.h>

void syscall_handler(arch_trapframe_t* tf) {
    log_debug("syscall entered\n");
}
