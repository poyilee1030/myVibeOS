/* user.ld — ring 3 程式的連結位址：0x40000000（第 256 個 PDE，和 kernel 用的區域分開）
 * 全部放進一個段、做成平面二進位：.bss 也變成實際的 0 跟著複製（Step 17 改用 ELF 才分開）。*/
ENTRY(_start)
SECTIONS {
    . = 0x40000000;
    .text : { *(.text.start) *(.text*) *(.rodata*) *(.data*) *(.bss*) *(COMMON) }   /* crt0 的 _start 排第一個 */
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame) }
}
