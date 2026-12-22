#ifndef INCLUDE_MEMORY_HELPERS_H_
#define INCLUDE_MEMORY_HELPERS_H_

#include <stdint.h>
#include <stddef.h>
#include <arch/memory/paging.h>

void* phys_to_virt(uintptr_t phys);
uint8_t memory_copy_to_user(void* user_dst, const void* kernel_src, size_t size, arch_address_space_t* addr_space);
uint8_t memory_copy_from_user(void* kernel_dst, const void* user_src, size_t size, arch_address_space_t* addr_space);
uint8_t memory_copy_string_from_user(char* kernel_dst, const char* user_src, size_t max_size, arch_address_space_t* addr_space);
uint8_t memory_validate_user_range(uintptr_t addr, size_t size, arch_address_space_t* addr_space, uint32_t required_flags);

#endif
