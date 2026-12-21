#include "memory/page_allocator.h"
#include "memory/physical_allocator.h"

#include <string.h>
#include <helpers.h>

static uint8_t memory_zero_page(uintptr_t paddr) {
    void* page = arch_phys_temp_map(paddr);
    if (!page)
        return 0;

    memset(page, 0, PAGE_SIZE);

    arch_phys_temp_unmap(page);
    return 1;
}

uint8_t memory_alloc_pages(arch_address_space_t* addr_space, uintptr_t vaddr, size_t num_pages, uint64_t flags) {
    if (!addr_space)
        return 0;

    size_t i = 0;
    uintptr_t curr_vaddr = vaddr;
    for (; i < num_pages; ++i) {
        uintptr_t paddr = pmm_alloc_frame();
        if (!paddr)
            goto cleanup;

        if (!memory_zero_page(paddr)) {
            pmm_free_frame(paddr);
            goto cleanup;
        }

        if (!arch_page_map(addr_space, curr_vaddr, paddr, flags)) {
            pmm_free_frame(paddr);
            goto cleanup;
        }


        curr_vaddr += PAGE_SIZE;
    }
    
    return 1;

cleanup:
    memory_free_pages(addr_space, vaddr, i); 
    return 0;
}

uint8_t memory_copy_to_space(arch_address_space_t* addr_space, uintptr_t vaddr, const void* buffer, size_t size) {
    if (!addr_space || !vaddr || !buffer)
        return 0;

    if (vaddr + size < vaddr)
        return 0;

    uintptr_t offset = 0; 
    while (size > 0) {
        uintptr_t current_vaddr = vaddr + offset;
        uintptr_t page_start = ALIGN_DOWN(current_vaddr, PAGE_SIZE);
        size_t page_offset = current_vaddr - page_start;

        uintptr_t phys = arch_virt_to_phys(addr_space, page_start);
        if (!phys)
            return 0;

        void* dst = arch_phys_temp_map(phys);
        if (!dst)
            return 0;
        
        size_t page_remaining = PAGE_SIZE - page_offset;
        size_t bytes = size > page_remaining ? page_remaining : size;
        memcpy((uint8_t*)dst + page_offset, (const uint8_t*)buffer + offset, bytes);
        arch_phys_temp_unmap(dst);

        size -= bytes;
        offset += bytes;
    }    

    return 1;
}

void memory_free_pages(arch_address_space_t* addr_space, uintptr_t vaddr, size_t num_pages) {
    if (!addr_space)
        return;

    for (size_t i = 0; i < num_pages; ++i, vaddr += PAGE_SIZE) {
        uintptr_t paddr = arch_page_unmap(addr_space, vaddr);
        if (!paddr)
            continue;

        pmm_free_frame(paddr);
    }
}


