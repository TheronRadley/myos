# Phase 0 Audit — Project Discovery and Engineering Foundation

Date: 2026-12-10
Branch: `arena/31bfd976-myos` (from `e9380e105accd7222f2aab3d6d96c07f8c40aa3d` on `main`)
Status: VERIFIED (foundation scope)

## 1. Objective

Establish a real, auditable engineering foundation for MyOS: inspect the
repository and environment, document the actual starting state, choose and
record defensible initial architecture decisions, create a reproducible build
and test workflow, and produce a minimal buildable kernel skeleton that proves
the toolchain works.

## 2. Repository state (before Phase 0 work)

The repository was effectively empty:

- Files: `README.md` only (`# myos`)
- Git: clean working tree on `arena/31bfd976-myos`, one commit (`e9380e1 Initial commit`)
- No source code, no build system, no tests, no bootloader integration, no docs.

Conclusion: no existing kernel/OS functionality to preserve. This is a greenfield
implementation inside an existing Git repository.

## 3. Host environment

### System
- OS/kernel: Linux 6.1.158+ x86_64 (Debian-based userspace)
- CPU: x86_64, 2 vCPUs
- RAM: 3.8 GiB total (~3.7 GiB available)
- Disk: 21G total, ~20G free on `/`
- User: `user` (non-root)
- Workspace: `/home/user/myos`

### Toolchain / dependency inventory

| Tool | Result | Notes |
|---|---|---|
| gcc | PRESENT (`/usr/bin/gcc`, 12.2.0, Debian) | x86_64-linux-gnu, default PIE enabled |
| g++ | PRESENT (12.2.0) | not needed for kernel |
| ld | PRESENT (`/usr/bin/ld`, GNU binutils 2.40) | supports elf_x86_64 |
| as | PRESENT (`/usr/bin/as`) | GNU assembler |
| make | PRESENT (GNU Make 4.3) | |
| python3 | PRESENT (3.11.2) | used for image builder/tests tooling |
| git | PRESENT (2.39.5) | |
| gh | PRESENT (2.23.0) | GitHub CLI available |
| readelf | PRESENT | ELF inspection |
| objdump | PRESENT | disassembly/inspection |
| nm | PRESENT | symbol inspection |
| size | PRESENT | section size reporting |
| strings | PRESENT | binary string inspection |
| strip | PRESENT | binary stripping |
| perl | PRESENT | not required |
| busybox | PRESENT | not required |
| nasm | MISSING | GAS used instead |
| yasm | MISSING | not needed |
| clang/lld | MISSING | gcc+ld used |
| cmake/ninja/meson | MISSING | make used |
| xorriso | MISSING | pure-Python image builder used |
| mtools/mkfs.fat | MISSING | pure-Python FAT32 builder used |
| qemu-system-x86_64 | MISSING | **boot runtime test blocker** |
| qemu-img | MISSING | not required |
| OVMF firmware | MISSING | **UEFI boot test blocker** |
| gdb | MISSING | not required for build |
| x86_64-elf-gcc | MISSING | native gcc used in freestanding mode |
| rustc/cargo | MISSING | Rust deferred |

### Network / package constraints

- Outbound internet allowed only to: `github.com`, `codeload.github.com`,
  `api.github.com`, `registry.npmjs.org`, `pypi.org`, `files.pythonhosted.org`.
- Debian/Ubuntu apt mirrors are NOT reachable from this environment's policy.
- Practical consequence: missing system packages cannot be installed via `apt`.
  Tools must be built from allowed sources, fetched as binaries from allowed
  hosts, or replaced with in-repo tooling.

## 4. Key technical findings

### 4.1 GCC default PIE

The host GCC is configured with `--enable-default-pie`. A naive freestanding
kernel compile with `-mcmodel=kernel` fails with:

```
cc1: error: code model kernel does not support PIC mode
```

Fix (validated): compile with `-fno-pic -fno-pie` and link with `-no-pie`.
This is now the project baseline.

### 4.2 Freestanding headers

Compiler-provided freestanding headers (`stdint.h`, `stddef.h`, `stdbool.h`,
`stdarg.h`) are available from
`/usr/lib/gcc/x86_64-linux-gnu/12/include` and work with `-ffreestanding`.
No hosted libc is linked (`-nostdlib`).

### 4.3 No runtime boot emulator

`qemu-system-x86_64` is not installed and cannot be obtained via apt (mirrors
not allowed). No ready static qemu-system binary was identified from allowed
GitHub sources during this audit. OVMF is also absent locally, though
`rust-osdev/ovmf-prebuilt` exists on GitHub and can be fetched when QEMU is
available.

Impact: kernel build and static verification can be performed; actual UEFI boot
cannot be runtime-verified in this environment.

### 4.4 Image creation without xorriso/mtools

Standard OS image workflows use `xorriso` (ISO) and/or `mtools`+`mkfs.fat`
(FAT images). Neither is available. A pure-Python GPT+FAT32 image builder was
implemented (`tools/build/make_image.py`) to produce a bootable UEFI disk image
containing the Limine loader, config, and kernel.

## 5. Architecture decisions (Phase 0)

See `ARCHITECTURE.md` and `docs/DECISIONS/0001-architecture-and-toolchain.md`.

Summary:
- x86_64, UEFI, Limine, modular monolithic kernel.
- C11 + GAS assembly.
- Freestanding native GCC with explicit flags.
- Higher-half kernel (`0xFFFFFFFF80000000`) loaded by Limine.
- Raw GPT + FAT32 ESP boot image (Python builder).
- Serial (COM1) as primary early debug channel.

## 6. Files created / modified (Phase 0)

### Created
- `.gitignore`
- `LICENSE`
- `README.md` (replaced stub)
- `ROADMAP.md`
- `ARCHITECTURE.md`
- `BUILDING.md`
- `TESTING.md`
- `CONTRIBUTING.md`
- `SECURITY.md`
- `CHANGELOG.md`
- `Makefile`
- `linker.ld`
- `boot/limine/limine.conf`
- `kernel/arch/x86_64/entry.S`
- `kernel/arch/x86_64/boot.c`
- `kernel/arch/x86_64/serial.c`
- `kernel/arch/x86_64/console.c`
- `kernel/include/kernel/boot.h`
- `kernel/include/kernel/console.h`
- `kernel/include/kernel/serial.h`
- `kernel/include/kernel/types.h`
- `kernel/include/kernel/limine.h` (vendored Limine protocol header)
- `tools/build/make_image.py`
- `tools/build/fetch_limine.sh`
- `tools/build/fetch_ovmf.sh`
- `tests/host/harness.h`
- `tests/host/test_harness.c`
- `tests/host/test_string.c`
- `tests/host/test_console.c`
- `docs/PHASE0_AUDIT.md`
- `docs/DEVELOPMENT_LOG.md`
- `docs/DECISIONS/0001-architecture-and-toolchain.md`

### Modified
- `README.md` (from stub to real project README)

## 7. Build / test workflow

Commands:

```sh
make            # build kernel ELF
make test       # run host-side tests
make verify     # build + ELF structural verification
make image      # build bootable GPT+FAT32 disk image (needs Limine files)
make run        # boot in QEMU (needs qemu-system-x86_64 + OVMF + Limine files)
make toolchain  # print tool/dependency status
```

## 8. Acceptance criteria (Phase 0)

| Criterion | Result |
|---|---|
| Repository inspected and current state documented | PASS |
| Architecture specification created | PASS |
| Dependency inventory recorded | PASS |
| Build workflow established (`make` builds kernel) | PASS |
| Testing workflow established (`make test` runs) | PASS |
| Git conventions documented | PASS |
| Persistent development log created | PASS |
| Roadmap created | PASS |
| Reproducible build produces artifact | PASS (`build/kernel.elf`) |
| QEMU boot verified | BLOCKED (no QEMU/OVMF) |

Overall: **VERIFIED for foundation scope**. Boot-runtime verification is explicitly
blocked by missing emulator/firmware in this environment and is carried into
Phase 1 as blocker B-001/B-002.

## 9. Risks and next steps

Next (Phase 1):
- Fetch/confirm Limine binary boot files and OVMF when a QEMU-capable
  environment is available.
- Boot the image in QEMU and capture serial diagnostics.
- Fix any boot issues found at runtime (Limine protocol handling, memory map
  assumptions, framebuffer format assumptions).
- Add a QEMU smoke-test script that asserts the boot marker.

Residual risks:
- The kernel has not been runtime-booted yet; Limine request/response handling
  may need adjustment when first executed in QEMU.
- Native GCC (not cross-compiler) remains a toolchain risk; mitigated by flags.
- No `gdb`/QEMU means no interactive debugging in this environment.
