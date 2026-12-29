.DEFAULT_GOAL := all

# =============================================================================
# Target architecture
# =============================================================================

ARCH ?= riscv64

ARCH_DIR := arch/$(ARCH)
ARCH_INC_DIR := $(ARCH_DIR)/include
ARCH_LINKER_SCRIPT := $(ARCH_DIR)/linker.ld
ARCH_CONFIG := $(ARCH_DIR)/config.mk

TARGET ?= $(ARCH)-elf

# =============================================================================
# Project directories
# =============================================================================

KERNEL_DIR := kernel
KERNEL_INC_DIR := include

BUILD_ROOT := build
BUILD_DIR := $(BUILD_ROOT)/$(ARCH)

ISO_DIR := isodir
SYSROOT := sysroot
USER_DIR := bin

# =============================================================================
# Shared UAPI headers
# =============================================================================

UAPI_DIR := $(KERNEL_INC_DIR)/uapi

UAPI_INC := $(abspath $(BUILD_DIR)/uapi/include)
UAPI_EXPORT_DIR := $(UAPI_INC)/uapi

SYSROOT_INC := $(SYSROOT)/usr/include
SYSROOT_LIB := $(SYSROOT)/usr/lib
SYSROOT_UAPI := $(SYSROOT_INC)/uapi

# =============================================================================
# Libraries
# =============================================================================

LIBC_DIR := libc
LIBK_DIR := libk
LIBGFX_DIR := libgfx

LIBK := $(BUILD_DIR)/libk.a
LIBC := $(LIBC_DIR)/build/libc.a
CRT0 := $(LIBC_DIR)/build/crt0.o
LIBGFX := $(LIBGFX_DIR)/build/libgfx.a

LIBC_INC := $(LIBC_DIR)/include
LIBK_INC := $(LIBK_DIR)/include

SYSROOT_LIBC := $(SYSROOT_LIB)/libc.a
SYSROOT_CRT0 := $(SYSROOT_LIB)/crt0.o
SYSROOT_STAMP := $(SYSROOT)/.libc-installed

# =============================================================================
# Output files
# =============================================================================

KERNEL_ELF := $(BUILD_DIR)/kernel.elf
KERNEL_BIN := $(BUILD_DIR)/kernel.bin
ISO := $(BUILD_DIR)/myos.iso
INITRD_IMG := $(BUILD_DIR)/initrd.img

# =============================================================================
# Architecture configuration
# =============================================================================

ifeq ($(wildcard $(ARCH_CONFIG)),)
$(error Unsupported architecture "$(ARCH)": missing $(ARCH_CONFIG))
endif

include $(ARCH_CONFIG)

# =============================================================================
# Toolchain
# =============================================================================

CC := $(TARGET)-gcc
AS := $(TARGET)-as
LD := $(TARGET)-gcc
OBJCOPY := $(TARGET)-objcopy

# =============================================================================
# Compiler and linker flags
# =============================================================================

COMMON_CPPFLAGS := \
	-I$(KERNEL_INC_DIR) \
	-I$(LIBK_INC)

ARCH_CPPFLAGS := \
	-I$(ARCH_INC_DIR)

CFLAGS := \
	-std=gnu99 \
	-ffreestanding \
	-O2 \
	-Wall \
	-Wextra \
	-g \
	-DARCH_$(ARCH)

DEPFLAGS := -MMD -MP

ASFLAGS :=

LDFLAGS := \
	-T $(ARCH_LINKER_SCRIPT) \
	-ffreestanding \
	-O2 \
	-nostdlib

LIBS := -lgcc

CFLAGS += $(ARCH_CFLAGS)
ASFLAGS += $(ARCH_ASFLAGS)
LDFLAGS += $(ARCH_LDFLAGS)
COMMON_CPPFLAGS += $(ARCH_CPPFLAGS_EXTRA)

QEMU_FLAGS :=

# =============================================================================
# Source discovery
# =============================================================================

KERNEL_C_SOURCES := \
	$(shell find $(KERNEL_DIR) -type f -name '*.c')

KERNEL_ASM_SOURCES := \
	$(shell find $(KERNEL_DIR) -type f -name '*.s')

KERNEL_CPP_ASM_SOURCES := \
	$(shell find $(KERNEL_DIR) -type f -name '*.S')

ARCH_C_SOURCES := \
	$(shell find $(ARCH_DIR) -type f -name '*.c')

ARCH_ASM_SOURCES := \
	$(shell find $(ARCH_DIR) -type f -name '*.s')

ARCH_CPP_ASM_SOURCES := \
	$(shell find $(ARCH_DIR) -type f -name '*.S')

# =============================================================================
# Object paths
# =============================================================================

KERNEL_C_OBJECTS := \
	$(patsubst %.c,$(BUILD_DIR)/%.o,$(KERNEL_C_SOURCES))

KERNEL_ASM_OBJECTS := \
	$(patsubst %.s,$(BUILD_DIR)/%.o,$(KERNEL_ASM_SOURCES))

KERNEL_CPP_ASM_OBJECTS := \
	$(patsubst %.S,$(BUILD_DIR)/%.o,$(KERNEL_CPP_ASM_SOURCES))

ARCH_C_OBJECTS := \
	$(patsubst %.c,$(BUILD_DIR)/%.o,$(ARCH_C_SOURCES))

ARCH_ASM_OBJECTS := \
	$(patsubst %.s,$(BUILD_DIR)/%.o,$(ARCH_ASM_SOURCES))

ARCH_CPP_ASM_OBJECTS := \
	$(patsubst %.S,$(BUILD_DIR)/%.o,$(ARCH_CPP_ASM_SOURCES))

OBJECTS := \
	$(ARCH_ASM_OBJECTS) \
	$(ARCH_CPP_ASM_OBJECTS) \
	$(ARCH_C_OBJECTS) \
	$(KERNEL_ASM_OBJECTS) \
	$(KERNEL_CPP_ASM_OBJECTS) \
	$(KERNEL_C_OBJECTS)

DEPENDENCIES := $(OBJECTS:.o=.d)

LIBC_HEADERS := \
	$(shell find $(LIBC_INC) -type f -name '*.h')

# =============================================================================
# Phony targets
# =============================================================================

.PHONY: \
	all \
	kernel \
	bin \
	debug \
	run \
	iso \
	img \
	clean \
	user \
	libc \
	libk \
	libgfx \
	uapi \
	headers_install \
	FORCE

all: kernel

kernel: $(KERNEL_ELF)

bin: $(KERNEL_BIN)

debug: COMMON_CPPFLAGS += -DMALLOC_DEBUG
debug: QEMU_FLAGS += -S -s
debug: run

FORCE:

# =============================================================================
# UAPI header export
# =============================================================================

# Export shared headers into an isolated development include directory.
# Preserve timestamps so unchanged headers don't trigger recompilation.

uapi:
	rm -rf $(UAPI_EXPORT_DIR)
	mkdir -p $(UAPI_EXPORT_DIR)
	cp -Rp $(UAPI_DIR)/. $(UAPI_EXPORT_DIR)/

# Install public kernel headers into the userspace sysroot.

headers_install: uapi
	rm -rf $(SYSROOT_UAPI)
	mkdir -p $(SYSROOT_UAPI)
	cp -Rp $(UAPI_EXPORT_DIR)/. $(SYSROOT_UAPI)/

# =============================================================================
# Kernel link
# =============================================================================

$(KERNEL_ELF): $(ARCH_LINKER_SCRIPT) $(OBJECTS) $(LIBK)
	@mkdir -p $(dir $@)
	$(LD) $(LDFLAGS) -o $@ $(OBJECTS) $(LIBK) $(LIBS)
	$(if $(POST_LINK_CHECK),$(POST_LINK_CHECK))

$(KERNEL_BIN): $(KERNEL_ELF)
	$(OBJCOPY) -O binary $< $@

# =============================================================================
# Generic kernel C compilation
# =============================================================================

$(BUILD_DIR)/kernel/%.o: kernel/%.c
	@mkdir -p $(dir $@)
	$(CC) \
		$(COMMON_CPPFLAGS) \
		$(CFLAGS) \
		$(DEPFLAGS) \
		-c $< \
		-o $@

# =============================================================================
# Architecture-specific C compilation
# =============================================================================

$(BUILD_DIR)/$(ARCH_DIR)/%.o: $(ARCH_DIR)/%.c
	@mkdir -p $(dir $@)
	$(CC) \
		$(COMMON_CPPFLAGS) \
		$(ARCH_CPPFLAGS) \
		$(CFLAGS) \
		$(DEPFLAGS) \
		-c $< \
		-o $@

# =============================================================================
# Generic kernel assembly compilation
# =============================================================================

$(BUILD_DIR)/kernel/%.o: kernel/%.s
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) $< -o $@

$(BUILD_DIR)/kernel/%.o: kernel/%.S
	@mkdir -p $(dir $@)
	$(CC) \
		$(COMMON_CPPFLAGS) \
		$(CFLAGS) \
		$(DEPFLAGS) \
		-c $< \
		-o $@

# =============================================================================
# Architecture-specific assembly compilation
# =============================================================================

$(BUILD_DIR)/$(ARCH_DIR)/%.o: $(ARCH_DIR)/%.s
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) $< -o $@

$(BUILD_DIR)/$(ARCH_DIR)/%.o: $(ARCH_DIR)/%.S
	@mkdir -p $(dir $@)
	$(CC) \
		$(COMMON_CPPFLAGS) \
		$(ARCH_CPPFLAGS) \
		$(CFLAGS) \
		$(DEPFLAGS) \
		-c $< \
		-o $@

# =============================================================================
# Kernel library
# =============================================================================

libk: $(LIBK)

$(LIBK): FORCE | uapi
	$(MAKE) -C $(LIBK_DIR) \
		ARCH=$(ARCH) \
		ARCH_CFLAGS="$(ARCH_CFLAGS)" \
		UAPI_INC="$(UAPI_INC)"
	@mkdir -p $(dir $@)
	@if ! cmp -s $(LIBK_DIR)/build/libk.a $@; then \
		cp -p $(LIBK_DIR)/build/libk.a $@; \
	fi

# =============================================================================
# C library and sysroot
# =============================================================================

libc: $(SYSROOT_STAMP)

$(SYSROOT_STAMP): FORCE $(LIBC_HEADERS) | headers_install
	$(MAKE) -C $(LIBC_DIR) \
		ARCH=$(ARCH) \
		UAPI_INC="$(UAPI_INC)"

	mkdir -p $(SYSROOT_INC)
	mkdir -p $(SYSROOT_LIB)

	cp -Rp $(LIBC_INC)/. $(SYSROOT_INC)/
	cp -p $(LIBC) $(SYSROOT_LIBC)
	cp -p $(CRT0) $(SYSROOT_CRT0)

	touch $@

# =============================================================================
# Graphics library
# =============================================================================

libgfx: $(LIBGFX)

$(LIBGFX):
	$(MAKE) -C $(LIBGFX_DIR) install ARCH=$(ARCH)

# =============================================================================
# User programs and initrd
# =============================================================================

user: libc
	$(MAKE) -C $(USER_DIR) ARCH=$(ARCH)

$(INITRD_IMG): user
	@mkdir -p $(dir $@)
	python3 initrd.py
	@if [ -f initrd.img ]; then mv initrd.img $@; fi

img: $(INITRD_IMG)

# =============================================================================
# ISO
# =============================================================================

ifeq ($(BOOT_MODE),grub-iso)

ISO_KERNEL_NAME ?= kernel.elf

$(ISO): $(KERNEL_ELF) libc user $(INITRD_IMG)
	rm -rf $(ISO_DIR)
	mkdir -p $(ISO_DIR)/boot/grub

	cp $(KERNEL_ELF) $(ISO_DIR)/boot/$(ISO_KERNEL_NAME)
	cp grub.cfg $(ISO_DIR)/boot/grub/
	cp $(INITRD_IMG) $(ISO_DIR)/boot/

	i686-elf-grub-mkrescue -o $(ISO) $(ISO_DIR)

iso: $(ISO)

else

iso:
	@echo "ISO boot is not supported for architecture $(ARCH)"
	@false

endif

# =============================================================================
# QEMU
# =============================================================================

run: $(RUN_DEPS)
	qemu-system-$(QEMU_ARCH) $(QEMU_ARGS) $(QEMU_FLAGS)

# =============================================================================
# Cleanup
# =============================================================================

clean:
	$(MAKE) -C $(LIBC_DIR) clean
	$(MAKE) -C $(LIBK_DIR) clean
	$(MAKE) -C $(LIBGFX_DIR) clean
	$(MAKE) -C $(USER_DIR) clean

	rm -rf $(BUILD_ROOT)
	rm -rf $(SYSROOT)

# =============================================================================
# Automatically generated header dependencies
# =============================================================================

-include $(DEPENDENCIES)
