#include "interrupts/exceptions.h"
#include "syscalls/syscalls.h"
#include "exec/process.h"
#include "exec/signal.h"
#include <arch/asm/helpers.h>
#include <stdio.h>

static inline uint8_t riscv_trap_from_user(const arch_trapframe_t* tf) {
    return (tf->sstatus & SSTATUS_SPP) == 0;
}

void riscv_exception_dispatcher(arch_trapframe_t* tf) {
    uint64_t cause = tf->scause & SCAUSE_CODE_MASK;
    uint8_t fatal = 0;
    process_t* current_process = process_get_current();
    switch(cause) {
        case SCAUSE_BREAKPOINT: break;
        case SCAUSE_ILLEGAL_INSTRUCTION: {
            if (riscv_trap_from_user(tf)) {
                process_exit_signal(SIGILL);
            }                                      
        } break;
        
        case SCAUSE_INST_ACCESS_FAULT:
        case SCAUSE_LOAD_ACCESS_FAULT:
        case SCAUSE_STORE_ACCESS_FAULT:
        case SCAUSE_INST_PAGE_FAULT:
        case SCAUSE_LOAD_PAGE_FAULT:
        case SCAUSE_STORE_PAGE_FAULT: {
            if (riscv_trap_from_user(tf))
                process_exit_signal(SIGSEGV);
            
            serial_printf("Process: %s\n", current_process->name); 
            serial_printf("scause: %l\n", tf->scause);
            serial_printf("sepc: %lx\n", tf->sepc);
            serial_printf("stval: %lx\n", tf->stval);
            serial_printf("sstatus: %lx\n", tf->sstatus);
            panic("Kernel Page Fault\n");
    
            break; // will never run, just in case though
        }

        case SCAUSE_ECALL_FROM_U: {
            tf->sepc += 4; // skip past the ecall instruction
            syscall_handler(tf);
            break;
        }
    }
    
    if (fatal) {
        for (;;) {
            arch_halt();
        }
    }
}
