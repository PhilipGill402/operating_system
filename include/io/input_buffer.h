#ifndef INCLUDE_IO_INPUT_BUFFER_H_
#define INCLUDE_IO_INPUT_BUFFER_H_

#include <stdint.h>
#include <uapi/types.h>
#include <arch/asm/helpers.h>
#include "exec/wait_queue.h"

#define INPUT_BUFFER_SIZE 255

typedef struct input_buffer {
    uint8_t size;
    uint8_t write_idx;
    uint8_t read_idx;
    char* buffer;

    wait_queue_t read_wq;
} input_buffer_t;

void input_buffer_alloc(void);
void input_buffer_write_char(char c);
char input_buffer_read_char(void);
ssize_t input_buffer_read(uint8_t* buffer, size_t count);

extern input_buffer_t input_buffer;

#endif
