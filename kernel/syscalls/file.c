#include "syscalls/file.h"
#include "exec/process.h"
#include "memory/helpers.h"
#include "fs/fs.h"
#include <stdlib.h>
#include <string.h>

#include <log.h>

ssize_t sys_write(uint32_t fd, const void* buffer, size_t count) {
    if (count == 0)
        return 0;

    process_t* current_process = process_get_current();
    if (!current_process)
        panic("write called with NULL current process");
    
    if (!memory_validate_user_range((uintptr_t)buffer, count, current_process->mem.addr_space, ARCH_PAGE_READ))
        return -1;

    file_desc_t** entry = (file_desc_t**)vector_get(&current_process->files.fds, fd);
    if (!entry)
        return -1;

    file_desc_t* file_desc = *entry;

    fs_node_t* node = file_desc->node;
    log_debug("%s\n", node->name);
    if (!node)
        return -1;
    
    size_t bytes_written = 0;
    uint8_t kbuffer[512];
    while (bytes_written < count) {
        size_t remaining = count - bytes_written;
        size_t chunk_size = remaining > sizeof(kbuffer) ? sizeof(kbuffer) : remaining;
        if (!memory_copy_from_user(kbuffer, (void*)((uintptr_t)buffer + bytes_written), chunk_size, current_process->mem.addr_space))
            break;
        
        size_t written = fs_writefile(node, kbuffer, file_desc->offset, chunk_size);
        file_desc->offset += written;
        bytes_written += written;

        if (written < chunk_size)
            break;
    }
    
    return bytes_written;
}

int32_t sys_open(const char* path, int32_t flags, int32_t mode) {
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("open called with NULL current process");
    
    char kpath[128];
    if (!memory_copy_string_from_user(kpath, path, 128, current_process->mem.addr_space))
        return -1;
    
    fs_node_t* file = resolve_path(kpath, current_process->files.cwd);
    if (!file)
        return -1;

    file_desc_t* file_desc = fs_create_file_desc(file, (uint32_t)flags);
    if (!file_desc)
        return -1;
    
    size_t fd = vector_size(&current_process->files.fds);
    vector_push_back(&current_process->files.fds, &file_desc);

    return (int32_t)fd;
}


