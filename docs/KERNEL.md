# Kernel

## Current status

**Status:** IN DEVELOPMENT (Phase 1/2/3 QEMU-verified; Phase 4 baseline + MADT/APIC routing/keyboard-echo + virtio-blk block + HPET/MCFG/ECAM + FADT/PM-timer slices QEMU-verified)

The kernel is a freestanding x86_64 ELF64 binary. It currently:
- boots via Limine v8 (UEFI path) and also boots via Limine BIOS/SeaBIOS path (`make run-bios`) when BIOS stages are installed
- initializes COM1 serial output
- initializes a basic framebuffer console (RGB framebuffer)
- initializes a VGA text-mode console (80x25 at physical `0xB8000`, mapped via HHDM) and mirrors kernel console output to it (visibly useful in BIOS/VGA text boot)
- reads Limine boot information (memory map, HHDM, kernel address, bootloader info, RSDP)
- prints boot diagnostics
- detects CPU features via CPUID/MSR
- installs its own GDT (kernel/user segments) and TSS (IST1 for double fault)
- installs an IDT with 256 ISR/IRQ stubs and C dispatch
- remaps/masks the legacy 8259 PIC (IRQ0-15 -> vectors 32-47)
- initializes PIT channel 0 for periodic IRQ0 ticks
- records LAPIC detection/MSR-enable state (MMIO register access deferred)
- records IOAPIC address groundwork (MMIO probe/routing deferred; ACPI MADT needed)
- initializes BSP per-CPU groundwork (GS base MSR)
- provides a minimal `context_switch` stack-swap primitive (groundwork for scheduler)
- provides `kprintf`/`ksnprintf` (including width/zero-padding for basic integer formatting)
- runs in-kernel self-tests: breakpoint exception (`int3`) resumes; PIT IRQ ticks observed under `sti`
- prints `MYOS: phase2 ok` when the Phase 2 self-tests pass
- initializes PMM (bitmap, Limine usable memory map), VMM (own PML4, kernel+HHDM 4GiB mapping, CR3 switch), and kernel heap (`kmalloc`/`kfree`/`kzalloc`)
- runs Phase 3 self-tests (PMM alloc/free + R/W, VMM map/write/read/unmap, heap alloc/free)
- prints `MYOS: phase3 ok` when Phase 3 self-tests pass
- discovers ACPI tables (RSDP/RSDT/XSDT signature+checksum validation, table listing; MADT/HPET/MCFG/FADT parsing)
- parses MADT (LAPIC/IOAPIC addresses, ISO mappings) and can route PIT/keyboard IRQs via IOAPIC+LAPIC (falls back to PIC)
- enumerates PCI devices (mechanism #1 config space)
- initializes CMOS RTC and reads current time
- initializes PS/2 keyboard driver (IRQ1, scancode set 1 ring buffer/key events)
- maintains a minimal device/driver registry for boot diagnostics
- exposes a minimal block-device interface and a virtio-blk legacy PCI driver (polling; LBA0 read self-test when a virtio-blk disk is attached)
- prints `MYOS: phase4 ok` when the Phase 4 baseline slice checks pass
- enters a minimal PS/2 keyboard echo loop (type to echo, ESC to halt) for interactive runtime proof

It does **not** yet implement: full process model (per-process address spaces/syscalls/user mode/ELF loading), filesystem, network/USB drivers, APIC timer/HPET timer interrupts, SMP, USB/network stack, or full memory protection policy (W^X/guard pages/OOM hardening beyond basic checks). Block-device support is limited to a minimal virtio-blk legacy PCI proof driver (no partition/filesystem layer). HPET is discovered/probed (counter read) but not programmed as a timer source.

Phase 5 groundwork (QEMU-verified 2026-12-11): minimal kernel-thread scheduler (`kernel/core/sched.c`) with round-robin preemption via PIT tick, cooperative yield/sleep, bootstrap task, and demo kernel threads (interleaved output + clean exits observed).

Phase 5 follow-up groundwork (code present in this branch, needs QEMU confirmation): `kprintf` uses a small IRQ-save spinlock to prevent garbled concurrent console/serial interleaving; scheduler has a minimal idle-task fallback and `sched_dump()` (`tasks` debug command); process-model groundwork (`kernel/core/process.c`, `kernel/include/kernel/process.h`) provides a fixed process table (PID/name/state/kind/PML4 placeholder), bootstrap kernel process registration, and `process_dump()` (`ps` debug command); scheduler-created kernel threads are linked to process records/PIDs and task exit marks the owning process zombie; syscall ABI/dispatch groundwork exists (`kernel/core/syscall.c`, `kernel/include/kernel/syscall.h`, IDs + kernel-side dispatch for `debug_write/exit/yield/getpid/sleep_ticks`, no ring-3 entry yet). Not yet wired into per-process address-space switching, user-mode execution, or ELF loading.

## Entry path

- `kernel/arch/x86_64/entry.S` — `_start`, stack setup, calls `kmain()`
- `kernel/arch/x86_64/boot.c` — Limine requests, boot info capture, console/VGA init, diagnostics, Phase 2/3/4 init + self-tests, halt
- `kernel/arch/x86_64/gdt.c` / `gdt_load.S` — GDT/TSS install
- `kernel/arch/x86_64/idt.c` / `isr_stubs.S` / `isr.c` — IDT, exception/IRQ dispatch
- `kernel/arch/x86_64/pic.c` — 8259 PIC remap/mask/EOI
- `kernel/arch/x86_64/pit.c` — PIT IRQ0 periodic tick counter
- `kernel/arch/x86_64/cpu.c` — CPUID/MSR/feature detection
- `kernel/arch/x86_64/apic.c` — LAPIC detection/MSR groundwork (MMIO deferred)
- `kernel/arch/x86_64/ioapic.c` — IOAPIC address recording groundwork (MMIO/routing deferred)
- `kernel/arch/x86_64/percpu.c` — BSP per-CPU state + GS base
- `kernel/arch/x86_64/context_switch.S` — callee-saved stack switch primitive
- `kernel/arch/x86_64/vmm.c` — 4-level paging / kernel address space
- `kernel/mm/pmm.c` — physical frame bitmap allocator
- `kernel/mm/heap.c` — kernel heap (`kmalloc`/`kfree`/`kzalloc`)
- `kernel/arch/x86_64/acpi.c` — ACPI RSDP/RSDT/XSDT discovery/validation + MADT/HPET/MCFG/FADT parsing
- `kernel/arch/x86_64/pci.c` — PCI mechanism #1 enumeration
- `kernel/arch/x86_64/rtc.c` — CMOS RTC
- `kernel/arch/x86_64/keyboard.c` — PS/2 keyboard IRQ1 driver
- `kernel/arch/x86_64/vga_text.c` — VGA text mode console (0xB8000)
- `kernel/arch/x86_64/virtio_blk.c` — virtio-blk legacy PCI block driver (polling)
- `kernel/core/device.c` — minimal device/driver registry
- `kernel/core/block.c` — minimal block-device interface

## Source layout (current)

```
kernel/
  arch/x86_64/
    entry.S          Entry point
    boot.c           Early C boot / diagnostics / phase init
    serial.c         COM1 serial driver
    console.c        Framebuffer text console (mirrors to VGA text)
    vga_text.c       VGA text mode console (0xB8000)
    gdt.c            GDT/TSS setup
    gdt_load.S       lgdt/ltr/segment reload
    idt.c            IDT setup
    isr_stubs.S      256 exception/IRQ entry stubs
    isr.c            Exception/IRQ dispatch + diagnostics
    pic.c            8259 PIC driver
    pit.c            PIT timer driver
    cpu.c            CPUID/MSR/feature detection
    apic.c           LAPIC groundwork
    ioapic.c         IOAPIC groundwork
    percpu.c         BSP per-CPU state
    context_switch.S Minimal context switch
    vmm.c            Virtual memory manager (paging)
    acpi.c           ACPI table discovery (MADT/HPET/MCFG/FADT)
    pci.c            PCI enumeration
    rtc.c            CMOS RTC driver
    keyboard.c       PS/2 keyboard driver
  mm/
    pmm.c            Physical memory manager
    heap.c           Kernel heap
  core/
    device.c         Minimal device/driver registry
    block.c          Minimal block-device interface
  include/
    limine.h         Vendored Limine v8 protocol header
    kernel/
      acpi.h apic.h block.h boot.h console.h context.h cpu.h device.h font8x8_basic.h gdt.h
      heap.h idt.h io.h ioapic.h isr.h keyboard.h pci.h percpu.h pic.h pit.h
      pmm.h printf.h rtc.h serial.h string.h types.h vga_text.h virtio_blk.h vmm.h
  lib/
    printf.c         Minimal kprintf/ksnprintf
    string.c         Freestanding string/memory helpers
```

## Build

```sh
make
make test
make verify
```

## Debug output

- Serial: COM1 (0x3F8), 115200 8N1
- Framebuffer: 8x8 ASCII console (if Limine provides an RGB framebuffer)
- VGA text mode: 80x25 text buffer at physical `0xB8000` (HHDM-mapped), mirrored from console output; visible when booted in real VGA text mode (e.g. `make run-bios` / SeaBIOS)

Boot markers:
- `MYOS: boot ok` — early boot/diagnostics completed (Phase 1 marker)
- `MYOS: phase2 ok` — Phase 2 self-tests passed (breakpoint exception resumed + PIT IRQ ticks observed)
- `MYOS: phase3 ok` — Phase 3 self-tests passed (PMM/VMM/heap)
- `MYOS: phase4 ok` — Phase 4 baseline slice checks passed (ACPI/PCI/RTC/keyboard initialized)

## Notes / limitations

- LAPIC/IOAPIC MMIO access is used when MADT provides an IOAPIC (Phase 4 routing groundwork). This relies on the kernel HHDM mapping covering the first 4GiB physical range. QEMU-verified on 2026-12-11 (MADT/ISO parsing, IOAPIC+LAPIC routing, PIT/keyboard IRQ routing, keyboard echo).
- HPET MMIO counter probe uses HHDM mapping (requires HPET base < 4GiB). QEMU-verified on 2026-12-11 (OVMF + BIOS/SeaBIOS; counter advancing; ECAM enabled for PCI config access).
- FADT/PM-timer probe reads the legacy ACPI PM timer I/O port when present (QEMU-verified on 2026-12-11, OVMF + BIOS/SeaBIOS).
- PIT remains the active timer source. When MADT/IOAPIC is available, PIT/keyboard IRQs are routed via IOAPIC+LAPIC and PIC is disabled; otherwise legacy PIC routing is used.
- APIC timer not implemented. HPET is parsed/probed (read-only counter check) but not used as a timer interrupt source.
- The interrupt frame currently covers ring-0 entries (no user-mode SS/RSP capture). User-mode support will extend this in Phase 7.
- VGA text mode is visible in BIOS/SeaBIOS boots; under UEFI/GOP the framebuffer console is the visible display.

## Phase 6 groundwork (VFS/ramfs, code-tested)

Minimal in-memory ramfs/VFS groundwork exists (`kernel/core/vfs.c`, `kernel/include/kernel/vfs.h`):

- root ramfs initialization at boot (`vfs_init()`)
- path lookup, mkdir/create, read/write, readdir, unlink, stat
- small kernel-global FD layer (open/close/read/write/seek/stat)
- boot-time seed dirs/files (`/bin`, `/etc`, `/dev`, `/tmp`, `/etc/motd`)
- debug prompt command `ls` dumps the ramfs tree

Host-side logic is covered by `tests/host/test_vfs.c` (passes in this environment). QEMU runtime confirmation for the boot-time `ls`/ramfs path is still pending (no QEMU/OVMF in sandbox). No mount table, no real disk-backed filesystem, no initramfs loader, no permissions model yet.

FAT32 read-only groundwork also exists (`kernel/core/fat32.c`, `kernel/include/kernel/fat32.h`): BPB mount, FAT chain traversal, root directory iteration, path lookup, file read (8.3 names only, read-only, no LFN/FAT12/FAT16/write). Host-tested by `tests/host/test_fat32.c` against an in-memory FAT32 image. Not yet wired into boot/VFS mount table.

## Phase 7 groundwork (ELF/syscall ABI, code-tested)

- Syscall ID/dispatch table groundwork exists (`kernel/core/syscall.c`, `kernel/include/kernel/syscall.h`); no ring-3 entry wired yet.
- ELF64 loader groundwork exists (`kernel/core/elf.c`, `kernel/include/kernel/elf.h`): validates ELF64 LE x86_64 headers, iterates PT_LOAD segments, copies file bytes and zero-fills BSS via an optional map callback. Host-tested (`tests/host/test_elf.c`).
- Not yet implemented: ring-3 entry, per-process user address-space loading, SYSCALL/SYSRET entry path, stable user ABI, init process, libc/runtime.
