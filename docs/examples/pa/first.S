/* first.S：boot.S 開頭那幾行，用來對照 AT&T 寫法與機器碼 */
.code16
    cli
    xorw    %ax, %ax
    movw    %ax, %ds
    movw    $0x7C00, %sp
    sti
    movb    $0x0E, %ah
    movb    $0x41, %al          /* 0x41 = 'A' */
    int     $0x10
    hlt
