#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <log.h>

#include <arch/boot/boot.h>
#include <arch/asm/helpers.h>
#include <arch/memory/paging.h>
#include <arch/memory/memory_map.h>
#include <arch/cpu/cpu_info.h>

#include "kernel.h"
#include "io/io.h"
#include "io/vga.h"
#include "io/framebuffer.h"
#include "io/input_buffer.h"
#include "multiboot.h"
#include "memory/heap.h"
#include "fs/fs.h"
#include "exec/scheduler.h"
#include "exec/elf.h"

static void scheduler_test(void) {
    log_debug("MADE IT!\n");
    for (;;) {
        arch_halt();
    }
}

void kernel_main(const kernel_boot_info_t* info) {
    if (!init_heap())
        panic("failed to initialize heap\n");
    log_debug("heap initialized\n");

    input_buffer_alloc();
    log_debug("input buffer initialized\n");
    
    uintptr_t initrd_addr = 0;
    size_t initrd_size = 0;
    for (uint8_t i = 0; i < info->region_count; ++i) {
        if (info->regions[i].type == MEM_FILESYSTEM) {
            initrd_addr = info->regions[i].mem_addr;
            initrd_size = info->regions[i].mem_size;
        }
    }

    if (!fs_init(initrd_addr, initrd_size))
        panic("failed to initialize file system\n");
    log_debug("file system initialized\n");

    if (!process_init())
        panic("failed to initialize processes\n");
    log_debug("processes initialized\n");

    if (!scheduler_init())
        panic("failed to initialize scheduler\n");
    log_debug("scheduler initialized\n");
    
    const char* argv[] = { "test", NULL };
    process_t* proc = process_alloc_user("/bin/test", 1, argv, PROC_INVALID_PID);
    if (!proc)
        panic("failed to allocate init process\n");
    process_register(proc, NULL);

    if (!scheduler_admit(proc))
        panic("failed to admit process\n");

    scheduler_start();
    panic("scheduler returned\n");
}
