#ifndef INCLUDE_MEMORY_PAGE_ALLOCATOR_
#define INCLUDE_MEMORY_PAGE_ALLOCATOR_

#include <stdint.h>

uint8_t memory_alloc_pages(arch_address_t* addr_space, uintptr_t vaddr, size_t num_pages, uint64_t flags);
void memory_free_pages(arch_address_t* addr_space, uintptr_t vaddr, size_t num_pages);

#endif
