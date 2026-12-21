#ifndef INCLUDE_MEMORY_PAGE_ALLOCATOR_
#define INCLUDE_MEMORY_PAGE_ALLOCATOR_

#include <stdint.h>
#include <stddef.h>
#include <arch/memory/paging.h>

uint8_t memory_alloc_pages(arch_address_space_t* addr_space, uintptr_t vaddr, size_t num_pages, uint64_t flags);
uint8_t memory_copy_to_space(arch_address_space_t* addr_space, uintptr_t vaddr, const void* buffer, size_t size);
void memory_free_pages(arch_address_space_t* addr_space, uintptr_t vaddr, size_t num_pages);

#endif
