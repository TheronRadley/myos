# Kernel

## Current status

**Status:** IN DEVELOPMENT (Phase 1 skeleton)

The kernel is a minimal freestanding x86_64 ELF64 binary. It currently:
- boots via Limine v8 (UEFI)
- initializes COM1 serial output
- initializes a basic framebuffer console
- reads Limine boot information (memory map, HHDM, kernel address, bootloader info)
- prints boot diagnostics
- halts

It does **not** yet implement interrupts, memory management, scheduling, syscalls, drivers (beyond serial/console), filesystems, or user mode.

## Entry path

- `kernel/arch/x86_64/entry.S` — `_start`, stack setup, calls `kmain()`
- `kernel/arch/x86_64/boot.c` — Limine requests, boot info capture, diagnostics, halt

## Source layout (current)

```
kernel/
  arch/x86_64/
    entry.S      Entry point
    boot.c       Early C boot code / diagnostics
    serial.c     COM1 serial driver
    console.c    Framebuffer text console
  include/
    limine.h     Vendored Limine v8 protocol header
    kernel/
      boot.h
      console.h
      io.h
      serial.h
      string.h
      types.h
  lib/
    string.c     Freestanding string/memory helpers
```

## Build

```sh
make
make verify
```

## Debug output

- Serial: COM1 (0x3F8), 115200 8N1
- Framebuffer: 8x8 ASCII console (if Limine provides a framebuffer)

The boot marker `MYOS: boot ok` is printed to serial/console when early boot completes.
