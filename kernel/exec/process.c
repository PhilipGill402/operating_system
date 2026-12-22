#include <vector.h>
#include <stdlib.h>
#include <helpers.h>
#include <arch/asm/helpers.h>
#include <arch/memory/paging.h>
#include <arch/memory/memory_map.h>
#include <arch/exec/user_mode.h>
#include <arch/exec/proc.h>
#include "exec/elf.h"
#include "memory/kstack.h"
#include "memory/page_allocator.h"
#include "memory/heap.h"
#include "exec/process.h"
#include "exec/scheduler.h"
#include "fs/fs.h"

static vector_t process_vector;
static pid_t next_pid = 0;

static void process_memory_free(process_memory_t* mem) {
    if (!mem)
        return;

    if (mem->addr_space && mem->addr_space != arch_kernel_address_space())
        arch_address_space_destroy(mem->addr_space);

    kstack_free(mem->kernel_stack_bottom);
}

static void process_lifecycle_free(process_lifecycle_t* lifecycle) {
    if (!lifecycle)
        return;

    vector_free(&lifecycle->children);
    wait_queue_destroy(&lifecycle->children_wq);

    lifecycle->state = PROC_TERMINATED;
}

static void process_files_free(process_files_t* files) {
    while (!vector_empty(&files->fds)) {
        file_desc_t* file_desc = *(file_desc_t**)vector_pop_back(&files->fds);
        fs_free_file_desc(file_desc);
    } 

    vector_free(&files->fds);
    kfree(files->cwd);
}

static void process_free(process_t* process) {
    if (!process)
        return;
    
    process_files_free(&process->files);
    process_lifecycle_free(&process->lifecycle);
    process_memory_free(&process->mem);
    arch_context_destroy(process->ctx);
    kfree(process->name);
    kfree(process);
}

static uint8_t process_remove_child(process_t* parent, pid_t cpid) {
    if (!parent)
        return 0;
    
    for (size_t i = 0; i < vector_size(&parent->lifecycle.children); ++i) {
        pid_t pid = *(pid_t*)vector_get(&parent->lifecycle.children, i);
        if (pid == cpid) {
            vector_erase(&parent->lifecycle.children, i);
            return 1;
        }
    }
    
    return 0;
}

static uint8_t process_unregister(process_t* process) {
    for (size_t idx = 0; idx < vector_size(&process_vector); ++idx) {
        process_t* proc = *(process_t**)vector_get(&process_vector, idx);
        if (proc == process) {
            vector_erase(&process_vector, idx);
            return 1;
        }
    }

    return 0;
}

static uint8_t process_reparent(pid_t cpid, pid_t ppid) {
    process_t* child = process_lookup(cpid);
    process_t* parent = process_lookup(ppid);

    if (!child || !parent)
        return 0;

    process_t* old_parent = process_lookup(child->lifecycle.parent);
    if (!old_parent)
        return 0;

    if (parent == old_parent)
        return 1;
    
    vector_push_back(&parent->lifecycle.children, &cpid);

    if (!process_remove_child(old_parent, cpid))
        return 0;

    child->lifecycle.parent = ppid;
    return 1;
}

static uint8_t process_reap(process_t* proc) {
    if (!proc)
        return 0;

    if (proc == process_get_current())
        return 0;

    if (proc->lifecycle.state != PROC_ZOMBIE)
        return 0;

    if (!vector_empty(&proc->lifecycle.children))
        return 0;
    
    process_t* parent = process_lookup(proc->lifecycle.parent);
    if (!parent)
        return 0;

    if (!process_remove_child(parent, proc->pid))
        return 0;

    if (!process_unregister(proc))
        return 0;
    
    process_free(proc);

    return 1;
}

static void process_user_bootstrap(void) {
    process_t* proc = process_get_current();
    arch_return_to_user(proc->mem.trapframe, proc->mem.kernel_stack_bottom + arch_kstack_size);
}

static pid_t process_alloc_pid(void) {
    pid_t pid = next_pid;
    ++next_pid;

    return pid;
}

static void process_register(process_t* proc) {
    if (!proc)
        return;

    vector_push_back(&process_vector, &proc);
}

static uint8_t process_lifecycle_init(process_lifecycle_t* lifecycle, pid_t ppid) {
    if (!lifecycle)
        return 0;

    lifecycle->parent = ppid;
    lifecycle->children = vector_create(sizeof(pid_t));
    if (lifecycle->children.capacity == 0)
        return 0;

    if (!wait_queue_init(&lifecycle->children_wq))
        return 0;

    lifecycle->state = PROC_NEW;
    lifecycle->exit_status = 0;

    return 1;
}

static uint8_t process_user_memory_init(process_memory_t* mem) {
    if (!mem)
        return 0;

    mem->addr_space = arch_address_space_create();
    if (!mem->addr_space)
        goto cleanup;

    size_t stack_num_pages = 16; // TODO: this is initially 16 pages, eventually this will be able to grow but it isnt implemented yet 
    uintptr_t user_stack_top = ALIGN_UP(arch_user_stack_start, PAGE_SIZE);
    uintptr_t user_stack_bottom = user_stack_top - (stack_num_pages * PAGE_SIZE);
    if (!memory_alloc_pages(mem->addr_space, user_stack_bottom, stack_num_pages, ARCH_PAGE_PRESENT | ARCH_PAGE_OWNED | ARCH_PAGE_USER | ARCH_PAGE_READ | ARCH_PAGE_WRITE))
        goto cleanup;

    mem->user_stack_top = user_stack_top;
    mem->user_stack_bottom = user_stack_bottom;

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

static uint8_t process_sched_init(process_sched_t* sched) {
    if (!sched)
        return 0;

    sched->priority = PROC_DEFAULT_PRIORITY;
    sched->ticks_remaining = 0;

    return 1;
}

static uint8_t process_files_init(process_files_t* files, pid_t ppid) {
    if (!files)
        return 0;

    files->fds = vector_create(sizeof(file_desc_t*));
    if (files->fds.capacity == 0)
        return 0;

    if (ppid == PROC_INVALID_PID) {
        files->cwd = fs_node_clone(fs_root);
    } else {
        process_t* parent = process_lookup(ppid);
        if (!parent)
            return 0;
        files->cwd = fs_node_clone(parent->files.cwd);
    }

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

static uint8_t process_init_user_args(process_t* proc, int argc, const char* const* argv, uintptr_t* initial_sp) {
    if (!proc || !argv || !initial_sp)
        return 0;

    if (argc >= PROC_MAX_ARGV)
        return 0;
    
    uintptr_t sp = proc->mem.user_stack_top;
    uintptr_t arg_addresses[PROC_MAX_ARGV];
    for (int i = 0; i < argc; ++i) {
        size_t len = strlen(argv[i]) + 1;
        sp -= len;
        
        if (!memory_copy_to_space(proc->mem.addr_space, sp, argv[i], len))
            return 0;

        arg_addresses[i] = sp;
    }
    
    arg_addresses[argc] = 0;
    
    size_t argv_size = (argc + 1) * sizeof(uintptr_t);
    size_t metadata_size = argv_size + sizeof(uintptr_t);
    sp = ALIGN_DOWN(sp - metadata_size, 16);
    
    uintptr_t user_argc = (uintptr_t)argc; 
    if (!memory_copy_to_space(proc->mem.addr_space, sp, &user_argc, sizeof(uintptr_t)))
        return 0;

    if (!memory_copy_to_space(proc->mem.addr_space, sp + sizeof(uintptr_t), arg_addresses, argv_size))
        return 0;
    
    *initial_sp = sp;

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

    if (!process_files_init(&process->files, ppid))
        goto cleanup;

    if (!process_stats_init(&process->stats))
        goto cleanup;

    return process;

cleanup:
    process_free(process);
    return NULL;
}

uint8_t process_init(void) {
    process_vector = vector_create(sizeof(process_t*));
    if (process_vector.capacity == 0)
        return 0;

    if (!kstack_init())
        return 0;

    return 1;
}

process_t* process_alloc_user(const char* path, int argc, const char* const* argv, pid_t ppid) {
    if (argc < 1 || !path || !argv || !argv[0])
        return NULL;

    const char* name = argv[0];

    process_t* proc = process_alloc(name, ppid);
    if (!proc)
        return NULL;

    if (!process_user_memory_init(&proc->mem))
        goto cleanup;

    fs_node_t* node = resolve_path(path, proc->files.cwd);
    if (!node)
        goto cleanup;

    if (!elf_load_from_file(node, proc->mem.addr_space, &proc->img))
        goto cleanup;
    
    uintptr_t initial_sp;
    if (!process_init_user_args(proc, argc, argv, &initial_sp))
        goto cleanup;

    proc->mem.trapframe = arch_trapframe_init(initial_sp, proc->img.entry);
    if (!proc->mem.trapframe)
        goto cleanup;
    
    uintptr_t kernel_stack_top = proc->mem.kernel_stack_bottom + arch_kstack_size;
    proc->ctx = arch_context_init(kernel_stack_top, process_user_bootstrap);
    if (!proc->ctx)
        goto cleanup;

    return proc;

cleanup:
    process_free(proc);
    return NULL;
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

process_t* process_lookup(pid_t pid) {
    for (size_t i = 0; i < vector_size(&process_vector); ++i) {
        process_t* proc = *(process_t**)vector_get(&process_vector, i);
        if (proc->pid == pid)
            return proc;
    }

    return NULL;
}

_Noreturn void process_exit(int exit_status) {
    process_t* proc = process_get_current();
    if (!proc)
        panic("trying to exit from NULL process\n");

    // reparent
    while (!vector_empty(&proc->lifecycle.children)) {
        pid_t cpid = *(pid_t*)vector_get(&proc->lifecycle.children, 0);
        if (!process_reparent(cpid, 0))
            panic("failed to reparent child process\n");
    }
    
    process_t* parent = process_lookup(proc->lifecycle.parent);
    if (parent)
        wait_queue_wake_all(&parent->lifecycle.children_wq);

    proc->lifecycle.exit_status = exit_status;
    proc->lifecycle.state = PROC_ZOMBIE;

    scheduler_exit_current();
}

process_t* process_get_current(void) {
    return scheduler_get_current();
}

pid_t process_waitpid(pid_t cpid, int* status) {
    uintptr_t irq_state = arch_interrupt_save();
    
    process_t* child = process_lookup(cpid);
    if (!child)
        goto cleanup;

    process_t* parent = process_get_current();
    if (!parent)
        goto cleanup;

    if (child->lifecycle.parent != parent->pid)
        goto cleanup; 

    while (child->lifecycle.state != PROC_ZOMBIE) {
        if (!wait_queue_wait(&parent->lifecycle.children_wq))
            goto cleanup;
    }

    if (!process_reap(child))
        goto cleanup;

    if (status)
        *status = child->lifecycle.exit_status;

    arch_interrupt_restore(irq_state);

    return cpid;

cleanup:
    arch_interrupt_restore(irq_state);
    return PROC_INVALID_PID;
}

