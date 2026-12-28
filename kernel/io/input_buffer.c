#include "io/input_buffer.h"
#include "memory/heap.h"
#include <errno.h>
#include <stdlib.h>

input_buffer_t input_buffer = { 0 };

void input_buffer_alloc(void) {
    input_buffer.size = 0;
    input_buffer.write_idx = 0;
    input_buffer.read_idx = 0;
    input_buffer.buffer = kmalloc(INPUT_BUFFER_SIZE * sizeof(char));
    if (!input_buffer.buffer)
        panic("failed to allocate input buffer");
    
    if (!wait_queue_init(&input_buffer.read_wq))
        panic("failed to allocate wait queue");
}

void input_buffer_write_char(char c) {
    // should only happen when the input buffer hasn't been initialized so just ignore
    if (!input_buffer.buffer)
        return;

    if (input_buffer.size == 255)
        return;

    input_buffer.buffer[input_buffer.write_idx] = c;
    input_buffer.write_idx = (input_buffer.write_idx + 1) % INPUT_BUFFER_SIZE;
    input_buffer.size++;

    wait_queue_wake_all(&input_buffer.read_wq);
}

char input_buffer_read_char(void) {
    // should only happen when the input buffer hasn't been initialized so just ignore 
    if (!input_buffer.buffer)
        return (char)0;

    char c = input_buffer.buffer[input_buffer.read_idx];
    input_buffer.read_idx = (input_buffer.read_idx + 1) % INPUT_BUFFER_SIZE;
    input_buffer.size--;
    
    return c;
}

ssize_t input_buffer_read(uint8_t* buffer, size_t count) {
    if (count == 0)
        return 0;

    uintptr_t irq_state = arch_interrupt_save();
    
    while (input_buffer.size == 0) {
        int32_t ret = wait_queue_wait_interruptible(&input_buffer.read_wq); 
        if (ret < 0) {
            arch_interrupt_restore(irq_state);
            return ret;
        }
    }
    
    size_t chars_written = 0;
    while (input_buffer.size != 0 && chars_written < count) {
        buffer[chars_written++] = input_buffer_read_char();
    }
    
    arch_interrupt_restore(irq_state);

    return chars_written;
}
