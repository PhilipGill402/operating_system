#ifndef INCLUDE_FS_PIPE_H_
#define INCLUDE_FS_PIPE_H_

#include <stdint.h>
#include <stddef.h>
#include "fs/fs_types.h"
#include "exec/wait_queue.h"

#define PIPE_CAPACITY 4096

typedef struct pipe {
    uint8_t* buffer;

    size_t write_idx;
    size_t read_idx;
    size_t count;
    
    size_t readers;
    size_t writers;

    wait_queue_t read_wq;
    wait_queue_t write_wq;
} pipe_t;

fs_node_t* pipe_create();
void pipe_destroy(fs_node_t* node);
int32_t pipe_read(fs_node_t* node, uint32_t offset, uint32_t size, uint8_t* buffer);
int32_t pipe_write(fs_node_t* node, char* buffer, uint32_t offset, uint32_t size);
uint8_t pipe_close_reader();
uint8_t pipe_close_writer();


#endif
