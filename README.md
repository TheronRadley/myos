# MyOS

MyOS is a terminal-first, x86_64 operating-system project built from scratch.

The goal is a genuinely usable operating system with its own kernel, boot
process, memory management, process model, drivers, filesystems, shell,
user-space utilities, networking, package management, security model,
recovery tools, and release pipeline. The terminal is the primary and only
user interface.

This repository is in early development. The project is being built
incrementally in phases, and only features that have been implemented and
verified are described as complete.

## Current status

- **Phase:** Phase 1 — VERIFIED. Phase 2 — VERIFIED. Phase 3 — VERIFIED (PMM/VMM/heap + self-tests confirmed in QEMU). Phase 4 — IN DEVELOPMENT (baseline + MADT/APIC routing + device registry + keyboard interactive echo + virtio-blk block read + HPET/MCFG/ECAM + FADT/PM-timer QEMU-verified; USB/network/broader ACPI scope still pending). Phase 5 — IN DEVELOPMENT (scheduler/kernel-thread groundwork QEMU-verified; process model/syscalls/user mode still pending).
- **Kernel:** freestanding x86_64 kernel (builds, links, ELF-verified); boots in QEMU through Phase 4 verified slices
- **Boot:** Limine v8 UEFI boot path works (`make run` with OVMF). BIOS/SeaBIOS boot path also works (`make run-bios`) and is the path where the VGA text-mode console is visibly displayed; serial diagnostics print bootloader/memory map and `MYOS: boot ok` / `MYOS: phase2 ok` / `MYOS: phase3 ok` / `MYOS: phase4 ok`
- **User space:** not started
- **Persistent storage:** not started
- **Networking:** not started
- **Package manager:** not started

See [`ROADMAP.md`](ROADMAP.md) for the phase plan and status definitions.
See [`docs/PHASE0_AUDIT.md`](docs/PHASE0_AUDIT.md) for the environment audit and the Phase 0 report.

## Project principles

- Correctness before feature count.
- Reliability before visual polish.
- Security before convenience when the trade-off is meaningful.
- Every feature must be testable.
- Every milestone must produce a working artifact.
- No fake functionality, no simulated kernel behavior, no placeholder success messages.

## Target architecture (initial)

| Area | Decision |
|---|---|
| CPU architecture | x86_64 |
| Firmware | UEFI |
| Bootloader | Limine |
| Kernel style | Modular monolithic |
| Kernel languages | C11 + x86_64 assembly (GNU as / GAS syntax) |
| Additional language | Rust for selected components when justified |
| Executable format | ELF64 |
| Initial ramdisk | initramfs (planned) |
| Initial persistent FS | FAT32 (planned) |
| Build system | GNU Make |
| Toolchain | Freestanding GCC + GNU Binutils (`ld`, `as`) |
| Emulator | QEMU (`qemu-system-x86_64`) |
| Image tools | Python image builder (no host `mtools`/`xorriso` required) |

Architecture decisions are recorded in [`ARCHITECTURE.md`](ARCHITECTURE.md) and
[`docs/DECISIONS/`](docs/DECISIONS/).

## Repository layout

```
boot/        Bootloader configuration and boot assets
kernel/      Kernel source (arch-specific and generic subsystems)
userspace/   User-space programs (init, shell, coreutils, apps) — created when implemented
system/      System configuration, services, startup scripts — created when implemented
tests/       Host-side and OS-side tests
tools/       Build and development tooling
docs/        Technical documentation and decision records
```

Directories are created when their components are implemented (no empty
placeholder trees).

## Building

See [`BUILDING.md`](BUILDING.md) for full instructions.

Quick start (host-side build only):

```sh
make            # build the kernel ELF
make test       # run host-side unit tests
make image      # build a bootable UEFI disk image (requires Limine boot files)
make run        # boot in QEMU (requires qemu-system-x86_64 + OVMF)
```

## Testing

See [`TESTING.md`](TESTING.md). The project uses host-side unit tests for pure
logic, build/ELF verification, and QEMU boot/integration tests when the emulator
is available.

## Security

See [`SECURITY.md`](SECURITY.md). The project does not yet provide a hardened or
production-ready security boundary; the document tracks the intended threat model
and current limitations.

## License

MyOS original source is licensed under the MIT License (see [`LICENSE`](LICENSE)).
Third-party components ported into this repository retain their upstream licenses.
