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
        *(.text .text.*)
    } :text
    .rodata : ALIGN(4096)
    {
        *(.rodata .rodata.*)
    } :text
    .data : ALIGN(4096)
    {
        *(.data .data.*)
    } :data
    .bss : ALIGN(4096)
    {
        *(COMMON)
        *(.bss .bss.*)
    } :data
    /DISCARD/ :
    {
        *(.comment)
        *(.note .note.*)
        *(.eh_frame .eh_frame_hdr)
    }
}
