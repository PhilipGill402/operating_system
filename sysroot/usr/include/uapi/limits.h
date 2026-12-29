#ifndef INCLUDE_UAPI_LIMITS_H_
#define INCLUDE_UAPI_LIMITS_H_

#define PATH_MAX        256
#define FDS_MAX         128
#define ARGV_MAX        32
#define ARGV_LENGTH_MAX 128

#define INT_MAX  __INT_MAX__
#define INT_MIN  (-INT_MAX - 1)
#define UINT_MAX (INT_MAX * 2U + 1U)

#endif
