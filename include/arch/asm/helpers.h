#ifndef INCLUDE_ARCH_ASM_HELPERS_H_
#define INCLUDE_ARCH_ASM_HELPERS_H_

#include <stdint.h>

void arch_disable_interrupts(void);
void arch_enable_interrupts(void);
uintptr_t arch_interrupt_save(void);
void arch_interrupt_restore(uintptr_t state);
void arch_halt(void);
void arch_cpu_relax(void);

#endif // !ARCH_ASM_
