/* pm512.S：證明「切到 protected mode」放得進一個開機磁區（影片 step01 的實驗，不是 repo 的程式） */
.code16
.global _start
_start:
    cli
    xorw    %ax, %ax
    movw    %ax, %ds
    movw    %ax, %ss
    movw    $0x7C00, %sp
    inb     $0x92, %al          /* 開 A20（fast gate）*/
    orb     $2, %al
    outb    %al, $0x92
    lgdt    gdtr
    movl    %cr0, %eax
    orb     $1, %al
    movl    %eax, %cr0
    ljmp    $0x08, $pm
.code32
pm: movw    $0x10, %ax
    movw    %ax, %ds
    movw    $0x0F50, 0xB8000    /* 亮白色的 'P' */
1:  hlt
    jmp     1b
.align 8
gdt:
    .quad 0
    .quad 0x00CF9A000000FFFF
    .quad 0x00CF92000000FFFF
gdtr:
    .word gdtr - gdt - 1
    .long gdt
end:
.fill 510 - (. - _start), 1, 0
.word 0xAA55
