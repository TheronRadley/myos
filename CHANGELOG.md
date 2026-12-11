# Changelog

All notable changes to this project will be documented in this file.

The project follows a phase-based development process. Until a stable release
exists, entries are grouped by date/phase rather than semver releases.

## [Unreleased]

### Phase 5 - Console output guard + process-model groundwork (2026-12-12, code/tests only; needs QEMU confirmation)

Added:
- `kernel/include/kernel/spinlock.h`: minimal IRQ-save spinlock primitive for single-core kernel critical sections.
- `kprintf` now serializes output with the IRQ-save spinlock to prevent garbled serial/console interleaving when kernel threads preempt during logging.
- Minimal idle kernel task in scheduler as a fallback runnable context.
- `sched_dump()` and kernel debug command `tasks` for scheduler/task inspection.
- Process-model groundwork: `kernel/include/kernel/process.h` + `kernel/core/process.c` (fixed process table, PID/name/state/kind/PML4 placeholder, bootstrap kernel process registration, `process_dump()`).
- Kernel debug command `ps` for process-table inspection.
- `process_init()` wired into boot before scheduler init.
- Task<->process linkage groundwork: scheduler-created kernel threads get process records/PIDs (`task.pid`), `tasks` shows PID, task exit marks owning process zombie.
- Syscall ABI/dispatch groundwork: `kernel/include/kernel/syscall.h` + `kernel/core/syscall.c` (syscall IDs + kernel-side dispatch for `debug_write/exit/yield/getpid/sleep_ticks`; no ring-3 entry yet), initialized at boot.

### Phase 6 - VFS/ramfs groundwork (2026-12-12, code/tests only; needs QEMU confirmation)

Added:
- Minimal in-memory VFS/ramfs (`kernel/include/kernel/vfs.h`, `kernel/core/vfs.c`): root filesystem, mkdir/create/lookup/read/write/readdir/unlink/stat, and FD-style open/close/read/write/seek.
- Boot-time ramfs seed (`/bin`, `/etc`, `/dev`, `/tmp`, `/etc/motd`) and `ls` debug command in kernel prompt.
- Host-side VFS test (`tests/host/test_vfs.c`) covering init/mkdir/lookup/read-write/FD/readdir/stat/unlink.
- FAT32 read-only groundwork (`kernel/include/kernel/fat32.h`, `kernel/core/fat32.c`): mount/parse BPB, iterate root dir, path lookup, file read over cluster chain (8.3 names only, read-only).
- Host-side FAT32 test (`tests/host/test_fat32.c`) with in-memory FAT32 image (mount/root/read/nested path).
- Debug prompt gained basic arg parsing and ramfs commands (`ls [path]`, `cat`, `echo`, `mkdir`, `touch`).

Known limitations / verification:
- Host build + host tests pass (including `test_vfs`, `test_fat32`).
- No QEMU runtime confirmation in this sandbox for boot-time ramfs/`ls`/FAT32 runtime path.

### Phase 7 - ELF/syscall ABI groundwork (2026-12-12, code/tests only)

Added:
- ELF64 parser/loader groundwork (`kernel/include/kernel/elf.h`, `kernel/core/elf.c`): validate ELF64 LE x86_64 ET_EXEC/ET_DYN, locate program headers, load PT_LOAD segments with BSS zero-fill and map callback.
- Host-side ELF test (`tests/host/test_elf.c`) covering validation, bad-magic rejection, payload load, and BSS zero-fill.

Known limitations / verification:
- Host build + host tests pass (including `test_elf`).
- No ring-3/userland execution path yet; ELF loader is groundwork only.
- Host build + host tests pass (`make clean && make -j4 && make test`) in this environment.
- No QEMU/OVMF available here; the console interleaving fix and new scheduler/process groundwork are **not QEMU-verified** in this session.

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

### Phase 1 - Bootloader and Kernel Entry (2026-12-10, VERIFIED by user QEMU/OVMF evidence)

Added:
- Fetched Limine v8.x-binary boot files (real `BOOTX64.EFI`).
- Built real bootable GPT+FAT32 UEFI disk image with Limine + kernel + config.
- QEMU smoke test script (`tests/integration/qemu_smoke.py`) and `make qemu-smoke`.
- Image-content verification (FAT32 walk + kernel SHA256 match).

Changed:
- Serial driver now uses bounded TX wait to avoid infinite hang on broken/missing UART.
- Framebuffer init rejects non-RGB framebuffer memory models.

Fixed:
- Renamed boot config to `limine.conf` (new Limine v8 format filename) to avoid Limine warning/20s timeout.
- Added minimal FAT32 LFN support in image builder so `limine.conf` can be stored correctly.

Blocked:
- QEMU/OVMF runtime boot verification (no `qemu-system-x86_64`/OVMF in environment).

### Phase 2 - CPU Architecture and Interrupts (2026-12-10, VERIFIED by user QEMU/OVMF evidence)

Added:
- GDT/TSS setup (kernel/user segments, TSS with IST1 double-fault stack).
- IDT with 256 gates and ASM ISR/IRQ stubs.
- Exception/IRQ C dispatch with register diagnostics and fatal halt policy.
- 8259 PIC remap/mask/EOI and PIT IRQ0 periodic tick driver.
- CPU feature detection (CPUID/MSR helpers, vendor/brand/features).
- LAPIC detection/MSR-read groundwork and IOAPIC address-recording groundwork (MMIO access deferred).
- BSP per-CPU groundwork and minimal context-switch primitive.
- Minimal `kprintf`/`ksnprintf`.
- In-kernel breakpoint (`int3`) and PIT-tick self-tests wired into boot path.
- Host-side `test_printf` unit test.

Changed:
- `kmain()` now initializes Phase 2 subsystems after Phase 1 diagnostics and reports `MYOS: phase2 ok` when self-tests pass.
- QEMU smoke test accepts `--marker` and reports Phase 2 marker presence.

Verified (user QEMU/OVMF serial log, WSL2/Windows 11):
- GDT/IDT/PIC/PIT/CPU init executed.
- Breakpoint exception (`int3`) dispatched and returned to execution.
- PIT IRQ0 ticks observed under STI (`10` ticks).
- Kernel printed `MYOS: phase2 ok` and halted cleanly.

### Phase 3 - Memory Management (2026-12-10, VERIFIED by user QEMU/OVMF evidence)

Added:
- PMM bitmap allocator (`kernel/mm/pmm.c`) for 4KiB frames using Limine USABLE memory map entries; reserves low memory and kernel image.
- VMM 4-level paging (`kernel/arch/x86_64/vmm.c`) with kernel page-table construction and CR3 switch; maps kernel image, HHDM first 4GiB (2MiB pages), and framebuffer range.
- Kernel heap (`kernel/mm/heap.c`) with `kmalloc`/`kfree`/`kzalloc` (first-fit, coalescing, VMM/PMM-backed growth).
- In-kernel Phase 3 self-tests (PMM alloc/free + HHDM R/W, VMM map/write/read/unmap, kmalloc/kzalloc/large alloc) and `MYOS: phase3 ok` marker.
- Host-side PMM unit test (`tests/host/test_pmm.c`).

Changed:
- `kmain()` now runs Phase 3 init/self-tests after Phase 2.

Verified (user QEMU/OVMF serial log, WSL2/Windows 11):
- PMM initialized (4096 MiB managed, 248 MiB free reported at init).
- VMM switched to kernel PML4 (HHDM 4GiB mapped, kernel mapped).
- Heap initialized (2MiB mapped, 16MiB max).
- PMM/VMM/heap self-tests passed and `MYOS: phase3 ok` printed.

### Phase 4 - Hardware Abstraction and Drivers (2026-12-10, IN DEVELOPMENT slice)

Added:
- ACPI foundation (`kernel/arch/x86_64/acpi.c`): Limine RSDP request capture, RSDP/RSDT/XSDT validation, table signature listing.
- PCI enumeration (`kernel/arch/x86_64/pci.c`): mechanism #1 config-space reads and device listing.
- CMOS RTC driver (`kernel/arch/x86_64/rtc.c`): time read/print.
- PS/2 keyboard driver (`kernel/arch/x86_64/keyboard.c`): IRQ1 handler, set 1 scancode mapping, key-event ring buffer.
- `inw/outw/inl/outl` port I/O helpers in `kernel/include/kernel/io.h`.
- Phase 4 boot-path diagnostics and `MYOS: phase4 ok` marker.
- VGA text mode console driver (`0xB8000`, 80x25) mirrored from console output; BIOS-boot QEMU targets (`run-bios`/`run-bios-headless`) and Limine BIOS stage install in image build (visible in BIOS/VGA text boot; under UEFI GOP the framebuffer console remains the displayed output).

Verified (user-run QEMU BIOS/SeaBIOS, 2026-12-10, `make run-bios`):
- Serial log reached `MYOS: phase4 ok` after Phase 1/2/3 markers.
- ACPI RSDP found (`BOCHS`, rev 0), RSDT tables `FACP APIC HPET MCFG WAET`.
- PCI enumerated 6 devices (host bridge, VGA display 1234:1111, e1000, ISA bridge, AHCI, SMBus).
- RTC read succeeded; PS/2 keyboard driver initialized (IRQ1).
- User confirmed the QEMU window showed the same boot text as the terminal (VGA text mode visible on BIOS/SeaBIOS path).

Fixed after first BIOS smoke:
- `kprintf` width/zero-padding support (`%02x`/`%04x`) to prevent varargs desync during PCI logging.

Pending:
- Remaining Phase 4 scope (device model, block-device interface, USB/network architecture, fuller ACPI/MADT use).
- UEFI/OVMF re-smoke on this exact commit not re-run (no known regression; framebuffer console path unchanged).

### Phase 4 - MADT/APIC routing + device registry + keyboard echo (2026-12-11, QEMU-verified)

Added:
- ACPI MADT parsing (`madt_parse`/`acpi_parse_madt`) for LAPIC address, IOAPIC entries, LAPIC CPU entries, and Interrupt Source Override (ISO) mapping; `madt_irq_to_gsi()` resolves ISA IRQ -> GSI/flags.
- LAPIC MMIO enable path (`lapic_enable`) with SVR/TPR setup and LAPIC EOI support.
- IOAPIC initialization/redirection programming (GSI routing for PIT IRQ0 and keyboard IRQ1, ISO polarity/trigger flags, mask/unmask, PIC-disable fallback path).
- Minimal device/driver registry (`kernel/core/device.c`) with register/list/dump.
- In-kernel PS/2 keyboard interactive echo loop after `MYOS: phase4 ok` (type in graphical QEMU; ESC halts) for real keypress proof.
- Host tests: `tests/host/test_madt.c`, `tests/host/test_device.c`.

Changed:
- `isr_dispatch` sends LAPIC EOI when APIC routing is active (PIC EOI fallback otherwise).
- `keyboard_init` avoids PIC unmask when IOAPIC routing is active.
- Phase 4 boot path now parses MADT, enables IOAPIC+LAPIC routing when available, registers devices, and falls back to PIC if not.

Verified (user-run QEMU, 2026-12-11):
- OVMF/UEFI smoke: `SMOKE TEST PASS: marker found: MYOS: phase4 ok` (`phase2 marker found` also reported).
- BIOS/SeaBIOS graphical run: reached `MYOS: phase4 ok`, entered keyboard echo loop, typed keys were echoed (`hello` + Enter shown in serial log), confirming PS/2 keyboard IRQ delivery via IOAPIC+LAPIC.
- Serial evidence: MADT parsed (`lapic=0xfee00000 ioapics=1 isos=5 lapics=1`, IRQ0->GSI2 override), LAPIC enabled, IOAPIC routed PIT (gsi2->vec0x20) and keyboard (gsi1->vec0x21), PIC disabled, device registry dumped 9 devices.

Pending:
- Remaining Phase 4 scope (block-device interface, USB/network architecture, broader ACPI table use beyond MADT).

### Phase 4 - Block-device interface + virtio-blk (2026-12-12, QEMU-verified)

Added:
- Minimal block-device interface (`kernel/core/block.c`, `kernel/include/kernel/block.h`): register/get/find/read/write with bounds checks.
- Virtio-blk legacy PCI driver (`kernel/arch/x86_64/virtio_blk.c`): probes transitional virtio-blk (1AF4:1001), legacy I/O BAR setup, single virtqueue, polling read/write (single-sector), block-device registration.
- Boot-time block self-test (when a virtio-blk device is present): reads LBA0 and prints `MYOS: block ok` if MBR signature `55 AA` is present.
- PCI config write helpers (`pci_config_write16/32`).
- Host test: `tests/host/test_block.c`.
- QEMU/Makefile support: `make blk-disk`, `make run-bios-blk`, `make run-bios-blk-headless`, `make qemu-smoke-blk`, and smoke script `--blk-image` option.

Fixed during QEMU verification:
- Used device-reported legacy virtqueue size (QEMU reports 256) instead of clamping to 128, which had caused queue layout/PFN mismatch and I/O timeouts.

Verified (user-run QEMU BIOS/SeaBIOS, 2026-12-11, `make run-bios-blk` with 1MiB test disk):
- `[virtio-blk] found 00:03.0 io_base=0xc000`
- `[virtio-blk] queue size=256`
- `[block] registered 'virtio-blk0' sector_size=512 sectors=2048`
- `[block] read LBA0 ok sig=55 aa first8=4d 59 4f 53 42 4c 4b 21` (`MYOSBLK!`)
- `MYOS: block ok`
- Phase 4 still reached `MYOS: phase4 ok`; keyboard echo also worked.

Pending:
- Remaining Phase 4 scope (USB/network architecture, broader ACPI table use beyond MADT).

### Phase 4 - HPET/MCFG ACPI parsing + ECAM/HPET probe (2026-12-12, QEMU-verified)

Added:
- ACPI HPET table parsing (`acpi_parse_hpet` / `acpi_parse_hpet_table`): extracts base address, comparator count, 64-bit counter capability, legacy-replacement flag, vendor/minimum tick.
- ACPI MCFG table parsing (`acpi_parse_mcfg` / `acpi_parse_mcfg_table`): extracts PCIe ECAM/MMCONFIG windows (base, segment, bus range).
- PCI ECAM/MMCONFIG config-access path (`pci_ecam_configure`): uses MMIO ECAM for config reads/writes when an MCFG segment-0 bus-0 window is available (falls back to legacy 0xCF8/0xCFC port I/O otherwise).
- Boot-time HPET/MCFG discovery/logging in Phase 4 init: registers `hpet`/`pcie-ecam` devices when present and performs a read-only HPET main-counter probe (`[hpet] ...`, `[selftest] HPET: counter read ok` when advancing).
- Host test: `tests/host/test_acpi_tables.c` (HPET/MCFG parser cases).

Verified (user-run QEMU, 2026-12-11):
- OVMF smoke (with virtio-blk test disk, marker `MYOS: block ok`): HPET parsed (`base=0xfed00000`, 64-bit, 2 comparators, legacy=1), counter advanced (`delta=2556447`), `[selftest] HPET: counter read ok`; MCFG parsed (`seg=0 bus=0-255 base=0xe0000000`), `[pci] ECAM enabled ...`, `[pci] using ECAM/MMCONFIG config access`; PCI enumeration still listed 7 devices; virtio-blk read still passed (`MYOS: block ok`).
- BIOS/SeaBIOS interactive (with virtio-blk test disk): HPET counter advanced (`delta=5331542`), `[selftest] HPET: counter read ok`; MCFG ECAM enabled at `base=0xb0000000`; PCI/virtio-blk still working (`MYOS: block ok`); `MYOS: phase4 ok`; keyboard echo worked (`heyyyyy!!!`).

Pending:
- Remaining Phase 4 scope (USB/network architecture, broader ACPI table use beyond MADT/HPET/MCFG, HPET timer programming).

### Phase 4 - FADT parsing + PM timer probe (2026-12-12, QEMU-verified)

Added:
- ACPI FADT (`FACP`) parsing (`acpi_parse_fadt` / `acpi_parse_fadt_table`): SCI/SMI command, PM1a/PM1b control blocks, PM timer block/length, boot architecture flags, FADT flags, reset register/value, century register, DSDT/X_DSDT address.
- Boot-time FADT discovery/logging in Phase 4 init: registers `fadt` device when present; probes ACPI PM timer (I/O port read, delta check) and registers `pm-timer` when available.
- Host tests: FADT parse/reject cases in `tests/host/test_acpi_tables.c`.

Verified (user-run QEMU, 2026-12-11):
- OVMF smoke: FADT parsed (`sci_int=9 smi_cmd=0xb2 pm1a=0x604 pm_tmr=0x608(len=4) reset=supported i/o addr=0xcf9 val=0xf century=50`); PM timer counter advanced (`delta=99093`), `[selftest] PM timer: counter read ok`; `MYOS: block ok` smoke PASS.
- BIOS/SeaBIOS interactive: PM timer counter advanced (`delta=263614`); `MYOS: block ok`, `MYOS: phase4 ok`; keyboard echo worked.

Pending:
- Remaining Phase 4 scope (USB/network architecture, HPET timer programming / broader ACPI use such as reset action / AML/power management).

### Phase 4 - Kernel debug prompt + ACPI reset helper (2026-12-12, QEMU-verified prompt / reset path pending manual test)

Added:
- Minimal kernel-mode debug prompt after boot (`help/clear/ticks/uptime/mem/pci/lsdev/lspci/reboot/halt`; ESC halts). This is a debug monitor, not the Phase 8 user-space shell.
- `acpi_reset()` helper using FADT reset register (I/O or MMIO) with 8042/triple-fault fallback.

Verified (user-run QEMU BIOS/SeaBIOS, 2026-12-11):
- Prompt appeared (`myos>`), commands worked: `help`, `clear`, `uptime` (`57.25 s, 5725 ticks @ 100Hz`), `mem` (PMM/heap stats shown).

Pending:
- Manual QEMU verification of `reboot` command / ACPI reset path and remaining commands (`pci`/`lsdev`/`ticks`).

### Phase 5 - Scheduler/kernel-thread groundwork (2026-12-12, QEMU-verified)

Added:
- Kernel task/thread structures (`kernel/include/kernel/task.h`, `kernel/include/kernel/sched.h`).
- Minimal round-robin scheduler (`kernel/core/sched.c`): bootstrap task registration, kernel thread creation (kmalloc stack + initial context frame), cooperative yield/sleep-ticks, timer-driven preemption hook.
- PIT IRQ0 post-EOI `sched_tick()` hook in `kernel/arch/x86_64/isr.c`.
- Boot-time scheduler init and two demo kernel threads (`demo-a`, `demo-b`) that print periodic messages before exiting.

Verified (user-run QEMU BIOS/SeaBIOS, 2026-12-11):
- `[sched] initialized (bootstrap task id=0, timeslice=10 ticks)`
- `demo-a`/`demo-b` created and interleaved (`[task A] ...`, `[task B] ...` with different tick values)
- Both tasks exited cleanly (`[sched] task 1 (demo-a) exited`, `[sched] task 2 (demo-b) exited`); no crash.

Notes:
- This is Phase 5 groundwork only (no processes/address-space separation, no user mode, no process syscalls, no IPC/signals/resource accounting).
- Output interleaving is expected (no console lock yet).
