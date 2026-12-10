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

Current status: **BLOCKED** in the Phase 0 audit environment (QEMU/OVMF not
installed). The Makefile provides the target; it fails with a clear message when
dependencies are missing.

Smoke-test method (when available):
- Boot image in QEMU headlessly with serial output to a log file.
- Wait for a known boot marker (e.g. `MYOS: boot ok`).
- Fail on timeout, panic marker, or missing marker.
- Capture the serial log as a test artifact.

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
| Build + ELF verification | build check | PASS |
| QEMU UEFI boot smoke | integration | BLOCKED (no QEMU/OVMF) |

## Environment limitations (Phase 0 audit)

The current development sandbox does not have `qemu-system-x86_64` or OVMF.
Runtime boot verification cannot be performed here. The project compensates with:
- strict freestanding compilation flags,
- ELF structure verification,
- host-side unit tests for pure logic,
- scripted QEMU smoke tests that will run automatically when QEMU is present.
