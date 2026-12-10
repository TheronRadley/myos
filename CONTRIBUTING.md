# Contributing to MyOS

This document defines the development conventions for MyOS.

## Core rules

- Keep the repository buildable. Do not commit a knowingly broken build.
- Do not fake functionality. If something is not implemented, say so clearly.
- Do not claim tests passed unless they actually ran and passed.
- Prefer small, reviewable changes that preserve working behavior.
- Add or update tests with behavior changes.

## Git conventions

- Work on the current Arena/session branch (do not create/switch branches).
- Write clear, descriptive commit messages.
- Recommended commit message style:
  - `phase0: establish build system and project docs`
  - `kernel: add GDT and IDT initialization`
  - `mm: implement physical page allocator`
  - `docs: record QEMU boot blocker`
- Keep commits focused. Separate mechanical refactors from behavioral changes when practical.
- Do not commit build artifacts (`build/`, `dist/`), downloaded tool binaries, or editor noise.

## Code style (C)

- C11 for kernel and C code.
- Use fixed-width integer types (`stdint.h`) where size matters.
- Prefer explicit function prototypes.
- Keep functions small and focused.
- Validate inputs at boundaries (especially syscall and hardware-facing code).
- Return explicit error codes; do not silently ignore failures.
- Avoid unnecessary global mutable state.
- Use descriptive names: `physical_alloc_page()`, not `pa()`.
- Comments should explain *why*, invariants, and hardware assumptions.

Formatting baseline (follow existing code in the file):
- 4-space indentation, no tabs.
- Braces on the same line for functions/control blocks.
- One statement per line.
- Keep lines reasonably short (target <= 100 chars).

## Assembly style (GAS / `.S`)

- Use GNU assembler syntax in `.S` files.
- Comment register usage, calling convention assumptions, and stack layout.
- Keep assembly stubs minimal; delegate logic to C where practical.

## Directory conventions

- Architecture-specific kernel code goes under `kernel/arch/<arch>/`.
- Generic kernel interfaces go under `kernel/include/`.
- User-space code goes under `userspace/`.
- Tests go under `tests/host/`, `tests/kernel/`, or `tests/integration/`.
- Build tools go under `tools/`.
- Docs go under `docs/`.

## Documentation

- Update `ROADMAP.md` when phase status changes.
- Update `CHANGELOG.md` for meaningful changes.
- Record significant architecture decisions in `docs/DECISIONS/`.
- Do not document nonexistent behavior as implemented.

## Definition of done (for a feature)

A feature is "done" only when:
1. The code is implemented.
2. It builds cleanly.
3. Relevant tests pass.
4. Documentation is updated.
5. The status in `ROADMAP.md` reflects reality (IMPLEMENTED/TESTED/VERIFIED as appropriate).
