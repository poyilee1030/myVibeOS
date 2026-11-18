; first.asm：first.S 的 NASM 寫法（Intel 語法），比對兩個組譯器產生的 bytes
bits 16
    cli
    xor     ax, ax
    mov     ds, ax
    mov     sp, 0x7C00
    sti
    mov     ah, 0x0E
    mov     al, 0x41            ; 0x41 = 'A'
    int     0x10
    hlt
