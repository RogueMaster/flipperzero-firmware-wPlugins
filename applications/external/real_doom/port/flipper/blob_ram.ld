/*
 * flipper-doom: the engine image for the RAM build (fap_ram), loaded from
 * the SD card into heap blocks by the app (no flash written).
 *
 * Two segments: CODE (.text, .rodata) and RAM (.got, .data, .bss). Both are
 * linked at placeholder addresses that build_blob.sh puts in place of
 * CODE_ORIGIN and RAM_ORIGIN; it links twice, at two pairs of them, and
 * tools/mkblob_ram.py finds the words to move by comparing the two.
 * Code reaches globals and constants through the GOT (r9), so the segments
 * may land anywhere relative to each other.
 */

MEMORY
{
    CODE (rx) : ORIGIN = CODE_ORIGIN, LENGTH = 256K
    RAM (rw)  : ORIGIN = RAM_ORIGIN, LENGTH = 128K
}

ENTRY(fz_engine_main)

SECTIONS
{
    .text :
    {
        KEEP(*(.text.fz_engine_main))
        *(.text .text.*)
    } > CODE

    .rodata :
    {
        *(.rodata .rodata.*)
        *(.data.rel.ro .data.rel.ro.*)
        . = ALIGN(4);
    } > CODE

    /* the start-up code (D_DoomMainSetup), last: once done, these bytes are
       pages of the page cache (PG_AddFixedPages in D_DoomMain) */
    .fzonce :
    {
        __fzonce_start = .;
        KEEP(*(.fzonce))
        . = ALIGN(4);
        __fzonce_end = .;
        __code_end = .;
    } > CODE

    .got :
    {
        __ram_start = .;
        *(.got.plt) *(.igot.plt) *(.got) *(.igot)
    } > RAM AT > CODE

    .data :
    {
        *(.data .data.*)
        . = ALIGN(4);
        __data_end = .;
    } > RAM AT > CODE

    .bss (NOLOAD) :
    {
        *(.bss .bss.*) *(COMMON)
        . = ALIGN(4);
        __bss_end = .;
    } > RAM

    /DISCARD/ :
    {
        *(.ARM.exidx*) *(.ARM.extab*) *(.comment) *(.init) *(.fini)
    }
}
