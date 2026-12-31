/* =============================================================================
 * idt.c — 建立並載入 IDT（Step 6）
 * =============================================================================
 *
 * 【IDT 是什麼？】
 *  Protected mode 下，CPU 收到中斷/例外「第 n 號」時，會到 IDT 的第 n 格
 *  （gate descriptor，8 bytes）查出：
 *      - 處理函式的位址（offset，拆成高低兩半存）
 *      - 要用哪個 code segment 執行它（selector → 我們的 GDT code 段 0x08）
 *      - 門的種類與權限（type_attr）
 *  然後自動 push eflags/cs/eip（部分例外再多 push 一個 error code）、跳過去。
 *
 * 【gate descriptor 的 8 bytes 佈局】（32-bit interrupt gate）
 *      bytes 0-1  offset[15:0]    處理函式位址低 16 bits
 *      bytes 2-3  selector        code segment 選擇子（0x08）
 *      byte  4    zero            保留，必須是 0
 *      byte  5    type_attr       P(1) DPL(2) S(1) type(4)
 *      bytes 6-7  offset[31:16]   處理函式位址高 16 bits
 *
 *  type_attr = 0x8E = 1000_1110b：
 *      P=1（這格有效）、DPL=00（只允許 ring0 觸發門）、S=0（系統描述符）、
 *      type=1110（32-bit interrupt gate：進入時 CPU 自動清 IF，關掉巢狀中斷）。
 * ========================================================================== */

#include "idt.h"

#define IDT_ENTRIES  256
#define CODE_SEL     0x08     /* GDT 裡的 kernel code 段（見 boot/stage2.S）*/
#define GATE_INT32   0x8E     /* P=1, DPL=0, 32-bit interrupt gate */
#define GATE_INT32_U 0xEE     /* P=1, DPL=3, 32-bit interrupt gate：ring 3 可以用 int n 進來（Step 15）*/

/* 一格 gate descriptor。__attribute__((packed)) 禁止編譯器為了對齊而在
 * 欄位之間塞 padding——這是「照硬體規格擺 bytes」的結構，一個 byte 都不能歪。 */
struct idt_entry {
    uint16_t offset_low;      /* handler 位址 [15:0] */
    uint16_t selector;        /* code segment 選擇子 */
    uint8_t  zero;            /* 保留 */
    uint8_t  type_attr;       /* P/DPL/S/type */
    uint16_t offset_high;     /* handler 位址 [31:16] */
} __attribute__((packed));

/* lidt 要吃的 6-byte 描述：表的大小-1 與線性位址（和 GDT 的 gdt_descriptor 同款）*/
struct idt_ptr {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed));

/* 表本體：未初始化 → 進 .bss，由 stage2.S 開機時清零。
 * 清零的格子 P=0（不存在），誤觸會變成一個查得到的例外，而不是亂跳。 */
static struct idt_entry idt[IDT_ENTRIES];
static struct idt_ptr   idtp;

static void set_gate(uint8_t n, uint32_t handler, uint8_t type_attr) {
    idt[n].offset_low  = (uint16_t)(handler & 0xFFFF);
    idt[n].selector    = CODE_SEL;
    idt[n].zero        = 0;
    idt[n].type_attr   = type_attr;
    idt[n].offset_high = (uint16_t)((handler >> 16) & 0xFFFF);
}

void idt_set_gate(uint8_t n, uint32_t handler) {
    set_gate(n, handler, GATE_INT32);
}

/* idt_set_gate_user：DPL 3 的門。軟體中斷（int n）時 CPU 檢查 CPL ≤ 門的 DPL；
 * 硬體中斷與例外不檢查。所以只有這種門，ring 3 才能主動打進來。 */
void idt_set_gate_user(uint8_t n, uint32_t handler) {
    set_gate(n, handler, GATE_INT32_U);
}

void idt_init(void) {
    idtp.limit = (uint16_t)(sizeof(idt) - 1);   /* 和 GDT 一樣：大小要減 1 */
    idtp.base  = (uint32_t)&idt;

    idt_load();
}

/* idt_load（Step 40）：表大家共用一份，可是 IDTR 每顆 CPU 自己有一個，所以每一顆都要自己 lidt */
void idt_load(void) {
    /* lidt 只是把「表在哪」記進 CPU 的 IDTR 暫存器；之後 CPU 每次接到中斷
     * 都會即時來查這塊記憶體，所以先 lidt、後填格子也完全沒問題。 */
    __asm__ volatile ("lidt %0" : : "m"(idtp));
}
