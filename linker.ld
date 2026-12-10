/*
 * MyOS kernel linker script (x86_64, Limine, higher-half)
 *
 * Based on the Limine C template layout (public domain / 0BSD in upstream),
 * adapted for MyOS naming and comments.
 *
 * IMPORTANT:
 * - Limine requests must be in a WRITABLE load segment because Limine writes
 *   response pointers back into request structures.
 * - The kernel is linked at the higher half (0xFFFFFFFF80000000).
 * - Sections are page-aligned so we can apply per-region permissions later.
 */

OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)

ENTRY(_start)

PHDRS
{
    limine_requests PT_LOAD FLAGS(6); /* RW */
    text            PT_LOAD FLAGS(5); /* R X */
    rodata          PT_LOAD FLAGS(4); /* R */
    data            PT_LOAD FLAGS(6); /* RW */
}

SECTIONS
{
    /* Higher-half kernel base mandated by Limine. */
    . = 0xFFFFFFFF80000000;
    __kernel_start = .;

    /* Limine requests: must be writable (bootloader writes responses). */
    .limine_requests : {
        KEEP(*(.limine_requests_start))
        KEEP(*(.limine_requests))
        KEEP(*(.limine_requests_end))
    } :limine_requests

    . = ALIGN(CONSTANT(MAXPAGESIZE));
    __text_start = .;
    .text : {
        *(.text .text.*)
    } :text
    __text_end = .;

    . = ALIGN(CONSTANT(MAXPAGESIZE));
    __rodata_start = .;
    .rodata : {
        *(.rodata .rodata.*)
    } :rodata

    .note.gnu.build-id : {
        *(.note.gnu.build-id)
    } :rodata
    __rodata_end = .;

    . = ALIGN(CONSTANT(MAXPAGESIZE));
    __data_start = .;

    /* GOT/PLT sections may be emitted by some toolchains; keep them explicit. */
    .got : {
        *(.got .got.*)
    } :data

    .got.plt : {
        *(.got.plt .got.plt.*)
    } :data

    .data : {
        *(.data .data.*)
    } :data
    __data_end = .;

    /* BSS must be last in the data mapping. */
    . = ALIGN(CONSTANT(MAXPAGESIZE));
    __bss_start = .;
    .bss : {
        *(COMMON)
        *(.bss .bss.*)
    } :data
    __bss_end = .;

    __kernel_end = .;

    /DISCARD/ : {
        *(.eh_frame*)
        *(.note .note.*)
        *(.comment)
    }
}
