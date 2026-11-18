/* memops.S：$ 立即數、符號、(暫存器) 三種運算元，對照 Intel 語法 */
.code32
.global _start
_start:
    movl    $msg, %esi          /* $msg：msg 的位址本身 */
    movl    msg, %eax           /* msg：到 msg 那個位址讀 4 bytes */
    movb    (%esi), %al         /* (%esi)：esi 指到的那個 byte */
    movb    %al, (%edi)         /* 寫到 edi 指到的那個 byte */
    movb    $0x0F, 1(%edi)      /* 1(%edi)：edi + 1 那個 byte */
msg:
    .asciz  "Hi"
