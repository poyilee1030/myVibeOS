/* =============================================================================
 * kernel.c — kernel 進入點（Step 8：PS/2 鍵盤）
 * =============================================================================
 *  這一步 kernel 第一次能接收輸入：
 *    idt_init() / isr_install()   Step 6 的例外框架
 *    irq_install()                Step 7：remap PIC、填 IDT 32~47
 *    pit_init(100)                Step 7：計時器（這一步也靠它每 10ms 叫醒主迴圈，見下面 hlt 的說明）
 *    keyboard_init()              掛上 IRQ1：按鍵的 scancode 進環狀緩衝區
 *    sti                          打開中斷總開關
 *
 *  驗證方式：要求使用者打 "Hello, World!" 再按 Enter，逐字回顯；Enter 之後印出
 *  scancode 統計與最早的 16 個 scancode，並和預期的字串比對印 PASS / FAIL。
 *  之後進入回顯模式：打什麼印什麼（Step 12 會把它換成 shell）。
 *  headless 測試用 QEMU monitor 的 sendkey 打字（tests/boot.keys）。
 * ========================================================================== */

#include "vga.h"
#include "idt.h"
#include "isr.h"
#include "irq.h"
#include "pit.h"
#include "keyboard.h"

#define PIT_HZ     100                  /* tick 頻率：100 Hz → 一個 tick = 10ms */
#define TEST_LINE  "Hello, World!"      /* 驗收要打的那一行 */
#define LINE_MAX   64                   /* 一行最多收幾個字元（再多就不收，但照樣回顯）*/

/* print_dec：印十進位正整數（freestanding 沒 printf，自己來）*/
static void print_dec(uint32_t v) {
    char buf[10];
    int  i = 0;
    do {
        buf[i++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (i--) {
        vga_putchar(buf[i]);
    }
}

/* print_hex8：印一個 byte 的兩位十六進位（scancode 習慣用十六進位看）*/
static void print_hex8(uint8_t v) {
    const char *digits = "0123456789abcdef";
    vga_putchar(digits[v >> 4]);
    vga_putchar(digits[v & 0xF]);
}

/* str_eq：兩個字串完全相同嗎（沒有 libc 的 strcmp）*/
static int str_eq(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

/* wait_char：等到鍵盤給出一個字元。
 *   hlt 讓 CPU 睡到下一個中斷。注意這裡有一個空窗：如果按鍵的 IRQ1 剛好在
 *   「keyboard_getchar() 回 -1」之後、「hlt」之前進來，CPU 會睡過頭，直到下一個中斷才醒。
 *   這裡不怕，因為 PIT 每 10ms 一定會叫醒它一次——最多晚 10ms 看到那個鍵。 */
static char wait_char(void) {
    int c;
    while ((c = keyboard_getchar()) < 0) {
        __asm__ volatile ("hlt");
    }
    return (char)c;
}

/* read_line：回顯並收一行，直到 Enter。不處理退格這類行編輯（Step 12 的事）：
 * 控制字元（Tab、Backspace、Esc…）不收也不回顯，螢幕上看到的永遠等於收進來的。 */
static void read_line(char *line, int max) {
    int n = 0;
    for (;;) {
        char c = wait_char();
        if (c == '\n') {
            vga_putchar(c);
            break;
        }
        if (n < max - 1 && c >= ' ') {
            line[n++] = c;
            vga_putchar(c);             /* 回顯：鍵盤不會自己把字印到螢幕上 */
        }
    }
    line[n] = '\0';
}

void kernel_main(void) {
    vga_init();

    vga_set_color(VGA_LIGHT_CYAN, VGA_BLACK);
    vga_write("vibeOS -- PS/2 keyboard (Step 8)\n");
    vga_set_color(VGA_DARK_GREY, VGA_BLACK);
    vga_write("================================\n");
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);

    idt_init();
    isr_install();
    vga_write("idt: 256 gates ready, exceptions 0..31 installed.\n");

    irq_install();
    vga_write("pic: IRQ 0..15 remapped to vectors 32..47 (all masked).\n");

    pit_init(PIT_HZ);
    vga_write("pit: channel 0 at ");
    print_dec(PIT_HZ);
    vga_write(" Hz, IRQ0 handler hooked & unmasked.\n");

    keyboard_init();
    vga_write("kbd: PS/2 keyboard on IRQ1 (scancode set 1), ring buffer ");
    print_dec(KBD_BUF_SIZE);
    vga_write(" bytes.\n");

    /* 所有 handler 都掛好、遮罩都設好之後才開中斷（Step 7 的規矩）*/
    __asm__ volatile ("sti");
    vga_write("sti: interrupts enabled -- the timer is now live.\n");

    vga_write("\n[test] type \"" TEST_LINE "\" then Enter:\n> ");
    char line[LINE_MAX];
    read_line(line, LINE_MAX);

    struct kbd_stats st;
    keyboard_stats(&st);
    vga_write("kbd: ");
    print_dec(st.scancodes);
    vga_write(" scancodes (");
    print_dec(st.makes);
    vga_write(" make, ");
    print_dec(st.breaks);
    vga_write(" break), ");
    print_dec(st.dropped);
    vga_write(" dropped.\n");

    uint8_t first[16];
    uint32_t n = keyboard_trace(first, 16);
    vga_write("first scancodes:");
    for (uint32_t i = 0; i < n; i++) {
        vga_putchar(' ');
        print_hex8(first[i]);
    }
    vga_putchar('\n');

    if (str_eq(line, TEST_LINE)) {
        vga_set_color(VGA_LIGHT_GREEN, VGA_BLACK);
        vga_write("[test] PASS: keyboard read \"" TEST_LINE "\"\n");
    } else {
        vga_set_color(VGA_LIGHT_RED, VGA_BLACK);
        vga_write("[test] FAIL: expected \"" TEST_LINE "\", got \"");
        vga_write(line);
        vga_write("\"\n");
    }
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);
    vga_write("Echo mode: type anything (Step 12 turns this into a shell).\n");

    for (;;) {
        char c = wait_char();
        if (c >= ' ' || c == '\n') {   /* 只回顯可見字元與換行：Esc（27）鏡像到 COM1 會被終端機當成控制序列 */
            vga_putchar(c);
        }
    }
}
