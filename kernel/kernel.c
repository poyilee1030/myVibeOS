/* =============================================================================
 * kernel.c — 第一支用 C 寫的 kernel（Step 4）
 * =============================================================================
 *
 * 【freestanding 環境】
 *  這支 C 跑在「裸機」上：沒有作業系統、沒有標準函式庫(libc)、沒有 crt0 啟動碼。
 *  因此跟一般 Linux 上的 C 程式很不一樣：
 *    - 不能 #include <stdio.h> 之類的標準標頭，連 uint8_t 這種型別都要自己定義。
 *    - 進入點不是 main()，而是被組語 trampoline 呼叫的 kernel_main()。
 *    - 環境不會幫我們做任何事——連「.bss 全域變數清零」都得靠組語自己來
 *      （見 stage2.S 在 call kernel_main 之前的清 bss 程式碼）。
 *
 * 【這一步做什麼】
 *  kernel_main 把一行字寫到 VGA 文字緩衝區與序列埠，證明「我們已經從手寫組語
 *  成功跳進 C 的世界」。真正的螢幕驅動（捲動、游標、座標）留到 Step 5。
 * ========================================================================== */

/* freestanding 不保證有 <stdint.h>，自己定義會用到的型別 */
typedef unsigned char  uint8_t;
typedef unsigned short uint16_t;

/* -----------------------------------------------------------------------------
 * outb：把一個 byte 寫到指定的 I/O 埠。
 *   C 本身沒有 I/O 指令，必須用 inline 組語。約束子的意思：
 *     "a"(val)  → 把 val 放進 AL（outb 規定來源是 AL）
 *     "Nd"(port)→ 把 port 放進 DX，或當成 0~255 的立即數
 * --------------------------------------------------------------------------- */
static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

#define VGA_MEM   ((volatile uint16_t *)0xB8000)  /* VGA 文字模式緩衝區起點 */
#define VGA_COLS  80                              /* 文字模式一列 80 格 */
#define COM1      0x3F8                           /* 序列埠 COM1 的資料埠 */
#define ATTR      0x0F                            /* 顏色屬性：亮白字、黑底 */

/* -----------------------------------------------------------------------------
 * kernel_main：組語 trampoline 用 `call` 跳進來的 C 進入點（cdecl，無參數）
 * --------------------------------------------------------------------------- */
void kernel_main(void) {
    const char *msg = "[C] kernel_main running -- we are in C now!";

    /* 寫在第 2 列（row 1），才不會蓋掉 stage2 寫在第 1 列的 [PM] 訊息 */
    volatile uint16_t *vga = VGA_MEM + VGA_COLS;

    for (int i = 0; msg[i] != '\0'; i++) {
        /* VGA 每格 2 bytes：高 byte = 屬性、低 byte = 字元 */
        vga[i] = ((uint16_t)ATTR << 8) | (uint8_t)msg[i];
        outb(COM1, (uint8_t)msg[i]);   /* 同時送序列埠，讓無圖形介面也驗證得到 */
    }
    outb(COM1, '\r');
    outb(COM1, '\n');

    /* kernel_main 這一步不需要返回；返回後由 stage2.S 的 hlt 迴圈兜著。 */
}
