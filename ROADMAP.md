# MyOS Roadmap

This roadmap is the persistent source of truth for project phase status.
It is updated at the end of every phase.

## Status definitions

| Status | Meaning |
|---|---|
| NOT STARTED | No implementation work has begun. |
| PLANNED | Scope and dependencies are understood; implementation has not begun. |
| IN DEVELOPMENT | Code is being written; not yet buildable/complete. |
| IMPLEMENTED | Code exists for the declared scope. |
| TESTED | Relevant automated or manual tests have run successfully. |
| VERIFIED | The feature passed its defined acceptance criteria in the stated environment. |
| BLOCKED | Work cannot proceed due to a documented blocker. |
| DEFERRED | Intentionally postponed with a recorded reason. |

Statuses are not interchangeable. "Implemented" does not mean "tested" or "verified".

## Current milestone

- **Active phase:** Phase 1 (Bootloader and Kernel Entry) — in development (runtime boot verification blocked by missing QEMU/OVMF)
- **Last completed phase:** Phase 0 — VERIFIED (foundation scope; see limitations)
- **Repository state:** builds a minimal freestanding x86_64 kernel ELF; host-side + image-builder tests pass; real bootable GPT+FAT32 UEFI image builds with Limine v8.x-binary; QEMU boot not yet runtime-verified in this environment (no `qemu-system-x86_64`/OVMF).

## Phase plan

### Phase 0 — Project Discovery and Engineering Foundation
**Status:** VERIFIED (2026-12-10, foundation scope)

Scope:
- [x] Inspect repository and environment
- [x] Record toolchain/dependency inventory
- [x] Define initial architecture decisions
- [x] Create core project documentation
- [x] Establish reproducible build workflow (`make`, linker script, freestanding flags)
- [x] Establish testing workflow (host-side unit tests + binary verification)
- [x] Establish Git conventions
- [x] Create persistent development log
- [x] Produce Phase 0 audit

Acceptance evidence:
- `make` builds `build/kernel.elf` successfully.
- `make test` runs host-side tests and passes.
- `make verify` performs build + ELF structure checks.
- QEMU boot test is **BLOCKED** in this environment (no `qemu-system-x86_64`, no OVMF).

Known blockers carried forward:
- `qemu-system-x86_64` not installed and not downloadable from allowed hosts (no Debian mirrors, no ready static binary identified on allowed hosts). QEMU boot tests cannot run here.
- OVMF firmware not present locally; can be fetched from GitHub (`rust-osdev/ovmf-prebuilt`) when QEMU is available.
- `xorriso`/`mtools` not installed; image creation uses a pure-Python FAT32/GPT image builder instead (sufficient for UEFI disk boot).
- `nasm` not installed; x86_64 assembly uses GNU `as` (GAS) syntax, which is fully capable.

### Phase 1 — Bootloader and Kernel Entry
**Status:** IN DEVELOPMENT (code + image pipeline complete; QEMU boot verification blocked)

Scope:
- [x] Limine bootloader integration (v8.x-binary fetched from GitHub; `BOOTX64.EFI` confirmed present)
- [x] UEFI boot image layout (GPT + FAT32 ESP, pure Python builder)
- [x] Kernel entry point (GAS, `_start`, own stack)
- [x] Freestanding kernel linker script (higher-half, ELF64, writable limine requests segment)
- [x] Limine v8 boot protocol requests/responses (base rev, framebuffer, memmap, HHDM, kernel addr, bootloader info)
- [x] Early serial output (COM1, 16550, polled; bounded TX timeout)
- [x] Early framebuffer console output (8x8 font, 32/24bpp RGB check)
- [x] Early kernel logging (serial + console)
- [x] Early panic handler (serial + console + halt)
- [x] Boot information capture (memory map, framebuffer, HHDM, kernel address)
- [x] Boot diagnostics printing (bootloader, kernel addr, HHDM, memory map, totals)
- [x] Bootable image generation (`make image`) — VERIFIED (image built with real Limine BOOTX64.EFI; FAT32 contents inspected; kernel SHA256 matches build)
- [x] QEMU run script (`make run` / `make run-headless`) — requires QEMU/OVMF
- [x] QEMU smoke test script (`tests/integration/qemu_smoke.py` + `make qemu-smoke`) — ready; skips gracefully when QEMU/OVMF missing
- [ ] Boot in QEMU via UEFI + Limine (**BLOCKED**: no `qemu-system-x86_64`/OVMF in environment)
- [ ] Verify diagnostic output in QEMU (**BLOCKED**)
- [ ] Invalid boot configuration tests (**BLOCKED**)

Acceptance criteria (phase): OS boots in QEMU through UEFI, enters the actual kernel, reads boot information, and prints verifiable diagnostic output.
Current blocker: B-001/B-002. Runtime evidence is required before marking VERIFIED.

### Phase 2 — CPU Architecture and Interrupts
**Status:** NOT STARTED

Planned scope: GDT, IDT, ISR/IRQ stubs, PIC/APIC, timer (PIT/HPET/APIC timer), CPU feature detection, per-CPU groundwork, panic/exception diagnostics. SMP deferred until single-core path is reliable.

### Phase 3 — Memory Management
**Status:** NOT STARTED

Planned scope: physical memory manager, virtual memory manager, paging, kernel heap, memory map/protection APIs, OOM handling, memory diagnostics.

### Phase 4 — Hardware Abstraction and Drivers
**Status:** NOT STARTED

Planned scope: device model, PCI enumeration, serial/timer/keyboard/RTC/console drivers, ACPI foundations, block-device interface, USB/network architecture.

### Phase 5 — Process and Thread Management
**Status:** NOT STARTED

Planned scope: processes/threads, context switching, scheduler, syscalls for process lifecycle, IPC basics, signals, resource accounting.

### Phase 6 — Filesystem and Storage
**Status:** NOT STARTED

Planned scope: VFS, initramfs, FAT32, ext2 (later), block device integration, mount management, file permissions/metadata.

### Phase 7 — User Space, System Calls, and Libraries
**Status:** NOT STARTED

Planned scope: syscall ABI, ring 3 entry, ELF loader, init process, minimal libc/runtime, core process syscalls.

### Phase 8 — Terminal and Custom Shell
**Status:** NOT STARTED

Planned scope: interactive shell, line editing, history, tab completion, pipes/redirection, jobs, scripting basics.

### Phase 9 — Core Utilities
**Status:** NOT STARTED

Planned scope: essential file/process/text/system/network/admin utilities (real implementations or carefully ported tools).

### Phase 10 — Networking
**Status:** NOT STARTED

Planned scope: Ethernet, ARP, IPv4, ICMP, UDP, TCP, DHCP, DNS, sockets, HTTP/TLS (staged).

### Phase 11 — Package Manager and Software Repositories
**Status:** NOT STARTED

Planned scope: package format, install/remove/upgrade, dependency resolution, signed indexes, rollback.

### Phase 12 — User Accounts and Security
**Status:** NOT STARTED

Planned scope: users/groups, authentication, password hashing, permissions, privilege separation, capabilities, auditing.

### Phase 13 — Service Manager and System Initialization
**Status:** NOT STARTED

Planned scope: init/service supervision, dependency ordering, service control CLI, logging, restart policies.

### Phase 14 — System Utilities and Administration
**Status:** NOT STARTED

Planned scope: monitoring, diagnostics, backup/restore tools, configuration management, power management.

### Phase 15 — Terminal Application Ecosystem
**Status:** NOT STARTED

Planned scope: editor, file manager, monitor, calculator, archive manager, docs/browser tooling, and other terminal apps.

### Phase 16 — Developer Experience
**Status:** NOT STARTED

Planned scope: native toolchain/ports, SDK, debug/profiling/tracing tools, dev workflow commands.

### Phase 17 — Reliability, Recovery, and Backups
**Status:** NOT STARTED

Planned scope: recovery mode, backup/restore, persistent crash logs, rollback, rescue media.

### Phase 18 — Internationalization and Terminal Polish
**Status:** NOT STARTED

Planned scope: UTF-8/Unicode handling, keymaps, locales, themes, virtual terminals, accessibility.

### Phase 19 — Installer, Release Engineering, and Stable Release
**Status:** NOT STARTED

Planned scope: installer, release artifacts/signing/checksums, upgrade path, stable release criteria.

### Phase 20 — Long-Term Maintenance and Expansion
**Status:** NOT STARTED

Planned scope: ongoing hardware/support/security/performance/ecosystem maintenance after stable release.

## Risk / blocker register

| ID | Blocker | Impact | Mitigation |
|---|---|---|---|
| B-001 | No `qemu-system-x86_64` in environment; cannot install from Debian mirrors (not in allowed hosts) | Cannot run QEMU boot/integration tests here | Build/ELF/host-unit tests now; provide `make run`; run QEMU in a properly provisioned environment. |
| B-002 | No OVMF firmware in environment | Cannot perform UEFI boot test | Fetch `rust-osdev/ovmf-prebuilt` (GitHub, allowed) when QEMU is available; document path. |
| B-003 | No `xorriso`/`mtools` | Cannot use standard ISO/FAT tooling | Pure-Python GPT+FAT32 image builder (`tools/build/make_image.py`) generates bootable disk images. |
| B-004 | No `nasm` | Cannot use NASM syntax assembly | Use GNU assembler (GAS/`.S`) which is installed and fully capable. |
| B-005 | No Rust toolchain installed | Rust components deferred | Use C/assembly for all current phases; add Rust only when toolchain is available and justified. |
