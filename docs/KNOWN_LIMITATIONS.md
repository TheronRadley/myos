# Known Limitations

This document records important limitations honestly. It is updated as the project evolves.

## Environment / verification limitations (current)

- **No QEMU/OVMF in this sandbox.** `qemu-system-x86_64` and OVMF are not installed and cannot be installed via apt (Debian mirrors not in allowed hosts). Runtime QEMU tests cannot be executed inside this sandbox.
- **No GDB.** Interactive debugging is not available in this sandbox.
- **Phase 1/2 boot verification evidence is external:** Phase 1 and Phase 2 were verified from user-run QEMU/OVMF serial logs on WSL2/Windows 11 (recorded in `docs/DEVELOPMENT_LOG.md`). That evidence is not reproducible inside this sandbox.

## Kernel limitations (current)

- Kernel reaches Phase 3 baseline (Phase 2 CPU/interrupts + PMM/VMM/heap/self-tests). Phase 1/2 are QEMU-verified (user-provided serial logs); Phase 3 is **not yet QEMU-verified in this sandbox**.
- PMM is a bitmap allocator capped at 4 GiB managed physical range; it uses only Limine USABLE entries and leaves bootloader-reclaimable memory reserved.
- VMM builds its own PML4 and maps the kernel image + HHDM for the first 4 GiB (2 MiB pages). It is a minimal baseline (no W^X enforcement, no guard pages, no user address-space management, no demand paging).
- Heap is a simple first-fit/coalescing kmalloc/kfree backed by PMM+VMM; no per-CPU allocator, no slab allocator, no OOM recovery policy beyond NULL/log.
- No scheduler/processes.
- No syscall interface.
- No user mode.
- No filesystem.
- No block/network/USB drivers.
- LAPIC MMIO register programming and IOAPIC MMIO routing are deferred (MSR detection/address recording only). PIT+PIC is the active timer/IRQ path.
- APIC timer/HPET not implemented.
- No SMP.
- Interrupt frame supports ring-0 entries only; user-mode frame extension needed before ring 3.
- No robust recovery from fatal exceptions (fatal exceptions halt).

## Boot/image limitations

- Image builder supports FAT32 8.3 names and minimal LFN entries (sufficient for `limine.conf`); not a full VFAT implementation.
- Image builder creates a fixed-size 64 MiB image by default.
- No ISO image generation (xorriso not available).
- Limine is pinned to v8.x-binary (fetchable via GitHub clone in this environment).

## Toolchain limitations

- Native `gcc` is used in freestanding mode (not a dedicated `x86_64-elf` cross-compiler). Mitigated by explicit flags and ELF verification.
- GAS/AT&T assembly syntax is used instead of NASM.

## Security limitations

- No security boundary is enforced yet (no user mode, no process isolation).
- See `SECURITY.md` for the intended model.
