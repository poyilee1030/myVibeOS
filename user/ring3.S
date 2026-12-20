/* =============================================================================
 * user/ring3.S — 第一個 ring 3 程式（Step 14）
 * =============================================================================
 *  連結在 0x40000000（user/user.ld），做成平面二進位，kernel 用 .incbin 把它包進映像，
 *  執行前複製到一個帶 PG_USER 的頁。它還不能呼叫 kernel（system call 是 Step 15），
 *  所以和 kernel 溝通的方式是「共用的資料區」：開頭 20 bytes 是固定的格式
 *  （kernel/kernel.c 的 struct ring3_shared，兩邊要一起改）。
 *
 *  做的事：把自己讀到的 CS、SS 寫進資料區，然後無窮迴圈數數。kernel 把 mode 改成 1，它就執行 cli；
 *  改成 2，就去讀 kernel 的頁 0x100000。兩個都是 ring 3 不准做的事。
 * ========================================================================== */
.code32
.section .text
.global _start
_start:                         /* 0x40000000 */
    jmp     main                /* 2 bytes，跳過下面的資料區 */
.align 4
cs_seen:    .long 0             /* +4  */
ss_seen:    .long 0             /* +8  */
counter:    .long 0             /* +12 */
mode:       .long 0             /* +16：kernel 寫，0 = 只數數、1 = cli、2 = 讀 kernel 的頁 */

main:
    movl    %cs, %eax
    movl    %eax, cs_seen       /* 低 2 位就是目前的特權等級（CPL）*/
    movl    %ss, %eax
    movl    %eax, ss_seen
1:
    incl    counter
    movl    mode, %eax
    cmpl    $1, %eax
    je      2f
    cmpl    $2, %eax
    je      3f
    jmp     1b
2:
    cli                         /* ring 3、IOPL=0：#GP */
    jmp     1b
3:
    movl    0x00100000, %eax    /* kernel 的 page directory，頁沒有 PG_USER：#PF */
    jmp     1b
