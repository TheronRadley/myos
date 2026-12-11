# Boot Process

## Current status

**Status:** VERIFIED (Phase 1–3 on QEMU/OVMF; Phase 4 baseline slice on QEMU BIOS/SeaBIOS, user-provided serial logs)

## Boot chain

1. Firmware loads Limine:
   - **UEFI path:** `EFI/BOOT/BOOTX64.EFI` from the ESP (used by `make run` with OVMF).
   - **BIOS path:** Limine BIOS stages installed in the image (`limine bios-install`) + `limine-bios.sys` (used by `make run-bios` / SeaBIOS; this is the path where VGA text mode is visibly displayed).
2. Limine reads `limine.conf` (from `boot/limine/`, `EFI/BOOT/`, or root).
3. Limine loads `boot/limine/kernel.elf` (ELF64, higher-half).
4. Limine sets up 64-bit long mode, paging, higher-half mapping, and a stack.
5. Limine jumps to the kernel ELF entry point (`_start`).
6. `_start` (`kernel/arch/x86_64/entry.S`) disables interrupts, switches to the kernel stack, clears RBP, calls `kmain()`.
7. `kmain()` (`kernel/arch/x86_64/boot.c`):
   - initializes COM1 serial
   - validates Limine base revision
   - captures boot info (bootloader name/version, HHDM offset, kernel phys/virt base, memory map, RSDP)
   - initializes framebuffer console (if Limine provides an RGB framebuffer)
   - initializes VGA text-mode console (0xB8000 via HHDM; mirrored console output)
   - prints diagnostics to serial and consoles
   - prints `MYOS: boot ok`
   - runs Phase 2 CPU/interrupt init + self-tests, prints `MYOS: phase2 ok`
   - runs Phase 3 PMM/VMM/heap init + self-tests, prints `MYOS: phase3 ok`
   - runs Phase 4 ACPI/PCI/RTC/keyboard/block init + checks (MADT/HPET/MCFG/FADT parse; IOAPIC+LAPIC routing when available, else PIC fallback; ECAM config when MCFG provides a usable window; HPET/PM-timer counter probes when present; virtio-blk LBA0 self-test when present), prints `MYOS: phase4 ok`
   - enters a minimal PS/2 keyboard echo loop (type to echo; ESC halts)

## Limine protocol requests (current)

- Base revision (v8 style, revision 2)
- Framebuffer request
- Memory map request
- HHDM request
- Kernel address request
- Bootloader info request
- RSDP request

## Boot artifacts

- `build/kernel.elf` — kernel ELF
- `dist/myos.img` — raw GPT disk image with FAT32 ESP (built by `make image`)

## Image layout (ESP)

```
EFI/BOOT/BOOTX64.EFI      Limine UEFI loader
EFI/BOOT/limine.conf       Limine config copy
limine.conf                Limine config copy
boot/limine/limine.conf    Limine config (canonical)
boot/limine/limine-bios.sys Limine BIOS stage (when available)
limine-bios.sys            Limine BIOS stage copy (when available)
boot/limine/kernel.elf    MyOS kernel
```

## Verification

- Build/ELF verification: `make verify` (PASS)
- Host unit tests: `make test` (PASS)
- QEMU UEFI boot (Phases 1–3): VERIFIED (user-provided OVMF serial logs)
- QEMU BIOS boot (Phase 4 baseline slice): VERIFIED (user-provided BIOS/SeaBIOS serial log; `MYOS: phase4 ok`; VGA text output visually confirmed)
- MADT/IOAPIC routing + keyboard echo slice (2026-12-11): VERIFIED (user-run QEMU OVMF smoke + BIOS/SeaBIOS interactive; IOAPIC+LAPIC routing active, typed keys echoed)

## Known limitations

- No SMP trampoline.
- No initramfs/modules loading.
- No panic backtrace/symbolization.
- Framebuffer console is basic (8x8 font, ASCII, no scrolling history).
- VGA text console is visible in BIOS/VGA text boots; under UEFI/GOP the framebuffer console is the displayed output.
