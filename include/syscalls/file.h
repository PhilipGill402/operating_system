#ifndef INCLUDE_SYSCALLS_FILE_H_
#define INCLUDE_SYSCALLS_FILE_H_

#include <stdint.h>
#include <stddef.h>
#include <uapi/types.h>
#include <uapi/io.h>

ssize_t sys_write(int32_t fd, const void* buffer, size_t count);
int32_t sys_open(const char* path, int32_t flags, int32_t mode);
int32_t sys_close(int32_t fd);
intptr_t sys_getcwd(char* buffer, size_t size);
int32_t sys_chdir(const char* path);
ssize_t sys_read(int32_t fd, void* buffer, size_t count);
ssize_t sys_getdents(int32_t fd, sys_dirent_t* dirents, size_t count);
int32_t sys_dup(int32_t fd);
int32_t sys_dup2(int32_t old_fd, int32_t new_fd);
int32_t sys_pipe(int32_t pipefd[2]);

#endif
