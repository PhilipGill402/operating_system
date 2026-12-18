#include <vector.h>
#include <arch/asm/helpers.h>
#include <arch/memory/paging.h>
#include <arch/memory/memory_map.h>
#include <arch/exec/user_mode.h>
#include <arch/exec/proc.h>
#include "memory/kstack.h"
#include "memory/heap.h"

#include "exec/process.h"

#include <helpers.h>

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

static uint8_t process_user_memory_init(process_memory_t* mem) {
    mem->addr_space = arch_address_space_create();
    if (!mem->addr_space)
        goto cleanup;
    
    size_t stack_num_pages = (arch_user_stack_end - arch_user_stack_start) / PAGE_SIZE;
    if (!memory_alloc_pages(mem->addr_space, ALIGN_DOWN(arch_user_stack_top, PAGE_SIZE), stack_num_pages, ARCH_PAGE_PRESENT | ARCH_PAGE_OWNED | ARCH_PAGE_USER | ARCH_PAGE_READ | ARCH_PAGE_WRITE))
        goto cleanup;

    mem->user_stack_top = arch_user_stack_top;

    mem->heap_start = arch_user_heap_start;
    mem->heap_break = arch_user_heap_start;
    mem->heap_mapped_end = arch_user_heap_start;

    return 1;

cleanup:
    arch_address_space_destroy(mem->addr_space);
    return 0;
}

static uint8_t process_memory_init(process_memory_t* mem) {
    mem->kernel_stack_bottom = kstack_alloc();
    if (!mem->kernel_stack_bottom)
        return 0;

    
    return 1;
}

static void process_memory_free(process_memory_t* mem) {
    if (mem->addr_space && mem->addr_space != arch_kernel_address_space())
        arch_address_space_destroy(mem->addr_space);

    kstack_free(mem->kernel_stack_bottom);
}

uint8_t process_init(void) {
    process_vector = vector_create(sizeof(process_t));
    if (process_vector.capacity == 0)
        return 0;

    return 1;
}

process_t* process_alloc_user(const char* name, pid_t ppid) {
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

    if (!process_memory_init(&process->memory))
        goto cleanup;

    if (!process_user_memory_init(&process->memory))
        goto cleanup;
    
    return process;

cleanup:
    process_memory_free(&process->memory);
    kfree(process->name); 
    kfree(process);
    return NULL;
}

process_t* process_alloc_kernel(const char* name, pid_t ppid);
void process_free(void);
process_t* process_lookup(pid_t pid);
process_t* process_get_current(void);
static pid_t process_alloc_pid(void);
static uint8_t process_register(void);
static void process_unregister(void);


