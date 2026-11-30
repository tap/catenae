/* Copyright 2026 Timothy Place and the catenae contributors
 * Carried from DspTap's platform/mps3_an547.ld (NOTICE.md): .rodata in its own output section,
 * placed in ITCM. */
/* Linker script for the Arm MPS3 AN547 FPGA image (Cortex-M55) as modeled
 * by QEMU's mps3-an547 machine. The ELF is loaded directly into RAM by
 * QEMU's -kernel loader, so .data needs no load-time copy (VMA == LMA).
 *
 * Memory map (QEMU model):
 *   ITCM   512 KB @ 0x00000000  - vector table (VTOR resets to 0) + read-only data
 *   SRAM     2 MB @ 0x01000000  - code
 *   DTCM   512 KB @ 0x20000000  - stack
 *   ISRAM    2 MB @ 0x21000000  - data + bss + heap
 *   DDR     16 MB @ 0x60000000  - CMSIS-DSP's tables, on the legs that link it, the asynchronous
 *                                 converter's banks and bridge's tables (of the board's 2 GB)
 */
MEMORY
{
    ITCM (rx)  : ORIGIN = 0x00000000, LENGTH = 512K
    CODE (rx)  : ORIGIN = 0x01000000, LENGTH = 2M
    DTCM (rw)  : ORIGIN = 0x20000000, LENGTH = 512K
    DATA (rw)  : ORIGIN = 0x21000000, LENGTH = 2M
    DDR (r)    : ORIGIN = 0x60000000, LENGTH = 16M
}

__stack_top = ORIGIN(DTCM) + LENGTH(DTCM);
/* MSPLIM (set in Reset_Handler): the stack owns all of DTCM, so the lowest
 * address it may legally reach is the region base. */
__stack_limit = ORIGIN(DTCM);

ENTRY(Reset_Handler)

SECTIONS
{
    .vectors : {
        KEEP(*(.vectors))
    } > ITCM

    .text : {
        *(.text*)
        KEEP(*(.init))
        KEEP(*(.fini))
    } > CODE

    /* CMSIS-DSP's tables, on the legs whose FFT back end it is (PLAN.md section 7.2): its inits
     * name every length's, so the link keeps them all, more than ITCM holds beside the battery's
     * constants, and ISRAM's heap is the battery's. In DDR, where QEMU's loader puts them as it
     * puts the rest. Named before .rodata, so this rule claims them first. */
    .rodata_cmsis : {
        *libCMSISDSP.a:*(.rodata*)
    } > DDR

    /* bridge's tables (catenae/bridge.h), its rows in each format and the designs in double they
     * are made from (bridge_tables.h): a battery that runs every design in every format holds them
     * all, more than ITCM holds beside the rest of its constants. In DDR beside CMSIS-DSP's; an
     * image that runs one design in one format holds a few kilobytes of them. */
    .rodata_bridge : {
        *(.rodata.*bridge_rows* .rodata.*bridge_design*)
    } > DDR

    /* The asynchronous converter's banks (catenae/async_bank.h): 1 MB in four formats in the image
     * of the two large banks, more than ITCM holds. In DDR as CMSIS-DSP's, each table its own
     * section under -fdata-sections, named for its k_async_ constant. */
    .rodata_async : {
        *(.rodata.*k_async_*)
    } > DDR

    /* Its own output section, so the size probes read .text and .rodata apart; in ITCM, beside
     * the vectors, so the battery's code has the 2 MB of SRAM to itself. */
    .rodata : {
        *(.rodata*)
    } > ITCM

    .ARM.extab : {
        *(.ARM.extab* .gnu.linkonce.armextab.*)
    } > CODE

    .ARM.exidx : {
        __exidx_start = .;
        *(.ARM.exidx* .gnu.linkonce.armexidx.*)
        __exidx_end = .;
    } > CODE

    .preinit_array : {
        PROVIDE_HIDDEN(__preinit_array_start = .);
        KEEP(*(.preinit_array*))
        PROVIDE_HIDDEN(__preinit_array_end = .);
    } > CODE

    .init_array : {
        PROVIDE_HIDDEN(__init_array_start = .);
        KEEP(*(SORT(.init_array.*)))
        KEEP(*(.init_array*))
        PROVIDE_HIDDEN(__init_array_end = .);
    } > CODE

    .fini_array : {
        PROVIDE_HIDDEN(__fini_array_start = .);
        KEEP(*(SORT(.fini_array.*)))
        KEEP(*(.fini_array*))
        PROVIDE_HIDDEN(__fini_array_end = .);
    } > CODE

    .data : {
        *(.data*)
    } > DATA

    .bss (NOLOAD) : {
        __bss_start__ = .;
        *(.bss*)
        *(COMMON)
        __bss_end__ = .;
    } > DATA

    .heap (NOLOAD) : ALIGN(8) {
        __heap_start__ = .;
        . = ORIGIN(DATA) + LENGTH(DATA);
        __heap_end__ = .;
    } > DATA

    /* librdimon's (unused, weak) _sbrk references `end`; satisfy it. */
    PROVIDE(end = __heap_start__);
}
