#ifndef INCLUDE_SYSCALLS_FILE_H_
#define INCLUDE_SYSCALLS_FILE_H_

#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>
#include <sys/io.h>

ssize_t sys_write(int32_t fd, const void* buffer, size_t count);
int32_t sys_open(const char* path, int32_t flags, int32_t mode);
int32_t sys_close(int32_t fd);
char* sys_getcwd(char* buffer, size_t size);
int32_t sys_chdir(const char* path);
ssize_t sys_read(int32_t fd, void* buffer, size_t count);
ssize_t sys_getdents(int32_t fd, fs_dirent_t* dirents, size_t count);

#endif
