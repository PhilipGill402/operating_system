#include "exec/elf.h"
#include "memory/page_allocator.h"
#include "fs/fs.h"
#include <stdio.h>
#include <log.h>
#include <helpers.h>

static uint8_t elf_validate_header(const uint8_t* elf, size_t size) {
    if (!elf) {
        log_error("elf data is NULL\n");
        return 0;
    }

    if (size < sizeof(elf64_ehdr_t)) {
        log_error("Elf not large enough for ELF header\n"); 
        return 0;
    }
    
    const elf64_ehdr_t* header = (const elf64_ehdr_t*)elf;

    if (header->e_ehsize != sizeof(elf64_ehdr_t)) {
        log_error("header size not equal to expected size\n");
        return 0;
    }

    if (header->e_ident[0] != ELFMAG0) {
        log_error("magic validation failed\n"); 
        return 0;
    } else if (header->e_ident[1] != ELFMAG1) {
        log_error("magic validation failed\n"); 
        return 0;
    } else if (header->e_ident[2] != ELFMAG2) {
        log_error("magic validation failed\n"); 
        return 0;
    }  else if (header->e_ident[3] != ELFMAG3) {
        log_error("magic validation failed\n"); 
        return 0;
    }

    if (header->e_ident[4] != ELFCLASS64) {
        log_error("not 64 bit ELF\n");
        return 0;
    }

    if (header->e_ident[5] != ELFDATA2LSB) {
        log_error("not little endian\n");
        return 0;
    }

    if (header->e_ident[EI_VERSION] != 1) {
        log_error("wrong ELF version\n");
        return 0;
    }

    if (header->e_version != 1) {
        log_error("wrong ELF version\n");
        return 0;
    }

    if (header->e_ident[7] != 0) {
        log_error("wrong ABI version\n");
        return 0;
    }

    if (header->e_type != ET_EXEC) {
        log_error("ELF type not recognized\n");
        return 0;
    }

    if (header->e_machine != EM_RISCV) {
        log_error("only riscv 64 bit machines supported\n");
        return 0;
    }

    return 1;
}

static uint8_t elf_validate_program_headers(const uint8_t* elf, size_t size) {
    const elf64_ehdr_t* header = (const elf64_ehdr_t*)elf;

    if (header->e_phoff < header->e_ehsize || header->e_phnum == 0 || header->e_phentsize != sizeof(elf64_phdr_t)) {
        log_error("malformed program header\n");
        return 0;
    }

    if (header->e_phoff > size || (header->e_phnum * sizeof(elf64_phdr_t)) > size - header->e_phoff) {
        log_error("program headers too big\n");
        return 0;
    }

    return 1;
}

static uint8_t elf_validate_segment(const elf64_phdr_t* ph, size_t size) {
    if (!ph)
        return 0;
    
    if (ph->p_filesz > ph->p_memsz) {
        log_error("segment contents must fit in memory\n");
        return 0;
    }

    if (ph->p_offset > size) {
        log_error("segment offset can't be greater than size\n");
        return 0;
    }

    if (ph->p_filesz > size - ph->p_offset) {
        log_error("segment contents must fit inside file\n");
        return 0;
    }

    if (ph->p_vaddr + ph->p_memsz < ph->p_vaddr) {
        log_error("segment range causes overflow\n");
        return 0;
    }

    // skip empty segment
    if (ph->p_memsz == 0 && ph->p_filesz == 0)
        return 1;

    uintptr_t seg_start = ph->p_vaddr;
    uintptr_t seg_end = ph->p_vaddr + ph->p_memsz;
    
    if (seg_end > UINTPTR_MAX - (PAGE_SIZE - 1)) {
        log_error("segment alignment causes overflow\n");
        return 0;
    }

    uintptr_t page_start = ALIGN_DOWN(seg_start, PAGE_SIZE);
    uintptr_t page_end = ALIGN_UP(seg_end, PAGE_SIZE);

    if (page_start < PAGE_SIZE || page_end > arch_user_virt_end || (page_start < arch_user_heap_end && page_end > arch_user_heap_start) || (page_start < arch_user_stack_end && page_end > arch_user_stack_start)) {
        log_error("segment falls in invalid memory address\n");
        return 0;
    }

    if (ph->p_align != 0 && ph->p_align != 1 && (ph->p_align & (ph->p_align - 1)) != 0) {
        log_error("invalid segment alignment\n");
        return 0;
    }

    if (ph->p_align > 1 && (ph->p_vaddr % ph->p_align) != (ph->p_offset % ph->p_align)) {
        log_error("segment alignment congruence failed\n");
        return 0;
    }

    if ((ph->p_vaddr % PAGE_SIZE) != (ph->p_offset % PAGE_SIZE)) {
        log_error("segment page alignment congruence failed\n");
        return 0;
    }

    if (ph->p_flags & ~(PF_R | PF_W | PF_X)) {
        log_error("unsupported segment permission flags\n");
        return 0;
    }

    uint8_t readable = (ph->p_flags & PF_R) != 0;
    uint8_t writable = (ph->p_flags & PF_W) != 0;
    uint8_t executable = (ph->p_flags & PF_X) != 0;

    if (!readable && !writable && !executable) {
        log_error("segment must have at least one permission\n");
        return 0;
    }

    if (writable && !readable) {
        log_error("segment is writable but not readable\n");
        return 0;
    }

    if (writable && executable) {
        log_error("segment is both writable and executable\n");
        return 0;
    }

    return 1;
}

static uint8_t elf_validate_segments(const uint8_t* elf, size_t size) {
    if (!elf)
        return 0;
    
    const elf64_ehdr_t* header = (const elf64_ehdr_t*)elf;
    uint32_t num_loadable_segs = 0;
    uintptr_t prev_page_end = 0;
    uint8_t entry_valid = 0;
    for (size_t i = 0; i < header->e_phnum; ++i) {
        uintptr_t offset = header->e_phoff + (i * header->e_phentsize);
        const elf64_phdr_t* ph = (const elf64_phdr_t*)((uintptr_t)elf + offset);
        switch (ph->p_type) {
            case PT_LOAD: {
                if (!elf_validate_segment(ph, size))
                    return 0;

                if (ph->p_memsz == 0)
                    break;

                uintptr_t seg_start = ph->p_vaddr;
                uintptr_t seg_end = ph->p_vaddr + ph->p_memsz;

                uintptr_t page_start = ALIGN_DOWN(seg_start, PAGE_SIZE);
                uintptr_t page_end = ALIGN_UP(seg_end, PAGE_SIZE);

                if (page_start < prev_page_end)
                    return 0;

                prev_page_end = page_end;

                if ((ph->p_flags & PF_X) && header->e_entry >= seg_start && header->e_entry < seg_end)
                    entry_valid = 1;

                ++num_loadable_segs;
            } break;
            default: break;
        }
    }
    
    return entry_valid && num_loadable_segs > 0;
}

static uint8_t elf_validate(const uint8_t* elf, size_t size) {
    if (!elf)
        return 0;

    if (!elf_validate_header(elf, size))
        return 0;

    if (!elf_validate_program_headers(elf, size))
        return 0;

    if (!elf_validate_segments(elf, size))
        return 0;

    return 1;
}

static uint64_t elf_get_segment_flags(uint32_t elf_flags) {
    uint64_t flags = ARCH_PAGE_PRESENT | ARCH_PAGE_OWNED | ARCH_PAGE_USER;
    
    if (elf_flags & PF_X)
        flags |= ARCH_PAGE_EXECUTE;

    if (elf_flags & PF_W)
        flags |= ARCH_PAGE_WRITE;

    if (elf_flags & PF_R)
        flags |= ARCH_PAGE_READ;

    return flags;
}

static void elf_destroy_segment(const elf64_phdr_t* ph, arch_address_space_t* addr_space) {
    if (ph->p_memsz == 0)
        return;

    uintptr_t seg_start = ph->p_vaddr;
    uintptr_t seg_end = ph->p_vaddr + ph->p_memsz;

    uintptr_t page_start = ALIGN_DOWN(seg_start, PAGE_SIZE);
    uintptr_t page_end = ALIGN_UP(seg_end, PAGE_SIZE);

    size_t page_count = (page_end - page_start) / PAGE_SIZE;
    
    memory_free_pages(addr_space, page_start, page_count);
}

static uint8_t elf_load_segment(const uint8_t* elf, const elf64_phdr_t* ph, arch_address_space_t* addr_space) {
    if (ph->p_memsz == 0)
        return 1;

    uintptr_t seg_start = ph->p_vaddr;
    uintptr_t seg_end = ph->p_vaddr + ph->p_memsz;

    uintptr_t page_start = ALIGN_DOWN(seg_start, PAGE_SIZE);
    uintptr_t page_end = ALIGN_UP(seg_end, PAGE_SIZE);

    size_t page_count = (page_end - page_start) / PAGE_SIZE;
    uint64_t flags = elf_get_segment_flags(ph->p_flags);
    
    if (!memory_alloc_pages(addr_space, page_start, page_count, flags))
        return 0;
    
    if (!memory_copy_to_space(addr_space, ph->p_vaddr, elf + ph->p_offset, ph->p_filesz)) {
        memory_free_pages(addr_space, page_start, page_count);
        return 0;
    }

    return 1;
}

static uint8_t elf_load_segments(const uint8_t* elf, arch_address_space_t* addr_space, elf_image_t* img) {
    if (!elf || !addr_space || !img)
        return 0;

    const elf64_ehdr_t* header = (const elf64_ehdr_t*)elf;
    
    size_t i;
    uintptr_t image_start = UINTPTR_MAX;
    uintptr_t image_end = 0;
    size_t num_segments = 0;
    uintptr_t entry = header->e_entry;
    for (i = 0; i < header->e_phnum; ++i) {
        const elf64_phdr_t* ph = (const elf64_phdr_t*)(elf + header->e_phoff + (header->e_phentsize * i));
        if (ph->p_memsz == 0)
            continue;

        if (ph->p_type == PT_LOAD) {
            if (!elf_load_segment(elf, ph, addr_space))
                goto cleanup;

            uintptr_t seg_start = ph->p_vaddr;
            uintptr_t seg_end = ph->p_vaddr + ph->p_memsz;

            uintptr_t page_start = ALIGN_DOWN(seg_start, PAGE_SIZE);
            uintptr_t page_end = ALIGN_UP(seg_end, PAGE_SIZE);

            if (page_start < image_start)
                image_start = page_start;

            if (page_end > image_end)
                image_end = page_end;

            ++num_segments;
        }
        
    }
    
    img->image_start = image_start;
    img->image_end = image_end;
    img->entry = entry;
    img->num_segments = num_segments;

    return 1;

cleanup:
    for (size_t j = 0; j < i; ++j) {
        const elf64_phdr_t* ph = (const elf64_phdr_t*)(elf + header->e_phoff + (header->e_phentsize * j));
        if (ph->p_type == PT_LOAD)
            elf_destroy_segment(ph, addr_space);
    }

    return 0;
}


static uint8_t* elf_read_file(fs_node_t* file, size_t* size) {
    if (!file || !size)
        return NULL;

    uint8_t* buffer = kmalloc(file->size);
    if (!buffer)
        return NULL;

    if (fs_read(file, 0, file->size, buffer) != (int32_t)file->size) {
        kfree(buffer);
        return NULL;
    }

    *size = file->size;
    
    return buffer;
}

static uint8_t elf_load(const uint8_t* elf, size_t size, arch_address_space_t* addr_space, elf_image_t* image) {
    if (!elf || !addr_space || !image)
        return 0;

    if (!elf_validate(elf, size))
        return 0;

    if (!elf_load_segments(elf, addr_space, image))
        return 0;

    return 1;
}

uint8_t elf_load_from_file(fs_node_t* file, arch_address_space_t* addr_space, elf_image_t* img) {
    if (!file || !addr_space || !img)
        return 0;

    size_t size = 0; 
    uint8_t* elf = elf_read_file(file, &size);
    if (!elf)
        return 0;
    
    uint8_t result = elf_load(elf, size, addr_space, img);
    
    kfree(elf);
    return result;
}

void elf_print_info(const uint8_t* elf) {
    const elf64_ehdr_t* header = (const elf64_ehdr_t*)elf;

    serial_printf("ELF Info\n");
    serial_printf("-----------\n");
    serial_printf("magic: ");
    serial_printf("%x, %c, %c, %c\n", header->e_ident[0], header->e_ident[1], header->e_ident[2], header->e_ident[3]);

    serial_printf("class: %d\n", header->e_ident[4]);
    serial_printf("data: %d\n", header->e_ident[5]);
    serial_printf("type: %d\n", header->e_type);
    serial_printf("machine: %d\n", header->e_machine);
    serial_printf("version: %d\n", header->e_version);
    serial_printf("entry: %x\n", header->e_entry);
    serial_printf("phoff: %x\n", header->e_phoff);
    serial_printf("phentsize: %d\n", header->e_phentsize);
    serial_printf("phnum: %d\n", header->e_phnum);
    serial_printf("shoff: %x\n", header->e_shoff);
    serial_printf("shentsize: %d\n", header->e_shentsize);
    serial_printf("shnum: %d\n", header->e_shnum);
    serial_printf("ehsize: %d\n", header->e_ehsize);
}
