#ifndef INCLUDE_UAPI_TYPES_H_
#define INCLUDE_UAPI_TYPES_H_

#include <stdint.h>
#include <stddef.h>

#define SSIZE_MAX INTPTR_MAX

typedef intptr_t  ssize_t;
typedef int32_t   pid_t;
typedef int64_t   off_t;

typedef uint32_t  uid_t;
typedef uint32_t  gid_t;
typedef uint32_t  mode_t;

typedef uint64_t  ino_t;
typedef uint32_t  dev_t;
typedef uint32_t  nlink_t;

typedef int64_t   time_t;
typedef int64_t   blkcnt_t;
typedef int32_t   blksize_t;

#endif
