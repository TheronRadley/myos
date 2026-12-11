# Boot Process

## Current status

**Status:** IMPLEMENTED (code), NOT VERIFIED (no QEMU/OVMF runtime test in current environment)

## Boot chain (intended)

1. UEFI firmware loads `EFI/BOOT/BOOTX64.EFI` (Limine v8.x UEFI loader) from the ESP.
2. Limine reads `limine.conf` (from `boot/limine/`, `EFI/BOOT/`, or root).
3. Limine loads `boot/limine/kernel.elf` (ELF64, higher-half).
4. Limine sets up 64-bit long mode, paging, higher-half mapping, and a stack.
5. Limine jumps to the kernel ELF entry point (`_start`).
6. `_start` (`kernel/arch/x86_64/entry.S`) disables interrupts, switches to the kernel stack, clears RBP, calls `kmain()`.
7. `kmain()` (`kernel/arch/x86_64/boot.c`):
   - initializes COM1 serial
   - validates Limine base revision
   - initializes framebuffer console (if available)
   - captures boot info (bootloader name/version, HHDM offset, kernel phys/virt base, memory map)
   - prints diagnostics to serial and framebuffer console
   - prints `MYOS: boot ok`
   - halts

## Limine protocol requests (current)

- Base revision (v8 style, revision 2)
- Framebuffer request
- Memory map request
- HHDM request
- Kernel address request
- Bootloader info request

## Boot artifacts

- `build/kernel.elf` — kernel ELF
- `dist/myos.img` — raw GPT disk image with FAT32 ESP (built by `make image`)

## Image layout (ESP)

```
EFI/BOOT/BOOTX64.EFI      Limine UEFI loader
EFI/BOOT/limine.conf       Limine config copy
limine.conf                Limine config copy
boot/limine/limine.conf    Limine config (canonical)
boot/limine/kernel.elf    MyOS kernel
```

## Verification

- Build/ELF verification: `make verify` (PASS)
- Host unit tests: `make test` (PASS)
- QEMU UEFI boot: **BLOCKED** in current environment (no `qemu-system-x86_64`, no OVMF)

## Known limitations

- No runtime boot confirmation yet.
- No SMP trampoline.
- No initramfs/modules loading.
- No panic backtrace/symbolization.
- Framebuffer console is basic (8x8 font, ASCII, no scrolling history).
