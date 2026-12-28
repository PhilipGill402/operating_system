#include "exec/wait_queue.h"
#include "exec/scheduler.h"
#include "exec/process.h"
#include "exec/signal.h"
#include <arch/asm/helpers.h>
#include <stdlib.h>
#include <errno.h>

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

int32_t wait_queue_wait_interruptible(wait_queue_t* wq) {
    if (!wq)
        return EINVAL;

    uintptr_t irq_state = arch_interrupt_save();

    process_t* current_process = scheduler_get_current();
    if (!current_process) {
        arch_interrupt_restore(irq_state);
        return EINVAL;
    }

    if (signal_should_interrupt(current_process)) {
        arch_interrupt_restore(irq_state);
        return EINTR;
    }

    current_process->sched.waiting_on = wq;
    current_process->sched.wait_interruptible = 1;

    enqueue(&wq->processes, &current_process);
    scheduler_block_current();

    current_process->sched.waiting_on = NULL;
    current_process->sched.wait_interruptible = 0;

    int32_t ret = 0;

    if (signal_should_interrupt(current_process)) {
        arch_interrupt_restore(irq_state);
        return EINTR;
    }

    arch_interrupt_restore(irq_state);
    
    return ret;
}

uint8_t wait_queue_wake_one(wait_queue_t* wq) {
    if (!wq)
        return 0;
    
    uintptr_t irq_state = arch_interrupt_save();

    process_t** entry = (process_t**)queue_first(&wq->processes);
    if (!entry || !*entry) {
        arch_interrupt_restore(irq_state);
        return 0;
    }

    process_t* proc = *entry;

    if (!scheduler_wake(proc)) {
        arch_interrupt_restore(irq_state);
        return 0;
    }

    dequeue(&wq->processes);

    proc->sched.waiting_on = NULL;
    proc->sched.wait_interruptible = 0;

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

void wait_queue_interrupt(process_t* process) {
    uintptr_t irq_state = arch_interrupt_save();
        
    if (!process->sched.waiting_on || !process->sched.wait_interruptible) {
        arch_interrupt_restore(irq_state);
        return;
    }

    if (process->lifecycle.state != PROC_BLOCKED) {
        arch_interrupt_restore(irq_state);
        return;
    }

    wait_queue_t* wq = process->sched.waiting_on;
    
    size_t count = queue_size(&wq->processes);
    uint8_t proc_found = 0;
    for (size_t i = 0; i < queue_size(&wq->processes); ++i) {
        process_t** entry = (process_t**)dequeue(&wq->processes);
        if (!entry)
            continue;

        process_t* curr_proc = *entry;
        if (process == curr_proc) {
            proc_found = 1;
            continue;
        }

        enqueue(&wq->processes, &curr_proc);
    }
    
    if (proc_found) {
        process->sched.waiting_on = NULL;
        process->sched.wait_interruptible = 0;
        process->lifecycle.state = PROC_READY;

        scheduler_admit_ready(process);
    }
    

    arch_interrupt_restore(irq_state);
}
