/* crt0.S — 使用者程式的進入點（Step 15；Step 24 加上 argc、argv）
 *  連結在 0x40000000 的第一個 byte（elf.ld 把 .text.start 排在最前面）。
 *  enter_user 用 iret 跳到這裡，不是 call：堆疊上沒有返回位址，有的是 kernel 排好的（kernel/elf.c 的 push_args）
 *      [esp] = argc，[esp+4] 起 = argv[0]、argv[1]…、0，再往上是字串
 *  把 argc 與「argv 陣列的位址」照 cdecl 推好，call main(argc, argv)；回傳值交給 exit，exit 不會返回。
 *  進來時 esp 是 16 的倍數；先空 8 bytes，推完兩個參數之後 call main 的當下仍然是（i386 ABI 的約定）。 */
.section .text.start
.global _start
_start:
    xorl    %ebp, %ebp          /* 最外層的堆疊框：沒有上一層 */
    movl    (%esp), %eax        /* argc */
    leal    4(%esp), %edx       /* argv = &argv[0]：陣列就在 argc 的上面 */
    subl    $8, %esp
    pushl   %edx                /* 第二個參數 argv */
    pushl   %eax                /* 第一個參數 argc */
    call    main
    movl    %eax, %ebx          /* exit 的參數：main 的回傳值 */
    movl    $0, %eax            /* SYS_EXIT */
    int     $0x80
1:  jmp     1b                  /* 不會走到這裡 */
