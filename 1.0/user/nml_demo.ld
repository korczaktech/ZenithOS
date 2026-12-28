ENTRY(_start)
PHDRS
{
    text PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
}
SECTIONS
{
    . = 0x0000008000000000;
    .text : ALIGN(4096)
    {
        KEEP(*(.text._start))
        *(.text .text.* .ltext .ltext.*)
    } :text
    .rodata : ALIGN(4096)
    {
        *(.rodata .rodata.* .lrodata .lrodata.*)
    } :text
    .data : ALIGN(4096)
    {
        *(.data .data.* .ldata .ldata.* .sdata .sdata.*)
        *(.init_array .init_array.*)
        *(.fini_array .fini_array.*)
    } :data
    .bss (NOLOAD) : ALIGN(4096)
    {
        *(COMMON)
        *(.bss .bss.* .lbss .lbss.* .sbss .sbss.*)
    } :data
    /DISCARD/ :
    {
        *(.comment)
        *(.note .note.*)
        *(.eh_frame .eh_frame_hdr)
    }
}
