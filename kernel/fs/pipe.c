#include "fs/pipe.h"
#include "memory/heap.h"
#include "exec/signal.h"
#include "exec/process.h"
#include <arch/asm/helpers.h>
#include <errno.h>

fs_node_t* pipe_create() {
    fs_node_t* node = NULL;
    pipe_t* pipe = NULL;
    uint8_t read_wq_init = 0;
    uint8_t write_wq_init = 0;
    
    node = kzmalloc(sizeof(fs_node_t));
    if (!node)
        goto cleanup;

    pipe = kzmalloc(sizeof(pipe_t));
    if (!pipe)
        goto cleanup;

    pipe->buffer = kzmalloc(PIPE_CAPACITY);
    if (!pipe->buffer)
        goto cleanup;

    pipe->write_idx = 0;
    pipe->read_idx = 0;
    pipe->count = 0;

    pipe->readers = 0;
    pipe->writers = 0;

    read_wq_init = wait_queue_init(&pipe->read_wq);
    if (!read_wq_init)
        goto cleanup;

    write_wq_init = wait_queue_init(&pipe->write_wq);
    if (!write_wq_init)
        goto cleanup;

    node->flags = FS_PIPE;
    node->read = pipe_read;
    node->writefile = pipe_write;
    node->device = pipe;
    
    return node;

cleanup:
    kfree(node);

    if (pipe)
        kfree(pipe->buffer);

    if (read_wq_init)
        wait_queue_destroy(&pipe->read_wq);

    if (write_wq_init)
        wait_queue_destroy(&pipe->write_wq);

    kfree(pipe);

    return NULL;
}

void pipe_destroy(fs_node_t* node) {
    pipe_t* pipe = (pipe_t*)node->device; 
    kfree(pipe->buffer);
    wait_queue_destroy(&pipe->read_wq);
    wait_queue_destroy(&pipe->write_wq);
    kfree(pipe);
    kfree(node);
}

int32_t pipe_read(fs_node_t* node, uint32_t offset, uint32_t size, uint8_t* buffer) {
    (void)offset;

    if (!node)
        return -1;

    if (size == 0)
        return 0;

    if (node->flags != FS_PIPE)
        return -1;
    
    uintptr_t irq_state = arch_interrupt_save();

    pipe_t* pipe = node->device;
    if (!pipe) {
        arch_interrupt_restore(irq_state);
        return -1;
    }

    while (pipe->count == 0) {
        if (pipe->writers == 0) {
            arch_interrupt_restore(irq_state);
            return 0;
        }

        int32_t ret = wait_queue_wait_interruptible(&pipe->read_wq);
        if (ret < 0) {
            arch_interrupt_restore(irq_state);
            return ret;
        }
    }

    size_t copy_size = size > pipe->count ? pipe->count : size;
    for (size_t i = 0; i < copy_size; ++i) {
        buffer[i] = pipe->buffer[pipe->read_idx];
        pipe->read_idx = (pipe->read_idx + 1) % PIPE_CAPACITY;
        --pipe->count;

    
        wait_queue_wake_all(&pipe->write_wq);
    }

    
    arch_interrupt_restore(irq_state);
    return copy_size;
}

int32_t pipe_write(fs_node_t* node, char* buffer, uint32_t offset, uint32_t size) {
    (void)offset;
    if (!node)
        return -1;
    
    if (size == 0)
        return 0;

    if (node->flags != FS_PIPE)
        return -1;
    
    uintptr_t irq_state = arch_interrupt_save();

    pipe_t* pipe = node->device;
    if (!pipe) {
        arch_interrupt_restore(irq_state);
        return -1;
    }
    
    while (pipe->count == PIPE_CAPACITY && pipe->readers > 0) {
        int32_t ret = wait_queue_wait_interruptible(&pipe->write_wq);
        if (ret < 0) {
            arch_interrupt_restore(irq_state);
            return ret;
        }
    }

    if (pipe->readers == 0) {
        signal_send(process_get_current(), SIGPIPE); 
        arch_interrupt_restore(irq_state);
        return EPIPE;
    }

    size_t copy_size = size > (PIPE_CAPACITY - pipe->count) ? (PIPE_CAPACITY - pipe->count) : size;
    for (size_t i = 0; i < copy_size; ++i) {
        pipe->buffer[pipe->write_idx] = buffer[i];
        pipe->write_idx = (pipe->write_idx + 1) % PIPE_CAPACITY;
        ++pipe->count;

    }

    wait_queue_wake_all(&pipe->read_wq);

    arch_interrupt_restore(irq_state);
    return copy_size;
}
