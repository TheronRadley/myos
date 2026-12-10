# Changelog

All notable changes to this project will be documented in this file.

The project follows a phase-based development process. Until a stable release
exists, entries are grouped by date/phase rather than semver releases.

## [Unreleased]

### Phase 0 - Project Discovery and Engineering Foundation (2026-12-10)

Added:
- Initial project documentation: README, ROADMAP, ARCHITECTURE, BUILDING,
  TESTING, CONTRIBUTING, SECURITY, CHANGELOG, LICENSE.
- Phase 0 audit report and persistent development log.
- Architecture decision record for initial toolchain/boot decisions.
- GNU Make build system for a freestanding x86_64 kernel ELF.
- Higher-half kernel linker script.
- Minimal x86_64 kernel skeleton (GAS entry + C kmain) with serial and
  framebuffer console output and Limine request scaffolding.
- Pure-Python GPT+FAT32 UEFI disk image builder (`tools/build/make_image.py`).
- Host-side unit test harness and initial string/boot-info tests.
- Build verification target (`make verify`).

Known limitations:
- No QEMU/OVMF in the current environment; boot has not been runtime-verified.
- Kernel is a Phase 1 skeleton only (no interrupts, PMM, scheduler, syscalls, FS).
