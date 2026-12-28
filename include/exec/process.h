#ifndef INCLUDE_EXEC_PROCESS_H_
#define INCLUDE_EXEC_PROCESS_H_

#include <stdint.h>
#include <stddef.h>
#include <vector.h>
#include <sys/limits/proc.h>
#include <arch/memory/paging.h>
#include <arch/exec/proc.h>
#include "exec/elf_types.h"
#include "exec/wait_queue.h"
#include "exec/signal.h"
#include "fs/fs_types.h"

#define PROC_INVALID_PID -1 
#define PROC_DEFAULT_PRIORITY 16

typedef int16_t pid_t;

typedef enum {
    PROC_NEW,
    PROC_READY,
    PROC_RUNNING,
    PROC_BLOCKED,
    PROC_ZOMBIE,
    PROC_TERMINATED,
    PROC_STOPPED
} proc_state_t;

typedef struct process_lifecycle {
    pid_t parent;
    vector_t children;
    wait_queue_t children_wq;
    proc_state_t state;
    int32_t exit_status;
    int32_t termination_signal;
    int32_t stop_signal;
    uint8_t stop_report_pending;
    uint8_t continue_report_pending;
} process_lifecycle_t;

typedef struct process_memory {
    arch_address_space_t* addr_space;
    arch_trapframe_t* trapframe;
    uintptr_t kernel_stack_bottom;
    uintptr_t user_stack_top;
    uintptr_t user_stack_bottom;
    uintptr_t heap_start;
    uintptr_t heap_break;
    uintptr_t heap_mapped_end;
} process_memory_t;

typedef struct process_sched {
    uint8_t priority;
    uint8_t ticks_remaining;
    wait_queue_t* waiting_on;
    uint8_t wait_interruptible;
} process_sched_t;

typedef struct process_files {
    file_desc_t* fds[PROC_MAX_FDS];
    fs_node_t* cwd;
} process_files_t;

typedef struct process_stats {
    uint64_t creation_time;
    uint64_t cpu_time;
    uint32_t ctx_switches;
} process_stats_t;

typedef struct process {
    pid_t pid;
    char* name;
    
    arch_context_t* ctx;

    elf_image_t img;
    process_lifecycle_t lifecycle;
    process_memory_t mem;
    process_sched_t sched;
    process_files_t files;
    process_stats_t stats;
    process_signals_t signals;
} process_t;

uint8_t process_init(void);
process_t* process_alloc_user(const char* path, int argc, const char* const* argv, pid_t ppid);
process_t* process_alloc_kernel(const char* name, void (*entry)(void), uint8_t priority, pid_t ppid);
process_t* process_clone(const process_t* parent, const arch_trapframe_t* tf);
uint8_t process_exec(process_t* process, arch_trapframe_t* tf, const char* path, int argc, const char* const* argv);
process_t* process_lookup(pid_t pid);
process_t* process_get_current(void);
pid_t process_waitpid(pid_t cpid, int32_t* status, uint32_t options);
_Noreturn void process_exit(int exit_status);
_Noreturn void process_exit_signal(int32_t signo);
void process_register(process_t* new_proc, process_t* parent);
void process_prepare_user_return(arch_trapframe_t* tf);
void process_stop_current(int32_t signo);
void process_continue(process_t* target, int32_t signo);

#endif // !INCLUDE_EXEC_PROCESS_H_
