/* =============================================================================
 * kernel.c — kernel 進入點（Step 9：E820 記憶體地圖 + 實體記憶體管理）
 * =============================================================================
 *  這一步 kernel 第一次知道「機器有多少 RAM、哪裡能用」：
 *    （stage2.S 在 real mode 先用 int 0x15/E820 把記憶體地圖存到 0x500）
 *    idt / irq / pit / keyboard   Step 6–8 的中斷、計時器、鍵盤（不變）
 *    pmm_init()                   讀 0x500 的地圖，建 4 KB 頁框的 bitmap
 *
 *  驗證方式：配三個頁框、還一個再配（要拿回同一個）、重複釋放（要被拒絕）、
 *  全部還回去之後空頁框數要回到原值，全部成立印 PASS。最後進入鍵盤回顯模式。
 * ========================================================================== */

#include "vga.h"
#include "idt.h"
#include "isr.h"
#include "irq.h"
#include "pit.h"
#include "keyboard.h"
#include "pmm.h"
#include "print.h"

#define PIT_HZ  100                     /* tick 頻率：100 Hz → 一個 tick = 10ms */

/* wait_char：等到鍵盤給出一個字元（Step 8；hlt 與空窗的說明見 Step 8 的章）*/
static char wait_char(void) {
    int c;
    while ((c = keyboard_getchar()) < 0) {
        __asm__ volatile ("hlt");
    }
    return (char)c;
}

/* pmm_selftest：照 Step 9 的驗收順序呼叫 PMM，每一步印出來，全部成立回 1 */
static int pmm_selftest(void) {
    int ok = 1;
    uint32_t before = pmm_free_count();

    uint32_t a = pmm_alloc_frame();
    uint32_t b = pmm_alloc_frame();
    uint32_t c = pmm_alloc_frame();
    vga_write("[test] alloc 3 frames: ");
    print_hex32(a);
    vga_putchar(' ');
    print_hex32(b);
    vga_putchar(' ');
    print_hex32(c);
    vga_putchar('\n');
    ok &= (a != 0 && b == a + PAGE_SIZE && c == b + PAGE_SIZE);   /* 從最低的空頁框起，連號 */

    pmm_free_frame(b);
    uint32_t d = pmm_alloc_frame();                /* 剛還的那格在最前面：應該拿回同一格 */
    vga_write("[test] free ");
    print_hex32(b);
    vga_write(", alloc again -> ");
    print_hex32(d);
    vga_write(d == b ? " (reused)\n" : " (NOT reused)\n");
    ok &= (d == b);

    int first  = pmm_free_frame(d);
    int second = pmm_free_frame(d);                /* 同一格還兩次：第二次要被拒絕 */
    vga_write("[test] double free of ");
    print_hex32(d);
    vga_write(second < 0 ? " rejected\n" : " ACCEPTED (bug)\n");
    ok &= (first == 0 && second < 0);

    pmm_free_frame(a);
    pmm_free_frame(c);
    vga_write("[test] free count back to ");
    print_dec(pmm_free_count());
    vga_putchar('\n');
    ok &= (pmm_free_count() == before);
    return ok;
}

void kernel_main(void) {
    vga_init();

    vga_set_color(VGA_LIGHT_CYAN, VGA_BLACK);
    vga_write("vibeOS -- physical memory manager (Step 9)\n");
    vga_set_color(VGA_DARK_GREY, VGA_BLACK);
    vga_write("==========================================\n");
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

    __asm__ volatile ("sti");
    vga_write("sti: interrupts enabled.\n\n");

    pmm_init();                         /* 印出 E820 地圖、bitmap 的位置與空頁框數 */

    if (pmm_selftest()) {
        vga_set_color(VGA_LIGHT_GREEN, VGA_BLACK);
        vga_write("[test] PASS: pmm\n");
    } else {
        vga_set_color(VGA_LIGHT_RED, VGA_BLACK);
        vga_write("[test] FAIL: pmm\n");
    }
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);
    vga_write("Echo mode: type anything (Step 12 turns this into a shell).\n");

    for (;;) {
        char c = wait_char();
        if (c >= ' ' || c == '\n') {   /* 只回顯可見字元與換行（Step 8 自審的修正）*/
            vga_putchar(c);
        }
    }
}
