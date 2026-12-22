#ifndef INCLUDE_SYSCALLS_FILE_H_
#define INCLUDE_SYSCALLS_FILE_H_

#include <stdint.h>
#include <stddef.h>

size_t sys_write(uint32_t fd, const void* buffer, size_t count);

#endif
