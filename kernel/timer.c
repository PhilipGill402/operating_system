#include "timer.h"
#include "exec/scheduler.h"
#include <arch/exec/proc.h>

volatile uint32_t ticks = 0;

void timer_callback(arch_trapframe_t* tf) {
    ticks++;
    arch_timer_ack();
    scheduler_tick(arch_trapframe_from_user(tf));
}

uint32_t timer_get_ticks() {
    return ticks;
}
