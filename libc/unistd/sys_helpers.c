#include <unistd.h>

intptr_t __sys0(uintptr_t sys_num) {
    register uintptr_t a0 asm("a0") = sys_num;

    asm volatile(
        "ecall"
        : "+r"(a0)
        :
        : "memory"
    );

    intptr_t ret = (intptr_t)a0;

    if (ret < 0) {
        errno = -ret;
        return -1;
    }

    return ret;
}

intptr_t __sys1(uintptr_t sys_num, uintptr_t arg1) {
    register uintptr_t a0 asm("a0") = sys_num;
    register uintptr_t a1 asm("a1") = arg1;

    asm volatile(
        "ecall"
        : "+r"(a0)
        : "r"(a1)
        : "memory"
    );

    intptr_t ret = (intptr_t)a0;

    if (ret < 0) {
        errno = -ret;
        return -1;
    }

    return ret;
}

intptr_t __sys2(uintptr_t sys_num, uintptr_t arg1, uintptr_t arg2) {
    register uintptr_t a0 asm("a0") = sys_num;
    register uintptr_t a1 asm("a1") = arg1;
    register uintptr_t a2 asm("a2") = arg2;

    asm volatile(
        "ecall"
        : "+r"(a0)
        : "r"(a1), "r"(a2)
        : "memory"
    );

    intptr_t ret = (intptr_t)a0;

    if (ret < 0) {
        errno = -ret;
        return -1;
    }

    return ret;
}

intptr_t __sys3(uintptr_t sys_num, uintptr_t arg1, uintptr_t arg2, uintptr_t arg3) {
    register uintptr_t a0 asm("a0") = sys_num;
    register uintptr_t a1 asm("a1") = arg1;
    register uintptr_t a2 asm("a2") = arg2;
    register uintptr_t a3 asm("a3") = arg3;

    asm volatile(
        "ecall"
        : "+r"(a0)
        : "r"(a1), "r"(a2), "r"(a3)
        : "memory"
    );

    intptr_t ret = (intptr_t)a0;

    if (ret < 0) {
        errno = -ret;
        return -1;
    }

    return ret;
}

intptr_t __sys4(uintptr_t sys_num, uintptr_t arg1, uintptr_t arg2, uintptr_t arg3, uintptr_t arg4) {
    register uintptr_t a0 asm("a0") = sys_num;
    register uintptr_t a1 asm("a1") = arg1;
    register uintptr_t a2 asm("a2") = arg2;
    register uintptr_t a3 asm("a3") = arg3;
    register uintptr_t a4 asm("a4") = arg4;

    asm volatile(
        "ecall"
        : "+r"(a0)
        : "r"(a1), "r"(a2), "r"(a3), "r"(a4)
        : "memory"
    );

    intptr_t ret = (intptr_t)a0;

    if (ret < 0) {
        errno = -ret;
        return -1;
    }

    return ret;
}

intptr_t __sys6(uintptr_t sys_num, uintptr_t arg1, uintptr_t arg2, uintptr_t arg3, uintptr_t arg4, uintptr_t arg5, uintptr_t arg6) {
    register uintptr_t a0 asm("a0") = sys_num;
    register uintptr_t a1 asm("a1") = arg1;
    register uintptr_t a2 asm("a2") = arg2;
    register uintptr_t a3 asm("a3") = arg3;
    register uintptr_t a4 asm("a4") = arg4;
    register uintptr_t a5 asm("a5") = arg5;
    register uintptr_t a6 asm("a6") = arg6;

    asm volatile(
        "ecall"
        : "+r"(a0)
        : "r"(a1), "r"(a2), "r"(a3),
          "r"(a4), "r"(a5), "r"(a6)
        : "memory"
    );

    intptr_t ret = (intptr_t)a0;

    if (ret < 0) {
        errno = -ret;
        return -1;
    }

    return ret;
}

