#include "syscalls/file.h"
#include "exec/process.h"
#include "memory/helpers.h"
#include "fs/fs.h"
#include "fs/pipe.h"
#include <stdlib.h>
#include <string.h>
#include <stack.h>
#include <sys/limits/fs.h>
#include <sys/io.h>

#include <log.h>

ssize_t sys_write(int32_t fd, const void* buffer, size_t count) {
    if (count == 0)
        return 0;

    process_t* current_process = process_get_current();
    if (!current_process)
        panic("write called with NULL current process");
    
    if (!memory_validate_user_range((uintptr_t)buffer, count, current_process->mem.addr_space, ARCH_PAGE_READ))
        return EFAULT;

    if (fd < 0)
        return EBADF;

    file_desc_t* file_desc = current_process->files.fds[fd];    
    if (!file_desc)
        return EBADF;
    
    fs_node_t* node = file_desc->node;
    if (!node)
        return EBADFD;

    ssize_t bytes_written = 0;
    uint8_t kbuffer[512];
    while (bytes_written < count) {
        size_t remaining = count - bytes_written;
        size_t chunk_size = remaining > sizeof(kbuffer) ? sizeof(kbuffer) : remaining;
        if (!memory_copy_from_user(kbuffer, (void*)((uintptr_t)buffer + bytes_written), chunk_size, current_process->mem.addr_space))
            break;
        
        int32_t written = fs_writefile(node, kbuffer, file_desc->offset, chunk_size);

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
    
    char kpath[FS_MAX_PATH_LENGTH];
    if (!memory_copy_string_from_user(kpath, path, FS_MAX_PATH_LENGTH, current_process->mem.addr_space))
        return EFAULT;
    
    fs_node_t* file = resolve_path(kpath, current_process->files.cwd);
    if (!file)
        return ENOENT;
    
    int32_t fd = -1;
    for (size_t i = 0; i < PROC_MAX_FDS; ++i) {
        file_desc_t* file_desc = current_process->files.fds[i];
        if (!file_desc) {
            fd = i;
            file_desc_t* new_desc = fs_create_file_desc(file, flags);
            if (!new_desc)
                return ENOMEM;

            current_process->files.fds[i] = new_desc;
            break;
        }
    }

    return fd;
}

int32_t sys_close(int32_t fd) {
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("close called with NULL current process\n");
    
    if (fd < 0)
        return EBADF;

    file_desc_t* file_desc = current_process->files.fds[fd];
    if (!file_desc)
        return EBADF;

    fs_free_file_desc(file_desc);

    return 0;
}

intptr_t sys_getcwd(char* buffer, size_t size) {
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("getcwd called with NULL current_process\n");
    
    intptr_t ret = 0;
    if (!memory_validate_user_range((uintptr_t)buffer, size, current_process->mem.addr_space, ARCH_PAGE_WRITE))
        return EFAULT;
    
    size_t buf_size = size > FS_MAX_PATH_LENGTH ? FS_MAX_PATH_LENGTH : size;
    char kbuffer[buf_size];

    stack_t node_stack = stack_create(sizeof(fs_node_t*));
    if (node_stack.capacity == 0)
        return ENOMEM;
    
    fs_node_t* node = fs_node_clone(current_process->files.cwd);
    if (!node) {
        ret = ENOMEM;
        goto cleanup;
    }

    while (strcmp(node->name, "/") != 0) {
        stack_push(&node_stack, &node);
        node = fs_parent(node);
        if (!node) {
            ret = ENOMEM;
            goto cleanup;
        }
    }
    
    size_t num_written = 0;
    do {
        if (num_written >= buf_size) {
            // ret = ??
            goto cleanup;
        }

        kbuffer[num_written++] = '/';

        if (!stack_empty(&node_stack)) {
            fs_node_t** entry = (fs_node_t**)stack_pop(&node_stack);
            if (!entry) {
                ret = ENOMEM;
                goto cleanup;
            }

            fs_node_t* node = *entry;
            if (!node) {
                ret = ENOMEM;
                goto cleanup;
            }

            size_t len = strlen(node->name);
            if (len + num_written > buf_size) {
                ret = ENOMEM; // ??
                goto cleanup; 
            }
            
            memcpy(kbuffer + num_written, node->name, len); 

            num_written += len;

            kfree(node);
        }
    } while (!stack_empty(&node_stack));

    if (num_written + 1 > size) {
        ret = ENOMEM; // ??
        goto cleanup;
    }

    kbuffer[num_written++] = '\0';

    if (!memory_copy_to_user(buffer, kbuffer, num_written, current_process->mem.addr_space)) {
        ret = EFAULT;
        goto cleanup;
    }
    
    return (intptr_t)buffer;

cleanup:
    stack_release(&node_stack);
    return ret;
}

int32_t sys_chdir(const char* path) {
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("chdir called with NULL current process\n");

    char kpath[FS_MAX_PATH_LENGTH]; 
    if (!memory_copy_string_from_user(kpath, path, FS_MAX_PATH_LENGTH, current_process->mem.addr_space))
        return EFAULT;

    fs_node_t* new_cwd = resolve_path(kpath, current_process->files.cwd);
    if (!new_cwd)
        return ENOENT;

    kfree(current_process->files.cwd);
    current_process->files.cwd = new_cwd;

    return 0;
}

ssize_t sys_read(int32_t fd, void* buffer, size_t count) {
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("read called with NULL current process\n");
    
    if (fd < 0 || fd >= PROC_MAX_FDS)
        return EBADF;

    file_desc_t* file_desc = current_process->files.fds[fd];
    if (!file_desc)
        return EBADF;

    if (!memory_validate_user_range((uintptr_t)buffer, count, current_process->mem.addr_space, ARCH_PAGE_WRITE))
        return EFAULT;
    
    uint8_t kbuffer[512];
    size_t offset = 0;
    while (count > 0) {
        size_t copy_size = count > sizeof(kbuffer) ? sizeof(kbuffer) : count;
        ssize_t bytes_read = fs_read(file_desc->node, file_desc->offset, copy_size, kbuffer);
        if (bytes_read < 0)
            return offset > 0 ? (ssize_t)offset : bytes_read;

        if (bytes_read == 0)
            break;

        if (!memory_copy_to_user((void*)((uintptr_t)buffer + offset), kbuffer, bytes_read, current_process->mem.addr_space))
            return offset > 0 ? (ssize_t)offset : EFAULT;

        offset += bytes_read;
        count -= bytes_read;
        file_desc->offset += bytes_read;

        if (bytes_read < copy_size)
            break;
    }

    return offset;
}

ssize_t sys_getdents(int32_t fd, fs_dirent_t* dirents, size_t count) {
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("getdents called with NULL current process\n");

    if (fd < 0 || fd >= PROC_MAX_FDS)
        return EBADF;
    
    file_desc_t* file_desc = current_process->files.fds[fd];
    if (!file_desc)
        return EBADF;

    fs_node_t* node = file_desc->node;
    size_t offset = file_desc->offset;

    const size_t max_batch_size = 10;
    ssize_t dirents_written = 0;
    while (count > 0) {
        size_t batch_size = count > max_batch_size ? max_batch_size : count;
        size_t batch_dirents_written = 0;
        fs_dirent_t kdirents[batch_size];

        for (size_t i = 0; i < batch_size; ++i) {
            fs_dirent_t* dirent = (fs_dirent_t*)fs_readdir(node, offset);
            if (!dirent)
                break;
            
            kdirents[batch_dirents_written++] = *dirent;
            ++offset;
        }

        if (batch_dirents_written == 0)
            break;

        if (!memory_copy_to_user(dirents + dirents_written, kdirents, sizeof(fs_dirent_t) * batch_dirents_written, current_process->mem.addr_space))
            return dirents_written > 0 ? dirents_written : EFAULT;

        file_desc->offset = offset;
        
        dirents_written += batch_dirents_written;
        count -= batch_dirents_written;
        
        if (batch_dirents_written < batch_size)
            break;
    }

    return dirents_written;
}

int32_t sys_dup(int32_t fd) {
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("dup called with NULL current process\n");

    if (fd < 0 || fd >= PROC_MAX_FDS)
        return EBADF;

    file_desc_t* original_fd = current_process->files.fds[fd];
    if (!original_fd)
        return EBADF;

    for (size_t i = 0; i < PROC_MAX_FDS; ++i) {
        file_desc_t* new_fd = current_process->files.fds[i];
        if (!new_fd) {
            current_process->files.fds[i] = original_fd;
            ++original_fd->num_refs;
            return i;
        }
    }

    return EMFILE;
}

int32_t sys_dup2(int32_t old_fd, int32_t new_fd) {
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("dup called with NULL current process\n");

    if (old_fd < 0 || old_fd >= PROC_MAX_FDS)
        return EBADF;
    
    if (new_fd < 0 || new_fd >= PROC_MAX_FDS)
        return EBADF;

    file_desc_t* old_file_desc = current_process->files.fds[old_fd];
    if (!old_file_desc)
        return EBADF;

    file_desc_t* new_file_desc = current_process->files.fds[new_fd];
    if (old_file_desc == new_file_desc)
        return new_fd;

    if (new_file_desc)
        sys_close(new_fd);

    current_process->files.fds[new_fd] = old_file_desc;
    ++old_file_desc->num_refs;

    return new_fd;
}

int32_t sys_pipe(int32_t pipefd[2]) {
    process_t* current_process = process_get_current();
    if (!current_process)
        panic("pipe called with NULL current process");

    if (!memory_validate_user_range((uintptr_t)pipefd, sizeof(int32_t) * 2, current_process->mem.addr_space, ARCH_PAGE_WRITE))
        return EFAULT;

    int32_t kpipefd[2] = { -1, -1 };
    size_t idx = 0;
    for (size_t i = 0; i < PROC_MAX_FDS; ++i) {
        if (!current_process->files.fds[i]) {
            kpipefd[idx++] = (int32_t)i;
        
            if (idx == 2)
                break;
        }
    }

    if (idx != 2)
        return EMFILE;

    fs_node_t* node = pipe_create();
    if (!node)
        return ENOMEM;

    file_desc_t* write_end = fs_create_file_desc(node, O_WRONLY);
    if (!write_end) {
        pipe_destroy(node);
        return ENOMEM;
    }

    file_desc_t* read_end = fs_create_file_desc(node, O_RDONLY);
    if (!read_end) {
        fs_free_file_desc(write_end);
        return ENOMEM;
    }

    if (!memory_copy_to_user(pipefd, kpipefd, sizeof(kpipefd), current_process->mem.addr_space)) {
        fs_free_file_desc(read_end);
        fs_free_file_desc(write_end);
        return EFAULT;
    }
    
    pipe_t* pipe = (pipe_t*)node->device;
    current_process->files.fds[kpipefd[0]] = read_end;
    current_process->files.fds[kpipefd[1]] = write_end;
    
    return 0; 
}
