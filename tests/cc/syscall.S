/* syscall.S — tests/cc 的程式用 gcc 編的時候，要有人提供 syscall（CC 內建）。照 cdecl：參數在 [esp+4] 起 */
.global syscall
syscall:
    pushl   %ebx                /* cdecl 規定要還原 */
    movl    8(%esp), %eax
    movl    12(%esp), %ebx
    movl    16(%esp), %ecx
    movl    20(%esp), %edx
    int     $0x80
    popl    %ebx
    ret
