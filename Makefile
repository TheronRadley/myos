
# MyOS Makefile
#
# Builds a freestanding x86_64 kernel ELF and (optionally) a bootable UEFI disk image.
# See BUILDING.md for full instructions.

# -----------------------------
# Configuration
# -----------------------------
ARCH            ?= x86_64
CC              := gcc
LD              := ld
PYTHON          := python3

BUILD_DIR       := build
OBJ_DIR         := $(BUILD_DIR)/obj
DIST_DIR        := dist
TEST_BUILD_DIR  := $(BUILD_DIR)/tests/host

KERNEL_ELF      := $(BUILD_DIR)/kernel.elf
KERNEL_MAP      := $(BUILD_DIR)/kernel.map
IMAGE           := $(DIST_DIR)/myos.img
BLK_IMAGE       ?= $(BUILD_DIR)/test-blk.img

LIMINE_DIR      ?= tools/limine
LIMINE_BRANCH   := v8.x-binary
LIMINE_REPO     := https://github.com/Limine-Bootloader/Limine.git

OVMF_DIR        ?= tools/ovmf
OVMF            ?= $(OVMF_DIR)/ovmf-code-$(ARCH).fd

QEMU            ?= qemu-system-x86_64
QEMU_MEM        ?= 256M

# -----------------------------
# Compiler flags (kernel)
# -----------------------------
CFLAGS := \
	-std=c11 \
	-ffreestanding \
	-fno-stack-protector \
	-fno-pic -fno-pie \
	-mno-red-zone \
	-mno-mmx -mno-sse -mno-sse2 \
	-mcmodel=kernel \
	-m64 \
	-Wall -Wextra -Wpedantic \
	-Wshadow -Wconversion \
	-Wstrict-prototypes -Wmissing-prototypes \
	-Werror=implicit-function-declaration \
	-fno-builtin \
	-Ikernel/include

ASFLAGS := $(CFLAGS)

LDFLAGS := \
	-nostdlib \
	-static \
	-no-pie \
	-z max-page-size=0x1000 \
	-z noexecstack

# -----------------------------
# Kernel sources
# -----------------------------
KERNEL_ASM_SRCS := \
	kernel/arch/x86_64/entry.S \
	kernel/arch/x86_64/gdt_load.S \
	kernel/arch/x86_64/isr_stubs.S \
	kernel/arch/x86_64/context_switch.S

KERNEL_C_SRCS := \
	kernel/arch/x86_64/boot.c \
	kernel/arch/x86_64/serial.c \
	kernel/arch/x86_64/console.c \
	kernel/arch/x86_64/vga_text.c \
	kernel/arch/x86_64/gdt.c \
	kernel/arch/x86_64/idt.c \
	kernel/arch/x86_64/isr.c \
	kernel/arch/x86_64/pic.c \
	kernel/arch/x86_64/pit.c \
	kernel/arch/x86_64/cpu.c \
	kernel/arch/x86_64/apic.c \
	kernel/arch/x86_64/ioapic.c \
	kernel/arch/x86_64/percpu.c \
	kernel/arch/x86_64/vmm.c \
	kernel/arch/x86_64/keyboard.c \
	kernel/arch/x86_64/rtc.c \
	kernel/arch/x86_64/pci.c \
	kernel/arch/x86_64/acpi.c \
	kernel/arch/x86_64/virtio_blk.c \
	kernel/mm/pmm.c \
	kernel/mm/heap.c \
	kernel/core/device.c \
	kernel/core/block.c \
	kernel/core/sched.c \
	kernel/core/process.c \
	kernel/core/syscall.c \
	kernel/core/vfs.c \
	kernel/core/fat32.c \
	kernel/core/elf.c \
	kernel/lib/string.c \
	kernel/lib/printf.c

KERNEL_OBJS := \
	$(patsubst %.S,$(OBJ_DIR)/%.o,$(KERNEL_ASM_SRCS)) \
	$(patsubst %.c,$(OBJ_DIR)/%.o,$(KERNEL_C_SRCS))

KERNEL_DEPS := $(KERNEL_OBJS:.o=.d)

# -----------------------------
# Host test sources
# -----------------------------
HOST_TEST_SRCS := \
	tests/host/test_harness.c \
	tests/host/test_string.c \
	tests/host/test_console.c \
	tests/host/test_printf.c \
	tests/host/test_pmm.c \
	tests/host/test_vga_text.c \
	tests/host/test_device.c \
	tests/host/test_madt.c \
	tests/host/test_acpi_tables.c \
	tests/host/test_block.c \
	tests/host/test_vfs.c \
	tests/host/test_fat32.c \
	tests/host/test_elf.c

HOST_TEST_BINS := $(patsubst tests/host/%.c,$(TEST_BUILD_DIR)/%,$(HOST_TEST_SRCS))

HOST_CFLAGS := \
	-std=c11 -O2 -g \
	-Wall -Wextra -Wpedantic \
	-Wshadow -Wconversion \
	-Wstrict-prototypes -Wmissing-prototypes \
	-Werror=implicit-function-declaration \
	-DHOST_TEST \
	-Ikernel/include \
	-Itests/host

# -----------------------------
# Default target
# -----------------------------
.PHONY: all
all: $(KERNEL_ELF)

# -----------------------------
# Kernel build
# -----------------------------
$(KERNEL_ELF): $(KERNEL_OBJS) linker.ld
	@mkdir -p $(BUILD_DIR)
	$(LD) $(LDFLAGS) -T linker.ld -Map=$(KERNEL_MAP) -o $@ $(KERNEL_OBJS)
	@echo "Built $@"

$(OBJ_DIR)/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -MMD -MP -c $< -o $@

$(OBJ_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

-include $(KERNEL_DEPS)

# -----------------------------
# Host-side tests
# -----------------------------
.PHONY: test
test: $(HOST_TEST_BINS)
	@set -e; \
	failed=0; \
	for t in $(HOST_TEST_BINS); do \
		echo "==> $$t"; \
		if ! $$t; then failed=1; fi; \
	done; \
	echo "==> python3 tests/host/test_image_builder.py"; \
	if ! $(PYTHON) tests/host/test_image_builder.py; then failed=1; fi; \
	if [ $$failed -ne 0 ]; then \
		echo "TESTS FAILED"; exit 1; \
	fi; \
	echo "ALL HOST TESTS PASSED"

$(TEST_BUILD_DIR)/test_harness: tests/host/test_harness.c
	@mkdir -p $(dir $@)
	$(CC) $(HOST_CFLAGS) -o $@ $^

$(TEST_BUILD_DIR)/test_string: tests/host/test_string.c kernel/lib/string.c
	@mkdir -p $(dir $@)
	$(CC) $(HOST_CFLAGS) -o $@ $^

$(TEST_BUILD_DIR)/test_console: tests/host/test_console.c kernel/arch/x86_64/console.c kernel/arch/x86_64/vga_text.c kernel/lib/string.c
	@mkdir -p $(dir $@)
	$(CC) $(HOST_CFLAGS) -o $@ $^

$(TEST_BUILD_DIR)/test_printf: tests/host/test_printf.c kernel/lib/printf.c kernel/lib/string.c
	@mkdir -p $(dir $@)
	$(CC) $(HOST_CFLAGS) -o $@ $^

$(TEST_BUILD_DIR)/test_pmm: tests/host/test_pmm.c kernel/mm/pmm.c
	@mkdir -p $(dir $@)
	$(CC) $(HOST_CFLAGS) -o $@ $^

$(TEST_BUILD_DIR)/test_vga_text: tests/host/test_vga_text.c kernel/arch/x86_64/vga_text.c
	@mkdir -p $(dir $@)
	$(CC) $(HOST_CFLAGS) -o $@ $^

$(TEST_BUILD_DIR)/test_device: tests/host/test_device.c kernel/core/device.c kernel/lib/string.c kernel/lib/printf.c
	@mkdir -p $(dir $@)
	$(CC) $(HOST_CFLAGS) -o $@ $^

$(TEST_BUILD_DIR)/test_madt: tests/host/test_madt.c kernel/arch/x86_64/acpi.c kernel/lib/string.c kernel/lib/printf.c
	@mkdir -p $(dir $@)
	$(CC) $(HOST_CFLAGS) -o $@ $^

$(TEST_BUILD_DIR)/test_acpi_tables: tests/host/test_acpi_tables.c kernel/arch/x86_64/acpi.c kernel/lib/string.c kernel/lib/printf.c
	@mkdir -p $(dir $@)
	$(CC) $(HOST_CFLAGS) -o $@ $^

$(TEST_BUILD_DIR)/test_block: tests/host/test_block.c kernel/core/block.c kernel/lib/string.c kernel/lib/printf.c
	@mkdir -p $(dir $@)
	$(CC) $(HOST_CFLAGS) -o $@ $^

$(TEST_BUILD_DIR)/test_vfs: tests/host/test_vfs.c kernel/core/vfs.c kernel/lib/string.c
	@mkdir -p $(dir $@)
	$(CC) $(HOST_CFLAGS) -o $@ $^

$(TEST_BUILD_DIR)/test_fat32: tests/host/test_fat32.c kernel/core/fat32.c kernel/core/block.c kernel/lib/string.c
	@mkdir -p $(dir $@)
	$(CC) $(HOST_CFLAGS) -o $@ $^

$(TEST_BUILD_DIR)/test_elf: tests/host/test_elf.c kernel/core/elf.c kernel/lib/string.c
	@mkdir -p $(dir $@)
	$(CC) $(HOST_CFLAGS) -o $@ $^

# -----------------------------
# Build/ELF verification
# -----------------------------
.PHONY: verify
verify: $(KERNEL_ELF)
	@echo "==> ELF header"
	readelf -h $(KERNEL_ELF) | grep -E 'Class:|Data:|Type:|Machine:|Entry point address:'
	@echo "==> Entry symbol"
	nm $(KERNEL_ELF) | grep ' _start$$'
	@echo "==> Kernel symbols (selected)"
	nm $(KERNEL_ELF) | grep -E ' kmain$$| g_boot_info$$| limine_requests_start_marker$$| limine_requests_end_marker$$'
	@echo "==> Program headers"
	readelf -l $(KERNEL_ELF) | grep -E 'LOAD|RW|R E|R  '
	@echo "==> Section sizes"
	size $(KERNEL_ELF)
	@echo "VERIFY OK"

# -----------------------------
# Limine boot files
# -----------------------------
.PHONY: limine
limine:
	@if [ -d "$(LIMINE_DIR)/.git" ]; then \
		echo "Limine already present at $(LIMINE_DIR)"; \
	else \
		echo "Cloning Limine ($(LIMINE_BRANCH))..."; \
		git clone --depth 1 --branch $(LIMINE_BRANCH) $(LIMINE_REPO) $(LIMINE_DIR); \
	fi
	@if [ ! -f "$(LIMINE_DIR)/limine" ]; then \
		echo "Building limine host tool..."; \
		$(MAKE) -C $(LIMINE_DIR) CC="$(CC)" CFLAGS="-O2 -pipe" limine; \
	else \
		echo "limine host tool already built"; \
	fi
	@echo "Limine ready: $(LIMINE_DIR)"

# -----------------------------
# OVMF (UEFI firmware for QEMU)
# -----------------------------
.PHONY: ovmf
ovmf:
	@mkdir -p $(OVMF_DIR)
	@if [ -f "$(OVMF)" ]; then \
		echo "OVMF already present: $(OVMF)"; \
		exit 0; \
	fi
	@echo "Attempting to fetch OVMF prebuilt firmware..."
	@if [ ! -d "$(OVMF_DIR)/edk2-ovmf-repo/.git" ]; then \
		git clone --depth 1 https://github.com/rust-osdev/ovmf-prebuilt.git $(OVMF_DIR)/edk2-ovmf-repo || true; \
	fi
	@# Try to locate an x86_64 OVMF fd in known locations
	@FOUND=""; \
	for p in \
		"$(OVMF)" \
		"$(OVMF_DIR)/edk2-ovmf-repo/ovmf-prebuilt/x64/OVMF.fd" \
		"$(OVMF_DIR)/edk2-ovmf-repo/ovmf-prebuilt/x64/OVMF_CODE.fd" \
		"/usr/share/OVMF/OVMF_CODE.fd" \
		"/usr/share/ovmf/OVMF.fd"; do \
		if [ -f "$$p" ]; then FOUND="$$p"; break; fi; \
	done; \
	if [ -n "$$FOUND" ]; then \
		echo "Found OVMF: $$FOUND"; \
		if [ "$$FOUND" != "$(OVMF)" ]; then cp "$$FOUND" "$(OVMF)"; fi; \
	else \
		echo "ERROR: Could not obtain OVMF automatically."; \
		echo "Provide an OVMF firmware file and set OVMF=/path/to/OVMF.fd"; \
		echo "See BUILDING.md for details."; \
		exit 1; \
	fi

# -----------------------------
# Bootable disk image
# -----------------------------
.PHONY: image
image: $(KERNEL_ELF)
	@if [ ! -f "$(LIMINE_DIR)/BOOTX64.EFI" ]; then \
		echo "ERROR: Limine boot files not found in $(LIMINE_DIR)."; \
		echo "Run: make limine"; \
		exit 1; \
	fi
	@mkdir -p $(DIST_DIR) $(BUILD_DIR)/iso-root/EFI/BOOT $(BUILD_DIR)/iso-root/boot/limine
	cp $(KERNEL_ELF) $(BUILD_DIR)/iso-root/boot/limine/kernel.elf
	cp boot/limine/limine.conf $(BUILD_DIR)/iso-root/boot/limine/limine.conf
	cp boot/limine/limine.conf $(BUILD_DIR)/iso-root/EFI/BOOT/limine.conf
	cp boot/limine/limine.conf $(BUILD_DIR)/iso-root/limine.conf
	cp $(LIMINE_DIR)/BOOTX64.EFI $(BUILD_DIR)/iso-root/EFI/BOOT/BOOTX64.EFI
	@# Include Limine BIOS stage when available (enables BIOS/VGA text boot)
	@if [ -f "$(LIMINE_DIR)/limine-bios.sys" ]; then \
		cp $(LIMINE_DIR)/limine-bios.sys $(BUILD_DIR)/iso-root/boot/limine/limine-bios.sys; \
		cp $(LIMINE_DIR)/limine-bios.sys $(BUILD_DIR)/iso-root/limine-bios.sys; \
		echo "Included limine-bios.sys (BIOS boot support)"; \
	fi
	$(PYTHON) tools/build/make_image.py \
		--root $(BUILD_DIR)/iso-root \
		--output $(IMAGE)
	@# Install Limine BIOS stages when host tool is available (safe for UEFI image too)
	@if [ -x "$(LIMINE_DIR)/limine" ] && [ -f "$(LIMINE_DIR)/limine-bios.sys" ]; then \
		"$(LIMINE_DIR)/limine" bios-install "$(IMAGE)"; \
		echo "Limine BIOS stages installed (image supports BIOS+UEFI boot)"; \
	else \
		echo "Note: limine bios-install not run (BIOS boot may be unavailable; UEFI boot unaffected)"; \
	fi
	@echo "Image created: $(IMAGE)"

# -----------------------------
# QEMU run targets
# -----------------------------
.PHONY: run
run: image
	@if ! command -v $(QEMU) >/dev/null 2>&1; then \
		echo "ERROR: $(QEMU) not found. Install QEMU or set QEMU=/path/to/qemu-system-x86_64"; \
		exit 1; \
	fi
	@if [ ! -f "$(OVMF)" ]; then \
		echo "ERROR: OVMF firmware not found at $(OVMF). Run: make ovmf (or set OVMF=...)"; \
		exit 1; \
	fi
	$(QEMU) \
		-machine q35 \
		-m $(QEMU_MEM) \
		-serial stdio \
		-drive if=pflash,format=raw,readonly=on,file=$(OVMF) \
		-drive format=raw,file=$(IMAGE)

.PHONY: run-headless
run-headless: image
	@if ! command -v $(QEMU) >/dev/null 2>&1; then \
		echo "ERROR: $(QEMU) not found."; exit 1; \
	fi
	@if [ ! -f "$(OVMF)" ]; then \
		echo "ERROR: OVMF firmware not found at $(OVMF)."; exit 1; \
	fi
	$(QEMU) \
		-machine q35 \
		-m $(QEMU_MEM) \
		-display none \
		-no-reboot \
		-serial stdio \
		-drive if=pflash,format=raw,readonly=on,file=$(OVMF) \
		-drive format=raw,file=$(IMAGE)

.PHONY: run-bios
run-bios: image
	@if ! command -v $(QEMU) >/dev/null 2>&1; then \
		echo "ERROR: $(QEMU) not found. Install QEMU or set QEMU=/path/to/qemu-system-x86_64"; \
		exit 1; \
	fi
	$(QEMU) \
		-machine q35 \
		-m $(QEMU_MEM) \
		-serial stdio \
		-drive format=raw,file=$(IMAGE)

.PHONY: run-bios-headless
run-bios-headless: image
	@if ! command -v $(QEMU) >/dev/null 2>&1; then \
		echo "ERROR: $(QEMU) not found."; exit 1; \
	fi
	$(QEMU) \
		-machine q35 \
		-m $(QEMU_MEM) \
		-display none \
		-no-reboot \
		-serial stdio \
		-drive format=raw,file=$(IMAGE)

.PHONY: blk-disk
blk-disk:
	@mkdir -p $(BUILD_DIR)
	@$(PYTHON) -c "import os; p='$(BLK_IMAGE)'; b=bytearray(1024*1024); b[510]=0x55; b[511]=0xAA; b[0:8]=b'MYOSBLK!'; open(p,'wb').write(b); print('Created', p, '('+str(len(b))+' bytes)')"

.PHONY: run-bios-blk
run-bios-blk: image blk-disk
	@if ! command -v $(QEMU) >/dev/null 2>&1; then \
		echo "ERROR: $(QEMU) not found."; exit 1; \
	fi
	$(QEMU) \
		-machine q35 \
		-m $(QEMU_MEM) \
		-serial stdio \
		-drive format=raw,file=$(IMAGE) \
		-drive if=none,id=vd0,format=raw,file=$(BLK_IMAGE) \
		-device virtio-blk-pci,drive=vd0,disable-modern=on

.PHONY: run-bios-blk-headless
run-bios-blk-headless: image blk-disk
	@if ! command -v $(QEMU) >/dev/null 2>&1; then \
		echo "ERROR: $(QEMU) not found."; exit 1; \
	fi
	$(QEMU) \
		-machine q35 \
		-m $(QEMU_MEM) \
		-display none \
		-no-reboot \
		-serial stdio \
		-drive format=raw,file=$(IMAGE) \
		-drive if=none,id=vd0,format=raw,file=$(BLK_IMAGE) \
		-device virtio-blk-pci,drive=vd0,disable-modern=on

.PHONY: qemu-smoke
qemu-smoke: image
	@$(PYTHON) tests/integration/qemu_smoke.py \
		--qemu $(QEMU) \
		--image $(IMAGE) \
		--ovmf $(OVMF) \
		--serial-log $(BUILD_DIR)/serial.log \
		--timeout 20

.PHONY: qemu-smoke-blk
qemu-smoke-blk: image blk-disk
	@$(PYTHON) tests/integration/qemu_smoke.py \
		--qemu $(QEMU) \
		--image $(IMAGE) \
		--ovmf $(OVMF) \
		--serial-log $(BUILD_DIR)/serial.log \
		--timeout 20 \
		--blk-image $(BLK_IMAGE) \
		--marker "MYOS: block ok"

# -----------------------------
# Toolchain status
# -----------------------------
.PHONY: toolchain
toolchain:
	@echo "Toolchain status:"
	@printf "  %-22s " "gcc";      if command -v $(CC) >/dev/null 2>&1; then $(CC) --version | head -1; else echo "MISSING"; fi
	@printf "  %-22s " "ld";       if command -v $(LD) >/dev/null 2>&1; then $(LD) --version | head -1; else echo "MISSING"; fi
	@printf "  %-22s " "as";       if command -v as >/dev/null 2>&1; then as --version | head -1; else echo "MISSING"; fi
	@printf "  %-22s " "make";     if command -v make >/dev/null 2>&1; then make --version | head -1; else echo "MISSING"; fi
	@printf "  %-22s " "python3";  if command -v $(PYTHON) >/dev/null 2>&1; then $(PYTHON) --version; else echo "MISSING"; fi
	@printf "  %-22s " "git";      if command -v git >/dev/null 2>&1; then git --version; else echo "MISSING"; fi
	@printf "  %-22s " "qemu";     if command -v $(QEMU) >/dev/null 2>&1; then $(QEMU) --version | head -1; else echo "MISSING (blocker B-001)"; fi
	@printf "  %-22s " "gdb";      if command -v gdb >/dev/null 2>&1; then gdb --version | head -1; else echo "MISSING (optional)"; fi
	@printf "  %-22s " "xorriso";  if command -v xorriso >/dev/null 2>&1; then xorriso --version | head -1; else echo "MISSING (not required; python image builder used)"; fi
	@printf "  %-22s " "nasm";     if command -v nasm >/dev/null 2>&1; then nasm -v; else echo "MISSING (not required; GAS used)"; fi
	@printf "  %-22s " "limine";   if [ -f "$(LIMINE_DIR)/BOOTX64.EFI" ]; then echo "present ($(LIMINE_DIR))"; else echo "MISSING (run: make limine)"; fi
	@printf "  %-22s " "ovmf";     if [ -f "$(OVMF)" ]; then echo "present ($(OVMF))"; else echo "MISSING (run: make ovmf or set OVMF=...)"; fi

# -----------------------------
# Clean
# -----------------------------
.PHONY: clean
clean:
	rm -rf $(BUILD_DIR) $(DIST_DIR)

.PHONY: distclean
distclean: clean
	rm -rf $(OVMF_DIR) tools/limine

.PHONY: help
help:
	@echo "MyOS build targets:"
	@echo "  make                 Build kernel ELF"
	@echo "  make test            Run host-side unit tests"
	@echo "  make verify          Build + verify ELF structure"
	@echo "  make image           Build bootable UEFI disk image (needs limine)"
	@echo "  make limine          Fetch Limine v8.x-binary boot files"
	@echo "  make ovmf            Fetch OVMF firmware for QEMU"
	@echo "  make run             Boot in QEMU (GUI/serial)"
	@echo "  make run-headless    Boot in QEMU (serial only)"
	@echo "  make run-bios        Boot in QEMU via BIOS/SeaBIOS (VGA text visible)"
	@echo "  make run-bios-blk    Boot BIOS + attach virtio-blk test disk"
	@echo "  make blk-disk        Create a small virtio-blk test disk image"
	@echo "  make qemu-smoke      Boot in QEMU and check boot marker"
	@echo "  make toolchain       Show tool/dependency status"
	@echo "  make clean           Remove build artifacts"
	@echo "  make distclean       Remove build artifacts and downloaded tools"
