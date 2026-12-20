/* crt0.S — 使用者程式的進入點（Step 15）
 *  連結在 0x40000000 的第一個 byte（user.ld 把 .text.start 排在最前面）。
 *  enter_user 用 iret 跳到這裡：呼叫 main，main 的回傳值交給 exit。exit 不會返回。 */
.section .text.start
.global _start
_start:
    call    main
    movl    %eax, %ebx          /* exit 的參數：main 的回傳值 */
    movl    $0, %eax            /* SYS_EXIT */
    int     $0x80
1:  jmp     1b                  /* 不會走到這裡 */
