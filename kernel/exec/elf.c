#include "exec/elf.h"
#include <stdio.h>
#include <log.h>
#include <helpers.h>

static uint8_t elf_load(const uint8_t* elf, size_t size, arch_addr_space_t addr_space, elf_image_t* image);

static uint8_t elf_validate_header(const uint8_t* elf, size_t size) {
    if (!elf) {
        log_error("elf data is NULL\n");
        return 0;
    }

    if (size < sizeof(Elf64_Ehdr)) {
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
        log_error("segment is both writable and executable");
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

static uint8_t elf_load_segments();

static uint8_t elf_load_segment(const uint8_t* elf, const elf64_phdr_t* ph, arch_addr_space_t* addr_space) {
    return 0;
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

static uint8_t* elf_read_file(fs_node_t* file, size_t* size) {
    if (!file || !size)
        return NULL;

    uint8_t* buffer = kmalloc(file->size);
    if (!buffer)
        return NULL;

    if (fs_read(file, 0, file->size, buffer) < (int32_t)file->size) {
        kfree(buffer);
        return NULL;
    }

    *size = file->size;
    
    return buffer;
}

uint8_t elf_load_from_file(fs_node_t* file, arch_addr_space_t* addr_space, elf_image_t* img);

void elf_print_info(const uint8_t* elf) {
    Elf64_Ehdr* header = (Elf64_Ehdr*)elf;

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

uint8_t elf_load(const uint8_t* elf, uint64_t size, process_t* process) {
    Elf64_Ehdr* header = (Elf64_Ehdr*)elf;
    uint8_t count = 0;
    uint64_t lowest_addr = 0xFFFFFFFFFFFFFFFF;
    uint64_t highest_addr = 0;

    for (uint64_t offset = header->e_phoff;
         offset < header->e_phoff + header->e_phentsize * header->e_phnum;
         offset += header->e_phentsize) {

        Elf64_Phdr* ph = (Elf64_Phdr*)((uint64_t)elf + offset);


        if (ph->p_type != PT_LOAD) {
            continue;
        }

        if (count >= MAX_SEGMENTS) {
            log_error("too many segments\n");
            return 0;
        }

        if (ph->p_offset > size || ph->p_filesz > size - ph->p_offset) {
            log_error("segment exceeds ELF file size\n");
            return 0;
        }

        if (ph->p_memsz < ph->p_filesz) {
            log_error("segment memsz smaller than filesz\n");
            return 0;
        }

        uint64_t seg_start = ph->p_vaddr;
        uint64_t seg_end = ph->p_vaddr + ph->p_memsz;

        if (seg_end > highest_addr) {
            highest_addr = seg_end;
        }

        if (seg_start < lowest_addr) {
            lowest_addr = ph->p_vaddr;
        }

        uint64_t page_start = seg_start & ~(PAGE_SIZE - 1);
        uint64_t page_end = (seg_end + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);

        for (uint64_t vaddr = page_start; vaddr < page_end; vaddr += PAGE_SIZE) {
            uint64_t frame = pmm_alloc_frame();
            if (!frame) {
                log_error("couldn't allocate frame\n"); 
                return 0;
            }

            if (!arch_page_map(process->addr_space, vaddr, frame, ARCH_PAGE_WRITE | ARCH_PAGE_USER | ARCH_PAGE_EXECUTE | ARCH_PAGE_READ)) {
                log_error("couldn't map page\n");
                pmm_free_frame(frame);
                return 0;
            }

            uint8_t* page = (uint8_t*)arch_phys_temp_map(frame);
            if (!page) {
                log_error("couldn't temp map the page\n");
                pmm_free_frame(frame);
                return 0;
            }

            memset(page, 0, PAGE_SIZE);

            uint64_t copy_start = vaddr;
            if (copy_start < ph->p_vaddr) {
                copy_start = ph->p_vaddr;
            }

            uint64_t copy_end = vaddr + PAGE_SIZE;
            if (copy_end > ph->p_vaddr + ph->p_filesz) {
                copy_end = ph->p_vaddr + ph->p_filesz;
            }

            if (copy_start < copy_end) {
                uint64_t dst_off = copy_start - vaddr;
                uint64_t src_off = ph->p_offset + (copy_start - ph->p_vaddr);
                uint64_t nbytes = copy_end - copy_start;

                memcpy(page + dst_off, elf + src_off, nbytes);
            }

            arch_phys_temp_unmap(page);
        }

        process->mem_ranges[count++] = (mem_range_t){ .start = page_start, .end = page_end };
    }

    process->num_ranges = count;
    process->image_end = align_up(highest_addr, PAGE_SIZE);
    process->image_base = lowest_addr;
    return 1;
}

uint32_t process_exec_from_elf(process_t* process, fs_node_t* elf, cmd_args_t* args) {
    if (!process || !elf) return 0;
    
    uint64_t size = 0;
    uint8_t* buffer = elf_from_file(elf, &size);
    
    if (!buffer)
        return 0;
    
    if (!elf_validate(buffer, size)) {
        kfree(buffer);
        return 0;
    }
    
    arch_address_space_t* old_addr_space = process->addr_space;
    arch_address_space_t* new_addr_space = arch_address_space_create();
    process->addr_space = new_addr_space;
    
    if (!process->addr_space) {
        kfree(buffer);
        process->addr_space = old_addr_space;
        arch_address_space_destroy(new_addr_space);
        return 0;
    }
    
    arch_address_space_activate(process->addr_space);

    if (!elf_load(buffer, size, process)) {
        process->addr_space = old_addr_space;
        kfree(buffer);
        arch_address_space_activate(process->addr_space);
        arch_address_space_destroy(new_addr_space);
        return 0;
    }

    Elf64_Ehdr* header = (Elf64_Ehdr*)buffer;
    process->entry = header->e_entry;
    
    if (!process_init_stack(process)) {
        process->addr_space = old_addr_space;
        kfree(buffer);
        arch_address_space_activate(process->addr_space);
        arch_address_space_destroy(new_addr_space);
        return 0;
    }
    
    uint64_t user_sp = process_add_argv_to_stack(process, args);
        
    if (!process_init_heap(process)) {
        process->addr_space = old_addr_space;
        kfree(buffer);
        arch_address_space_activate(old_addr_space);
        arch_address_space_destroy(new_addr_space);
        return 0;
    }
    
    strcpy(process->name, elf->name);
    
    arch_trapframe_reset(process->trapframe, user_sp, process->entry); 
    
    kfree(buffer);
    return 1;
}

process_t* process_create_from_elf(fs_node_t* elf) {
    uint64_t size;
    process_t* process = kzmalloc(sizeof(process_t));

    process_init_file_descriptors(process);
    process->cwd = fs_node_clone(fs_root);
    
    uint8_t* buf = elf_from_file(elf, &size);
    
    if (!elf_validate(buf, size)) {
        kfree(buf);
        process_destroy(process); 
        return NULL;
    }

    Elf64_Ehdr* header = (Elf64_Ehdr*)buf;
    uint64_t entry = header->e_entry;
    process->entry = header->e_entry;
    process->addr_space = arch_address_space_create();
    if (!process->addr_space) {
        log_error("failed to init the address space\n"); 
        kfree(buf);
        process_destroy(process);
        return NULL;
    }

    if (!elf_load(buf, size, process)) {
        log_error("failed to load the elf\n"); 
        kfree(buf);
        process_destroy(process);
        return NULL; 
    }

    if (!process_init_stack(process)) {
        log_error("failed to initialize the stack of the process\n");
        kfree(buf);
        process_destroy(process);
        return NULL;
    }

    char* init_argv[] = {
        elf->name,
        NULL
    };
    
    cmd_args_t args = {
        .argc = 0,
        .argv = {
            init_argv[0],
            NULL
        }
    };
    
    uint64_t user_sp = process_add_argv_to_stack(process, &args);

    if (!process_init_heap(process)) {
        log_error("failed to initialize the heap of the process\n");
        kfree(buf);
        process_destroy(process);
        return NULL;
    }
    
    process->kernel_stack_bottom = (uintptr_t)kmalloc(arch_kstack_size);
    process->kernel_stack_top = process->kernel_stack_bottom + arch_kstack_size;
    memset((void*)process->kernel_stack_bottom, 0, arch_kstack_size);
    
    process->trapframe = arch_trapframe_init(user_sp, process->entry);
    if (!process->trapframe) {
        kfree(buf);
        process_destroy(process);
        return NULL;
    }

    process->context = arch_context_init(process->kernel_stack_top, process_first_entry);
    
    process->pid = num_processes++;
    process->ticks_left = DEFAULT_MAX_TICKS;
    process->state = PROC_READY;
    
    process->wait.type = WAIT_NONE;

    process->exit_status = 0;
    
    process->vmas = NULL;
    
    process->pending_signals = 0;

    process_table[process->pid] = process;
    
    strcpy(process->name, elf->name);

    kfree(buf);
    
    return process;
}

uint8_t elf_execute(fs_node_t* elf) {
    process_t* process = process_create_from_elf(elf);

    if (!process) {
        return 0;
    }
    
    enqueue(&current_processes, &process);
    
    return 1;
}

