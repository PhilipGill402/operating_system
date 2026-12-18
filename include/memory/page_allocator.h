#ifndef INCLUDE_MEMORY_PAGE_ALLOCATOR_
#define INCLUDE_MEMORY_PAGE_ALLOCATOR_

#include <stdint.h>

uint8_t memory_alloc_pages(uintptr_t vaddr, size_t num_pages);
void memory_free_pages(uintptr_t vaddr, size_t num_pages);

#endif
