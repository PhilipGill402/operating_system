#include <vector.h>
#include <arch/asm/helpers.h>
#include <arch/memory/paging.h>
#include <arch/memory/memory_map.h>
#include <arch/exec/user_mode.h>
#include <arch/exec/proc.h>
#include "memory/physical_allocator.h"
#include "memory/heap.h"

#include "exec/process.h"
#include "memory/helpers.h"

// forward declaration to avoid circular dependency
fs_node_t* resolve_path(const char* path, fs_node_t* cwd);

vector_t process_vector;

static uint8_t process_lifecycle_init(process_lifecycle_t* lifecycle, pid_t ppid) {
    if (!lifecycle)
        return 0;

    lifecycle->parent = ppid;
    lifecycle->children = vector_create(sizeof(pid_t));
    if (lifecycle->children.capacity == 0)
        return 0;

    lifecycle->state = PROC_NEW;
    lifecycle->exit_status = 0;

    return 1;
}

static uint8_t process_memory_init(process_memory_t* mem, void (*entry)(void)) {
    mem->kernel_stack_top = ;
    mem->user_stack_top = 
    mem->heap_start

    mem->addr_space = arch_address_space_create();
    mem->ctx = arch_context_init(mem->kernel_stack_top, entry);

    return 1;
}

uint8_t process_init(void) {
    process_vector = vector_create(sizeof(process_t));
    if (process_vector.capacity == 0)
        return 0;

    return 1;
}

process_t* process_alloc(char* name, pid_t ppid) {
    process_t* process = kzmalloc(sizeof(process_t));
    if (!process)
        goto cleanup;
    
    process->pid = process_alloc_pid();
    if (process->pid == PROC_INVALID_PID)
        goto cleanup;

    process->name = kzmalloc(strlen(name) + 1);
    if (!name)
        goto cleanup;

    strcpy(process->name, name);

    if (!process_lifecycle_init(&process->lifecycle, ppid))
        goto cleanup;
    
    return process;

cleanup:
    kfree(process->name); 
    kfree(process);
    return NULL;
}

void process_free(void);
process_t* process_lookup(pid_t pid);
process_t* process_get_current(void);
static pid_t process_alloc_pid(void);
static uint8_t process_register(void);
static void process_unregister(void);


