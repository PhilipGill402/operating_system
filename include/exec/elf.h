#ifndef INCLUDE_EXEC_ELF_H_
#define INCLUDE_EXEC_ELF_H_

#include <stdint.h>
#include <arch/memory/paging.h>
#include "fs/fs_types.h"
#include "exec/elf_types.h"

uint8_t elf_load_from_file(fs_node_t* file, arch_address_space_t* addr_space, elf_image_t* img);
void elf_print_info();

#endif // !INCLUDE_EXEC_ELF_H_
