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

static vector_t process_vector;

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

static void process_lifecycle_free(process_lifecycle_t* lifecycle) {
    if (!lifecycle)
        return;

    vector_free(&lifecycle->children);
    lifecycle->state = PROC_TERMINATED;
}

static uint8_t process_user_memory_init(process_memory_t* mem) {
    if (!mem)
        return 0;

    mem->addr_space = arch_address_space_create();
    if (!mem->addr_space)
        goto cleanup;

    size_t stack_num_pages = 16; // TODO: this is initially 16 pages, eventually this will be able to grow but it isnt implemented yet 
    uintptr_t user_stack_top = ALIGN_UP(arch_user_stack_top, PAGE_SIZE);
    uintptr_t user_stack_bottom = user_stack_top - (stack_num_pages * PAGE_SIZE);
    if (!memory_alloc_pages(mem->addr_space, user_stack_bottom, stack_num_pages, ARCH_PAGE_PRESENT | ARCH_PAGE_OWNED | ARCH_PAGE_USER | ARCH_PAGE_READ | ARCH_PAGE_WRITE))
        goto cleanup;

    mem->user_stack_top = user_stack_top;

    mem->heap_start = arch_user_heap_start;
    mem->heap_break = arch_user_heap_start;
    mem->heap_mapped_end = arch_user_heap_start;

    return 1;

cleanup:
    arch_address_space_destroy(mem->addr_space);
    mem->addr_space = NULL;
    return 0;
}

static uint8_t process_memory_init(process_memory_t* mem) {
    if (!mem)
        return 0;

    mem->kernel_stack_bottom = kstack_alloc();
    if (!mem->kernel_stack_bottom)
        return 0;

    return 1;
}

static void process_memory_free(process_memory_t* mem) {
    if (!mem)
        return;

    if (mem->addr_space && mem->addr_space != arch_kernel_address_space())
        arch_address_space_destroy(mem->addr_space);

    kstack_free(mem->kernel_stack_bottom);
}

static uint8_t process_sched_init(process_sched_t* sched) {
    if (!sched)
        return 0;

    sched->priority = PROC_DEFAULT_PRIORITY;
    sched->ticks_remaining = 0;

    return 1;
}

static uint8_t process_files_init(process_files_t* files) {
    if (!files)
        return 0;

    memset(files->fds, 0, sizeof(files->fds));

    return 1;
}

static uint8_t process_stats_init(process_stats_t* stats) {
    if (!stats)
        return 0;
    
    // TODO: once timing is figured out use it here
    stats->creation_time = 0;
    stats->cpu_time = 0;
    stats->ctx_switches = 0;

    return 1;
}

uint8_t process_init(void) {
    process_vector = vector_create(sizeof(process_t*));
    if (process_vector.capacity == 0)
        return 0;

    return 1;
}

static process_t* process_alloc(const char* name, pid_t ppid) {
    if (!name)
        return NULL;

    process_t* process = kzmalloc(sizeof(process_t));
    if (!process)
        return NULL;
    
    process->pid = process_alloc_pid();
    if (process->pid == PROC_INVALID_PID)
        goto cleanup;

    process->name = kzmalloc(strlen(name) + 1);
    if (!process->name)
        goto cleanup;

    strcpy(process->name, name);

    if (!process_lifecycle_init(&process->lifecycle, ppid))
        goto cleanup;

    if (!process_memory_init(&process->mem))
        goto cleanup;

    if (!process_sched_init(&process->sched))
        goto cleanup;

    if (!process_files_init(&process->files))
        goto cleanup;

    if (!process_stats_init(&process->stats))
        goto cleanup;
    
    return process;

cleanup:
    process_lifecycle_free(&process->lifecycle);
    process_memory_free(&process->mem);
    kfree(process->name); 
    kfree(process);
    return NULL;
}

process_t* process_alloc_user(const char* path, int argc, const char* const* argv, pid_t ppid) {
    if (argc < 1 || !path || !argv)
        return NULL;

    const char* name = argv[0];

    
}

process_t* process_alloc_kernel(const char* name, void (*entry)(void), uint8_t priority, pid_t ppid) {
    if (!name || !entry)
        return NULL;

    process_t* proc = process_alloc(name, ppid);
    if (!proc)
        return NULL;

    proc->mem.addr_space = arch_kernel_address_space();
    proc->sched.priority = priority;

    uintptr_t kernel_stack_top = proc->mem.kernel_stack_bottom + arch_kstack_size; 
    proc->ctx = arch_context_init(kernel_stack_top, entry);
    if (!proc->ctx) {
        process_free(proc);
        return NULL;
    }

    return proc;
}

void process_free(process_t* process) {
    if (!process)
        return;

    process_lifecycle_free(&process->lifecycle);
    process_memory_free(&process->mem);
    kfree(process->name);
    kfree(process);
}

process_t* process_lookup(pid_t pid) {
    for (size_t i = 0; i < vector_size(&process_vector); ++i) {
        process_t* proc = *(process_t**)vector_get(&process_vector, i);
        if (proc->pid == pid)
            return proc;
    }

    return NULL;
}

process_t* process_get_current(void);

static pid_t process_alloc_pid(void) {
    pid_t pid = 0;
    for (size_t i = 0; i < vector_size(&process_vector); ++i) {
        process_t* proc = *(process_t**)vector_get(&process_vector, i);
        if (proc->pid >= pid)
            pid = proc->pid + 1;
    } 

    return pid;
}

static void process_register(process_t* proc) {
    if (!proc)
        return;

    vector_push_back(&process_vector, &proc);
}

static void process_unregister(process_t* proc) {
    for (size_t idx = 0; idx < vector_size(&process_vector); ++idx) {
        process_t* proc = *(process_t**)vector_get(&process_vector, idx);
        if (proc == process) {
            vector_erase(&process_vector, idx);
            break;
        }
    }
}


