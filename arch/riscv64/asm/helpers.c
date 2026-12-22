#include <arch/asm/helpers.h>

#define SSTATUS_SIE (1UL << 1)

void arch_disable_interrupts(void) {
    __asm__ volatile("csrci sstatus, 2" ::: "memory");
}

void arch_enable_interrupts(void) {
    __asm__ volatile("csrsi sstatus, 2" ::: "memory");
}

void arch_halt(void) {
    __asm__ volatile("wfi");
}

void arch_cpu_relax(void) {
    __asm__ volatile("nop");
}

uintptr_t arch_interrupt_save(void) {
    uintptr_t state;

    asm volatile("csrrci %0, sstatus, 2" : "=r"(state) :: "memory");

    return state & SSTATUS_SIE;
}

void arch_interrupt_restore(uintptr_t state) {
    if (state & SSTATUS_SIE) {
        asm volatile("csrsi sstatus, 2" ::: "memory");
    } else {
        asm volatile("csrci sstatus, 2" ::: "memory");
    }
}
