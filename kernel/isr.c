/* =============================================================================
 * isr.c — CPU 例外的 C 端處理（Step 6）
 * =============================================================================
 *
 * 【分工】組語 stub（isr_stubs.S）負責「存/還原暫存器、統一堆疊框架、iret」
 *  這些 C 做不到的事；真正「決定怎麼處理」的邏輯放在這裡的 isr_handler。
 *
 * 【trap vs fault —— 兩種例外，兩種下場】
 *  - trap（如 3 號中斷點、4 號溢位）：CPU 推的 eip 指向「下一條指令」，
 *    處理完直接返回，程式若無其事地繼續跑。→ 我們印個訊息就 return。
 *  - fault（如 0 號除零、13 號 #GP、14 號 #PF）：eip 指向「出事的那條指令」，
 *    直接返回會再執行一次、再炸一次、無限輪迴。正經 OS 會修好原因（例如
 *    #PF 把頁調進來）再返回；現在還沒有可修的東西，所以印出完整暫存器
 *    現場（相當於 kernel panic 畫面）然後停機。
 * ========================================================================== */

#include "isr.h"
#include "file.h"
#include "process.h"
#include "task.h"
#include "signal.h"
#include "screen.h"
#include "idt.h"
#include "vga.h"

/* isr_stubs.S 匯出的表：32 個 stub 的位址 */
extern uint32_t isr_stub_table[32];

/* Intel 手冊 0~31 號例外的名字（保留的就標 reserved）*/
static const char *const exc_name[32] = {
    "Divide Error (#DE)",           "Debug (#DB)",
    "NMI",                          "Breakpoint (#BP)",
    "Overflow (#OF)",               "BOUND Range (#BR)",
    "Invalid Opcode (#UD)",         "Device Not Available (#NM)",
    "Double Fault (#DF)",           "Coprocessor Overrun",
    "Invalid TSS (#TS)",            "Segment Not Present (#NP)",
    "Stack Fault (#SS)",            "General Protection (#GP)",
    "Page Fault (#PF)",             "reserved (15)",
    "x87 FP Error (#MF)",           "Alignment Check (#AC)",
    "Machine Check (#MC)",          "SIMD FP (#XM)",
    "Virtualization (#VE)",         "Control Protection (#CP)",
    "reserved (22)",                "reserved (23)",
    "reserved (24)",                "reserved (25)",
    "reserved (26)",                "reserved (27)",
    "reserved (28)",                "reserved (29)",
    "reserved (30)",                "reserved (31)",
};

/* print_hex32：印 "0x" + 固定 8 位十六進位（freestanding 沒 printf，自己來）*/
static void print_hex32(uint32_t v) {
    static const char digits[] = "0123456789ABCDEF";
    vga_write("0x");
    for (int shift = 28; shift >= 0; shift -= 4) {
        vga_putchar(digits[(v >> shift) & 0xF]);
    }
}

/* 十進位（印 pid 用；這個檔案的 print_hex32 是自己的版本，所以不 include print.h）*/
static void print_udec(uint32_t v) {
    char buf[10];
    int n = 0;
    do {
        buf[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n) {
        vga_putchar(buf[--n]);
    }
}

/* 印 " name=0x........"，讓暫存器 dump 一行行排整齊 */
static void print_reg(const char *name, uint32_t v) {
    vga_write(name);
    vga_putchar('=');
    print_hex32(v);
}

static exc_handler_t exc_handlers[32];   /* .bss，開機清零 = 都沒有人註冊 */

exc_handler_t isr_set_handler(uint8_t n, exc_handler_t h) {
    exc_handler_t old = 0;
    if (n < 32) {                         /* 只有 CPU 例外（0–31）；IRQ 走 irq.c 自己的表 */
        old = exc_handlers[n];
        exc_handlers[n] = h;
    }
    return old;
}

void isr_install(void) {
    for (int i = 0; i < 32; i++) {
        idt_set_gate((uint8_t)i, isr_stub_table[i]);
    }
}

/* -----------------------------------------------------------------------------
 * isr_handler：所有 0~31 號例外的共同 C 入口（由 isr_common 呼叫）
 * --------------------------------------------------------------------------- */
void isr_handler(struct regs *r);   /* 給 -Wmissing-prototypes 類警告一個交代 */

void isr_handler(struct regs *r) {
    /* 有人註冊了這個例外、而且說修好了（例如 #PF 把頁映射好了）：直接返回，
     * iret 回到出事的那條指令重新執行。這就是檔頭說的「正經 OS 會修好原因再返回」。 */
    exc_handler_t h = exc_handlers[r->int_no & 31];
    if (h && h(r)) {
        signal_deliver(r);             /* Step 28 */
        return;
    }

    /* Step 14：出事的是 ring 3 的程式（被打斷時的 CS 低 2 位 = 3），而且是它自己的錯（fault）：
     * 只結束這個 task，kernel 照常跑。task_exit 不會返回，這個中斷框架連同堆疊之後由 reap 回收。
     * NMI、machine check、double fault 是硬體或 kernel 的事，剛好發生在 ring 3 也不能怪它：照舊走下面的路。
     * #DB（1）算程式的錯：ring 3 用 popf 就能打開 TF，沒有除錯器在接；放它走下面的路等於讓任何程式停掉整台。
     * #BP、#OF（3、4）的門是 DPL 0，ring 3 的 int3、into 會變成 #GP，走不到這裡。 */
    uint32_t n = r->int_no & 31;
    int fault = !(n == 2 || n == 3 || n == 4 || n == 8 || n == 18);  /* NMI、trap、#DF、#MC 不算程式的錯 */
    if ((r->cs & 3) == 3 && fault) {
        vga_write("ring 3 fault in pid ");
        print_udec(task_current()->proc->pid);
        vga_write(": ");
        vga_write(exc_name[r->int_no & 31]);
        vga_write(", killed (eip ");
        print_hex32(r->eip);
        vga_write(", err ");
        print_hex32(r->err_code);
        vga_write(")\n");
        file_say(task_current()->proc, "crashed: ");      /* Step 56：在視窗的終端機裡跑的，上面那一行它看不到 */
        file_say(task_current()->proc, exc_name[r->int_no & 31]);
        file_say(task_current()->proc, "\n");
        task_exit_with(-1);              /* Step 15：被殺的結束碼是 -1（task_wait 收得到）*/
    }

    if (r->int_no == 3 || r->int_no == 4) screen_leave();
    else                                  screen_halt();   /* Step 52：要停機了。圖形模式時印的字沒有人看得到 */
    vga_set_color(VGA_LIGHT_RED, VGA_BLACK);
    vga_write("EXC ");
    print_hex32(r->int_no);
    vga_write(": ");
    vga_write(exc_name[r->int_no & 31]);
    vga_write("  err=");
    print_hex32(r->err_code);
    vga_write("  eip=");
    print_hex32(r->eip);
    vga_putchar('\n');
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);

    /* trap（中斷點/溢位）：eip 已指向下一條指令，返回就能繼續跑 */
    if (r->int_no == 3 || r->int_no == 4) {
        return;
    }

    /* fault：返回會無限重複觸發。印出完整現場後停機（教學版 panic）。 */
    vga_write("  ");
    print_reg("eax", r->eax); print_reg("  ebx", r->ebx);
    print_reg("  ecx", r->ecx); print_reg("  edx", r->edx);
    vga_putchar('\n');
    vga_write("  ");
    print_reg("esi", r->esi); print_reg("  edi", r->edi);
    /* pusha 存的 esp 指向例外框架本身（int_no 處），對讀 dump 的人沒意義；
     * 被中斷程式當下的 esp 要再跳過 int_no/err_code/eip/cs/eflags 共 20 bytes。
     * （走到這裡的一定是 ring 0 的例外：ring 3 的在上面就結束掉了，所以沒有 useresp/ss 這兩格。）*/
    print_reg("  ebp", r->ebp); print_reg("  esp", r->esp + 20);
    vga_putchar('\n');
    vga_write("  ");
    print_reg("cs ", r->cs);  print_reg("  eflags", r->eflags);
    vga_putchar('\n');

    vga_set_color(VGA_LIGHT_RED, VGA_BLACK);
    vga_write("Unrecoverable fault. System halted.\n");
    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
}
