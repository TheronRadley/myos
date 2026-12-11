# Known Limitations

This document records important limitations honestly. It is updated as the project evolves.

## Environment / verification limitations (current)

- **No QEMU runtime verification in this sandbox.** `qemu-system-x86_64` is not installed and cannot be installed via apt (Debian mirrors not in allowed hosts). Phase 2 QEMU runtime verification (exception/timer IRQ) is BLOCKED here.
- **No OVMF firmware in this sandbox.** OVMF can be fetched from GitHub when QEMU is available.
- **No GDB.** Interactive debugging is not available in this sandbox.
- **Phase 1 boot verification evidence is external:** Phase 1 was verified from a user-run QEMU/OVMF serial log on WSL2/Windows 11 (recorded in `docs/DEVELOPMENT_LOG.md`). That evidence is not reproducible inside this sandbox.

## Kernel limitations (current)

- Kernel reaches Phase 2 baseline (GDT/TSS, IDT, ISR/IRQ dispatch, PIC, PIT, CPU feature detection, APIC/IOAPIC groundwork, breakpoint/timer self-tests) but Phase 2 runtime behavior is **not QEMU-verified in this sandbox**.
- No paging/PMM/VMM/heap (uses Limine-provided paging; no MMIO mapping policy yet).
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
