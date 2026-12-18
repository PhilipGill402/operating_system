#ifndef INCLUDE_MEMORY_KSTACK_H_
#define INCLUDE_MEMORY_KSTACK_H_

#include <stdint.h>

uint8_t kstack_init(void);
uintptr_t kstack_alloc(void);
void kstack_free(uintptr_t kstack_bottom);

#endif
