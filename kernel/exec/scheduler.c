#include <queue.h>
#include <arch/asm/helpers.h>
#include "exec/process.h"
#include "exec/scheduler.h"

static queue_t ready_queue;
static process_t* current_process;
static process_t* idle_process;
static uint8_t scheduling_started;
static uint8_t reschedule_requested;

static void scheduler_idle_entry(void) {
    arch_enable_interrupts(); 
    for (;;) {
        arch_cpu_idle();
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

    scheduling_started = 0;
    reschedule_requested = 0;

    return 1;
}

_Noreturn void scheduler_start(void);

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
    process_t* outgoing = scheduler_get_current();

    if (outgoing->lifecycle.state == PROC_RUNNING && outgoing != idle_process) {
        outgoing->lifecycle.state = PROC_READY;
        enqueue(&ready_queue, &outgoing);
    }

    process_t* incoming = queue_empty(&ready_queue) ? idle_process : *(process_t**)dequeue(&ready_queue);
    incoming->lifecycle.state = PROC_RUNNING;
    current_process = incoming;
    
    arch_context_switch(outgoing->ctx, incoming->ctx);
}

void scheduler_yield(void);
_Noreturn void scheduler_exit_current(void);
void scheduler_block_current(void);
uint8_t scheduler_wake(process_t* proc);
void scheduler_tick(void);

extern void riscv_trap_entry(void);

static inline void* phys_to_virt(uintptr_t phys) {
    return (void*)(phys + arch_kernel_offset);
}

queue_t current_processes;

static process_t* idle_process;

static _Noreturn void idle_entry(void) {
    current_process = idle_process;
    idle_process->state = PROC_IDLE; 
    for (;;) {
        arch_enable_interrupts();
        arch_halt();
        
        schedule();
    }
}

void scheduler_init(void) {
    current_processes = queue_create(sizeof(process_t*));
    
    idle_process = kmalloc(sizeof(process_t));
    memset(idle_process, 0, sizeof(process_t));
    strcpy(idle_process->name, "idle");
    idle_process->pid = UINT32_MAX;
    idle_process->state = PROC_READY;
    
    idle_process->kernel_stack_bottom = (uintptr_t)kmalloc(arch_kstack_size);
    idle_process->kernel_stack_top = idle_process->kernel_stack_bottom + arch_kstack_size;
    
    idle_process->context = arch_context_init(idle_process->kernel_stack_top, idle_entry);
    idle_process->addr_space = arch_kernel_address_space();
}

void check_pending_signals(process_t* proc) {
    if (proc->pending_signals & SIGKILL) {
        log_debug("killing process %s (%d)\n", proc->name, proc->pid);
        proc->pending_signals &= ~SIGKILL;
        proc->exit_status = 128 + SIGKILL;
        proc->state = PROC_TERMINATED;
        return;
    } 
    
    if (proc->pending_signals & SIGTERM) {
        log_debug("terminating process %s (%d)\n", proc->name, proc->pid);
        proc->pending_signals &= ~SIGTERM;
        proc->exit_status = 128 + SIGTERM; 
        proc->state = PROC_TERMINATED;
        return;
    } 
    
    if (proc->pending_signals & SIGSTOP) {
        log_debug("stopping process %s (%d)\n", proc->name, proc->pid);
        proc->pending_signals &= ~SIGSTOP;
        proc->state = PROC_BLOCKED;
        return;
    } 

    if (proc->pending_signals & SIGCONT) {
        log_debug("continuing process %s (%d)\n", proc->name, proc->pid);
        proc->pending_signals &= ~SIGCONT; 
        if (proc->state == PROC_BLOCKED) 
            proc->state = PROC_READY;
    }
}

process_t* dequeue_ready(void) {
    process_t* next;
    
    uint32_t size = queue_size(&current_processes);
    for (uint32_t i = 0; i < size; i++) {
        next = *(process_t**)dequeue(&current_processes);

        if (!next) {
            return NULL;
        }

        check_pending_signals(next);
        
        if (next->state == PROC_READY)
            return next;

        enqueue(&current_processes, &next);
    } 

    return NULL;
}

void schedule_and_enter(void) {
    process_t* next = dequeue_ready();
         
    if (!next) {
        // switch to idle process
        arch_address_space_activate(idle_process->addr_space); 
        arch_context_switch(current_process->context, idle_process->context);
        return;
    }
    
    current_process = next;
    current_process->state = PROC_RUNNING;
    current_process->ticks_left = DEFAULT_MAX_TICKS;

    arch_address_space_activate(current_process->addr_space);
    arch_return_to_user(current_process->trapframe, current_process->kernel_stack_top);
}

void schedule(void) {
    process_t* outgoing = current_process;

    if (!outgoing) {
        log_error("no current process\n");
        return;
    }

    if (outgoing != idle_process) {
        if (outgoing->state == PROC_RUNNING)
            outgoing->state = PROC_READY;

        if (outgoing->state == PROC_READY)
            enqueue(&current_processes, &outgoing);
    }
    
    process_wake_blocked();
    process_t* incoming = dequeue_ready();

    if (!incoming) {
        if (outgoing->state == PROC_READY) {
            outgoing->state = PROC_RUNNING;
            return;
        }
        // TODO: implement idle task
        current_process = idle_process;
        
        arch_address_space_activate(idle_process->addr_space);
        arch_context_switch(outgoing->context, idle_process->context);
        return;
    }
    
    current_process = incoming;
    incoming->state = PROC_RUNNING;
    incoming->ticks_left = DEFAULT_MAX_TICKS;
    
    arch_address_space_activate(incoming->addr_space);
    arch_context_switch(outgoing->context, incoming->context);
}

static uint8_t process_is_blocked_ready(process_t* proc) {
    if (!proc || proc->state != PROC_BLOCKED)
        return 0;

    switch (proc->wait.type) {
        case WAIT_FD: {
            uint32_t fd = proc->wait.fd.fd;

            if (fd >= MAX_FDS)
                return 1;

            file_desc_t* desc = proc->fds[fd];

            if (!desc || !desc->node)
                return 1;

            uint32_t events = fs_poll(desc->node, desc->offset);
            return (events & proc->wait.fd.events) != 0;
        }

        case WAIT_CHILD: {
            process_t* child = get_process(proc->wait.child.pid);

            return !child || child->state == PROC_TERMINATED;
        }

        case WAIT_POLL: {
            for (uint32_t i = 0; i < proc->wait.poll.nfds; ++i) {
                uint32_t fd = proc->wait.poll.fds[i].fd;
                uint32_t event_mask = proc->wait.poll.fds[i].events;
                
                if (fd >= MAX_FDS)
                    continue;

                file_desc_t* desc = proc->fds[fd];

                if (!desc || !desc->node)
                    continue;

                if (fs_poll(desc->node, desc->offset) & event_mask)
                    return 1;
            } 

            return 0;
        }

        case WAIT_CHANNEL:
        case WAIT_NONE:
        default:
            return 0;
    }
}

void process_wake_blocked(void) {
    for (uint32_t i = 0; i < MAX_PROCESSES; i++) {
        process_t* proc = process_table[i];
        if (!proc)
            continue;

        if (proc->state != PROC_BLOCKED)
            continue;

        if (!process_is_blocked_ready(proc))
            continue;
        
        proc->state = PROC_READY;
        enqueue(&current_processes, &proc);
    }
}

