# Testing MyOS

This document defines the testing workflow for MyOS. A feature is not considered
verified until its acceptance criteria pass in the stated environment.

## Test layers

### 1. Host-side unit tests (`tests/host/`)

Purpose: test pure logic that does not require ring 0 or real hardware (string
functions, bitmap allocator logic, path parsing, memory-map parsing, ELF parsing
helpers, etc.).

How they run:
- Compiled with the host `gcc` (normal hosted build).
- Linked against a small test harness (`tests/host/harness.h`).
- Executed as normal Linux user-space binaries.

Command:

```sh
make test
```

Outputs:
- Test binaries under `build/tests/host/`
- Pass/fail summary on stdout; non-zero exit code on failure.

Rules:
- Every host-testable kernel utility should have tests here.
- Tests must be deterministic.
- No test may depend on network access or host-specific mutable state outside the build tree.

### 2. Build / binary verification

Purpose: confirm the kernel compiles, links, and has the expected ELF structure.

Command:

```sh
make verify
```

Checks:
- `make` succeeds.
- `build/kernel.elf` exists.
- ELF is 64-bit x86-64.
- Entry symbol (`_start`) is present.
- Required Limine sections/symbols are present.
- No unexpected undefined symbols (beyond explicit allowed cases, if any).
- `size`/section layout is reported.

### 3. QEMU smoke / boot tests (`tests/integration/`)

Purpose: verify the OS actually boots and prints expected diagnostics.

Command:

```sh
make qemu-smoke
```

Requirements:
- `qemu-system-x86_64`
- OVMF firmware
- Limine boot files
- Built image (`make image`)

The Makefile target exits with a clear SKIP when QEMU/OVMF is missing (as in
the sandbox). On a host with QEMU+OVMF, it boots headless, captures serial
output to `build/qemu-serial.log`, and checks for `MYOS: boot ok`.

For later-phase markers:

```sh
python3 tests/integration/qemu_smoke.py --image dist/myos.img \
  --ovmf /usr/share/OVMF/OVMF_CODE_4M.fd \
  --serial-log /tmp/myos-serial.log --marker "MYOS: phase4 ok"
```

For the virtio-blk block-driver smoke (attaches a test disk):

```sh
make blk-disk
python3 tests/integration/qemu_smoke.py --image dist/myos.img \
  --ovmf /usr/share/OVMF/OVMF_CODE_4M.fd \
  --serial-log /tmp/myos-serial.log --blk-image build/test-blk.img --marker "MYOS: block ok"
```

Or: `make qemu-smoke-blk`.

To see the VGA text-mode console visually (BIOS/SeaBIOS path, no OVMF):

```sh
make run-bios          # graphical
make run-bios-headless # serial stdio only
make run-bios-blk      # graphical BIOS + virtio-blk test disk
```

Manual keyboard proof (after `MYOS: phase4 ok` the kernel enters a PS/2 echo loop):
- Run `make run-bios` (or `make run`) graphically, focus the QEMU window, type keys.
- Typed characters should appear on the VGA/serial console; `ESC` halts the kernel.

### 4. Kernel / in-OS tests (later phases)

Purpose: run tests inside MyOS itself (interrupt handling, syscall behavior,
filesystem operations, process isolation).

These will be built as user-space or kernel test binaries and executed by an
in-OS test runner once the relevant subsystems exist.

### 5. Static analysis / warnings

Compiler warnings are treated seriously:

```sh
make            # builds with -Wall -Wextra -Wpedantic ...
make lint       # (optional) extra static checks when tools exist
```

Future additions:
- `clang --analyze` / scan-build when clang is available.
- `cppcheck` when available.
- Stack/UB sanitizers for host-side tests.

## Test naming

- Host tests: `tests/host/test_<area>.c`
- Integration tests: `tests/integration/test_<area>.sh` or `.py`
- Kernel tests: `tests/kernel/test_<area>.c` (later)

## Regression policy

- Every bug fix should include a regression test where practical.
- A regression test must fail before the fix (conceptually) and pass after.
- Regressions in previously passing build/host tests block phase completion.

## Current test inventory

| Test | Type | Status |
|---|---|---|
| `tests/host/test_harness.c` | host unit | PASS (validates harness) |
| `tests/host/test_string.c` | host unit | PASS (kernel string helpers) |
| `tests/host/test_console.c` | host unit | PASS |
| `tests/host/test_printf.c` | host unit | PASS (includes width/zero-padding regression) |
| `tests/host/test_pmm.c` | host unit | PASS |
| `tests/host/test_vga_text.c` | host unit | PASS |
| `tests/host/test_device.c` | host unit | PASS |
| `tests/host/test_madt.c` | host unit | PASS |
| `tests/host/test_acpi_tables.c` | host unit | PASS |
| `tests/host/test_block.c` | host unit | PASS |
| `tests/host/test_image_builder.py` | host unit | PASS |
| Build + ELF verification | build check | PASS |
| QEMU boot smoke (`MYOS: phase4 ok`) | integration | PASS (user-run QEMU OVMF smoke + BIOS/SeaBIOS interactive, 2026-12-10/2026-12-11; not reproducible in sandbox). Includes MADT/APIC routing + keyboard echo verification. |
| QEMU virtio-blk smoke (`MYOS: block ok`) | integration | PASS (user-run QEMU BIOS/SeaBIOS with virtio-blk test disk, 2026-12-11; not reproducible in sandbox) |
| QEMU HPET/MCFG/ECAM boot evidence | integration | PASS (user-run QEMU OVMF smoke + BIOS/SeaBIOS interactive with virtio-blk disk, 2026-12-11; HPET counter advancing, ECAM enabled, PCI/virtio-blk/phase4 markers still ok; not reproducible in sandbox) |
| QEMU FADT/PM-timer boot evidence | integration | PASS (user-run QEMU OVMF smoke + BIOS/SeaBIOS interactive with virtio-blk disk, 2026-12-11; FADT parsed, PM timer counter advancing, block/phase4 markers still ok; not reproducible in sandbox) |
| QEMU kernel debug prompt / ACPI reset | integration (manual) | PARTIAL PASS (user-run QEMU BIOS/SeaBIOS, 2026-12-11: `help`, `clear`, `uptime`, `mem` observed working; `reboot`/`pci`/`lsdev`/`ticks` not manually exercised) |
| QEMU scheduler/kernel-thread demo (Phase 5 groundwork) | integration (manual/smoke) | NOT RUN in sandbox (pending user QEMU verification; expect `[sched] initialized`, demo thread A/B interleaved messages, then `myos>` prompt still responsive) |

## Environment limitations (Phase 0 audit)

The current development sandbox does not have `qemu-system-x86_64` or OVMF.
Runtime boot verification cannot be performed here. The project compensates with:
- strict freestanding compilation flags,
- ELF structure verification,
- host-side unit tests for pure logic,
- scripted QEMU smoke tests that will run automatically when QEMU is present.
