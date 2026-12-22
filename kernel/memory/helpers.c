#include "memory/helpers.h"
#include <arch/memory/memory_map.h>
#include <helpers.h>
#include <string.h>

void* phys_to_virt(uintptr_t phys) {
    return (void*)(phys + arch_kernel_offset);
}

uint8_t memory_copy_to_user(void* user_dst, const void* kernel_src, size_t size, arch_address_space_t* addr_space) {
    size_t remaining_size = size;
    uintptr_t addr = (uintptr_t)user_dst;
    while (remaining_size > 0) {
        uintptr_t phys = arch_virt_to_phys(addr_space, addr);
        if (!phys)
            return 0;

        uintptr_t frame = ALIGN_DOWN(phys, PAGE_SIZE);
        uintptr_t offset = phys & (PAGE_SIZE - 1);
        uint8_t* page = (uint8_t*)arch_phys_temp_map(frame);
        if (!page)
            return 0;

        size_t bytes_to_copy = remaining_size < (PAGE_SIZE - offset) ? remaining_size : (PAGE_SIZE - offset);
        memcpy(page + offset, kernel_src, bytes_to_copy);

        arch_phys_temp_unmap(page);
        addr += bytes_to_copy;
        remaining_size -= bytes_to_copy;
        kernel_src = (uint8_t*)kernel_src + bytes_to_copy;
    }

    return 1;
}

uint8_t memory_copy_from_user(void* kernel_dst, const void* user_src, size_t size, arch_address_space_t* addr_space) {
    size_t remaining_size = size;
    uintptr_t addr = (uintptr_t)user_src;
    while (remaining_size > 0) {
        uintptr_t phys = arch_virt_to_phys(addr_space, addr);
        if (!phys)
            return 0;

        uintptr_t frame = ALIGN_DOWN(phys, PAGE_SIZE);
        uintptr_t offset = phys & (PAGE_SIZE - 1);
        
        uint8_t* page = (uint8_t*)arch_phys_temp_map(frame);
        if (!page)
            return 0;

        size_t bytes_to_copy = remaining_size < (PAGE_SIZE - offset) ? remaining_size : (PAGE_SIZE - offset);
        memcpy(kernel_dst, page + offset, bytes_to_copy);
        
        arch_phys_temp_unmap(page);
        addr += bytes_to_copy;
        remaining_size -= bytes_to_copy;
        kernel_dst = (uint8_t*)kernel_dst + bytes_to_copy;
    } 

    return 1;
}

uint8_t memory_copy_string_from_user(char* kernel_dst, const char* user_src, size_t max_size, arch_address_space_t* addr_space) {
    if (!kernel_dst || !user_src || max_size == 0 || !addr_space)
        return 0;

    if ((uintptr_t)user_src + max_size < (uintptr_t)user_src)
        return 0;
    
    for (size_t offset = 0; offset < max_size; ++offset) {
        if (!memory_copy_from_user(&kernel_dst[offset], &user_src[offset], 1, addr_space))
            return 0;

        if (kernel_dst[offset] == '\0')
            return 1;
    }

    return 0;
}

uint8_t memory_validate_user_range(uintptr_t addr, size_t size, arch_address_space_t* addr_space, uint32_t required_flags) { 
    required_flags |= ARCH_PAGE_PRESENT | ARCH_PAGE_USER;
    
    uintptr_t start = addr;
    uintptr_t end = addr + size;
    
    // check overflow
    if (end < addr)
        return 0;
    
    // check address range fits in user virt range
    if (start < arch_user_virt_start || end > arch_user_virt_end)
        return 0;
    
    // check page flags
    uintptr_t vaddr = addr;
    while (size > 0) {
        uint32_t flags = 0;
        if (!arch_page_get_flags(addr_space, vaddr, &flags))
            return 0;
        
        if ((flags & required_flags) != required_flags)
            return 0;

        uintptr_t page_offset = vaddr % PAGE_SIZE;
        size_t remaining_in_page = PAGE_SIZE - page_offset;
        size_t increment = size > remaining_in_page ? remaining_in_page : size;

        vaddr += increment;
        size -= increment;
    }
    
    return 1;
}
