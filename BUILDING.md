# Building MyOS

## Supported build host

Development is currently validated on Linux x86_64. The kernel is built as a
freestanding ELF64 binary using a host GCC cross-targeted by flags (not a
dedicated `x86_64-elf` cross-compiler).

## Required tools

| Tool | Purpose | Required for |
|---|---|---|
| `gcc` | Compile C/assembly | kernel build |
| `ld` (GNU binutils) | Link kernel ELF | kernel build |
| `as` (GNU binutils) | Assemble `.S` files (invoked via gcc) | kernel build |
| `make` | Build orchestration | all builds |
| `python3` | Image builder / host test tooling | image, tests |
| `readelf`, `nm`, `objdump`, `size` | Binary inspection/verification | verify/test |
| `git` | Version control | development |

### Optional / phase-dependent tools

| Tool | Purpose | Status in current audit |
|---|---|---|
| `qemu-system-x86_64` | Boot and integration testing | **NOT INSTALLED** (blocker B-001) |
| OVMF firmware (`OVMF.fd`) | UEFI firmware for QEMU | **NOT INSTALLED** (blocker B-002) |
| `gdb` | Debugging | NOT INSTALLED |
| `xorriso` | ISO image creation | NOT INSTALLED (not required; disk image used) |
| `nasm` | Alternative assembler | NOT INSTALLED (GAS used instead) |

## Quick start

```sh
# 1. Build the kernel ELF
make

# 2. Run host-side unit tests
make test

# 3. Verify the built ELF
make verify

# 4. Build a bootable UEFI disk image (requires Limine boot files)
make image

# 5. Boot in QEMU (requires qemu-system-x86_64 + OVMF)
make run
```

## Build outputs

```
build/
  kernel.elf        Freestanding x86_64 kernel ELF
  kernel.map        Linker map
  iso-root/         Staging tree for image creation
dist/
  myos.img          Bootable GPT+FAT32 UEFI disk image (after `make image`)
```

## Obtaining Limine boot files

The boot image requires Limine UEFI boot files (`BOOTX64.EFI`, `limine-bios.sys`
for future BIOS path). The Makefile can fetch the official Limine v8 binary
release from GitHub (an allowed host in this environment):

```sh
make limine
```

This downloads/clones the Limine binary branch into `tools/limine/` (gitignored).
If you already have Limine, point `LIMINE_DIR` at it:

```sh
make image LIMINE_DIR=/path/to/limine
```

## Obtaining OVMF (for QEMU UEFI boot)

QEMU UEFI boot requires OVMF firmware. A prebuilt copy can be obtained from the
`rust-osdev/ovmf-prebuilt` GitHub repository (allowed host):

```sh
make ovmf
```

Or provide your own:

```sh
make run OVMF=/path/to/OVMF.fd
```

## Running in QEMU

When QEMU and OVMF are available:

```sh
make run
```

The default QEMU invocation is roughly:

```sh
qemu-system-x86_64 \
  -machine q35 \
  -m 256M \
  -serial stdio \
  -drive if=pflash,format=raw,readonly=on,file=$OVMF \
  -drive format=raw,file=dist/myos.img
```

To run without a graphical window (serial-only):

```sh
make run-headless
```

To boot via BIOS/SeaBIOS (shows the VGA 80x25 text console in the QEMU window;
no OVMF required):

```sh
make run-bios
make run-bios-headless
```

To boot BIOS with a virtio-blk test disk attached (for block-driver proof):

```sh
make run-bios-blk
```

## Toolchain check

```sh
make toolchain
```

This prints detected tools and reports missing optional dependencies.

## Troubleshooting

### "qemu-system-x86_64: command not found"
QEMU is not installed. Install it in an environment with package access, or use
a prebuilt binary. The kernel ELF and image can still be built and inspected
without QEMU.

### "Limine boot files not found"
Run `make limine` (requires GitHub access) or supply `LIMINE_DIR`.

### "OVMF firmware not found"
Run `make ovmf` (requires GitHub access) or supply `OVMF=/path/to/OVMF.fd`.

### Build fails with PIE-related errors
The build intentionally uses `-fno-pie -no-pie`. Ensure you are using the
project Makefile and not invoking gcc with host defaults.

### "No rule to make target ..."
Run `make clean` and then `make`. If the issue persists, confirm you are in the
repository root (`/home/user/myos`).

## Reproducibility notes

- The kernel build uses explicit compiler/linker flags; no host C library is linked.
- The image builder is pure Python and deterministic for the same inputs.
- Limine binary files are an external pinned dependency (version recorded in the Makefile).
- Build outputs go under `build/` and `dist/` (gitignored).
