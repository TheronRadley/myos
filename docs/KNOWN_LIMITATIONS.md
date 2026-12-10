# Known Limitations

This document records important limitations honestly. It is updated as the project evolves.

## Environment / verification limitations (current)

- **No QEMU runtime boot verification in this environment.** `qemu-system-x86_64` is not installed and cannot be installed via apt (Debian mirrors not in allowed hosts). The kernel has not been booted.
- **No OVMF firmware locally.** OVMF can be fetched from GitHub when QEMU is available.
- **No GDB.** Interactive debugging is not available in this environment.

## Kernel limitations (current)

- Kernel is a Phase 1 skeleton only: it boots (by design), prints diagnostics, and halts.
- No GDT/IDT setup beyond what Limine provides.
- No interrupt/exception handling.
- No PMM/VMM/heap.
- No scheduler/processes.
- No syscall interface.
- No filesystem.
- No drivers beyond minimal serial output and framebuffer console.
- No user mode.

## Boot/image limitations

- Image builder supports FAT32 8.3 names only (no long file names).
- Image builder creates a fixed-size 64 MiB image by default.
- No ISO image generation (xorriso not available).
- Limine is pinned to v8.x-binary (fetchable via GitHub clone in this environment).

## Toolchain limitations

- Native `gcc` is used in freestanding mode (not a dedicated `x86_64-elf` cross-compiler). Mitigated by explicit flags and ELF verification.
- GAS/AT&T assembly syntax is used instead of NASM.

## Security limitations

- No security boundary is enforced yet (no user mode, no process isolation).
- See `SECURITY.md` for the intended model.
