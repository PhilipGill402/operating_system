#include "memory/page_allocator.h"
#include "memory/physical_allocator.h"

#include <string.h>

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


