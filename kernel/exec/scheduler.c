#include <queue.h>
#include <arch/asm/helpers.h>
#include <arch/exec/user_mode.h>
#include "exec/process.h"
#include "exec/scheduler.h"

#include <log.h>

static queue_t ready_queue;
static process_t* current_process;
static process_t* idle_process;
static uint8_t scheduling_started;
static uint8_t reschedule_requested;
static arch_context_t* boot_context;

static void scheduler_idle_entry(void) {
    arch_enable_interrupts();
    for (;;) {
        scheduler_yield();
    }
}

uint8_t scheduler_init(void) {
    ready_queue = queue_create(sizeof(process_t*));
    if (ready_queue.capacity == 0)
        return 0;

    current_process = NULL;
    
    idle_process = process_alloc_kernel("IDLE", scheduler_idle_entry, 1, PROC_INVALID_PID);
    if (!idle_process)
        return 0;

    boot_context = arch_context_empty();
    if (!boot_context)
        return 0;

    scheduling_started = 0;
    reschedule_requested = 0;

    return 1;
}

_Noreturn void scheduler_start(void) {
    if (scheduling_started)
        panic("can't restart scheduling\n");

    arch_disable_interrupts();

    process_t* first_process = queue_empty(&ready_queue) ? idle_process : *(process_t**)dequeue(&ready_queue);
    if (!first_process)
        panic("can't find a first process\n");
    
    first_process->sched.ticks_remaining = SCHED_QUANTUM_TICKS;
    first_process->lifecycle.state = PROC_RUNNING;
    current_process = first_process;
    scheduling_started = 1;
    reschedule_requested = 0;

    arch_address_space_activate(first_process->mem.addr_space);
    arch_context_switch(boot_context, first_process->ctx);

    panic("first process somehow returned\n");
}

uint8_t scheduler_admit(process_t* proc) {
    if (!proc)
        return 0;

    if (proc->lifecycle.state != PROC_NEW)
        return 0;

    if (!proc->ctx)
        return 0;

    if (proc == idle_process)
        return 0;

    enqueue(&ready_queue, &proc);
    proc->lifecycle.state = PROC_READY;

    return 1;
}

process_t* scheduler_get_current(void) {
    return current_process;
}

void scheduler_schedule(void) {
    uintptr_t irq_state = arch_interrupt_save();

    process_t* outgoing = scheduler_get_current();

    if (queue_empty(&ready_queue) && outgoing->lifecycle.state == PROC_RUNNING) {
        arch_interrupt_restore(irq_state);
        return;
    }
    
    process_t* incoming = queue_empty(&ready_queue) ? idle_process : *(process_t**)dequeue(&ready_queue);
    if (outgoing->lifecycle.state == PROC_RUNNING) {
        if (outgoing != idle_process)
            enqueue(&ready_queue, &outgoing);
        
        outgoing->lifecycle.state = PROC_READY;
    }
    
    incoming->sched.ticks_remaining = SCHED_QUANTUM_TICKS;
    incoming->lifecycle.state = PROC_RUNNING;
    ++incoming->stats.ctx_switches;

    current_process = incoming;
    
    arch_address_space_activate(incoming->mem.addr_space);
    arch_context_switch(outgoing->ctx, incoming->ctx);
    arch_interrupt_restore(irq_state);
}

void scheduler_yield(void) {
    if (!scheduling_started)
        return;

    if (!current_process || current_process->lifecycle.state != PROC_RUNNING)
        panic("NULL current_process or current_process is not running so can't yield\n");
    
    scheduler_schedule();
}

_Noreturn void scheduler_exit_current(void) {
    if (!scheduling_started)
        panic("can't exit current process as scheduling has not started\n");

    if (!current_process)
        panic("can't exit NULL process\n");

    if (current_process->lifecycle.state != PROC_ZOMBIE)
        panic("current process is not a zombie\n");

    if (current_process == idle_process)
        panic("can't exit idle process\n");

    scheduler_schedule();

    panic("zombie process resumed execution\n");
}

void scheduler_block_current(void) {
    if (!scheduling_started)
        return;

    if (!current_process)
        return;
    
    if (current_process->lifecycle.state != PROC_RUNNING)
        return;

    if (current_process == idle_process)
        return;

    uintptr_t irq_state = arch_interrupt_save();

    current_process->lifecycle.state = PROC_BLOCKED;

    scheduler_schedule();

    arch_interrupt_restore(irq_state);
}

uint8_t scheduler_wake(process_t* proc) {
    if (!proc)
        return 0;

    if (proc->lifecycle.state != PROC_BLOCKED)
        return 0;
    
    uintptr_t irq_state = arch_interrupt_save();

    proc->lifecycle.state = PROC_READY;
    enqueue(&ready_queue, &proc);

    arch_interrupt_restore(irq_state);

    return 1;
}

void scheduler_tick(uint8_t from_user) {
    if (!scheduling_started)
        return;

    if (!current_process)
        return;

    if (!from_user)
        return;

    ++current_process->stats.cpu_time;
    if (current_process->sched.ticks_remaining > 0) 
        --current_process->sched.ticks_remaining;

    if (current_process->sched.ticks_remaining <= 0) {
        if (!queue_empty(&ready_queue))
            scheduler_schedule();
        else
            current_process->sched.ticks_remaining = SCHED_QUANTUM_TICKS;
    }
}

uint8_t scheduler_admit_ready(process_t* proc) {
    if (!proc)
        return 0;

    if (proc->lifecycle.state != PROC_READY)
        return 0;

    enqueue(&ready_queue, &proc);

    return 1;
}

