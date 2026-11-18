/* labels.S：數字標籤 1: / 1b / 2f，與 .asciz、.fill、.word 產生的 bytes */
.code16
print:
1:  lodsb
    testb   %al, %al
    jz      2f
    int     $0x10
    jmp     1b
2:  ret
msg:
    .asciz  "OK"
    .fill   4, 1, 0xEE
    .word   0xAA55
