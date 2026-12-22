#include "exec/wait_queue.h"
#include "exec/scheduler.h"
#include "exec/process.h"
#include <arch/asm/helpers.h>
#include <stdlib.h>

uint8_t wait_queue_init(wait_queue_t* wq) {
    if (!wq)
        return 0;

    wq->processes = queue_create(sizeof(process_t*));
    if (wq->processes.capacity == 0)
        return 0;

    return 1;
}

void wait_queue_destroy(wait_queue_t* wq) {
    if (!wq)
        return;
    
    if (!queue_empty(&wq->processes))
        panic("destroying wait queue with processes still in it\n");

    queue_free(&wq->processes);
}

uint8_t wait_queue_wait(wait_queue_t* wq) {
    if (!wq)
        return 0;
    
    uintptr_t irq_state = arch_interrupt_save();

    process_t* current_process = scheduler_get_current();
    if (!current_process) {
        arch_interrupt_restore(irq_state);
        return 0;
    }

    enqueue(&wq->processes, &current_process);
    scheduler_block_current();

    arch_interrupt_restore(irq_state);

    return 1;
}

uint8_t wait_queue_wake_one(wait_queue_t* wq) {
    if (!wq)
        return 0;
    
    uintptr_t irq_state = arch_interrupt_save();

    process_t* proc = *(process_t**)queue_first(&wq->processes);
    if (!proc) {
        arch_interrupt_restore(irq_state);
        return 0;
    }

    if (!scheduler_wake(proc)) {
        arch_interrupt_restore(irq_state);
        return 0;
    }

    (void)dequeue(&wq->processes);

    arch_interrupt_restore(irq_state);

    return 1;
}

size_t wait_queue_wake_all(wait_queue_t* wq) {
    if (!wq)
        return 0;

    size_t num_woken = 0; 

    uintptr_t irq_state = arch_interrupt_save();
    while (!queue_empty(&wq->processes)) {
        if (!wait_queue_wake_one(wq))
            break;

        ++num_woken;
    }

    arch_interrupt_restore(irq_state);

    return num_woken;
}

uint8_t wait_queue_empty(wait_queue_t* wq) {
    if (!wq)
        return 0;

    return queue_empty(&wq->processes);
}
