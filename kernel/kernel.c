/* =============================================================================
 * kernel.c — kernel 進入點（Step 10：分頁）
 * =============================================================================
 *  這一步打開分頁：之後 CPU 用的每個位址都要經過 page directory / page table 翻譯。
 *    idt / irq / pit / keyboard   Step 6–8 的中斷、計時器、鍵盤（不變）
 *    pmm_init()                   Step 9：E820 地圖 → 4 KB 頁框的配置器
 *    paging_init()                頁表從 PMM 拿；一對一映射前 4 MB；載入 CR3、設 CR0.PG
 *
 *  驗證方式：把 0xC0000000 映射到新頁框寫值、從實體位址讀回；同一頁框的第二個虛擬位址；
 *  解除映射後查不到；寫需求分頁區的未映射位址，由 #PF handler 當場配頁、指令重新執行。
 *  全部成立印 PASS，最後進入鍵盤回顯模式。
 * ========================================================================== */

#include "vga.h"
#include "idt.h"
#include "isr.h"
#include "irq.h"
#include "pit.h"
#include "keyboard.h"
#include "pmm.h"
#include "print.h"
#include "paging.h"

#define PIT_HZ  100                     /* tick 頻率：100 Hz → 一個 tick = 10ms */

/* wait_char：等到鍵盤給出一個字元（Step 8；hlt 與空窗的說明見 Step 8 的章）*/
static char wait_char(void) {
    int c;
    while ((c = keyboard_getchar()) < 0) {
        __asm__ volatile ("hlt");
    }
    return (char)c;
}

/* print_result：自我測試的結論，PASS 綠色、FAIL 紅色 */
static void print_result(const char *name, int ok) {
    vga_set_color(ok ? VGA_LIGHT_GREEN : VGA_LIGHT_RED, VGA_BLACK);
    vga_write(ok ? "[test] PASS: " : "[test] FAIL: ");
    vga_write(name);
    vga_putchar('\n');
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);
}

/* pmm_selftest：Step 9 的驗收，這一步當回歸測試、在開分頁之前跑；配的頁全部還回去，每一步印出來，全部成立回 1 */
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

/* paging_selftest：照 Step 10 的驗收順序操作分頁，每一步印出來，全部成立回 1 */
static int paging_selftest(void) {
    int ok = 1;

    /* ① 高位址映射：先配資料頁，再 map（map_page 會自己替 0xC0000000 那一區配 page table）*/
    uint32_t frame = pmm_alloc_frame();
    if (frame == 0 || frame >= IDENTITY_LIMIT || map_page(0xC0000000u, frame, PG_WRITE) != 0) {
        vga_write("[test] no usable frame below 4 MB\n");   /* 下面要用實體位址讀它，必須在一對一映射裡 */
        return 0;
    }
    *(volatile uint32_t *)0xC0000000u = 0xCAFEBABEu;           /* 透過新的虛擬位址寫 */
    uint32_t via_phys = *(volatile uint32_t *)frame;            /* 透過一對一映射（實體位址）讀 */
    vga_write("[test] map 0xc0000000 -> ");
    print_hex32(frame);
    vga_write(", write 0xcafebabe, read back via ");
    print_hex32(frame);
    vga_write(": ");
    print_hex32(via_phys);
    vga_putchar('\n');
    ok &= (via_phys == 0xCAFEBABEu);

    /* ② 同一個頁框的第二個虛擬位址（別名）*/
    map_page(0xC0001000u, frame, PG_WRITE);
    uint32_t via_alias = *(volatile uint32_t *)0xC0001000u;
    vga_write("[test] alias 0xc0001000 -> ");
    print_hex32(frame);
    vga_write(" reads ");
    print_hex32(via_alias);
    vga_putchar('\n');
    ok &= (via_alias == 0xCAFEBABEu);

    /* ③ 解除映射 */
    unmap_page(0xC0000000u);
    uint32_t after = virt_to_phys(0xC0000000u);
    vga_write("[test] unmap 0xc0000000: lookup -> ");
    vga_write(after == 0xFFFFFFFFu ? "not mapped\n" : "STILL MAPPED\n");
    ok &= (after == 0xFFFFFFFFu);

    /* ④ 需求分頁：寫一個還沒映射的位址，#PF handler 配一頁、映射、返回，寫入重新執行 */
    vga_write("[test] write to unmapped 0xd0000000 ...\n");
    *(volatile uint32_t *)0xD0000000u = 0x12345678u;
    uint32_t v = *(volatile uint32_t *)0xD0000000u;
    vga_write("[test] value at 0xd0000000 = ");
    print_hex32(v);
    vga_putchar('\n');
    ok &= (v == 0x12345678u);
    return ok;
}

void kernel_main(void) {
    vga_init();

    vga_set_color(VGA_LIGHT_CYAN, VGA_BLACK);
    vga_write("vibeOS -- paging (Step 10)\n");
    vga_set_color(VGA_DARK_GREY, VGA_BLACK);
    vga_write("==========================\n");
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
    print_result("pmm", pmm_selftest());

    paging_init();                      /* 建頁表、一對一映射前 4 MB、開 CR0.PG */

    print_result("paging", paging_selftest());
    vga_write("Echo mode: type anything (Step 12 turns this into a shell).\n");

    for (;;) {
        char c = wait_char();
        if (c >= ' ' || c == '\n') {   /* 只回顯可見字元與換行（Step 8 自審的修正）*/
            vga_putchar(c);
        }
    }
}
