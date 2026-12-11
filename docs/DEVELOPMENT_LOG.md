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
- Limine boot config (`boot/limine/limine.conf`).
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

## 2026-12-10 — Phase 1 (Bootloader and Kernel Entry) — in-progress work

### Session context
- Branch: `arena/31bfd976-myos`
- Starting point: Phase 0 commit `47483de` (foundation + kernel skeleton present)

### What was done
- Fetched Limine v8.x-binary from GitHub (`make limine`) — confirmed real boot files present (`BOOTX64.EFI` 249856 bytes, `limine-bios.sys`, etc.).
- Built a real bootable image (`make image`) with:
  - `EFI/BOOT/BOOTX64.EFI` (Limine v8 UEFI loader)
  - `boot/limine/kernel.elf` (MyOS kernel)
  - `limine.conf` copied to `boot/limine/`, `EFI/BOOT/`, and ESP root
- Verified image contents by parsing GPT+FAT32 structures: all expected files present; kernel SHA256 in image matches `build/kernel.elf`.
- Added QEMU smoke test script `tests/integration/qemu_smoke.py` and wired `make qemu-smoke` to use it (polls serial log for `MYOS: boot ok`, graceful SKIP when QEMU/OVMF missing).
- Hardened serial driver: bounded TX wait timeout (prevents infinite hang on missing/broken UART); disables serial output after timeout.
- Hardened framebuffer init: rejects non-RGB framebuffer memory model.

### Build/test results
- `make clean && make` — PASS.
- `make test` — PASS (32 cases, 4124 assertions, 0 failures; includes image builder test).
- `make limine` — PASS (cloned v8.x-binary, built limine host tool).
- `make image` — PASS (64 MiB GPT+FAT32 image produced; contents verified).
- `make qemu-smoke` — SKIP (no `qemu-system-x86_64` in environment; blocker B-001).

### Known limitations / blockers
- B-001: no `qemu-system-x86_64` in this environment; cannot install from apt (mirrors not in allowed hosts) and no suitable static binary found on allowed hosts.
- B-002: no OVMF firmware locally.
- Phase 1 acceptance criterion requires actual QEMU UEFI boot evidence; cannot be marked VERIFIED until boot log is captured.

### Next steps
1. Run `make qemu-smoke` on a host with `qemu-system-x86_64` + OVMF (and Limine files).
2. Capture serial log showing `MYOS: boot ok` and memory-map diagnostics.
3. Fix any runtime boot issues discovered.
4. Add negative/invalid-config boot test cases (bad config path / missing kernel) where practical.
5. Mark Phase 1 VERIFIED only with runtime evidence, then start Phase 2 (GDT/IDT/exceptions/IRQs).

## 2026-12-10 — Phase 1 boot verification (user-provided evidence)

### Evidence
- User ran MyOS in QEMU (UEFI/OVMF, headless serial) on Windows 11 + WSL2 Ubuntu.
- Serial log confirmed:
  - Limine 8.7.0 loaded `boot():/boot/limine/kernel.elf`
  - Physical base `0xfe0e000`, virtual base `0xffffffff80000000`, entry `0xffffffff80001000`
  - Base revision 2, 5 requests, HHDM top `0x100000000`
  - Kernel serial initialized, boot info printed (bootloader, addresses, HHDM, memory map)
  - `MYOS: boot ok` then halt

### Fix applied during verification
- Renamed boot config to `limine.conf` (new Limine v8 format filename) and added minimal FAT32 LFN support in `tools/build/make_image.py`.
- Reason: Limine v8 warns/delays when a `.cfg` filename is used with the new config format; in headless QEMU the key-dismiss prompt was not dismissible via terminal stdin.

### Status
- Phase 1 acceptance criteria met (UEFI boot + kernel entry + boot info diagnostics verified).
- Remaining small follow-up: invalid boot-config negative tests.

## 2026-12-10 — Phase 2 (CPU/Interrupts baseline) — implemented, QEMU runtime blocked

### Session context
- Branch: `arena/be18c2bb-myos` (base `91af260`, Phase 1 verified)
- Starting point: commit `390d53c` (Phase 1 docs marked verified)

### What was done
- Added Phase 2 kernel CPU/interrupt groundwork (real code, wired into build):
  - `kernel/arch/x86_64/gdt.c` + `gdt_load.S`: GDT (null/kernel code+data/user data+code/TSS) and TSS (IST1 for double fault), `lgdt`/segment reload/`ltr`.
  - `kernel/arch/x86_64/idt.c` + `isr_stubs.S` + `isr.c`: 256 IDT gates, 256 ASM ISR/IRQ stubs, common C dispatch, exception names/diagnostics (register dump, CR2 for #PF), fatal-halt policy, breakpoint returns for self-test.
  - `kernel/arch/x86_64/pic.c`: 8259 PIC remap to vectors 32-47, mask/unmask, EOI, cascade handling.
  - `kernel/arch/x86_64/pit.c`: PIT channel 0 periodic IRQ0 handler + tick counter (default 100 Hz in init).
  - `kernel/arch/x86_64/cpu.c`: CPUID vendor/brand/feature detection and MSR/CR helpers.
  - `kernel/arch/x86_64/apic.c`: LAPIC detection and IA32_APIC_BASE MSR enable check (MMIO register access intentionally deferred).
  - `kernel/arch/x86_64/ioapic.c`: IOAPIC address recording groundwork (MMIO probe/routing intentionally deferred; ACPI MADT needed).
  - `kernel/arch/x86_64/percpu.c`: BSP per-CPU struct and GS_BASE MSR setup.
  - `kernel/arch/x86_64/context_switch.S`: minimal callee-saved context switch primitive.
  - `kernel/lib/printf.c` + `kernel/include/kernel/printf.h`: minimal `kprintf`/`ksnprintf`.
- Wired Phase 2 init into `kmain()` (`kernel/arch/x86_64/boot.c`) after Phase 1 diagnostics:
  `cpu_init -> gdt_init -> idt_init -> pic_init -> pit_init(100) -> lapic_init -> ioapic_init -> percpu_init -> int3 self-test -> STI+PIT tick observation -> CLI -> "MYOS: phase2 ok" (or fail marker)`.
- Added host test `tests/host/test_printf.c` and wired it into `make test`.
- Updated `tests/integration/qemu_smoke.py` to support `--marker` and to report `MYOS: phase2 ok` presence (default required marker remains `MYOS: boot ok`).
- Updated docs (`README.md`, `ROADMAP.md`, `docs/KERNEL.md`, `docs/KNOWN_LIMITATIONS.md`, `CHANGELOG.md`).

### Safety/deferral decisions made during implementation
- LAPIC/IOAPIC MMIO register reads/writes were deferred. Limine HHDM guarantees coverage for memory-map regions, not arbitrary MMIO; without an explicit MMIO mapping policy/paging control, MMIO probing risks a page fault. MSR detection/address recording is kept as real groundwork.
- ISR frame struct was limited to ring-0 entry fields (no SS/RSP) because CPU pushes SS/RSP only on privilege change; the stub already handles iretq correctly for both cases.
- Stack alignment is forced before `isr_dispatch` call in the common ISR stub (SysV ABI safety).

### Build/test results (sandbox)
- `make clean && make` — PASS.
- `make test` — PASS (host tests pass, including printf; image builder test passes).
- `make verify` — PASS (ELF64, entry/symbols/LOAD segments confirmed; Phase 2 symbols present).
- `make qemu-smoke` — **SKIP** (no `qemu-system-x86_64`, no OVMF; B-001/B-002).

### Not verified (honest)
- No QEMU runtime evidence for Phase 2 in this sandbox. The `int3` + PIT IRQ self-test path is wired in code but has not been executed under QEMU here.
- APIC timer/HPET/IOAPIC IRQ routing not implemented.
- SMP not implemented.

### Next steps
1. Run on a QEMU+OVMF host: `make clean && make && make image && make qemu-smoke` (or run manually and capture serial log). For Phase 2 evidence prefer `python3 tests/integration/qemu_smoke.py --image dist/myos.img --ovmf /path/to/OVMF_CODE_4M.fd --serial-log /tmp/myos-serial.log --marker "MYOS: phase2 ok"`.
2. Confirm serial log shows: GDT/IDT/PIC/PIT init lines, CPU feature line, breakpoint handled, PIT ticks observed, `MYOS: phase2 ok`.
3. If timer IRQ is not observed in QEMU, debug PIC/IRQ path before marking Phase 2 verified.
4. After runtime evidence, mark Phase 2 VERIFIED and start Phase 3 (physical/virtual memory manager).

## 2026-12-10 — Phase 2 QEMU runtime verification (user-provided evidence)

### Evidence
- User ran MyOS in QEMU (UEFI/OVMF, headless serial) on Windows 11 + WSL2 Ubuntu.
- Command used (from user report): `make run-headless OVMF=/usr/share/OVMF/OVMF_CODE_4M.fd` after `make clean && make && make image`.

Key serial evidence (user-provided):
- Boot/Phase 1: Limine 8.7.0 loaded kernel (phys `0xfe01000`, virt `0xffffffff80000000`, entry `0xffffffff80001000`), memory map printed, `MYOS: boot ok`.
- CPU detection: `vendor=AuthenticAMD family=15 model=107 stepping=1`, `brand=QEMU Virtual CPU version 2.5+`, `features: apic=yes x2apic=no msr=yes tsc=yes sse2=yes`.
- Subsystem init: `[gdt] GDT loaded (kernel/user segments + TSS)`, `[idt] IDT loaded (256 gates)`, `[pic] PIC remapped to vectors 32-47 and masked`, `[pit] PIT initialized at 100 Hz`.
- APIC/IOAPIC groundwork: `[apic] LAPIC detected phys=0xfee00000 msr_enabled=yes (MMIO deferred)`, `[ioapic] no MADT address yet; using fallback 0xfec00000 (not probed)`, `[ioapic] mapped at virt=0xffff8000fec00000 (deferred probe/routing)`, `[cpu] percpu initialized (bsp index=0)`.
- Exception handling: `[EXCEPTION] Breakpoint (#BP) at rip=0xffffffff800024bb` followed by `[selftest] breakpoint handled; resumed execution`.
- Timer IRQ handling: `[selftest] enabling interrupts for timer tick test...` then `[selftest] PIT ticks observed: 10 (ok)`.
- Completion: `MYOS: phase2 ok` and `Halting (scheduler not implemented yet).`

### Status
- Phase 2 acceptance target met: CPU exception and timer interrupt handling work in QEMU.
- Phase 2 marked **VERIFIED** (user-provided QEMU/OVMF serial log).
- Deferred (not required for this baseline): APIC timer/HPET, IOAPIC MMIO routing/ACPI MADT, SMP, full paging/MMIO mapping policy.

### Next steps
1. Start Phase 3 (Memory Management): physical memory manager from Limine memory map, paging/virtual memory manager, kernel heap, memory diagnostics.
2. Keep MMIO mapping policy explicit before enabling LAPIC/IOAPIC MMIO register access.

## 2026-12-10 — Phase 3 (Memory Management baseline) — implemented, QEMU runtime pending

### Session context
- Branch: `arena/025e17e7-myos` (from `e25dfd1` / main, which contains verified Phase 1/2)
- Starting point: Phase 2 VERIFIED.

### What was done
- Added PMM bitmap allocator (`kernel/mm/pmm.c`, `kernel/include/kernel/pmm.h`):
  - 4KiB frame bitmap (static BSS, capped at 4GiB managed range).
  - Initializes from Limine memory map: frees only USABLE regions, reserves <1MiB and kernel image.
  - Bootloader-reclaimable intentionally left reserved for now.
  - APIs: `pmm_init/alloc_frame/free_frame/alloc_frames/free_frames`, counters.
- Added VMM 4-level paging (`kernel/arch/x86_64/vmm.c`, `kernel/include/kernel/vmm.h`):
  - Builds a new PML4 using PMM-allocated page tables.
  - Maps kernel image (4KiB pages), HHDM first 4GiB (2MiB pages), framebuffer memmap range defensively.
  - Switches CR3 to kernel PML4.
  - APIs: `vmm_init/map_page/map_2mb/unmap_page/virt_to_phys`.
- Added kernel heap (`kernel/mm/heap.c`, `kernel/include/kernel/heap.h`):
  - `kmalloc/kfree/kzalloc` first-fit allocator with coalescing.
  - Grows by allocating/mapping PMM frames into a dedicated higher-half range (`0xFFFF900000000000`, initial 2MiB, max 16MiB).
- Wired Phase 3 into `kmain()` after Phase 2: PMM -> VMM -> heap -> self-tests -> `MYOS: phase3 ok`.
- In-kernel self-tests: PMM alloc/free + HHDM frame R/W + free-count restoration; VMM map/write/read/unmap; kmalloc/kzalloc/large alloc.
- Added host PMM unit test (`tests/host/test_pmm.c`) and wired into `make test`.

### Build/test results (sandbox)
- `make clean && make` — PASS.
- `make test` — PASS (existing harness/string/console/printf tests pass; new `test_pmm`: 5 cases, 118 assertions; image builder test PASS).
- QEMU runtime verification — **NOT RUN** in sandbox (no `qemu-system-x86_64`, no OVMF; B-001/B-002).

### Not verified (honest)
- No QEMU runtime evidence for Phase 3 in this sandbox. CR3 switch / VMM mappings / heap runtime behavior must be confirmed in QEMU.
- No W^X/guard pages/user address spaces yet.
- No OOM recovery policy beyond NULL/log.

### Next steps
1. Run on a QEMU+OVMF host:
   `make clean && make && make image && python3 tests/integration/qemu_smoke.py --image dist/myos.img --ovmf /usr/share/OVMF/OVMF_CODE_4M.fd --serial-log /tmp/myos-serial.log --marker "MYOS: phase3 ok"`.
2. Confirm serial log shows PMM init counts, VMM CR3 switch, heap init, PMM/VMM/heap self-tests, and `MYOS: phase3 ok`.
3. If it triple-faults/resets before `phase3 ok`, debug VMM mappings (kernel/HHDM/framebuffer/stack) first.
4. After QEMU evidence, mark Phase 3 VERIFIED and proceed to Phase 4 (Hardware Abstraction and Drivers) planning/implementation.

## 2026-12-10 — Phase 3 QEMU runtime verification (user-provided evidence)

### Evidence
- User ran Phase 3 QEMU smoke on Windows 11 + WSL2 Ubuntu.
- Command used (from user report): `python3 tests/integration/qemu_smoke.py --image dist/myos.img --ovmf /usr/share/OVMF/OVMF_CODE_4M.fd --serial-log /tmp/myos-serial.log --marker "MYOS: phase3 ok"` after `make clean && make && make image`.

Key serial evidence (user-provided):
- Smoke result: `SMOKE TEST PASS: marker found: MYOS: phase3 ok` (Phase 2 marker also found).
- PMM: `[pmm] managed=1048576 frames (4096 MiB), free=63509 frames (248 MiB), used=985067 frames`
- VMM: `[vmm] switched to kernel PML4 at phys=0x100000 (HHDM 4GiB mapped, kernel mapped)`
- Heap: `[heap] initialized base=0xffff900000000000 mapped=2048 KiB max=16384 KiB`
- Self-tests: `[selftest] PMM alloc/free ok (3 frames)`, `[selftest] VMM map/write/read ok (va=0xffffa00000001000 -> pa=0x30c000)`, `[selftest] kmalloc/kzalloc ok`, `[selftest] large kmalloc ok`
- Diagnostics: `[pmm] total=4096 MiB free=246 MiB used=3849 MiB`, `[heap] total=2097120 bytes free=2097120 bytes used=0 bytes`
- Completion: `MYOS: phase3 ok` then `Halting (scheduler not implemented yet).`

### Status
- Phase 3 acceptance target met: kernel manages physical/virtual memory and provides a working kernel heap with diagnostics (verified in QEMU).
- Phase 3 marked **VERIFIED** (user-provided QEMU/OVMF serial log).

### Next steps
1. Start Phase 4 (Hardware Abstraction and Drivers): device model, PCI enumeration, keyboard input, RTC, improved console, ACPI foundations.
2. Keep MMIO mapping policy explicit before using LAPIC/IOAPIC MMIO beyond current groundwork.

## 2026-12-10 — Phase 4 (Hardware/Drivers baseline slice) — IN DEVELOPMENT

### Session context
- Branch: `arena/161153f3-myos` (from `ef38253` / main, which contains verified Phase 1/2/3)
- Starting point: Phase 3 VERIFIED.

### What was done (slice)
- Added ACPI foundation (`kernel/arch/x86_64/acpi.c`, `kernel/include/kernel/acpi.h`):
  - Added Limine RSDP request in boot.c and captured `rsdp_addr` in `boot_info`.
  - Validates RSDP signature/checksum, locates RSDT/XSDT, validates table checksum, lists ACPI table signatures.
- Added PCI enumeration (`kernel/arch/x86_64/pci.c`, `kernel/include/kernel/pci.h`):
  - Mechanism #1 config-space reads (`0xCF8/0xCFC`), bus/slot/function scan, multifunction/bridge handling, device listing.
- Added CMOS RTC driver (`kernel/arch/x86_64/rtc.c`, `kernel/include/kernel/rtc.h`):
  - Reads RTC registers with update-in-progress handling and BCD/12h conversion; prints time.
- Added PS/2 keyboard driver (`kernel/arch/x86_64/keyboard.c`, `kernel/include/kernel/keyboard.h`):
  - IRQ1 handler, set 1 scancode translation (basic ASCII/modifiers/extended keys), ring buffer/key-event API.
- Extended `kernel/include/kernel/io.h` with 16/32-bit port I/O (`inw/outw/inl/outl`).
- Wired Phase 4 init/diagnostics into `kmain()` (ACPI/PCI/RTC/keyboard + basic checks) and `MYOS: phase4 ok` marker.

### Build/test results (sandbox)
- `make clean && make` — PASS.
- `make test` — PASS (existing host tests + image builder test).

### Not verified (honest)
- No QEMU runtime evidence for this Phase 4 slice in sandbox (no qemu/OVMF).
- Keyboard interrupt behavior not runtime-tested (headless smoke cannot type keys).
- Phase 4 overall scope is not complete (device model, block-device interface, USB/network architecture, fuller ACPI/MADT use still pending).

### Next steps
1. Run on QEMU+OVMF host:
   `make clean && make && make image && python3 tests/integration/qemu_smoke.py --image dist/myos.img --ovmf /usr/share/OVMF/OVMF_CODE_4M.fd --serial-log /tmp/myos-serial.log --marker "MYOS: phase4 ok"`.
2. Confirm serial log shows ACPI RSDP/tables, PCI device list, RTC time, keyboard init, and `MYOS: phase4 ok`.
3. Manually test keyboard input in graphical QEMU (`make run ...`) and observe key IRQ/characters (follow-up instrumentation may be needed).
4. Continue Phase 4 with a real device/driver registry and selected next driver (block/ACPI MADT/input refinement) before claiming phase complete.

## 2026-12-10 — Phase 4 baseline slice QEMU runtime verification (user-provided evidence)

### Evidence
- User ran MyOS in QEMU (BIOS/SeaBIOS, graphical window + serial stdio) on Windows 11 + WSL2 Ubuntu.
- Command used (from user report): `make clean && make && make image && make run-bios` (Limine BIOS stages installed by image build).
- User confirmed the QEMU window showed the same boot text as the terminal (VGA text mode visible).

Key serial evidence (user-provided):
- Boot/Phase 1/2/3: Limine 8.7.0 BIOS boot, kernel loaded (phys `0xfee5000`, virt `0xffffffff80000000`), memory map printed, `MYOS: boot ok`, `MYOS: phase2 ok` (breakpoint handled + PIT ticks observed), `MYOS: phase3 ok` (PMM/VMM/heap self-tests).
- VGA text: `[vga] VGA text mode initialized (80x25 @ 0xB8000 via HHDM)`.
- ACPI: `[acpi] RSDP found rev=0 oem='BOCHS '`, `[acpi] RSDT has 5 table(s): FACP APIC HPET MCFG WAET`.
- PCI: `[pci] enumerated 6 device(s)` (8086:29c0 host bridge, 1234:1111 display, 8086:10d3 e1000, 8086:2918 ISA bridge, 8086:2922 AHCI, 8086:2930 SMBus).
- RTC: `[rtc] CMOS RTC initialized (2026-12-11 09:16:53)`.
- Keyboard: `[kbd] PS/2 keyboard initialized (IRQ1)`, self-test `status=0x1c irq_count=0` (driver initialized; no keypress during smoke).
- Completion: `MYOS: phase4 ok` then `Halting (scheduler not implemented yet).`

### Bug found/fixed during verification
- First BIOS smoke page-faulted in Phase 4 PCI listing (`vector=14 Page Fault`, `CR2=0x1`). Root cause: `kprintf` did not parse width/zero-padding (`%02x`/`%04x`), causing varargs desync. Fixed by adding minimal width/zero-pad support in `kernel/lib/printf.c` + regression test (`tests/host/test_printf.c`).

### Status
- Phase 4 baseline slice is **QEMU-verified** on BIOS/SeaBIOS (serial marker + user-confirmed VGA text display).
- UEFI/OVMF was not re-smoked on this exact commit (no known regression; framebuffer console path unchanged).
- Remaining Phase 4 scope still pending: formal device/driver registry/model, block-device interface, USB/network architecture, fuller ACPI/MADT/HPET use, interactive keyboard runtime evidence.

## 2026-12-11 — Phase 4 slice: MADT/APIC routing + device registry + keyboard echo (implemented, QEMU pending)

### Session context
- Branch: `arena/ae924361-myos` (active), branched from `ecef137` (main, includes merged PR #5 / Phase 4 baseline slice).
- Starting point: Phase 4 baseline slice QEMU-verified (BIOS/SeaBIOS, `MYOS: phase4 ok`).

### What was done
- ACPI/MADT:
  - Extended `kernel/include/kernel/acpi.h` and `kernel/arch/x86_64/acpi.c` with MADT structures and parsing (`madt_parse`, `acpi_parse_madt`).
  - Parses LAPIC address, LAPIC CPU entries, IOAPIC entries, and Interrupt Source Override (ISO) entries.
  - Added `madt_irq_to_gsi()` for ISA IRQ -> GSI/flags resolution (identity fallback when no ISO).
- LAPIC/IOAPIC routing groundwork:
  - Reworked LAPIC (`kernel/arch/x86_64/apic.c`, `kernel/include/kernel/apic.h`) to support physical-address override and MMIO enable (`lapic_enable`), SVR/TPR setup, LAPIC ID read, and LAPIC EOI.
  - Reworked IOAPIC (`kernel/arch/x86_64/ioapic.c`, `kernel/include/kernel/ioapic.h`) to initialize from MADT IOAPIC info, read version/max redirs, mask entries, program redirection entries, and route ISA IRQs with ISO polarity/trigger flags.
  - `isr_dispatch` now sends LAPIC EOI when LAPIC routing is enabled, otherwise PIC EOI.
  - Phase 4 boot path (`kernel/arch/x86_64/boot.c`) parses MADT; when an IOAPIC is available it enables LAPIC, programs IOAPIC routes for PIT IRQ0 and keyboard IRQ1, then disables PIC. Falls back to legacy PIC routing when MADT/IOAPIC is unavailable.
  - `keyboard_init` no longer unmasks PIC IRQ1 when IOAPIC routing is active.
- Device registry:
  - Added minimal registry (`kernel/include/kernel/device.h`, `kernel/core/device.c`) with register/get/dump/type-name helpers.
  - Phase 4 registers ACPI/PIC-or-LAPIC+IOAPIC/PCI/RTC/keyboard/COM1/console/PIT devices for diagnostics.
- Keyboard interactive proof:
  - Added `keyboard_echo_loop()` after `MYOS: phase4 ok`: enables interrupts, waits for IRQs (`hlt`), echoes PS/2 keypresses to VGA/serial, ESC halts. Intended for graphical QEMU manual proof.

### Tests/build
- `make clean && make -j4` — PASS.
- `make test` — PASS (existing host tests + image builder + new `test_madt` and `test_device`).

### Not verified (honest)
- No QEMU runtime verification in this sandbox (no `qemu-system-x86_64`/OVMF/KVM).
- IOAPIC+LAPIC routing path not runtime-verified (especially PIT IRQ0 override -> GSI2 on QEMU q35, keyboard IRQ1 routing, LAPIC EOI behavior).
- Interactive keyboard echo not runtime-verified (requires graphical QEMU keypress).
- The smoke marker `MYOS: phase4 ok` is still printed before the echo loop, so existing smoke tests should remain compatible, but this was not runtime-confirmed.

### Next steps
1. Run BIOS smoke: `python3 tests/integration/qemu_smoke.py --image dist/myos.img --serial-log /tmp/myos-serial.log --marker "MYOS: phase4 ok"` (or the UEFI smoke command) and confirm the log shows MADT parsing, IOAPIC/LAPIC routing, and the existing `MYOS: phase4 ok` marker.
2. Run graphical QEMU (`make run-bios` or `make run`) and type keys to confirm `[kbd] Interactive keyboard echo` shows characters on VGA/serial; press ESC to halt.
3. If PIT/keyboard IRQs stop firing under IOAPIC routing, debug GSI override/redirection/EOI path before claiming verification.
4. Continue Phase 4 with a block-device interface + first QEMU-friendly block driver (virtio-blk or ATA PIO) for Phase 6 filesystem groundwork.

## 2026-12-11 — Phase 4 MADT/APIC routing + keyboard echo QEMU verification (user-provided evidence)

### Evidence
- User ran the OVMF/UEFI smoke test on WSL2/Windows 11:
  - `python3 tests/integration/qemu_smoke.py --image dist/myos.img --ovmf /usr/share/OVMF/OVMF_CODE_4M.fd --serial-log /tmp/myos-serial.log --marker "MYOS: phase4 ok"`
  - Result: `SMOKE TEST PASS: marker found: MYOS: phase4 ok` (`phase2 marker found: MYOS: phase2 ok`).
- User then ran BIOS/SeaBIOS graphical boot (`make run-bios`) and typed into the QEMU window.

Key serial evidence (user-provided):
- ACPI/MADT: `RSDP found rev=0 oem='BOCHS '`, `RSDT has 5 table(s): FACP APIC HPET MCFG WAET`, `MADT: lapic=0xfee00000 flags=0x1 ioapics=1 isos=5 lapics=1`, ISO `irq=0 -> gsi=2 flags=0x0`.
- APIC/IOAPIC routing: `LAPIC enabled (id=0 svr=0x1ff)`, `IOAPIC ready phys=0xfec00000 ... max_redir=23`, `route gsi=2 -> vec=0x20 ... unmasked` (PIT), `using IOAPIC+LAPIC routing (PIC disabled)`, `route gsi=1 -> vec=0x21 ... unmasked` (keyboard).
- Device registry: 9 devices registered (acpi, lapic, ioapic, pci, rtc, keyboard, com1, console, pit).
- Phase 4 checks: PCI 6 devices, RTC read ok, keyboard initialized (`irq_count=0` at selftest), `MYOS: phase4 ok`.
- Interactive keyboard proof: echo prompt shown and user-typed input echoed in serial log (`hellos` then Enter produced new prompt), confirming PS/2 keypress delivery via IOAPIC-routed IRQ1.

### Status
- MADT/APIC routing + device registry + keyboard echo slice is **QEMU-verified** (OVMF smoke + BIOS interactive).
- Remaining Phase 4 scope still pending: block-device interface, USB/network architecture, broader ACPI table use beyond MADT.

## 2026-12-12 — Phase 4 slice: block-device interface + virtio-blk (implemented, QEMU pending)

### Session context
- Branch: `arena/ae924361-myos` (active), branched from `ecef137` (main).
- Starting point: MADT/APIC routing + keyboard echo slice QEMU-verified.

### What was done
- Block interface:
  - Added `kernel/include/kernel/block.h` and `kernel/core/block.c` (minimal fixed-size block-device registry; read/write with bounds validation; find/get helpers).
- Virtio-blk driver:
  - Added `kernel/include/kernel/virtio_blk.h` and `kernel/arch/x86_64/virtio_blk.c`.
  - Legacy/transitional virtio-blk PCI probe (`1AF4:1001`), BAR0 I/O-port setup, feature negotiation (no advanced features), single virtqueue allocated from PMM, polling read/write (single-sector requests).
  - Registers as block device `virtio-blk0` on success.
- PCI:
  - Added `pci_config_write16/32` helpers.
- Boot integration:
  - `phase4_init` initializes block subsystem, probes virtio-blk after PCI init.
  - If a virtio-blk device is present, reads LBA0 and prints sector signature/bytes; prints `MYOS: block ok` when MBR signature `55 AA` is present.
  - If no virtio-blk device is present, logs and continues (does not fail existing smoke).
- Tooling:
  - Makefile targets: `blk-disk`, `run-bios-blk`, `run-bios-blk-headless`, `qemu-smoke-blk`.
  - `tests/integration/qemu_smoke.py` supports `--blk-image` to attach a legacy virtio-blk test disk.
- Tests:
  - Added `tests/host/test_block.c` (register/read/bounds/reject-bad cases).

### Tests/build
- `make clean && make -j4` — PASS.
- `make test` — PASS (includes `test_block`).

### Not verified (honest)
- No QEMU runtime verification in this sandbox.
- Virtio-blk read/write path not runtime-verified.
- Only legacy virtio-blk PCI (`disable-modern=on`) is supported; modern virtio-pci not implemented.
- Driver is polling-only and single-sector per request.

### Next steps
1. Run: `make clean && make && make blk-disk && python3 tests/integration/qemu_smoke.py --image dist/myos.img --ovmf /usr/share/OVMF/OVMF_CODE_4M.fd --serial-log /tmp/myos-serial.log --blk-image build/test-blk.img --marker "MYOS: block ok"` (or `make qemu-smoke-blk`).
2. Run graphical BIOS: `make run-bios-blk` and confirm serial shows virtio-blk probe, LBA0 read, and `MYOS: block ok`.
3. After verification, continue Phase 4 with remaining scope (USB/network architecture, broader ACPI table use) or start Phase 6 storage/filesystem groundwork on top of the block interface.

## 2026-12-11 — Phase 4 virtio-blk block-driver QEMU verification (user-provided evidence)

### Evidence
- User ran BIOS/SeaBIOS QEMU with an attached virtio-blk test disk (`make run-bios-blk`; 1MiB test disk with `MYOSBLK!` and MBR signature `55 AA`).

Key serial evidence (user-provided):
- Virtio device present: `00:03.0 vendor=1af4 device=1001 class=01/00 (storage)`.
- Driver init: `[virtio-blk] found 00:03.0 io_base=0xc000`, `[virtio-blk] queue size=256`, `[virtio-blk] ready (capacity=2048 sectors, 1 MiB)`.
- Block read: `[block] registered 'virtio-blk0' sector_size=512 sectors=2048`, `[block] read LBA0 ok sig=55 aa first8=4d 59 4f 53 42 4c 4b 21`.
- Markers: `MYOS: block ok` and `MYOS: phase4 ok`.
- Keyboard echo still worked after boot (`bobo` typed).

### Bug found/fixed during verification
- First attempt timed out (`[virtio-blk] timeout lba=0`). Root cause: driver clamped legacy virtqueue size to 128, but QEMU reported 256; queue layout/PFN mismatch caused the device to complete in a different location than polled. Fixed by using the device-reported queue size as-is.

### Status
- Block-device interface + virtio-blk legacy PCI read path is **QEMU-verified**.
- Remaining Phase 4 scope still pending: USB/network architecture, broader ACPI table use beyond MADT.

## 2026-12-12 — Phase 4 ACPI HPET/MCFG parsing + ECAM/HPET probe (host-tested)

### Goal
- Continue Phase 4 by implementing the next concrete ACPI/driver-foundation items from ROADMAP: broader ACPI table parsing/use beyond MADT (HPET/MCFG).

### Implemented
- **HPET ACPI parsing** (`kernel/include/kernel/acpi.h`, `kernel/arch/x86_64/acpi.c`):
  - `acpi_parse_hpet()` / `acpi_parse_hpet_table()` parse the HPET table (base GAS address, comparator count, 64-bit counter capability, legacy-replacement flag, PCI vendor ID, minimum tick).
  - Rejects bad signature/size and unsupported non-memory address spaces.
- **MCFG ACPI parsing**:
  - `acpi_parse_mcfg()` / `acpi_parse_mcfg_table()` parse ECAM/MMCONFIG configuration entries (base, segment, start/end bus).
- **PCI ECAM/MMCONFIG config access** (`kernel/include/kernel/pci.h`, `kernel/arch/x86_64/pci.c`):
  - `pci_ecam_configure()` enables MMIO config-space reads/writes for buses in the configured window.
  - Falls back to legacy 0xCF8/0xCFC port I/O when ECAM is not configured or bus is out of range.
  - Defensive range check: ECAM window must fit in the HHDM-mapped first 4GiB.
- **Boot integration** (`kernel/arch/x86_64/boot.c`):
  - Parses/logs HPET and MCFG after ACPI init.
  - Configures PCI ECAM from the first usable MCFG segment-0 bus-0 window before PCI enumeration.
  - Performs a read-only HPET main-counter MMIO probe (enable-if-needed, read counter twice, restore config) and prints `[selftest] HPET: counter read ok` when advancing.
  - Registers `hpet` / `pcie-ecam` in the device registry when discovered.
- **Host test**: `tests/host/test_acpi_tables.c` (HPET/MCFG parser happy-path + reject cases).

### Verification
- `make -j4` PASS.
- `make test` PASS (includes `test_acpi_tables`: 7 cases, 27 assertions, 0 failures).

### Notes / pending
- QEMU runtime verification pending (expect HPET/MCFG logs and ECAM-enabled PCI enumeration on QEMU q35/OVMF/SeaBIOS).
- HPET is probed read-only; HPET timer programming/IRQ routing not implemented.
- USB/network architecture and broader ACPI table use remain pending.

## 2026-12-11 — Phase 4 HPET/MCFG/ECAM QEMU verification (user-provided evidence)

### Evidence
- User ran OVMF smoke (`python3 tests/integration/qemu_smoke.py ... --blk-image build/test-blk.img --marker "MYOS: block ok"`) and BIOS/SeaBIOS interactive (`make run-bios-blk`) on WSL2/Win11.

Key serial evidence (user-provided):
- OVMF: `XSDT has 6 table(s): FACP APIC HPET MCFG WAET BGRT`; HPET `base=0xfed00000 rev=1 comparators=2 64-bit legacy=1 vendor=0x8086 min_tick=0`; `[hpet] counter=6530 -> 2562977 (delta=2556447) advancing`; `[selftest] HPET: counter read ok`; MCFG `seg=0 bus=0-255 base=0xe0000000`; `[pci] ECAM enabled ...`; `[pci] using ECAM/MMCONFIG config access`; 7 PCI devices enumerated; virtio-blk LBA0 read ok; `MYOS: block ok`; smoke PASS.
- BIOS/SeaBIOS: `RSDT has 5 table(s): FACP APIC HPET MCFG WAET`; HPET counter advanced (`delta=5331542`); MCFG ECAM `base=0xb0000000`; PCI/virtio-blk still working; `MYOS: block ok`; `MYOS: phase4 ok`; keyboard echo worked (`heyyyyy!!!`).

### Status
- HPET/MCFG parsing, HPET counter probe, and PCI ECAM/MMCONFIG config access are **QEMU-verified** (OVMF + BIOS/SeaBIOS).
- Remaining Phase 4 scope still pending: USB/network architecture, broader ACPI table use beyond MADT/HPET/MCFG (e.g. FADT/PM timer details, HPET timer programming).

## 2026-12-12 — Phase 4 FADT parsing + ACPI PM timer probe (host-tested)

### Goal
- Continue Phase 4 "broader ACPI table use" with a small, low-risk slice: parse FADT (FACP) and expose/probe the legacy ACPI PM timer.

### Implemented
- **FADT parsing** (`kernel/include/kernel/acpi.h`, `kernel/arch/x86_64/acpi.c`):
  - `acpi_parse_fadt()` / `acpi_parse_fadt_table()` parse key FADT fields (SCI/SMI command, ACPI enable/disable, PM1a/PM1b control blocks, PM timer block/length, IAPC boot arch flags, FADT flags, reset register/value, century register, DSDT/X_DSDT address).
  - Defensive length checks for optional/extended fields.
- **Boot integration** (`kernel/arch/x86_64/boot.c`):
  - Parses/logs FADT during Phase 4 init.
  - Registers `fadt` device when present.
  - Probes ACPI PM timer via I/O port read when `PM_TMR_BLK` is present; logs delta and registers `pm-timer` device on success.
- **Host tests**: added FADT parse/reject cases to `tests/host/test_acpi_tables.c`.

### Verification
- `make -j4` PASS.
- `make test` PASS (includes `test_acpi_tables`: 11 cases, 49 assertions, 0 failures).

### Notes / pending
- QEMU runtime verification pending (expect FADT log + PM timer advancing on QEMU).
- No ACPI enable/reset action and no AML interpretation; PM timer is only probed read-only.

## 2026-12-11 — Phase 4 FADT/PM-timer QEMU verification (user-provided evidence)

### Evidence
- User ran OVMF smoke (`--marker "MYOS: block ok"`) and BIOS/SeaBIOS interactive (`make run-bios-blk`) on WSL2/Win11.

Key serial evidence (user-provided):
- OVMF: `[acpi] FADT: sci_int=9 smi_cmd=0xb2 acpi_en=2/3 pm1a=0x604 pm_tmr=0x608(len=4) ... reset=supported(i/o=1 addr=0xcf9 val=0xf) century=50`; `[acpi] PM timer: port=0x608 bits=24 t1=0xdcc762 t2=0xde4a77 delta=99093 advancing`; `[selftest] PM timer: counter read ok`; smoke PASS (`MYOS: block ok`).
- BIOS/SeaBIOS: PM timer counter advanced (`delta=263614`); `[selftest] PM timer: counter read ok`; `MYOS: block ok`; `MYOS: phase4 ok`; keyboard echo worked.

### Status
- FADT parsing and ACPI PM timer probe are **QEMU-verified** (OVMF + BIOS/SeaBIOS).
- Remaining Phase 4 scope still pending: USB/network architecture, broader ACPI use (HPET timer programming, ACPI reset action, AML/power management).

## 2026-12-12 — Kernel debug prompt + ACPI reset helper (host-tested)

### Goal
- Improve post-boot interactivity (beyond raw key echo) and expose an ACPI reset path using already-parsed FADT reset info.

### Implemented
- `acpi_reset()` in `kernel/arch/x86_64/acpi.c`: attempts FADT reset register (I/O or MMIO) when advertised; falls back to 8042 pulse and triple-fault.
- Replaced the minimal keyboard echo loop with a small kernel-mode debug prompt (`myos>`) supporting: `help`, `clear`, `ticks`, `uptime`, `mem`, `pci`/`lspci`, `lsdev`, `reboot`, `halt` (ESC also halts).
- Kept the prompt serial+VGA/console visible; this is a kernel debug monitor, not the Phase 8 user-space shell.

### Verification
- `make -j4` PASS.
- `make test` PASS (host tests unchanged).

### Notes / pending
- QEMU runtime verification pending (manual): confirm prompt appears, commands work, and `reboot` resets via FADT/8042 fallback.

## 2026-12-11 — Kernel debug prompt QEMU verification (partial, user-provided evidence)

### Evidence
- User booted BIOS/SeaBIOS QEMU (`make run-bios-blk`) and interacted with the prompt.

Observed:
- `myos>` prompt appeared.
- `help` listed commands.
- `clear` worked.
- `uptime` -> `uptime: 57.25 s (5725 ticks @ 100Hz)`.
- `mem` -> PMM/heap stats (`total=1048576 frames (4096 MiB) free=64451 (251 MiB) used=984125 (3844 MiB)`, heap totals shown).

### Status
- Kernel debug prompt is **QEMU-verified (partial)**.
- Not manually exercised in this run: `pci`/`lspci`, `lsdev`, `ticks` (explicit command), `reboot` (ACPI reset path), `halt` command (ESC halt was used previously).

## 2026-12-12 — Phase 5 scheduler/kernel-thread groundwork (host-tested)

### Goal
- Start Phase 5 with the smallest real scheduler slice: kernel threads + round-robin switching + timer-driven preemption.

### Implemented
- **Task/scheduler primitives** (`kernel/include/kernel/task.h`, `kernel/include/kernel/sched.h`, `kernel/core/sched.c`):
  - Fixed task table (kernel threads only), bootstrap task (task 0) representing the running kernel/debug-prompt context.
  - `sched_create_kernel_thread()` allocates a 16KiB kernel stack via `kmalloc` and builds an initial context frame compatible with `context_switch`.
  - Cooperative `sched_yield()` / `sched_sleep_ticks()`; zombie cleanup on later schedule passes.
  - `sched_tick()` wakes sleepers and preempts on a fixed timeslice (10 ticks / 100ms).
- **IRQ hook** (`kernel/arch/x86_64/isr.c`): calls `sched_tick()` after IRQ0 handler + EOI (so preemption does not skip EOI).
- **Boot demo** (`kernel/arch/x86_64/boot.c`): initializes scheduler after Phase 4 and creates two demo kernel threads (`demo-a`, `demo-b`) that print periodic messages then exit; bootstrap task continues into the `myos>` debug prompt.

### Verification
- `make clean && make -j4` PASS.
- `make test` PASS (existing host tests + image builder).

### Notes / risks / pending
- QEMU runtime verification pending (risk: context-switch/stack-layout bugs, interrupt/preemption races).
- No process/address-space model, no user-mode threads, no syscall lifecycle APIs, no IPC/signals/resource accounting.
- Scheduler is single-core, no idle-task abstraction, no priorities, no locking beyond simple cli/sti discipline.

## 2026-12-11 — Phase 5 scheduler/kernel-thread QEMU verification (user-provided evidence)

### Evidence
- User booted BIOS/SeaBIOS QEMU (`make run-bios-blk`) with the Phase 5 scheduler demo.

Key serial evidence (user-provided):
- `[sched] initialized (bootstrap task id=0, timeslice=10 ticks)`
- `[sched] created task 1 'demo-a' rsp=0xffff900000003fe8 stack=0xffff900000000020..0xffff900000004020`
- `[sched] created task 2 'demo-b' rsp=0xffff900000008008 stack=0xffff900000004040..0xffff900000008040`
- `[sched] kernel threads created (demo-a/demo-b)`
- `myos>` prompt appeared, then interleaved task output:
  - `[task A] hello 0..4` / `[task B] hello 0..4` with increasing tick values
  - `[sched] task 1 (demo-a) exited`
  - `[sched] task 2 (demo-b) exited`
- No crash/triple fault observed.

### Status
- Phase 5 scheduler/kernel-thread groundwork is **QEMU-verified** (preemption, sleep, task exit, system stability).
- Known cosmetic limitation: no console output lock, so task output can interleave with prompt/output.
- Remaining Phase 5 scope still pending (process model, user mode, syscalls, IPC/signals/resource accounting, scheduler hardening).

## 2026-12-12 — Console output guard + scheduler/process-model groundwork (no QEMU in sandbox)

### Goal
- Fix the cosmetic garbled console/serial interleaving seen during the QEMU-verified Phase 5 demo by serializing kernel log output.
- Push Phase 5 groundwork forward (idle task / scheduler cleanup) and start real process-model groundwork toward the Phase 6/7/8 path.

### Implemented
- **Console output guard** (`kernel/include/kernel/spinlock.h`, `kernel/lib/printf.c`): added a minimal IRQ-save spinlock and wrapped `kprintf` formatting+output in the lock so a preempted task cannot interleave characters mid-line with another task. The lock is single-core friendly (cli/sti + atomic flag) and uses a trylock/no-deadlock fallback for exceptional nested-fault cases.
- **Scheduler cleanup** (`kernel/core/sched.c`, `kernel/include/kernel/sched.h`): added a minimal idle kernel thread (`idle`, `sti;hlt` loop) as a fallback runnable context; added `sched_dump()` and debug command `tasks` for task inspection.
- **Process-model groundwork** (`kernel/include/kernel/process.h`, `kernel/core/process.c`, `kernel/arch/x86_64/boot.c`, `Makefile`): added a fixed process table with PID/name/state/kind (`kernel`/future `user`) and a `pml4_phys` placeholder (0 = shared kernel/global mapping). Registered the bootstrap kernel process (PID 0) during boot (`process_init()`), exposed `process_dump()` via debug command `ps`. Not yet wired into scheduler context switching, per-process address spaces, user mode, or syscalls.
- **Debug prompt** (`kernel/arch/x86_64/boot.c`): help text now includes `ps` and `tasks`.
- **Task<->process linkage + syscall groundwork** (same session, follow-up): `task.pid` links scheduler tasks to process records; kernel-thread creation registers a kernel process; scheduler exit marks owning process zombie; `tasks` shows PID. Added syscall ID/dispatch groundwork (`kernel/include/kernel/syscall.h`, `kernel/core/syscall.c`) with kernel-side handlers for `debug_write/exit/yield/getpid/sleep_ticks` and boot-time `syscall_init()` (no ring-3 syscall entry path yet).

### Verification
- `make clean && make -j4` PASS.
- `make test` PASS (all existing host tests + image builder test).

### Notes / risks / pending
- **Not QEMU-verified in this session** (no QEMU/OVMF in sandbox): the kprintf lock should eliminate the previously observed garbled interleaving, but needs user-run QEMU confirmation; idle-task/process-dump paths also need runtime confirmation.
- Process model is identity/metadata groundwork only: no task<->process linkage in scheduler, no per-process CR3/address-space switching, no user-mode ring3 entry, no syscall ABI, no ELF loader.
- `kprintf` now disables interrupts for the duration of formatting/output (acceptable for debug logging; may increase IRQ latency for long prints).
- Remaining Phase 5 scope: wire process lifecycle to tasks, address spaces, user-mode entry, syscalls (exit/wait/yield/sleep/fork/exec path), IPC/signals/resource accounting, wait queues/blocking I/O integration.
