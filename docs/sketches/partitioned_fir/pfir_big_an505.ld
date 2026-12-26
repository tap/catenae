/* Copyright 2026 Timothy Place
 * Throwaway (docs/sketches/partitioned_fir): beside platform/mps2_an505.ld, for the workloads
 * whose tables and rings pass the 4 MB that script gives data. QEMU's mps2-an505 has 16 MB of
 * PSRAM at 0x80000000 (hw/arm/mps2-tz.c), which that script leaves unused; .bss.pfir_big goes there.
 * NOLOAD and not between the start-up's __bss_start__ and __bss_end__: QEMU's RAM starts as zeros,
 * the stage's reset zeroes a ring and the designer writes every bin of a table that is read. */
MEMORY
{
    BIG (rw) : ORIGIN = 0x80000000, LENGTH = 16M
}

SECTIONS
{
    .pfir_big (NOLOAD) : {
        *(.bss.pfir_big*)
    } > BIG
}
INSERT BEFORE .bss;
