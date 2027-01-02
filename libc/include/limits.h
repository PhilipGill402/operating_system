#ifndef LIBC_INCLUDE_LIMITS_H_
#define LIBC_INCLUDE_LIMITS_H_

#include <uapi/limits.h>

#define INT_MAX  __INT_MAX__
#define INT_MIN  (-INT_MAX - 1)
#define UINT_MAX (INT_MAX * 2U + 1U)

#endif
