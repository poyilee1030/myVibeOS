/* sizes.S：同一個 mov 寫成 b / w / l 三種尾碼，在 .code16 與 .code32 底下各組譯一次，看機器碼差在哪 */
.code16
    movb    $1, %al
    movw    $1, %ax
    movl    $1, %eax
.code32
    movb    $1, %al
    movw    $1, %ax
    movl    $1, %eax
