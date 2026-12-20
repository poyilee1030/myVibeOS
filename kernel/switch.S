/* =============================================================================
 * switch.S — context switch（Step 13）
 * =============================================================================
 *  void task_switch(uint32_t *old_esp, uint32_t new_esp);
 *
 *  為什麼只存 4 個暫存器？task_switch 是一個普通的 C 函式呼叫（cdecl）：
 *    - eax、ecx、edx 是 caller-saved：呼叫它的 C 程式碼本來就不期待它們被保留
 *    - ebx、esi、edi、ebp 是 callee-saved：被呼叫的一方必須原樣還回去 → 推上堆疊
 *    - eip：call 指令已經把返回位址推上堆疊了
 *    - eflags（含 IF）：呼叫者在關中斷的狀態下呼叫，回來之後由呼叫者自己還原
 *  所以「一個 task 的全部狀態」= 它的堆疊 + 堆疊指標。存好 esp、換成另一個 task 的 esp、
 *  pop、ret——ret 跳到的是「另一個 task 當初呼叫 task_switch 的下一行」。
 *
 *  呼叫前（old 的堆疊）：                 換完 esp、pop 之前（new 的堆疊）：
 *      new_esp      ← 24(%esp)                edi  ← new_esp 指的地方
 *      old_esp      ← 20(%esp)                esi
 *      返回位址      ← 16(%esp)                ebx
 *      ebp  ebx  esi  edi（剛推的）              ebp
 *                                              返回位址（新 task：task_trampoline）
 * ========================================================================== */

.global task_switch
task_switch:
    pushl   %ebp
    pushl   %ebx
    pushl   %esi
    pushl   %edi
    movl    20(%esp), %eax      /* eax = old_esp（&prev->esp）*/
    movl    24(%esp), %ecx      /* ecx = new_esp：一定要在換堆疊之前讀，換了之後 24(%esp) 是別人的東西 */
    movl    %esp, (%eax)        /* 存下 old 的 esp：之後換回來時從這裡接著 pop */
    movl    %ecx, %esp          /* ★ 換堆疊：從這一行起，我們在另一個 task 的堆疊上 */
    popl    %edi
    popl    %esi
    popl    %ebx
    popl    %ebp
    ret                         /* 回到 new 當初呼叫 task_switch 的地方（或新 task 的 trampoline）*/
