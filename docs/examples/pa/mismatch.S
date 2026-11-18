/* mismatch.S：尾碼和暫存器大小對不上，GAS 會拒絕組譯 */
.code16
    movw    $1, %al             /* w = 16 bits，但 %al 只有 8 bits */
