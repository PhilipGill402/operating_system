#include <signal.h>
#include <errno.h>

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

int32_t sigemptyset(sigset_t* set) {
    if (!set) {
        return -1;
    }

    *set = 0;

    return 0;
}

int32_t sigfillset(sigset_t* set);
int32_t sigaddset(sigset_t* set, int signo);
int32_t sigdelset(sigset_t* set, int signo);
int32_t sigismember(const sigset_t* set, int signo);
