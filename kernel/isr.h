/* =============================================================================
 * isr.h — CPU 例外處理（ISR, Interrupt Service Routine）的公開介面
 * =============================================================================
 *  isr_stubs.S 的組語 stub 會把「中斷當下所有暫存器」照固定順序推上堆疊，
 *  再呼叫 C 的 isr_handler()。struct regs 就是那個堆疊框架的 C 視角——
 *  欄位順序必須與 stub 的 push 順序完全一致（見 isr_stubs.S 的說明）。
 * ========================================================================== */
#ifndef ISR_H
#define ISR_H

#include "types.h"

/* 中斷當下的暫存器快照。欄位由低位址往高位址排 = 由「最後 push」往「最先 push」排：
 *   ① stub push 的段暫存器（gs 最後推，所以位址最低）
 *   ② pusha 推的 8 個通用暫存器（esp 是 pusha 之前的值，僅供參考）
 *   ③ stub 推的向量編號與 error code（沒有 error code 的例外補 0）
 *   ④ CPU 進中斷時自動推的 eip/cs/eflags
 *   ⑤ 從 ring 3 進來時，CPU 先換到 TSS 的 ss0:esp0，再多推使用者的 esp 與 ss（在 ring 0 被中斷時沒有這兩格）
 */
struct regs {
    uint32_t gs, fs, es, ds;                          /* ① */
    uint32_t edi, esi, ebp, esp, ebx, edx, ecx, eax;  /* ② pusha 的順序 */
    uint32_t int_no, err_code;                        /* ③ */
    uint32_t eip, cs, eflags;                         /* ④ */
    uint32_t useresp, ss;                             /* ⑤ 只有從 ring 3 進來時 CPU 才推（Step 14）*/
};

void isr_install(void);   /* 把 0~31 號例外的 stub 填進 IDT（要先 idt_init）*/

/* 例外的個別處理程式（Step 10）：回 1 = 修好了，直接返回重新執行出事的指令；
 * 回 0 = 修不了，照舊印出現場並停機。目前只有 14 號（#PF）有人註冊。 */
typedef int (*exc_handler_t)(struct regs *r);
exc_handler_t isr_set_handler(uint8_t n, exc_handler_t h);   /* 回傳原本的 handler（Step 18：測試暫時換掉 #PF 再換回來）*/

#endif /* ISR_H */
