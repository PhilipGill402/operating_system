#include "syscalls/file.h"
#include "exec/process.h"
#include "memory/helpers.h"
#include "fs/fs.h"
#include <stdlib.h>

size_t sys_write(uint32_t fd, const void* buffer, size_t count) {
    if (count == 0)
        return 0;

    process_t* current_process = process_get_current();
    if (!current_process)
        panic("write called with NULL current process");
    
    if (!memory_validate_user_range((uintptr_t)buffer, count, current_process->mem.addr_space, ARCH_PAGE_READ))
        return 0;

    file_desc_t* entry = (file_desc_t*)vector_get(&current_process->files.fds, fd);
    if (!entry)
        return 0;

    fs_node_t* node = entry->node;
    if (!node)
        return 0;
    
    size_t bytes_written = 0;
    uint8_t kbuffer[512];
    while (bytes_written < count) {
        size_t remaining = count - bytes_written;
        size_t chunk_size = remaining > sizeof(kbuffer) ? sizeof(kbuffer) : remaining;
        if (!memory_copy_from_user(kbuffer, (void*)((uintptr_t)buffer + bytes_written), chunk_size, current_process->mem.addr_space))
            break;
        
        size_t written = fs_writefile(node, kbuffer, entry->offset, chunk_size);
        entry->offset += written;
        bytes_written += written;

        if (written < chunk_size)
            break;
    }
    
    return bytes_written;
}
