#ifndef LIBK_INCLUDE_SYS_WAIT_H_
#define LIBK_INCLUDE_SYS_WAIT_H_


// Wait options
#define WNOHANG     0x01
#define WUNTRACED   0x02
#define WCONTINUED  0x08

// Status extraction
#define WEXITSTATUS(status) (((status) >> 8) & 0xFF)
#define WTERMSIG(status)    ((status) & 0x7F)
#define WSTOPSIG(status)    (((status) >> 8) & 0xFF)

// Status classification
#define WIFEXITED(status)    (WTERMSIG(status) == 0)

#define WIFSIGNALED(status)  (WTERMSIG(status) != 0 && \
                             WTERMSIG(status) != 0x7F)

#define WIFSTOPPED(status)   (((status) & 0xFF) == 0x7F)
#define WIFCONTINUED(status) ((status) == 0xFFFF)

// Core dump detection
#define WCOREDUMP(status)    (((status) & 0x80) != 0)

#endif
