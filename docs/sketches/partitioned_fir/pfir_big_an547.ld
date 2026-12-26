/* Copyright 2026 Timothy Place
 * Throwaway (docs/sketches/partitioned_fir): beside platform/mps3_an547.ld, for the workloads
 * whose tables and rings pass the 2 MB that script gives data. QEMU's mps3-an547 has 2 GB of DDR
 * at 0x60000000 (hw/arm/mps2-tz.c), of which that script takes the first 16 MB for read-only
 * tables; .bss.pfir_big goes in the 16 MB after them. NOLOAD and not between the
 * start-up's __bss_start__ and __bss_end__: QEMU's RAM starts as zeros, the stage's reset zeroes a
 * ring and the designer writes every bin of a table that is read. */
MEMORY
{
    BIG (rw) : ORIGIN = 0x61000000, LENGTH = 16M
}

SECTIONS
{
    .pfir_big (NOLOAD) : {
        *(.bss.pfir_big*)
    } > BIG
}
INSERT BEFORE .bss;
