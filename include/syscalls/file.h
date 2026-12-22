#ifndef INCLUDE_SYSCALLS_FILE_H_
#define INCLUDE_SYSCALLS_FILE_H_

#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>

ssize_t sys_write(uint32_t fd, const void* buffer, size_t count);
int32_t sys_open(const char* path, int32_t flags, int32_t mode);

#endif
