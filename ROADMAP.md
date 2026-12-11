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

- **Active phase:** Phase 5 groundwork (scheduler/kernel threads QEMU-verified) while Phase 4 remains IN DEVELOPMENT (USB/network and broader ACPI use still pending)
- **Last completed phase:** Phase 3 — VERIFIED (QEMU/OVMF serial evidence: PMM/VMM/heap init, self-tests passed, `MYOS: phase3 ok`; see dev log)
- **Repository state:** builds a freestanding x86_64 kernel ELF with Phase 2/3 baselines plus Phase 4 driver-foundation work (ACPI RSDP/RSDT/XSDT + MADT/HPET/MCFG/FADT parsing, PCI enumeration with optional ECAM/MMCONFIG config access, CMOS RTC, PS/2 keyboard IRQ1 driver, VGA text-mode console, IOAPIC/LAPIC routing groundwork, minimal device registry, block-device interface, virtio-blk legacy PCI driver, HPET counter MMIO probe, ACPI PM-timer probe, kernel debug prompt) and Phase 5 scheduler groundwork (kernel task structs, round-robin scheduler, timer-driven preemption hook, kernel thread demo). Host-side + image-builder tests pass. Phase 1, 2, and 3 are VERIFIED from user-run QEMU/OVMF serial logs. Phase 4 baseline/routing/block/ACPI slices are QEMU-verified as recorded below. Phase 5 scheduler/kernel-thread demo is QEMU-verified (2026-12-11, BIOS/SeaBIOS: interleaved demo threads, clean exits, system stable).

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
**Status:** VERIFIED (2026-12-10, user-provided QEMU/OVMF serial log on WSL2/Windows 11)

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
- [x] Boot in QEMU via UEFI + Limine — VERIFIED (Limine 8.7.0 loaded kernel, base revision 2, 5 requests)
- [x] Verify diagnostic output in QEMU — VERIFIED (serial log shows bootloader, phys/virt base, HHDM, memory map, `MYOS: boot ok`)
- [ ] Invalid boot configuration tests (deferred follow-up)

Acceptance criteria (phase): OS boots in QEMU through UEFI, enters the actual kernel, reads boot information, and prints verifiable diagnostic output. **MET** (user-provided QEMU serial log).

### Phase 2 — CPU Architecture and Interrupts
**Status:** VERIFIED (2026-12-10, user-provided QEMU/OVMF serial log on WSL2/Windows 11)

Scope:
- [x] GDT with kernel/user segments + TSS (IST1 for double fault)
- [x] IDT with 256 gates (exception + IRQ stubs)
- [x] ISR/IRQ assembly stubs and common C dispatch
- [x] CPU exception handler/diagnostics (vector name, registers, CR2 for #PF; halt on fatal)
- [x] PIC (8259) remap/mask/EOI (IRQ0-15 -> vectors 32-47)
- [x] PIT timer driver (IRQ0, configurable Hz; tick counter)
- [x] CPU feature detection (CPUID vendor/brand/features; MSR helpers)
- [x] Local APIC detection/MSR enable groundwork (MMIO register access deferred until MMIO mapping policy is explicit)
- [x] IOAPIC address recording groundwork (MMIO probe/routing deferred; requires ACPI MADT)
- [x] Per-CPU groundwork (BSP percpu struct + GS base MSR)
- [x] Minimal context-switch primitive (`context_switch.S`, callee-saved stack swap)
- [x] Kernel kprintf/ksnprintf (serial+console)
- [x] In-kernel self-tests: breakpoint exception (`int3`) resumes; PIT IRQ ticks observed under `sti`
- [x] Host-side ksnprintf unit test
- [x] Build + host tests pass in sandbox
- [x] QEMU runtime verification of exception + timer IRQ behavior — VERIFIED (user-provided QEMU/OVMF serial log)
- [ ] APIC timer / HPET / IOAPIC IRQ routing (deferred; requires MMIO mapping + ACPI/MADT)
- [ ] SMP (deferred until single-core path is reliable)

Acceptance criteria (phase target): CPU exception and timer interrupt handling work in QEMU. **MET** (user-provided QEMU/OVMF serial log).

Evidence (sandbox, 2026-12-10):
- `make clean && make && make test` EXIT 0 (host tests pass: harness/string/console/printf cases + image builder test).
- `build/kernel.elf` links with Phase 2 symbols (`gdt_init/idt_init/isr_dispatch/pit_init/cpu_init/lapic_init/ioapic_init/context_switch/isr_stub_table`).

Evidence (user QEMU/OVMF, WSL2 Ubuntu on Windows 11, 2026-12-10):
- Boot: Limine 8.7.0 loaded `kernel.elf` (phys `0xfe01000`, virt `0xffffffff80000000`, entry `0xffffffff80001000`), `MYOS: boot ok`.
- CPU: `AuthenticAMD family=15 model=107 stepping=1`, `QEMU Virtual CPU version 2.5+`, features `apic=yes x2apic=no msr=yes tsc=yes sse2=yes`.
- GDT/IDT/PIC/PIT init logged: `GDT loaded`, `IDT loaded (256 gates)`, `PIC remapped to vectors 32-47 and masked`, `PIT initialized at 100 Hz`.
- APIC/IOAPIC groundwork logged: LAPIC detected `phys=0xfee00000 msr_enabled=yes (MMIO deferred)`; IOAPIC fallback `0xfec00000` recorded (not probed).
- Exception handling verified: `[EXCEPTION] Breakpoint (#BP) at rip=0xffffffff800024bb` followed by `[selftest] breakpoint handled; resumed execution`.
- Timer IRQ handling verified: `[selftest] PIT ticks observed: 10 (ok)`.
- Completion marker: `MYOS: phase2 ok` then clean halt.

### Phase 3 — Memory Management
**Status:** VERIFIED (2026-12-10, user-provided QEMU/OVMF serial log on WSL2/Windows 11)

Scope:
- [x] Physical memory manager (PMM) bitmap allocator (4KiB frames, Limine USABLE memmap regions)
- [x] PMM reserves low memory + kernel image; bootloader-reclaimable left reserved for now
- [x] Virtual memory manager (VMM) 4-level x86_64 paging (PML4/PDPT/PD/PT)
- [x] Kernel page table build + CR3 switch (kernel mapped, HHDM first 4GiB mapped via 2MiB pages, framebuffer range mapped)
- [x] Kernel heap (`kmalloc`/`kfree`/`kzalloc`, first-fit, coalescing, grows by mapping PMM frames)
- [x] Memory diagnostics (PMM/heap totals/free/used printed)
- [x] In-kernel self-tests: PMM alloc/free + frame R/W via HHDM; VMM map/write/read/unmap; kmalloc/kzalloc/large alloc
- [x] Host-side PMM unit test
- [x] Build + host tests pass in sandbox
- [x] QEMU runtime verification (`MYOS: phase3 ok`) — VERIFIED (user-provided QEMU/OVMF serial log)
- [ ] OOM policy hardening / broader allocation failure handling (partial; basic OOM paths return NULL/log)
- [ ] Memory protection APIs / W^X / guard pages (deferred)
- [ ] Full memory-map edge-case validation beyond QEMU smoke (deferred)

Acceptance criteria (phase target): kernel can manage physical/virtual memory and provide a working kernel heap with diagnostics. **MET** (user-provided QEMU/OVMF serial log).

Evidence (sandbox, 2026-12-10):
- `make clean && make && make test` EXIT 0 (includes new `test_pmm`: 5 cases, 118 assertions).
- `build/kernel.elf` links Phase 3 symbols (`pmm_init/pmm_alloc_frame/vmm_init/vmm_map_page/kmalloc/kfree/heap_init`).

Evidence (user QEMU/OVMF, WSL2 Ubuntu on Windows 11, 2026-12-10):
- Smoke test: `SMOKE TEST PASS: marker found: MYOS: phase3 ok` (`phase2 marker found` also reported).
- PMM: `managed=1048576 frames (4096 MiB), free=63509 frames (248 MiB), used=985067 frames`.
- VMM: `switched to kernel PML4 at phys=0x100000 (HHDM 4GiB mapped, kernel mapped)`.
- Heap: `initialized base=0xffff900000000000 mapped=2048 KiB max=16384 KiB`.
- Self-tests: `PMM alloc/free ok (3 frames)`, `VMM map/write/read ok (va=0xffffa00000001000 -> pa=0x30c000)`, `kmalloc/kzalloc ok`, `large kmalloc ok`.
- Diagnostics: `pmm total=4096 MiB free=246 MiB used=3849 MiB`, `heap total=2097120 bytes free=2097120 bytes used=0 bytes`.
- Completion: `MYOS: phase3 ok` then clean halt.

### Phase 4 — Hardware Abstraction and Drivers
**Status:** IN DEVELOPMENT (2026-12-10 baseline slice QEMU-verified; 2026-12-11 MADT/APIC routing + device registry + keyboard echo + virtio-blk block + HPET/MCFG/ECAM + FADT/PM-timer slices QEMU-verified)

Planned scope: device model, PCI enumeration, serial/timer/keyboard/RTC/console drivers, ACPI foundations, block-device interface, USB/network architecture.

Completed slices:
- [x] ACPI foundation: Limine RSDP request + RSDP/RSDT/XSDT validation and table-signature listing
- [x] PCI enumeration (mechanism #1 config-space reads), device listing
- [x] CMOS RTC read/print
- [x] PS/2 keyboard driver (IRQ1, scancode set 1, ring buffer/key events)
- [x] VGA text-mode console (0xB8000, 80x25, mirrored from kernel console output; visible in BIOS/VGA-text boot)
- [x] Port I/O helpers extended (`inw/outw/inl/outl`)
- [x] Boot-path wiring + diagnostics (`MYOS: phase4 ok` marker)
- [x] QEMU runtime verification (baseline slice, `MYOS: phase4 ok`) — VERIFIED (user-run QEMU BIOS/SeaBIOS serial log, 2026-12-10; VGA text output visually confirmed in QEMU window)
- [x] ACPI MADT parsing (LAPIC/IOAPIC/ISO entries) + IRQ source override resolution (host-tested)
- [x] IOAPIC+LAPIC routing groundwork (IOAPIC redirection for PIT/keyboard, LAPIC enable/EOI, PIC fallback/disable path)
- [x] Minimal device/driver registry (register/list/dump; host-tested)
- [x] Minimal in-kernel PS/2 keyboard interactive echo loop (VGA/serial) for runtime keypress proof
- [x] QEMU runtime verification of MADT/APIC routing + keyboard interactive echo — VERIFIED (user-run QEMU OVMF smoke `MYOS: phase4 ok` + BIOS/SeaBIOS interactive run, 2026-12-11; typed keys echoed in QEMU window)
- [x] Block-device interface (minimal register/read/write API; host-tested)
- [x] Virtio-blk legacy PCI driver (polling, single-sector read/write) + boot-time LBA0 read self-test when device present
- [x] QEMU runtime verification of virtio-blk block read (`MYOS: block ok` with attached test disk) — VERIFIED (user-run QEMU BIOS/SeaBIOS, 2026-12-11; queue size 256, LBA0 sig `55 AA`, first8 `MYOSBLK!`)
- [x] HPET ACPI table parsing + MMIO counter probe (host-tested)
- [x] MCFG ACPI table parsing + PCI ECAM/MMCONFIG config-access path (host-tested)
- [x] QEMU runtime verification of HPET/MCFG/ECAM boot logs — VERIFIED (user-run QEMU OVMF smoke + BIOS/SeaBIOS interactive, 2026-12-11; HPET counter advancing; MCFG ECAM enabled at 0xE0000000 on OVMF / 0xB0000000 on SeaBIOS; PCI enumeration and virtio-blk still working)
- [x] FADT (FACP) parsing + PM-timer info/probe (host-tested)
- [x] QEMU runtime verification of FADT/PM-timer boot logs — VERIFIED (user-run QEMU OVMF smoke + BIOS/SeaBIOS interactive, 2026-12-11; FADT parsed, PM timer 24-bit counter advancing at 0x608)
- [ ] USB/network architecture
- [x] ACPI reset helper (FADT reset register + 8042/triple-fault fallback; host-built; reboot path not manually exercised in QEMU)
- [x] Minimal kernel debug prompt (post-boot commands; QEMU-verified 2026-12-11: help/clear/uptime/mem observed in BIOS run)
- [ ] Broader ACPI table use beyond MADT/HPET/MCFG/FADT (e.g. HPET timer programming, richer ACPI reset/shutdown flows, AML/power management)

Acceptance criteria (phase target): not yet fully met (phase scope remains in progress). Baseline, MADT/APIC routing + keyboard echo, virtio-blk block, HPET/MCFG/ECAM, and FADT/PM-timer slices are QEMU-verified; debug prompt QEMU-verified (reboot command path not manually exercised); USB/network and broader ACPI use remain.

### Phase 5 — Process and Thread Management
**Status:** IN DEVELOPMENT (groundwork started 2026-12-12; scheduler/thread demo QEMU-verified)

Planned scope: processes/threads, context switching, scheduler, syscalls for process lifecycle, IPC basics, signals, resource accounting.

Completed groundwork:
- [x] Kernel task/thread struct + fixed task table (`kernel/include/kernel/task.h`)
- [x] Round-robin kernel scheduler (`kernel/core/sched.c`): init, create kernel thread, yield, sleep-ticks, timer-tick preemption hook
- [x] Bootstrap task (current kernel/debug prompt context) registered as task 0
- [x] Kernel thread stack allocation via kmalloc + initial context frame for `context_switch`
- [x] PIT IRQ0 post-EOI scheduler hook (`sched_tick`) in ISR dispatch
- [x] Demo kernel threads (A/B) to prove scheduling/preemption
- [x] QEMU runtime verification of scheduler/thread demo — VERIFIED (user-run QEMU BIOS/SeaBIOS, 2026-12-11; interleaved `[task A]`/`[task B]` output, clean exits, no crash)
- [x] Console output guard (code present, needs QEMU confirmation): `kprintf` IRQ-save spinlock to prevent garbled serial/console interleaving during preemption
- [x] Idle-task scheduler fallback + `tasks` debug command (`sched_dump`) (code present, needs QEMU confirmation)
- [x] Process-model groundwork (code present, needs QEMU confirmation): fixed process table (`kernel/core/process.c`, `kernel/include/kernel/process.h`) with PID/name/state/kind/PML4 placeholder, bootstrap kernel process registration, `ps` debug command
- [x] Task<->process linkage groundwork (code present, needs QEMU confirmation): kernel threads get process records/PIDs (`task.pid`), scheduler exit marks owning process zombie; syscall ID/dispatch groundwork (`kernel/core/syscall.c`, `kernel/include/kernel/syscall.h`) for exit/yield/getpid/sleep/debug_write (no ring-3 entry yet)

Pending:
- [ ] Per-process resource accounting / wait-reap semantics (process lifecycle beyond minimal zombie marking)
- [ ] Real process address-space management (per-process PML4, kernel/user mappings, CR3 switching)
- [ ] User-mode threads/processes (ring 3), TSS/RSP0 user-entry groundwork
- [ ] Syscalls for process lifecycle (fork/exec/exit/wait/yield/sleep) and syscall ABI
- [ ] IPC basics, signals, resource accounting
- [ ] Scheduler hardening (priorities, SMP readiness, wait queues/blocking I/O integration)

Acceptance criteria (phase target): not met (groundwork only).

### Phase 6 — Filesystem and Storage
**Status:** IN DEVELOPMENT (groundwork started 2026-12-12)

Planned scope: VFS, initramfs, FAT32, ext2 (later), block device integration, mount management, file permissions/metadata.

Completed groundwork:
- [x] Minimal in-memory VFS/ramfs core (`kernel/core/vfs.c`, `kernel/include/kernel/vfs.h`): root mount, mkdir/create/lookup/read/write/readdir/unlink/stat, FD-style open/close/read/write/seek/stat
- [x] Boot-time ramfs seed (`/bin`, `/etc`, `/dev`, `/tmp`, `/etc/motd`) and debug `ls` command
- [x] Host-side VFS unit test (`tests/host/test_vfs.c`) — PASS
- [x] Minimal FAT32 read-only groundwork (`kernel/core/fat32.c`, `kernel/include/kernel/fat32.h`): mount BPB parse, root/dir lookup, file read by cluster chain (8.3 names, no LFN/write) — host-tested
- [x] Host-side FAT32 unit test (`tests/host/test_fat32.c`) — PASS

Pending:
- [ ] Real VFS mount table / node ops abstraction for multiple FS backends
- [ ] initramfs packaging/loading from boot modules
- [ ] FAT32 driver (read/write) over block device
- [ ] Block-device integration beyond virtio-blk proof read
- [ ] File permissions/metadata/ownership model
- [ ] Persistence + fsck/recovery hooks

### Phase 7 — User Space, System Calls, and Libraries
**Status:** IN DEVELOPMENT (groundwork started 2026-12-12)

Planned scope: syscall ABI, ring 3 entry, ELF loader, init process, minimal libc/runtime, core process syscalls.

Completed groundwork:
- [x] Syscall ID/dispatch table groundwork (`kernel/core/syscall.c`, `kernel/include/kernel/syscall.h`) — kernel-side dispatch for basic IDs (no ring-3 entry)
- [x] Minimal ELF64 parser/loader groundwork (`kernel/core/elf.c`, `kernel/include/kernel/elf.h`): validate ELF64 x86_64 headers, PT_LOAD segment copy/BSS zero-fill via map callback — host-tested

Pending:
- [ ] Ring 3 entry / user-mode GDT/TSS/SYSCALL wiring
- [ ] SYSCALL/SYSRET (or int 0x80) entry path + user/kernel stack switching
- [ ] Per-process user address space + ELF loading into user mappings
- [ ] Stable syscall ABI + userland wrappers
- [ ] init process / PID 1 bootstrap
- [ ] Minimal libc/runtime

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
