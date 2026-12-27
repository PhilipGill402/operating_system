#ifndef ARCH_RISCV64_INCLUDE_INTERRUPTS_IRQ_H_
#define ARCH_RISCV64_INCLUDE_INTERRUPTS_IRQ_H_

#define SCAUSE_INTERRUPT_BIT   (1ULL << 63)
#define SSTATUS_SPP (1UL << 8)
void riscv_irq_init(void);

#endif
