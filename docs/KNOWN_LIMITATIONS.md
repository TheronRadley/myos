# Known Limitations

This document records important limitations honestly. It is updated as the project evolves.

## Environment / verification limitations (current)

- **No QEMU/OVMF in this sandbox.** `qemu-system-x86_64` and OVMF are not installed and cannot be installed via apt (Debian mirrors not in allowed hosts). Runtime QEMU tests cannot be executed inside this sandbox.
- **No GDB.** Interactive debugging is not available in this sandbox.
- **Phase 1/2/3/4-slice boot verification evidence is external:** Phase 1/2/3 were verified from user-run QEMU/OVMF serial logs on WSL2/Windows 11. The Phase 4 baseline slice (`MYOS: phase4 ok`) was verified from a user-run QEMU BIOS/SeaBIOS serial log on WSL2/Windows 11 (`make run-bios`); the user also confirmed VGA text output was visible in the QEMU window on that BIOS path. Evidence is recorded in `docs/DEVELOPMENT_LOG.md` but is not reproducible inside this sandbox.

## Kernel limitations (current)

- Kernel reaches Phase 4 baseline slice (Phase 2 CPU/interrupts + Phase 3 PMM/VMM/heap/self-tests + Phase 4 ACPI/PCI/RTC/keyboard/VGA-text diagnostics) plus MADT/APIC-routing/device-registry/keyboard-echo work. Phase 1/2/3 and the Phase 4 slices implemented so far are QEMU-verified by user-provided logs (OVMF smoke + BIOS/SeaBIOS interactive); this sandbox still cannot run QEMU itself.
- VGA text mode console writes to `0xB8000` (80x25) and is mirrored from kernel console output. It is visibly displayed in BIOS/VGA text boot (`make run-bios` / SeaBIOS). Under UEFI/GOP boot the framebuffer console is the displayed output; the VGA text buffer may not be visible there (serial remains authoritative).
- PMM is a bitmap allocator capped at 4 GiB managed physical range; it uses only Limine USABLE entries and leaves bootloader-reclaimable memory reserved.
- VMM builds its own PML4 and maps the kernel image + HHDM for the first 4 GiB (2 MiB pages). It is a minimal baseline (no W^X enforcement, no guard pages, no user address-space management, no demand paging).
- Heap is a simple first-fit/coalescing kmalloc/kfree backed by PMM+VMM; no per-CPU allocator, no slab allocator, no OOM recovery policy beyond NULL/log.
- No full process model. Phase 5 groundwork exists: minimal round-robin kernel-thread scheduler (preemptive tick hook + cooperative yield/sleep), bootstrap task + demo kernel threads (QEMU-verified 2026-12-11). Console output is guarded by a small spinlock/IRQ-save lock in `kprintf` to prevent garbled interleaving (code present; needs QEMU confirmation). Minimal process-model groundwork exists (`process.{h,c}` process table/IDs/kernel-process bootstrap) but is not wired into scheduler context switching or user-mode execution. No user-mode processes/threads, no process lifecycle syscalls, no ELF loader, no IPC/signals/resource accounting.
- No syscall interface.
- No user mode.
- No filesystem.
- Block-device support is minimal: a block interface and a virtio-blk legacy PCI driver exist (polling, single-sector requests, no IRQ, no modern virtio-pci, no partition/filesystem layer). QEMU-verified on 2026-12-11 (legacy virtio-blk, LBA0 read).
- No network/USB drivers.
- Phase 4 remains incomplete: USB/network architecture and broader ACPI use beyond MADT/HPET/MCFG/FADT are still pending (e.g. HPET timer programming, ACPI reset action, AML/power management). The device registry is minimal (static bookkeeping only, no driver bind/probe lifecycle).
- IOAPIC+LAPIC routing is implemented (MADT parse, ISO resolution, PIT/keyboard redirection, LAPIC EOI, PIC disable/fallback) and was QEMU-verified on 2026-12-11 (IRQ0->GSI2 override, keyboard IRQ1 routed, keys echoed). Legacy PIC remains the fallback when MADT/IOAPIC is unavailable.
- HPET/MCFG ACPI tables are parsed and were QEMU-verified on 2026-12-11 (OVMF + BIOS/SeaBIOS). HPET main counter is probed read-only at boot when present (counter advancing observed); HPET timer programming/interrupts are not implemented. MCFG ECAM/MMCONFIG PCI config access is wired when a usable segment-0 window is present and was QEMU-verified (ECAM enabled; PCI enumeration/virtio-blk still functional).
- FADT (FACP) is parsed and the legacy ACPI PM timer is probed read-only when present (QEMU-verified 2026-12-11, OVMF + BIOS/SeaBIOS). No ACPI reset/action or AML interpretation.
- APIC timer not implemented.
- No SMP.
- Keyboard interactive echo is a minimal proof (not a shell/editor); it was manually verified in BIOS QEMU.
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
