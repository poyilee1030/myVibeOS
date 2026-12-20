/* elf.ld — Step 17 起使用者程式連結成 ELF（hello、counter）。
 *  兩個 PT_LOAD 段，用 PHDRS 明講（不讓 ld 自己決定、也不把 ELF 標頭載進記憶體）：
 *    text：0x40000000 起，程式碼與唯讀資料，r-x（crt0 的 _start 排第一個，entry = 0x40000000）
 *    data：下一個 4 KB 邊界起，.data 與 .bss，rw-；.bss 只佔記憶體、不佔檔案（p_memsz > p_filesz）
 *  兩段不共用任何一頁，loader 才能替它們設不同的權限。
 *  Step 14 的 ring3.S 仍用 user.ld（平面二進位，編進 kernel）。 */
ENTRY(_start)
PHDRS {
    text PT_LOAD FLAGS(5);      /* PF_R | PF_X */
    data PT_LOAD FLAGS(6);      /* PF_R | PF_W */
}
SECTIONS {
    . = 0x40000000;
    .text   : { *(.text.start) *(.text*) } :text
    .rodata : { *(.rodata*) } :text
    . = ALIGN(0x1000);
    .data   : { *(.data*) } :data
    .bss    : { *(.bss*) *(COMMON) } :data
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame) }
}
