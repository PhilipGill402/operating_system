#include "memory/kstack.h"
#include "memory/page_allocator.h"
#include "memory/heap.h"
#include <arch/memory/memory_map.h>

#include <log.h>

static uint8_t* kstack_bitmap = NULL;
static size_t kstack_bitmap_size = 0;
static size_t kstack_bitmap_num_slots = 0;
static size_t kstack_slot_size = 0;

static void kstack_bitmap_set(size_t slot) {
    if (slot >= kstack_bitmap_num_slots)
        return;

    size_t idx = slot / 8;
    size_t shift = slot % 8;

    kstack_bitmap[idx] |= 1 << shift;
}

static void kstack_bitmap_clear(size_t slot) {
    if (slot >= kstack_bitmap_num_slots)
        return;

    size_t idx = slot / 8;
    size_t shift = slot % 8;

    kstack_bitmap[idx] &= ~(1 << shift);
}

static uint8_t kstack_bitmap_get(size_t slot) {
    if (slot >= kstack_bitmap_num_slots)
        return 1;

    size_t idx = slot / 8;
    size_t shift = slot % 8;

    return (kstack_bitmap[idx] & (1 << shift)) != 0;
}

uint8_t kstack_init(void) {
    kstack_slot_size = arch_kstack_size + PAGE_SIZE;
    kstack_bitmap_num_slots = arch_kstack_region_size / kstack_slot_size;
    kstack_bitmap_size = (kstack_bitmap_num_slots + 7) / 8;

    kstack_bitmap = kzmalloc(kstack_bitmap_size);
    if (!kstack_bitmap)
        return 0;

    return 1;
}

uintptr_t kstack_alloc(void) {
    for (size_t i = 0; i < kstack_bitmap_num_slots; ++i) {
        if (!kstack_bitmap_get(i)) {
            uintptr_t slot_base = arch_kstack_region_start + (i * kstack_slot_size);
            uintptr_t kstack_bottom = slot_base + PAGE_SIZE;
            if (!memory_alloc_pages(arch_kernel_address_space(), kstack_bottom, arch_kstack_size / PAGE_SIZE, ARCH_PAGE_PRESENT | ARCH_PAGE_READ | ARCH_PAGE_WRITE | ARCH_PAGE_OWNED))
                return 0;

            kstack_bitmap_set(i);
            return kstack_bottom;
        }
    }
    
    return 0;
}

void kstack_free(uintptr_t kstack_bottom) {
    if (kstack_bottom < arch_kstack_region_start || kstack_bottom > (arch_kstack_region_start + arch_kstack_region_size))
        return;

    size_t slot = (kstack_bottom - arch_kstack_region_start - PAGE_SIZE) / kstack_slot_size;
    memory_free_pages(arch_kernel_address_space(), kstack_bottom, arch_kstack_size / PAGE_SIZE);
    kstack_bitmap_clear(slot);
}
