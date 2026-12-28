#include <vector.h>
#include <stdlib.h>
#include <helpers.h>
#include <sys/wait.h>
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

#include "memory/physical_allocator.h"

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

static void process_files_free_fds(process_files_t* files) {
    for (size_t i = 0; i < PROC_MAX_FDS; ++i) {
        file_desc_t* fd = files->fds[i];
        if (fd) {
            files->fds[i] = NULL;
            fs_free_file_desc(fd);
        }
    }
}

static void process_files_free(process_files_t* files) {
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
    process_prepare_user_return(proc->mem.trapframe);
    arch_return_to_user(proc->mem.trapframe, proc->mem.kernel_stack_bottom + arch_kstack_size);
}

static pid_t process_alloc_pid(void) {
    pid_t pid = next_pid;
    ++next_pid;

    return pid;
}

void process_register(process_t* new_proc, process_t* parent) {
    if (!new_proc)
        return;

    vector_push_back(&process_vector, &new_proc);
    
    if (parent)
        vector_push_back(&parent->lifecycle.children, &new_proc->pid);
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

static uint8_t process_lifecycle_clone(const process_lifecycle_t* parent_lifecycle, process_lifecycle_t* child_lifecycle, pid_t parent_pid) {
    (void)parent_lifecycle; 
    return process_lifecycle_init(child_lifecycle, parent_pid); 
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

static uint8_t process_user_memory_clone(const process_memory_t* parent_mem, process_memory_t* child_mem, const arch_trapframe_t* tf) {
    if (!parent_mem || !child_mem)
        return 0;

    child_mem->addr_space = arch_address_space_clone(parent_mem->addr_space);
    if (!child_mem->addr_space)
        return 0;

    child_mem->kernel_stack_bottom = kstack_alloc();
    if (!child_mem->kernel_stack_bottom)
        return 0;
    
    child_mem->trapframe = arch_trapframe_init(parent_mem->user_stack_top, 0);
    if (!child_mem->trapframe)
        return 0;

    arch_trapframe_copy(child_mem->trapframe, tf);

    arch_trapframe_set_ret(child_mem->trapframe, 0);

    child_mem->user_stack_top = parent_mem->user_stack_top;
    child_mem->user_stack_bottom = parent_mem->user_stack_bottom;
    child_mem->heap_start = parent_mem->heap_start;
    child_mem->heap_break = parent_mem->heap_break;
    child_mem->heap_mapped_end = parent_mem->heap_mapped_end;

    return 1;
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
    sched->waiting_on = NULL;
    sched->wait_interruptible = 0;

    return 1;
}

static uint8_t process_sched_clone(const process_sched_t* parent_sched, process_sched_t* child_sched) {
    if (!parent_sched || !child_sched)
        return 0;

    child_sched->priority = parent_sched->priority;
    child_sched->ticks_remaining = 0;

    return 1;
}

static uint8_t process_files_init(process_files_t* files, pid_t ppid) {
    if (!files)
        return 0;

    memset(files->fds, 0, sizeof(files->fds));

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

static uint8_t process_files_clone(const process_files_t* parent_files, process_files_t* child_files) {
    if (!parent_files || !child_files)
        return 0;

    child_files->cwd = fs_node_clone(parent_files->cwd);
    if (!child_files->cwd)
        return 0;

    for (size_t i = 0; i < PROC_MAX_FDS; ++i) {
        child_files->fds[i] = parent_files->fds[i]; 
        if (parent_files->fds[i]) 
            ++parent_files->fds[i]->num_refs;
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

static uint8_t process_stats_clone(const process_stats_t* parent_stats, process_stats_t* child_stats) {
    (void)parent_stats;
    return process_stats_init(child_stats);
}

static uint8_t process_init_user_args(process_t* proc, arch_address_space_t* addr_space, int argc, const char* const* argv, uintptr_t* initial_sp) {
    if (!proc || !argv || !initial_sp)
        return 0;

    if (argc >= PROC_MAX_ARGV)
        return 0;
    
    uintptr_t sp = proc->mem.user_stack_top;
    uintptr_t arg_addresses[PROC_MAX_ARGV];
    for (int i = 0; i < argc; ++i) {
        size_t len = strlen(argv[i]) + 1;
        sp -= len;
        
        if (!memory_copy_to_space(addr_space, sp, argv[i], len))
            return 0;

        arg_addresses[i] = sp;
    }
    
    arg_addresses[argc] = 0;
    
    size_t argv_size = (argc + 1) * sizeof(uintptr_t);
    size_t metadata_size = argv_size + sizeof(uintptr_t);
    sp = ALIGN_DOWN(sp - metadata_size, 16);
    
    uintptr_t user_argc = (uintptr_t)argc; 
    if (!memory_copy_to_space(addr_space, sp, &user_argc, sizeof(uintptr_t)))
        return 0;

    if (!memory_copy_to_space(addr_space, sp + sizeof(uintptr_t), arg_addresses, argv_size))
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

    if (!signal_init(&process->signals))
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
    if (!process_init_user_args(proc, proc->mem.addr_space, argc, argv, &initial_sp))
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

_Noreturn static void process_terminate(int32_t exit_status, int32_t signo) {
    process_t* proc = process_get_current();
    if (!proc)
        panic("trying to exit from NULL process\n");

    // reparent
    while (!vector_empty(&proc->lifecycle.children)) {
        pid_t cpid = *(pid_t*)vector_get(&proc->lifecycle.children, 0);
        if (!process_reparent(cpid, 0))
            panic("failed to reparent child process\n");
    }

    process_files_free_fds(&proc->files);
    
    proc->lifecycle.exit_status = exit_status;
    proc->lifecycle.termination_signal = signo; 
    proc->lifecycle.state = PROC_ZOMBIE;

    process_t* parent = process_lookup(proc->lifecycle.parent);
    if (parent) {
        signal_send(parent, SIGCHLD);
        wait_queue_wake_all(&parent->lifecycle.children_wq);
    }

    scheduler_exit_current();
}

_Noreturn void process_exit(int exit_status) {
    process_terminate(exit_status, 0); 
}

_Noreturn void process_exit_signal(int32_t signo) {
    process_terminate(0, signo);
}

process_t* process_get_current(void) {
    return scheduler_get_current();
}

pid_t process_waitpid(pid_t cpid, int32_t* status, uint32_t options) {
    if (options & ~(WNOHANG | WUNTRACED | WCONTINUED))
        return EINVAL;

    uintptr_t irq_state = arch_interrupt_save();

    int32_t ret = PROC_INVALID_PID; 
    uint8_t wnohang = (options & WNOHANG) != 0;
    uint8_t wuntraced = (options & WUNTRACED) != 0;
    uint8_t wcontinued = (options & WCONTINUED) != 0;
    
    process_t* child = process_lookup(cpid);
    if (!child)
        goto cleanup;

    process_t* parent = process_get_current();
    if (!parent)
        goto cleanup;

    if (child->lifecycle.parent != parent->pid)
        goto cleanup; 
    
    while (1) {
        if (child->lifecycle.state == PROC_ZOMBIE) {
            if (status) {
                if (child->lifecycle.termination_signal != 0)
                    *status = child->lifecycle.termination_signal & 0x7F;
                else
                    *status = (child->lifecycle.exit_status & 0xFF) << 8;
            } 

            if (!process_reap(child))
                goto cleanup;

            arch_interrupt_restore(irq_state);
            return cpid;
        } else if (wuntraced && child->lifecycle.state == PROC_STOPPED && child->lifecycle.stop_report_pending) {
            if (status)
                *status = ((child->lifecycle.stop_signal & 0xFF) << 8) | 0x7F;

            child->lifecycle.stop_report_pending = 0;
            child->lifecycle.stop_signal = 0;

            arch_interrupt_restore(irq_state);
            return cpid;
        } else if (wcontinued && child->lifecycle.continue_report_pending) {
            if (status)
                *status = 0xFFFF;

            child->lifecycle.continue_report_pending = 0;

            arch_interrupt_restore(irq_state);
            return cpid;
        } else if (wnohang) {
            arch_interrupt_restore(irq_state);
            return 0;
        }

        int32_t result = wait_queue_wait_interruptible(&parent->lifecycle.children_wq);
        if (result < 0) {
            ret = result;
            goto cleanup;
        } 
    }
        
cleanup:
    arch_interrupt_restore(irq_state);
    return ret;
}

process_t* process_clone(const process_t* parent, const arch_trapframe_t* tf) {
    if (!parent)
        return NULL;
    
    process_t* process = kzmalloc(sizeof(process_t));
    if (!process)
        return NULL;

    process->pid = process_alloc_pid();
    if (process->pid == PROC_INVALID_PID)
        goto cleanup;

    process->name = kzmalloc(strlen(parent->name) + 1);
    if (!process->name)
        goto cleanup;

    strcpy(process->name, parent->name);

    process->img = parent->img;

    if (!process_lifecycle_clone(&parent->lifecycle, &process->lifecycle, parent->pid))
        goto cleanup;

    if (!process_user_memory_clone(&parent->mem, &process->mem, tf))
        goto cleanup;

    process->ctx = arch_context_init(process->mem.kernel_stack_bottom + arch_kstack_size, process_user_bootstrap);
    if (!process->ctx)
        goto cleanup;

    if (!process_files_clone(&parent->files, &process->files))
        goto cleanup;

    if (!process_sched_clone(&parent->sched, &process->sched))
        goto cleanup;

    if (!process_stats_clone(&parent->stats, &process->stats))
        goto cleanup;

    if (!signal_clone(&process->signals, &parent->signals))
        goto cleanup;

    return process;

cleanup:
    process_free(process);
    return NULL;
}

uint8_t process_exec(process_t* process, arch_trapframe_t* tf, const char* path, int argc, const char* const* argv) {
    if (!process || !path || !argv || !tf)
        return 0;

    if (argc < 1)
        return 0;

    char* new_name = NULL;
    arch_address_space_t* new_addr_space = NULL;
    fs_node_t* node = NULL;
    elf_image_t new_img = { 0 };

    new_name = kzmalloc(strlen(argv[0]) + 1);
    if (!new_name)
        goto cleanup;

    strcpy(new_name, argv[0]);
    
    new_addr_space = arch_address_space_create();
    if (!new_addr_space)
        goto cleanup;
        
    node = resolve_path(path, process->files.cwd);
    if (!node)
        goto cleanup;
    
    if (!elf_load_from_file(node, new_addr_space, &new_img))
        goto cleanup;

    if (!signal_exec_reset(&process->signals))
        goto cleanup;

    size_t stack_num_pages = 16; // TODO: this is initially 16 pages, eventually this will be able to grow but it isnt implemented yet 
    uintptr_t user_stack_top = ALIGN_UP(arch_user_stack_start, PAGE_SIZE);
    uintptr_t user_stack_bottom = user_stack_top - (stack_num_pages * PAGE_SIZE);
    
    process->mem.user_stack_top = user_stack_top;
    process->mem.user_stack_bottom = user_stack_bottom;

    if (!memory_alloc_pages(new_addr_space, user_stack_bottom, stack_num_pages, ARCH_PAGE_PRESENT | ARCH_PAGE_OWNED | ARCH_PAGE_USER | ARCH_PAGE_READ | ARCH_PAGE_WRITE))
        goto cleanup;
    
    uintptr_t initial_sp;
    if (!process_init_user_args(process, new_addr_space, argc, argv, &initial_sp))
        goto cleanup;

    process->mem.heap_start = arch_user_heap_start;
    process->mem.heap_break = arch_user_heap_start;
    process->mem.heap_mapped_end = arch_user_heap_start;
    
    arch_trapframe_reset(tf, initial_sp, new_img.entry);

    process->img = new_img;
    
    kfree(process->name); 
    process->name = new_name;
    
    arch_address_space_t* old_addr_space = process->mem.addr_space;
    process->mem.addr_space = new_addr_space;
    arch_address_space_activate(new_addr_space);
    arch_address_space_destroy(old_addr_space);

    return 1;

cleanup:
    kfree(new_name);
    arch_address_space_destroy(new_addr_space);
    kfree(node);
    return 0;
}

void process_prepare_user_return(arch_trapframe_t* tf) {
    signal_deliver_pending(tf);
}

void process_stop_current(int32_t signo) {
    uintptr_t irq_state = arch_interrupt_save(); 

    process_t* process = process_get_current();
    if (!process)
        panic("NULL current process in 'process_stop_current'\n");

    process->lifecycle.state = PROC_STOPPED;
    process->lifecycle.stop_signal = signo;
    process->lifecycle.stop_report_pending = 1;
    process->lifecycle.continue_report_pending = 0;
    
    process_t* parent = process_lookup(process->lifecycle.parent);
    if (parent) {
        signal_send(parent, SIGCHLD);
        wait_queue_wake_all(&parent->lifecycle.children_wq);
    }
    

    scheduler_schedule();
    
    arch_interrupt_restore(irq_state);
}

void process_continue(process_t* target, int32_t signo) {
    if (!target)
        return;
    

    uintptr_t irq_state = arch_interrupt_save();

    if (target->lifecycle.state != PROC_STOPPED) {
        arch_interrupt_restore(irq_state);
        return;
    } 
    
    target->lifecycle.state = PROC_READY;
    target->lifecycle.stop_report_pending = 0;
    
    if (signo == SIGCONT) {
        target->lifecycle.continue_report_pending = 1;
        
        process_t* parent = process_lookup(target->lifecycle.parent);
        if (parent) {
            signal_send(parent, SIGCHLD);
            wait_queue_wake_all(&parent->lifecycle.children_wq);
        }
    }

    scheduler_admit_ready(target);

    arch_interrupt_restore(irq_state);
}

