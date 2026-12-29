#ifndef SYSCALLS_H_
#define SYSCALLS_H_

#include <stdint.h>
#include <stddef.h>
#include <errno.h>
#include <sys/io.h>
#include <sys/fb.h>
#include <sys/poll.h>
#include <signal.h>
#include <uapi/types.h>
#include <uapi/syscall.h>

/* HELPERS */
intptr_t __sys0(uintptr_t sys_num);
intptr_t __sys1(uintptr_t sys_num, uintptr_t arg1);
intptr_t __sys2(uintptr_t sys_num, uintptr_t arg1, uintptr_t arg2);
intptr_t __sys3(uintptr_t sys_num, uintptr_t arg1, uintptr_t arg2, uintptr_t arg3);
intptr_t __sys4(uintptr_t sys_num, uintptr_t arg1, uintptr_t arg2, uintptr_t arg3, uintptr_t arg4);
intptr_t __sys6(uintptr_t sys_num, uintptr_t arg1, uintptr_t arg2, uintptr_t arg3, uintptr_t arg4, uintptr_t arg5, uintptr_t arg6);

/* SYS Calls */
int32_t read(uint32_t fd, char* buffer, size_t count);
int32_t write(uint32_t fd, const char* buffer, size_t count);
void exit(int32_t error_code);
int32_t fork();
int32_t execve(const char* path, const char* argv[]);
char* getcwd(char* buffer, size_t size);
int32_t chdir(const char* path);
pid_t getpid();
void* brk(void* new_addr);
void* sbrk(size_t increment);
int32_t open(const char* path, uint32_t flags, mode_t mode);
int32_t getdents(uint32_t fd, dirent_t* dents, uint32_t count);
int32_t waitpid(pid_t pid, int32_t* status, uint32_t options);
int32_t close(uint32_t fd);
int32_t lseek(uint32_t fd, uint32_t offset);
int32_t kill(pid_t pid, int32_t sig);
void* mmap(void* addr, uint32_t length, int32_t prot, int32_t flags, int32_t fd, uint32_t offset);
int32_t munmap(void* addr, uint32_t length);
int32_t fb_info(fb_info_t* info);
int32_t fb_flush(uint32_t x, uint32_t y, uint32_t width, uint32_t height);
int32_t yield();
int32_t dup(uint32_t old_fd);
int32_t dup2(uint32_t old_fd, uint32_t new_fd);
int32_t mkdir(const char* path, uint32_t mode);
int32_t poll(pollfd_t* fds, uint32_t nfds);
int32_t pipe(int32_t pipefd[2]);
int32_t sigprocmask(int32_t how, const sigset_t* set, sigset_t* oldset);

#endif
