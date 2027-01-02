#include <signal.h>
#include <errno.h>
#include <unistd.h>

#define SIGNAL_MASK(signo) (1U << ((signo) - 1))

static const char* const signal_descriptions[NSIG] = {
    [0]       = "Unknown signal",
    [SIGHUP]  = "Hangup",
    [SIGINT]  = "Interrupt",
    [SIGQUIT] = "Quit",
    [SIGILL]  = "Illegal instruction",
    [SIGTRAP] = "Trace/breakpoint trap",
    [SIGABRT] = "Aborted",
    [SIGBUS]  = "Bus error",
    [SIGFPE]  = "Floating point exception",
    [SIGKILL] = "Killed",
    [SIGUSR1] = "User defined signal 1",
    [SIGSEGV] = "Segmentation fault",
    [SIGUSR2] = "User defined signal 2",
    [SIGPIPE] = "Broken pipe",
    [SIGALRM] = "Alarm clock",
    [SIGTERM] = "Terminated",
    [SIGSTKFLT] = "Stack fault",
    [SIGCHLD] = "Child exited",
    [SIGCONT] = "Continued",
    [SIGSTOP] = "Stopped (signal)",
    [SIGTSTP] = "Stopped",
    [SIGTTIN] = "Stopped (tty input)",
    [SIGTTOU] = "Stopped (tty output)",
    [SIGURG]  = "Urgent I/O condition",
    [SIGXCPU] = "CPU time limit exceeded",
    [SIGXFSZ] = "File size limit exceeded",
    [SIGVTALRM] = "Virtual timer expired",
    [SIGPROF] = "Profiling timer expired",
    [SIGWINCH] = "Window changed",
    [SIGIO]   = "I/O possible",
    [SIGPWR]  = "Power failure",
    [SIGSYS]  = "Bad system call"
};

char* strsignal(int32_t signo) {
    if (signo < 0 || signo >= NSIG)
        return NULL;

    return signal_descriptions[signo];
}

int sigemptyset(sigset_t* set) {
    if (!set) {
        errno = EFAULT; 
        return -1;
    }

    *set = 0;

    return 0;
}

int sigfillset(sigset_t* set) {
    if (!set) {
        errno = EFAULT;
        return -1;
    }

    *set = UINT32_MAX;

    return 0;
}

int sigaddset(sigset_t* set, int signo) {
    if (!set) {
        errno = EFAULT;
        return -1;
    }

    if (signo <= 0 || signo >= NSIG) {
        errno = EINVAL;
        return -1;
    }

    *set |= SIGNAL_MASK(signo);
    
    return 0;
}

int sigdelset(sigset_t* set, int signo) {
    if (!set) {
        errno = EFAULT;
        return -1;
    }

    if (signo <= 0 || signo >= NSIG) {
        errno = EINVAL;
        return -1;
    }

    *set &= ~SIGNAL_MASK(signo);

    return 0;
}
int sigismember(const sigset_t* set, int signo) {
    if (!set) {
        errno = EFAULT;
        return -1;
    }

    if (signo <= 0 || signo >= NSIG) {
        errno = EINVAL;
        return -1;
    }

    return (*set & SIGNAL_MASK(signo)) != 0; 
}

int32_t sigaction(int32_t signo, const sigaction_t* act, sigaction_t* oldact) {
    return __sys3(SYS_SIGACTION, signo, (uintptr_t)act, (uintptr_t)oldact);
}
