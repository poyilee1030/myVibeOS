/* user.ld — ring 3 程式的連結位址：0x40000000（第 256 個 PDE，和 kernel 用的區域分開）*/
ENTRY(_start)
SECTIONS {
    . = 0x40000000;
    .text : { *(.text) *(.rodata*) *(.data) *(.bss) }
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame) }
}
