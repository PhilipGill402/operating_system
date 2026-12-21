#include "timer.h"

volatile uint32_t ticks = 0;

void timer_callback(arch_trapframe_t* tf) {
    ticks++;
    arch_timer_ack();
}

uint32_t timer_get_ticks() {
    return ticks;
}
