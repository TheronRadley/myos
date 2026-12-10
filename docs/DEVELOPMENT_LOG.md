# MyOS Development Log

This is the persistent progress log for MyOS. Future sessions should read this
file and `ROADMAP.md` before making changes.

## 2026-12-10 — Phase 0 (Project Discovery and Engineering Foundation)

### Session context
- Branch: `arena/31bfd976-myos`
- Base: `e9380e105accd7222f2aab3d6d96c07f8c40aa3d` (`main`, "Initial commit")
- Repository state at start: only `README.md` containing `# myos`

### What was inspected
- Repository tree and git history.
- Host system: Linux 6.1.158+ x86_64, Debian userspace, 2 vCPUs, 3.8 GiB RAM, ~20G free disk.
- Toolchain availability: gcc 12.2.0, ld 2.40, as, make 4.3, python3 3.11.2, git, gh, binutils inspection tools present.
- Missing critical OS-dev tools: nasm, xorriso, mtools/mkfs.fat, qemu-system-x86_64, OVMF, gdb, x86_64-elf cross-compiler, rust toolchain.
- Network constraint confirmed: only GitHub/PyPI/npm hosts allowed; Debian apt mirrors not available.

### Decisions made
- Use native `gcc` in freestanding mode (not a cross-compiler) with explicit flags including `-fno-pie -no-pie` because host gcc defaults to PIE.
- Use GAS (`.S`) assembly instead of NASM.
- Use a pure-Python GPT+FAT32 image builder instead of xorriso/mtools.
- Boot target: UEFI + Limine, higher-half kernel.
- Serial COM1 as primary early diagnostic channel.

### What was implemented
- Core project docs (README, ROADMAP, ARCHITECTURE, BUILDING, TESTING, CONTRIBUTING, SECURITY, CHANGELOG, LICENSE).
- Phase 0 audit and this development log.
- Makefile build system with `make`, `make test`, `make verify`, `make image`, `make run`, `make toolchain`.
- Higher-half linker script (`linker.ld`).
- Minimal kernel skeleton:
  - `kernel/arch/x86_64/entry.S` — `_start` entry, stack setup, call into C `kmain`.
  - `kernel/arch/x86_64/boot.c` — Limine requests, boot-info capture, early diagnostics, panic/halt.
  - `kernel/arch/x86_64/serial.c` — COM1 serial output.
  - `kernel/arch/x86_64/console.c` — framebuffer console (basic glyph/character rendering).
  - Kernel headers under `kernel/include/kernel/`.
  - Vendored `limine.h` protocol header.
- Limine boot config (`boot/limine/limine.cfg`).
- Pure-Python image builder (`tools/build/make_image.py`).
- Host-side test harness and tests (`tests/host/`).

### Build/test results
- `make clean && make` — PASS (kernel.elf built).
- `make test` — PASS (host-side tests).
- `make verify` — PASS (ELF structure checks).
- `make image` — requires Limine boot files (`make limine`); image builder itself tested.
- `make run` / QEMU boot smoke — BLOCKED (no qemu-system-x86_64 / OVMF in environment).

### Known limitations / blockers
- B-001: no qemu-system-x86_64 available (cannot runtime-boot test here).
- B-002: no OVMF firmware locally.
- B-003: no xorriso/mtools (mitigated by Python image builder).
- B-004: no nasm (mitigated by GAS).
- B-005: no rust toolchain (deferred).

### Next steps (Phase 1)
1. Obtain Limine binary files (`make limine`) in an environment with the allowed GitHub access.
2. Obtain OVMF (`make ovmf` or provide path).
3. Boot `dist/myos.img` in QEMU via UEFI and confirm serial boot marker.
4. Fix any runtime issues discovered (Limine response handling, framebuffer assumptions, etc.).
5. Add automated QEMU smoke test that checks for `MYOS: boot ok`.
6. Document Phase 1 verification evidence.

### How to resume
```sh
cd /home/user/myos
make toolchain
make clean && make verify
make test
# if qemu+ovmf+limine are available:
make limine
make ovmf
make image
make run-headless
```
