# MyOS Architecture

This document records the initial architecture decisions for MyOS. Decisions may
evolve only when technical evidence justifies the change; changes must be recorded
in `docs/DECISIONS/`.

## 1. Target platform

- **CPU architecture:** x86_64 (primary and only supported target for now).
- **Firmware:** UEFI.
- **Bootloader:** Limine (UEFI boot path).
- **Execution environment:** QEMU (`qemu-system-x86_64`) for development; real x86_64 hardware later.
- **Kernel style:** Modular monolithic kernel (single address space/supervisor binary with well-defined internal subsystem interfaces).

Rationale: matches the project mandate, has mature emulator/tooling support, and
keeps early kernel development inspectable.

## 2. Languages and toolchain

- **Kernel languages:** C11 and x86_64 assembly.
- **Assembly syntax:** GNU assembler (GAS) via `.S` files assembled by `gcc`/`as`.
  - Rationale: `nasm` is not installed in the current environment; GAS is installed,
    capable, and commonly used for kernels. This is a tooling choice, not an ABI change.
- **User-space languages (planned):** C first; Rust for selected components when justified.
- **Compiler:** `gcc` (system, x86_64-linux-gnu) in freestanding mode.
  - No `x86_64-elf-gcc` cross-compiler is available in this environment.
  - The native compiler is acceptable because we target the same architecture and
    compile/link freestanding with defensive flags (no hosted libc, no PIE, no red zone,
    no SSE/MMX, kernel code model).
  - Risk: host compiler defaults can leak in; mitigated by explicit flags and ELF verification.
- **Linker:** GNU `ld`.
- **Build system:** GNU Make.
- **Emulator:** QEMU.
- **Debugger:** GDB (when available).

### Freestanding kernel compiler flags (baseline)

```
-std=c11
-ffreestanding
-fno-stack-protector
-fno-pic -fno-pie
-mno-red-zone
-mno-mmx -mno-sse -mno-sse2
-mcmodel=kernel
-m64
-Wall -Wextra -Wpedantic
-Wshadow -Wconversion
-Wstrict-prototypes -Wmissing-prototypes
-Werror=implicit-function-declaration
```

### Linker flags (baseline)

```
-nostdlib -static -no-pie
-z max-page-size=0x1000
-T linker.ld
```

## 3. Boot and image format

- **Boot protocol:** Limine boot protocol (v8+ request/response model).
- **Kernel binary:** ELF64 (`ET_EXEC`/`ET_DYN` as produced by linker script; loaded by Limine).
- **Kernel virtual base:** higher-half, `0xFFFFFFFF80000000` (standard Limine higher-half kernel).
- **Boot artifact:** raw GPT disk image containing a FAT32 EFI System Partition (ESP).
  - ESP contains: `EFI/BOOT/BOOTX64.EFI` (Limine UEFI loader), `limine.conf`, `kernel.elf`.
  - Rationale: pure-Python image builder works without `mtools`, `xorriso`, or root privileges.
- **ISO image:** deferred until `xorriso` is available (not required for UEFI disk boot in QEMU).

### Limine request model

The kernel places Limine requests in dedicated ELF sections:
- `.limine_requests_start` / `.limine_requests_end` markers
- `.limine_requests` for request/response structures

Requests used initially:
- Base revision
- Framebuffer request
- Memory map request
- HHDM (higher-half direct map) request
- Kernel address request
- Bootloader info request (optional)

## 4. Kernel memory model

- **Higher-half kernel:** kernel code/data mapped at `0xFFFFFFFF80000000 + physical_offset` as loaded by Limine.
- **HHDM:** all physical memory mapped linearly at the Limine-provided HHDM offset for early kernel access.
- **Physical memory manager:** bitmap allocator first (simple, auditable), buddy allocator later if justified.
- **Virtual memory:** 4-level x86_64 paging; kernel and user address spaces separated.
- **Heap:** kernel heap allocator on top of PMM + VMM (slab/simple allocator; design TBD in Phase 3).

## 5. Interrupt and CPU model

- **GDT:** kernel code/data segments, TSS, user segments (when user mode arrives).
- **IDT:** 256 entries; CPU exception handlers + IRQ handlers.
- **Interrupt controllers:** PIC disabled after APIC initialization; Local APIC + I/O APIC for interrupts.
- **Timer:** HPET or LAPIC timer for scheduler ticks (PIT as fallback/early reference).
- **SMP:** deferred until single-core interrupts/scheduling are reliable.

## 6. Process model

- Kernel threads and user processes.
- Preemptive scheduler (round-robin baseline, priority scheduling later).
- Per-process address spaces.
- System calls via `syscall`/`sysret` (x86_64).
- POSIX-inspired process API where practical.

## 7. Filesystem model

- **VFS** as the common interface.
- **initramfs** at boot.
- **FAT32** for first persistent storage/ESP interoperability.
- **ext2** as the first native Unix-style persistent filesystem.
- Virtual filesystems: `/proc`, `/dev`, `/sys` (planned).

## 8. User-space ABI

- ELF64 executables.
- MyOS syscall ABI (documented; Linux-compatible where convenient but not promised).
- Small custom C library (`libc`) for MyOS user programs.
- POSIX-inspired utilities/behavior where practical.

## 9. Security model (initial)

- Hardware-enforced kernel/user separation (ring 0/ring 3, paging NX/protection).
- No kernel execution of untrusted user input.
- All user pointers validated at syscall boundaries.
- Passwords never stored in plaintext (hashing when auth exists).
- Signed package/update verification required before install (when packages exist).
- Threat model documented in `SECURITY.md`.

## 10. Driver model

- Explicit device discovery (PCI/ACPI enumeration).
- Driver registration by device class/bus.
- Consistent block/char/network device interfaces.
- Unsupported hardware fails gracefully with clear diagnostics.

## 11. Testing model

- **Host-side unit tests:** pure logic compiled and run on the host with `gcc`.
- **Build verification:** compile/link succeeds; ELF structure checked with `readelf`/`nm`/`objdump`/`size`.
- **QEMU smoke tests:** scripted boot and diagnostic capture (when QEMU+OVMF available).
- **Integration tests:** run inside MyOS in QEMU (later phases).
- **Regression tests:** added for every bug fix where practical.

## 12. Directory layout

```
boot/        Bootloader config and assets
kernel/      Kernel source
  arch/x86_64/   Architecture-specific code
  include/       Kernel headers
  cpu/           CPU/interrupt/scheduling core (as implemented)
  memory/        PMM/VMM/heap (as implemented)
  drivers/       Drivers (as implemented)
  fs/            VFS/filesystems (as implemented)
  syscall/       Syscall interface (as implemented)
userspace/   User programs (as implemented)
tests/       Tests
  host/          Host-side unit tests
  kernel/        Kernel-side tests (later)
  integration/   QEMU/integration tests (later)
tools/       Build/dev tooling
docs/        Documentation and decision records
```

## 13. Known architectural risks

- Native GCC (not a cross-compiler) may introduce host-default assumptions; mitigated by flags and binary checks.
- GAS syntax instead of NASM is fine but means examples from NASM-oriented OS tutorials must be translated.
- No QEMU in the current environment means boot behavior is not yet runtime-verified.
- Limine binary boot files must be obtained from the official Limine release (GitHub) to build a boot image.
