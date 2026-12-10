# Decision 0001 — Initial Architecture and Toolchain

Date: 2026-12-10
Status: Accepted
Phase: 0

## Context

MyOS is a greenfield terminal-first operating-system project. The mandate
specifies x86_64, UEFI, Limine, modular monolithic kernel, C/assembly primary,
Rust optional, Make/CMake, QEMU/GDB. The development environment is a Linux
x86_64 sandbox with gcc/ld/as/make/python3 but without nasm, xorriso, mtools,
qemu-system-x86_64, OVMF, gdb, or a dedicated x86_64-elf cross-compiler.

## Decisions

### D1: Native GCC in freestanding mode (no cross-compiler)
- Use system `x86_64-linux-gnu-gcc` with explicit freestanding flags.
- Rationale: same target architecture; cross-compiler not installed and cannot be
  built/fetched easily within constraints; freestanding flags prevent hosted-libc
  linkage.
- Risk: host compiler defaults may leak.
- Mitigations: `-ffreestanding -nostdlib -fno-pie -fno-pic -mno-red-zone
  -mcmodel=kernel -mno-mmx -mno-sse -mno-sse2`, link with `-nostdlib -static
  -no-pie`, verify ELF with `readelf`/`nm`.

### D2: GAS assembly instead of NASM
- Use GNU assembler (`.S` files compiled via `gcc`).
- Rationale: `as` is installed; NASM is not; GAS is fully capable for kernel work.
- Consequence: assembly uses AT&T/GAS syntax conventions (project will be consistent).

### D3: Pure-Python GPT+FAT32 image builder
- `tools/build/make_image.py` creates a bootable UEFI disk image.
- Rationale: no `xorriso`, no `mtools`, no `mkfs.fat`, no root/loop-mount needed.
- Consequence: image format is raw GPT disk image (good for QEMU `-drive format=raw`);
  ISO can be added later.

### D4: Limine v8 binary protocol
- Use Limine boot protocol request/response structures in dedicated sections.
- Rationale: mandated; modern and well-documented; supports UEFI and higher-half kernels.

### D5: Higher-half kernel
- Link/load kernel at `0xFFFFFFFF80000000` (mcmodel=kernel).
- Rationale: standard Limine higher-half convention; clean separation of
  physical/virtual addressing.

### D6: Host-side unit tests for pure logic
- Compile selected kernel logic as host tests under `tests/host/`.
- Rationale: runtime QEMU boot is currently blocked; host tests provide real,
  executable verification for pure functions/data structures.

## Consequences

- The project can be built and partially verified in this constrained environment.
- Boot runtime verification is deferred until QEMU+OVMF are available.
- Future sessions must not claim boot verification without actual QEMU evidence.
