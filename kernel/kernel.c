/* =============================================================================
 * kernel.c — kernel 進入點（Step 13：多工）
 * =============================================================================
 *  開機自我測試之後變成 init（Step 21：shell 在 ring 3）。Step 13 起，kernel_main 本身是 pid 0，排程器可以在 IRQ0
 *  把 CPU 換給別的 task（自我測試建了四個：兩個合作、兩個只能被搶佔）。
 *    idt / irq / pit / keyboard   Step 6–8 的中斷、計時器、鍵盤（不變）
 *    pmm_init()                   Step 9：E820 地圖 → 4 KB 頁框的配置器
 *    paging_init()                Step 10：頁表、一對一映射前 4 MB、CR3、CR0.PG
 *    heap_init()                  Step 11：heap 放在 0xE0000000，kmalloc / kfree
 *    task_init()                  Step 13：kernel_main 變成 pid 0，之後 task_create 的 task 輪流跑
 *    gdt_init()                   Step 14：ring 3 的段與 TSS
 *    mouse_init()                 Step 53：同一顆 8042 上的滑鼠（IRQ12）
 *    syscall_init()               Step 15：int 0x80（DPL 3 的門）
 *    ata_init() / disk_init()     Step 22：ATA PIO 硬碟驅動；檔案系統留在硬碟上（Step 16–21 是 Stage 1 讀進來的 RAM disk）
 *    fat_mount()                  Step 16：FAT12（Step 23 起可以寫：fatw_selftest）
 *    elf_selftest()               Step 17：從檔案系統載入 ELF，每個行程自己的 page directory
 *    uaccess_selftest()           Step 18：CR0.WP 開著，kernel 碰使用者記憶體只走 copy_from_user / copy_to_user
 *    files_selftest()             Step 19：FILES.ELF 用 open、read、close 讀檔，結束時 kernel 關掉它沒關的 fd
 *    spawn_selftest()             Step 20：SPAWN.ELF 在 ring 3 啟動、等待別的程式；它留下的孤兒由 pid 0 收
 *    abi_selftest()               Step 21：給 shell 用的新 system call 不信任使用者的指標與個數
 *    pci_init()                   Step 29：掃描 PCI 匯流排 0，找到網卡
 *    screen_init()                Step 52：找顯示卡；平常還是文字模式
 *    e1000_init()                 Step 30：網卡驅動，DMA 與中斷收送封包
 *    smp_init()                   Step 40：從 ACPI 找出有幾顆 CPU，其他的叫醒、報到、睡著
 *    net_init()                   Step 31：netd 收封包，ARP 用 IP 位址問出 MAC
 *    init_run()                   Step 21：pid 0 變成 init，啟動 SHELL.ELF（ring 3）、等它、再啟動；收孤兒（不會返回）
 *
 *  驗證方式：Step 9–12 的自我測試與 shell 照跑（回歸）；Step 13 的 tasks_selftest 驗合作式讓出、
 *  搶佔與回收，tests/boot.keys 最後打 ps。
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
#include "heap.h"
#include "init.h"
#include "pic.h"
#include "task.h"
#include "gdt.h"
#include "syscall.h"
#include "process.h"
#include "ata.h"
#include "layout.h"
#include "disk.h"
#include "journal.h"
#include "fat.h"
#include "uaccess.h"
#include "elf.h"
#include "syscall_nr.h"
#include "io.h"
#include "wait.h"
#include "file.h"
#include "swap.h"
#include "pci.h"
#include "screen.h"
#include "input.h"
#include "mouse.h"
#include "e1000.h"
#include "net.h"
#include "arp.h"
#include "icmp.h"
#include "ip.h"
#include "socket.h"
#include "tcp.h"
#include "udp.h"
#include "vm.h"
#include "smp.h"
#include "lock.h"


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

/* heap_report：heap 現在有幾塊、空著多少；回傳 heap_walk 的結果（0 = 完好）*/
static int heap_report(uint32_t *blocks, uint32_t *free_bytes, uint32_t *pages) {
    uint32_t free_blocks;
    return heap_walk(blocks, &free_blocks, free_bytes, pages);
}

/* heap_selftest：照 Step 11 的驗收順序呼叫 kmalloc / kfree，每一步印出來，全部成立回 1 */
static int heap_selftest(void) {
    int ok = 1;
    uint32_t blocks, free_bytes, pages;

    /* ① 三個大小不同的區塊：位址連續、都對齊 16 */
    uint8_t *a = kmalloc(10);
    uint8_t *b = kmalloc(100);
    uint8_t *c = kmalloc(32);
    vga_write("[test] kmalloc 10, 100, 32 -> ");
    print_hex32((uint32_t)a);
    vga_putchar(' ');
    print_hex32((uint32_t)b);
    vga_putchar(' ');
    print_hex32((uint32_t)c);
    int aligned = a && b && c && (((uint32_t)a | (uint32_t)b | (uint32_t)c) & (HEAP_ALIGN - 1)) == 0;
    vga_write(aligned ? " (16-byte aligned)\n" : " (NOT aligned)\n");
    ok &= aligned;

    /* ② 還掉中間那塊再要一塊小的：first-fit 拿回同一個位置，多的切成空塊 */
    kfree(b);
    uint8_t *d = kmalloc(50);
    vga_write("[test] free ");
    print_hex32((uint32_t)b);
    vga_write(", kmalloc 50 -> ");
    print_hex32((uint32_t)d);
    vga_write(d == b ? " (reused, split)\n" : " (NOT reused)\n");
    ok &= (d == b);

    /* ③ 錯誤的釋放：被拒絕，heap 照樣完好 */
    kfree(a);
    kfree(a);                                    /* 重複釋放 */
    kfree(c + 8);                                /* 指到區塊中間 */
    kfree(c);
    kfree(d);
    int walk = heap_report(&blocks, &free_bytes, &pages);
    ok &= (walk == 0);
    vga_write("[test] free all -> ");
    print_dec(blocks);
    vga_write(blocks == 1 ? " block, " : " blocks, ");
    print_dec(free_bytes);
    vga_write(walk == -1 ? " bytes free (heap corrupted)\n" :
              walk == -2 ? " bytes free (NOT coalesced)\n" : " bytes free (coalesced)\n");
    ok &= (blocks == 1 && free_bytes == PAGE_SIZE - 16);

    /* ④ 比 heap 現有的空間大：heap 向 PMM 要頁長大 */
    uint8_t *big = kmalloc(10000);
    ok &= (heap_report(&blocks, &free_bytes, &pages) == 0);
    vga_write("[test] kmalloc 10000 -> ");
    print_hex32((uint32_t)big);
    vga_write(", heap grew to ");
    print_dec(pages);
    vga_write(" pages\n");
    ok &= (big != 0 && pages == 3);
    if (big) {
        int good = 1;
        for (uint32_t i = 0; i < 10000; i++) {
            big[i] = (uint8_t)(i * 7);
        }
        for (uint32_t i = 0; i < 10000; i++) {
            good &= (big[i] == (uint8_t)(i * 7));
        }
        vga_write(good ? "[test] wrote and checked 10000 bytes\n" : "[test] data MISMATCH in 10000 bytes\n");
        ok &= good;
    }
    kfree(big);
    ok &= (heap_report(&blocks, &free_bytes, &pages) == 0);
    vga_write("[test] kfree -> ");
    print_dec(blocks);
    vga_write(blocks == 1 ? " block, " : " blocks, ");
    print_dec(free_bytes);
    vga_write(" bytes free\n");
    ok &= (blocks == 1 && free_bytes == 3 * PAGE_SIZE - 16);

    /* ⑤ 超過上限：回 0，heap 不變 */
    void *huge = kmalloc(8u << 20);
    uint32_t before = pages;
    ok &= (heap_report(&blocks, &free_bytes, &pages) == 0);
    vga_write("[test] kmalloc 8 MB -> ");
    print_hex32((uint32_t)huge);
    vga_write(" (over the 4 MB heap limit)\n");
    ok &= (huge == 0 && pages == before);
    return ok;
}

/* -----------------------------------------------------------------------------
 * spurious_selftest：ROADMAP 待辦一（假的 IRQ7 / IRQ15）的驗收
 *  QEMU 不會產生假中斷，所以用軟體中斷 int 0x27 / 0x2f 走同一條 IRQ7 / IRQ15 的路
 *  （CPU 照樣經過 IDT 的 39 / 47 號 gate，但 PIC 根本沒有送這個中斷，ISR 裡沒有它——
 *  正是假中斷的樣子）。要在 IRQ0 的 handler 裡做：那時主 PIC 的 ISR bit 0 = 1，
 *  多送一個 non-specific EOI 就會把它清掉，讀 ISR 就看得出來。
 * --------------------------------------------------------------------------- */
static irq_handler_t pit_handler;           /* 原本掛在 IRQ0 的 PIT handler */
static volatile int  spur_state;            /* 0 = 還沒開始、1 = 等下一個 IRQ0、2 = 量完了 */
static uint16_t isr_in_irq0, isr_after7, isr_after15;

static void print_0x8(uint8_t v) {         /* 一個 byte 印成 0x01（ISR、selector 用）*/
    vga_write("0x");
    print_hex8(v);
}

static void irq0_probe(struct regs *r) {
    pit_handler(r);                         /* tick 照數 */
    if (spur_state != 1) {
        return;
    }
    isr_in_irq0 = pic_read_isr();           /* 主 PIC：IRQ0 正在服務 → 0x01 */
    __asm__ volatile ("int $0x27");         /* 假的 IRQ7 */
    isr_after7 = pic_read_isr();
    __asm__ volatile ("int $0x2f");         /* 假的 IRQ15 */
    isr_after15 = pic_read_isr();
    spur_state = 2;
}

static int spurious_selftest(void) {
    pit_handler = irq_get_handler(0);
    irq_set_handler(0, irq0_probe);
    spur_state = 1;
    while (spur_state != 2) {
        __asm__ volatile ("hlt");           /* 等下一個 IRQ0（10 ms 內）*/
    }
    irq_set_handler(0, pit_handler);

    vga_write("[test] in IRQ0: master ISR = ");
    print_0x8((uint8_t)isr_in_irq0);
    vga_putchar('\n');
    vga_write("[test] spurious IRQ7 (int 0x27): ");
    vga_write((uint8_t)isr_after7 == (uint8_t)isr_in_irq0 ? "no EOI, master ISR still " : "EOI sent! master ISR now ");
    print_0x8((uint8_t)isr_after7);
    vga_putchar('\n');
    vga_write("[test] spurious IRQ15 (int 0x2f): ");
    vga_write((uint8_t)isr_after15 == (uint8_t)isr_in_irq0 ? "EOI only for master IRQ2, master ISR still "
                                                           : "wrong EOI! master ISR now ");
    print_0x8((uint8_t)isr_after15);
    vga_write(", slave ISR ");
    print_0x8((uint8_t)(isr_after15 >> 8));
    vga_putchar('\n');
    vga_write("irq: spurious IRQ7 x");
    print_dec(irq_spurious_count(7));
    vga_write(", IRQ15 x");
    print_dec(irq_spurious_count(15));
    vga_putchar('\n');
    return (uint8_t)isr_in_irq0 == 0x01 && isr_after7 == isr_in_irq0 && isr_after15 == isr_in_irq0
        && irq_spurious_count(7) == 1 && irq_spurious_count(15) == 1;
}

/* -----------------------------------------------------------------------------
 * tasks_selftest：Step 13 的驗收
 *  ① 合作式：A、B 各迴圈 3 次，每次在 order[] 記一個字母再 task_yield()。環上的順序是
 *     kernel → A → B → kernel …，kernel 自己什麼都不記、一直讓出，所以記錄應該是 ABABAB。
 *  ② 搶佔式：C、D 是無窮迴圈、從不讓出。kernel 也不讓出、只盯著 tick 數 30 個 tick；
 *     兩個計數器都前進了，就表示 IRQ0 真的把 CPU 從不肯放手的 task 手上搶走了。
 *  ③ 回收：A、B 自己結束、C、D 被殺，都變成 zombie；kernel 讓出一次，schedule 裡的 reap 回收它們。
 * --------------------------------------------------------------------------- */
static char order[8];
static volatile uint32_t order_n;
static volatile uint32_t count_c, count_d;

static void coop(char letter) {
    for (int i = 0; i < 3; i++) {
        if (order_n < sizeof(order) - 1) {
            order[order_n++] = letter;
        }
        task_yield();
    }
}
static void task_a(void) { coop('A'); }
static void task_b(void) { coop('B'); }
static void task_c(void) { for (;;) count_c++; }
static void task_d(void) { for (;;) count_d++; }

static int tasks_selftest(void) {
    int ok = 1;
    uint32_t blocks0, free0, pages0;
    heap_report(&blocks0, &free0, &pages0);

    struct task *a = task_create("A", task_a);
    struct task *b = task_create("B", task_b);
    if (!a || !b) {
        vga_write("[test] task_create failed\n");
        return 0;
    }
    uint32_t pa = a->pid, pb = b->pid;
    vga_write("[test] created A (pid ");
    print_dec(pa);
    vga_write("), B (pid ");
    print_dec(pb);
    vga_write(")\n");
    while (task_alive(pa) || task_alive(pb)) {
        task_yield();
    }
    order[order_n] = 0;
    vga_write("[test] yield order: ");
    vga_write(order);
    vga_putchar('\n');
    ok &= (order_n == 6 && order[0] == 'A' && order[1] == 'B' && order[2] == 'A' &&
           order[3] == 'B' && order[4] == 'A' && order[5] == 'B');

    struct task *c = task_create("C", task_c);
    struct task *d = task_create("D", task_d);
    if (!c || !d) {
        vga_write("[test] task_create failed\n");
        return 0;
    }
    uint32_t pc = c->pid, pd = d->pid;
    uint32_t t0 = pit_ticks();
    while (pit_ticks() - t0 < 30) {
        /* 不讓出：只有 IRQ0 的搶佔能讓 C、D 跑 */
    }
    uint32_t cc = count_c, cd = count_d;
    vga_write("[test] preempt: C (pid ");
    print_dec(pc);
    vga_write(") and D (pid ");
    print_dec(pd);
    vga_write(cc && cd ? ") never yield, both counted in 30 ticks\n" : ") never yield, NOT both counted\n");
    ok &= (cc != 0 && cd != 0);

    task_kill(pc);
    task_kill(pd);
    task_yield();                        /* schedule → reap：回收 A、B、C、D */
    uint32_t left = task_count();
    vga_write("[test] killed C and D; after reaping ");
    print_dec(left);
    vga_write(left == 1 ? " task left\n" : " tasks left\n");
    ok &= (left == 1);

    uint32_t blocks1, free1, pages1;
    ok &= (heap_report(&blocks1, &free1, &pages1) == 0);
    ok &= (blocks1 == 1);               /* 4 份 PCB 與堆疊都還回去、合併成一塊 */
    return ok;
}

/* -----------------------------------------------------------------------------
 * usermode_selftest：Step 14 的驗收
 *  user/ring3.S 連結在 USER_BASE，開頭 20 bytes 是和 kernel 共用的資料區（struct ring3_shared）。
 *  ① 複製到一個帶 PG_USER 的頁、另配一頁使用者堆疊；建一個 task，它的進入函式用 iret 進 ring 3。
 *  ② kernel 忙等 20 個 tick：使用者程式不讓出，kernel 還能回來，表示 ring 3 也被 IRQ0 搶佔了；
 *     資料區裡的 CS、SS 是程式自己在 ring 3 讀到的。
 *  ③ mode = 1 → 程式執行 cli → #GP → isr_handler 只結束這個 task。
 *  ④ 再跑一次，mode = 2 → 程式讀 kernel 的頁 → #PF（U 位 = 1）→ 結束。
 * --------------------------------------------------------------------------- */
#define USER_BASE   0x40000000u
#define USER_STACK  0x40002000u             /* 使用者堆疊那一頁；esp 從頁尾 0x40003000 往下長 */

struct ring3_shared {                       /* 和 user/ring3.S 開頭的排列一致 */
    uint32_t jmp;                           /* +0  jmp main（2 bytes）與對齊 */
    volatile uint32_t cs_seen;              /* +4  */
    volatile uint32_t ss_seen;              /* +8  */
    volatile uint32_t counter;              /* +12 */
    volatile uint32_t mode;                 /* +16 */
};

extern const uint8_t ring3_start[], ring3_end[];   /* user_blob.S：.incbin 進來的 build/ring3.bin */

static void user_task(void) {
    enter_user(USER_BASE, USER_STACK + PAGE_SIZE);  /* 不會返回 */
}

/* load_ring3：把程式複製到 USER_BASE（每次都重新複製：資料區回到初值）*/
static void load_ring3(void) {
    uint8_t *dst = (uint8_t *)USER_BASE;
    for (uint32_t i = 0; i < PAGE_SIZE; i++) {
        dst[i] = 0;
    }
    for (const uint8_t *p = ring3_start; p < ring3_end; p++) {
        *dst++ = *p;
    }
}

static int run_until_killed(uint32_t pid, uint32_t mode) {
    struct ring3_shared *sh = (struct ring3_shared *)USER_BASE;
    sh->mode = mode;
    uint32_t t0 = pit_ticks();
    while (task_alive(pid) && pit_ticks() - t0 < 100) {
        task_yield();                       /* 讓它跑：它看到 mode 就會出事 */
    }
    return !task_alive(pid);
}

static int usermode_selftest(void) {
    int ok = 0;
    struct task *t = 0;
    uint32_t code = pmm_alloc_frame();
    uint32_t stack = pmm_alloc_frame();
    if (!code || !stack || map_page(USER_BASE, code, PG_WRITE | PG_USER) != 0 ||
        map_page(USER_STACK, stack, PG_WRITE | PG_USER) != 0) {
        vga_write("[test] cannot map the user pages\n");
        goto out;
    }
    vga_write("[test] user program at ");
    print_hex32(USER_BASE);
    vga_write(", stack page ");
    print_hex32(USER_STACK);
    vga_write(" (PG_USER)\n");
    struct ring3_shared *sh = (struct ring3_shared *)USER_BASE;

    /* ①② 進 ring 3、被搶佔 */
    load_ring3();
    t = task_create("ring3", user_task);
    if (!t) {
        goto out;
    }
    uint32_t pid = t->pid;
    uint32_t t0 = pit_ticks();
    while (pit_ticks() - t0 < 20) {
        /* 不讓出：只能靠 IRQ0 從 ring 3 把 CPU 搶回來 */
    }
    vga_write("[test] ring 3 (pid ");
    print_dec(pid);
    vga_write("): cs = ");
    print_0x8((uint8_t)sh->cs_seen);
    vga_write(", ss = ");
    print_0x8((uint8_t)sh->ss_seen);
    vga_write((sh->cs_seen & 3) == 3 ? " (CPL 3)\n" : " (NOT ring 3)\n");
    ok = (sh->cs_seen == USER_CS && sh->ss_seen == USER_DS);
    uint32_t count = sh->counter;
    vga_write(count ? "[test] ring 3 loop was preempted: counter > 0, kernel got the CPU back\n"
                    : "[test] ring 3 loop never ran\n");
    ok &= (count != 0);

    /* ③ cli → #GP */
    int killed = run_until_killed(pid, 1);
    vga_write("[test] cli in ring 3 -> #GP, pid ");
    print_dec(pid);
    vga_write(killed ? " killed\n" : " still alive\n");
    ok &= killed;
    if (!killed) {
        goto out;                           /* 還活著：不要在它腳下重新載入程式、還頁 */
    }

    /* ④ 讀 kernel 的頁 → #PF */
    load_ring3();
    t = task_create("ring3", user_task);
    if (!t) {
        ok = 0;
        goto out;
    }
    pid = t->pid;
    killed = run_until_killed(pid, 2);
    vga_write("[test] read of kernel page in ring 3 -> #PF, pid ");
    print_dec(pid);
    vga_write(killed ? " killed\n" : " still alive\n");
    ok &= killed;

out:
    if (t && task_alive(t->pid)) {
        task_kill(t->pid);                  /* 測試失敗時也不要留一個還在 ring 3 跑的 task */
    }
    task_yield();                           /* reap：回收 task 的 PCB 與 kernel 堆疊 */
    unmap_page(USER_BASE);
    unmap_page(USER_STACK);
    if (code) pmm_free_frame(code);
    if (stack) pmm_free_frame(stack);
    return ok;
}

/* syscall_selftest：Step 15 的驗收（Step 17 起 hello 是檔案系統裡的 HELLO.ELF）。hello 自己印出它的測試結果（都經過 write），
 * kernel 這邊只看它跑完了沒、結束碼對不對 */
static int syscall_selftest(void) {
    uint32_t pid;
    int32_t code;
    if (process_run("HELLO.ELF", 0, &pid, &code) != 0) {     /* Step 17：從檔案系統載入 */
        vga_write("[test] cannot run hello\n");
        return 0;
    }
    vga_write("[test] hello (pid ");
    print_dec(pid);
    vga_write(") exited with code ");
    if (code < 0) {
        vga_putchar('-');              /* 被殺的是 -1 */
    }
    print_dec((uint32_t)(code < 0 ? -code : code));
    vga_putchar('\n');
    return code == 7;
}

/* ata_selftest：Step 22 的驗收。① 讀 FS_LBA：FAT 的 boot sector，結尾 55 aa（讀得到、位置也對）
 *  兩樣都對、而且 OEM 名稱是 VIBEOS，才確定這是我們的映像；不然一個 byte 都不寫。
 *  ② 寫 SCRATCH_LBA（os.img 的最後一個磁區，make 做出來是 0）：固定的內容，flush，再讀回來比對。
 *  QEMU 結束之後 scripts/disk-check.py 在主機上讀 os.img，確認那些 bytes 真的到了檔案裡 */
static uint8_t ata_buf[ATA_SECTOR_SIZE], ata_back[ATA_SECTOR_SIZE];

static int ata_selftest(void) {
    if (ata_read(FS_LBA, 1, ata_buf) != 0) {
        vga_write("[test] ata: cannot read LBA ");
        print_dec(FS_LBA);
        vga_putchar('\n');
        return 0;
    }
    vga_write("[test] ata: read LBA ");
    print_dec(FS_LBA);
    vga_write(": boot sector signature ");
    print_hex8(ata_buf[510]);
    vga_putchar(' ');
    print_hex8(ata_buf[511]);
    const char *oem = "VIBEOS  ";             /* scripts/mkfat.py 寫在 boot sector 第 3–10 byte 的名稱 */
    int ours = ata_buf[510] == 0x55 && ata_buf[511] == 0xAA;
    for (uint32_t i = 0; i < 8; i++) {
        ours &= ata_buf[3 + i] == (uint8_t)oem[i];
    }
    vga_write(ours ? ", OEM name VIBEOS\n" : ", not a vibeOS disk: skipping the write test\n");
    if (!ours) {
        return 0;                              /* 不是我們的硬碟：一個 byte 都不寫 */
    }

    for (uint32_t i = 0; i < ATA_SECTOR_SIZE; i++) {
        ata_buf[i] = (uint8_t)i;
        ata_back[i] = 0;
    }
    const char *head = "vibeOS ATA write test, LBA ";
    uint32_t n = 0;
    for (; head[n]; n++) {
        ata_buf[n] = (uint8_t)head[n];
    }
    char digits[10];
    uint32_t nd = 0;
    for (uint32_t v = SCRATCH_LBA; nd == 0 || v; v /= 10) {
        digits[nd++] = (char)('0' + v % 10);
    }
    while (nd) {
        ata_buf[n++] = (uint8_t)digits[--nd];
    }
    ata_buf[n] = '\n';
    int w = ata_write(SCRATCH_LBA, 1, ata_buf);
    int r = ata_read(SCRATCH_LBA, 1, ata_back);
    uint32_t same = 0;
    while (same < ATA_SECTOR_SIZE && ata_back[same] == ata_buf[same]) {
        same++;
    }
    vga_write("[test] ata: wrote LBA ");
    print_dec(SCRATCH_LBA);
    vga_write(w ? " failed" : " and read it back: ");
    if (!w) {
        print_dec(same);
        vga_write(r ? " (read failed)" : " bytes match");
    }
    vga_putchar('\n');
    return w == 0 && r == 0 && same == ATA_SECTOR_SIZE;
}

/* fat_selftest：Step 16 的驗收。列根目錄、看 NOTES.TXT 的 cluster 鏈、整檔讀、從中間讀、讀空檔、找不存在的檔 */
static int fat_selftest(void) {
    struct fat_file f;
    int ok = 1;

    /* Step 17 起根目錄多了 ELF，它們的大小依工具鏈而不同：名字全列，大小只印文字檔 */
    vga_write("[test] root directory:");
    for (uint32_t i = 0; fat_dir(0, i, &f) > 0; i++) {
        vga_putchar(' ');
        vga_write(f.name);
        if (f.attr & FAT_ATTR_DIR) vga_putchar('/');
    }
    vga_write("\n[test] text files: ");
    for (uint32_t i = 0, n = 0; fat_dir(0, i, &f) > 0; i++) {
        uint32_t k = 0;
        while (f.name[k]) k++;
        if (k < 4 || f.name[k - 4] != '.' || f.name[k - 3] != 'T' || f.name[k - 2] != 'X' || f.name[k - 1] != 'T') continue;
        vga_write(n++ ? ", " : "");
        vga_write(f.name);
        vga_putchar(' ');
        print_dec(f.size);
    }
    vga_putchar('\n');

    if (fat_open(0, "NOTES.TXT", &f) != 0) {
        vga_write("[test] NOTES.TXT not found\n");
        return 0;
    }
    vga_write("[test] NOTES.TXT clusters:");
    uint32_t chain = 0;
    for (uint16_t c = f.cluster; c >= 2 && c < FAT_EOC && chain < 16; c = fat_next(c), chain++) {
        vga_putchar(' ');
        print_dec(c);
    }
    vga_putchar('\n');
    ok &= chain == (f.size + 511) / 512;

    char *all = kmalloc(f.size);
    int n = all ? fat_read(&f, 0, all, f.size) : -1;
    if (n != (int)f.size || n < 2) {
        vga_write("[test] read NOTES.TXT failed\n");
        kfree(all);
        return 0;
    }
    int start = n - 1;                 /* 最後一行：最後的 \n 之前、再往前一個 \n 之後 */
    while (start > 0 && all[start - 1] != '\n') start--;
    vga_write("[test] read NOTES.TXT: ");
    print_dec((uint32_t)n);
    vga_write(" bytes, last line \"");
    for (int i = start; i < n - 1; i++) vga_putchar(all[i]);
    vga_write("\"\n");

    char part[20];
    int m = fat_read(&f, 500, part, sizeof part);
    int same = m == (int)sizeof part;
    for (int i = 0; same && i < m; i++) same = part[i] == all[500 + i];
    vga_write("[test] read 20 bytes at offset 500 (crosses a cluster): ");
    vga_write(same ? "same as the full read\n" : "DIFFERENT\n");
    ok &= same;
    kfree(all);

    if (fat_open(0, "EMPTY.TXT", &f) != 0) {
        vga_write("[test] EMPTY.TXT not found\n");
        return 0;
    }
    m = fat_read(&f, 0, part, sizeof part);
    vga_write("[test] read EMPTY.TXT: ");
    print_dec((uint32_t)m);
    vga_write(" bytes\n");
    ok &= m == 0 && f.cluster == 0;

    int missing = fat_open(0, "NOSUCH.TXT", &f);
    /* Step 38：路徑一段一段走，每一段只把那個目錄看一遍 */
    char path[PATH_MAX + 1];
    struct fat_file d;
    fat_open(0, "NOTES.TXT", &f);
    fat_read(&f, 0, part, 1);          /* 目錄的磁區不在緩衝區裡了 */
    uint32_t reads = disk_reads();
    int deep = fat_open(0, "/docs/deep/notes.txt", &f);
    reads = disk_reads() - reads;
    int up = fat_open(0, "docs/deep/../../docs/deep", &d), named = up == 0 ? fat_path(d.cluster, path, sizeof path) : -1;
    vga_write("[test] fat: /docs/deep/notes.txt has ");
    print_dec(deep == 0 ? f.size : 0);
    vga_write(" bytes, found with ");
    print_dec(reads);
    vga_write(" sector reads; it is in ");
    vga_write(named > 0 ? path : "?");
    vga_putchar('\n');
    ok &= deep == 0 && f.size == 46 && reads <= 3 && named == 10;
    vga_write("[test] open NOSUCH.TXT: ");
    vga_write(missing ? "not found\n" : "FOUND?\n");
    ok &= missing != 0;
    return ok;
}

/* elf_selftest：Step 17 的驗收。同一個 ELF 同時跑兩份、壞掉的 ELF 被拒絕、頁框全部收回 */
static void print_code(int32_t c) {
    if (c < 0) {
        vga_putchar('-');
        c = -c;
    }
    print_dec((uint32_t)c);
}

/* 還空著的記憶體（bytes）：空的頁框加上 kernel heap 裡空著的（Step 26）。測試途中 heap 可能長大：
 * 那幾頁換了地方，沒有不見；但 heap 裡漏掉的東西照樣看得出來 */
static uint32_t memory_left(void) {
    uint32_t blocks, free_blocks, free_bytes, pages;
    heap_walk(&blocks, &free_blocks, &free_bytes, &pages);
    return pmm_free_count() * PAGE_SIZE + free_bytes;
}

static int elf_selftest(void) {
    uint32_t before = memory_left(), promised = pmm_promised();
    uint32_t pid[2];
    int32_t code[2];
    int ok = 1;
    int started = 0;
    while (started < 2 && process_spawn("COUNTER.ELF", 0, &pid[started]) == 0) {
        started++;
    }
    for (int i = 0; i < started; i++) {   /* 兩份都建好了才開始等：等第一份的時候，兩份輪流跑 */
        if (process_wait(pid[i], &code[i]) != 0) ok = 0;
    }
    if (started < 2 || !ok) {             /* 已經跑起來的那一份也等完、收回，才結束測試 */
        vga_write("[test] cannot run two copies of COUNTER.ELF\n");
        return 0;
    }
    for (int i = 0; i < 2; i++) {
        vga_write("[test] copy ");
        print_dec((uint32_t)i + 1);
        vga_write(" (pid ");
        print_dec(pid[i]);
        vga_write(") exited with code ");
        print_code(code[i]);
        vga_putchar('\n');
        ok &= code[i] == (int32_t)pid[i];   /* 回傳自己的 pid = 沒被另一份蓋掉 */
    }

    const char *bad[] = { "BAD.ELF", "EVIL.ELF", "SHARE.ELF" };
    for (int i = 0; i < 3; i++) {
        uint32_t p;
        int32_t c;
        int r = process_run(bad[i], 0, &p, &c);
        vga_write("[test] ");
        vga_write(bad[i]);
        vga_write(r == PROC_BAD_ELF ? " rejected\n" : " was NOT rejected\n");
        ok &= r == PROC_BAD_ELF;
    }

    uint32_t after = memory_left();
    vga_write("[test] free frames after the two copies: ");
    if (after == before && pmm_promised() == promised) {   /* Step 34：載到一半失敗的，答應過的也要還 */
        vga_write("all returned\n");
    } else {
        print_dec(before - after);
        vga_write(" missing, still promised: ");
        print_dec(pmm_promised() - promised);
        vga_putchar('\n');
        ok = 0;
    }
    return ok;
}

/* -----------------------------------------------------------------------------
 * uaccess_selftest：Step 18 的驗收
 *  在一份新的位址空間裡映射兩頁使用者頁：UA_RO 唯讀、UA_RW 可寫，切過去（關中斷），然後
 *  ① kernel 直接寫 UA_RO：CR0.WP 開著 → #PF。測試暫時換上 wp_probe 當 #PF 的 handler：
 *     記下 error code，把那一頁改成可寫再返回，CPU 重新執行那條寫入就成功了（不讓整台停下）。
 *     WP 沒開的話根本不會 #PF，wp_err 停在 NO_FAULT。
 *  ② UA_RO 改回唯讀，copy_to_user 寫它：軟體先擋下，回 -EFAULT
 *  ③ copy_to_user 寫 UA_RW、copy_from_user 讀回來
 *  ④ copy_from_user 從 kernel 的位址讀；copy_to_user 從 UA_RW 的最後 2 bytes 寫 4 bytes（跑進沒映射的頁）
 *  在那之前 ⓪ 先看 loader：載入 COUNTER.ELF（不執行），text 頁要已經收回成唯讀，data 頁與堆疊頁可寫。
 * --------------------------------------------------------------------------- */
#define UA_RO     0x40000000u
#define UA_RW     0x40001000u
#define NO_FAULT  0xFFFFFFFFu
#define COW_RACE  0x40000000u

void syscall_handler(struct regs *r);       /* syscall.c：int 0x80 的 C 入口（測試直接呼叫它）*/

static uint32_t          wp_pd;
static volatile uint32_t wp_err = NO_FAULT;
static exc_handler_t     wp_old;           /* 原本的 #PF handler（paging.c 的 page_fault）*/

static int wp_probe(struct regs *r) {
    uint32_t addr;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(addr));
    if (wp_err != NO_FAULT || (r->cs & 3) || (addr & ~0xFFFu) != UA_RO) {
        return wp_old ? wp_old(r) : 0;     /* 不是測試要的那一次：照原本的路處理 */
    }
    wp_err = r->err_code;
    uint32_t pte = pd_lookup(wp_pd, UA_RO);
    pd_map(wp_pd, UA_RO, pte, (pte & 0xFFF) | PG_WRITE);   /* 修好：改成可寫（pd_map 會 invlpg）*/
    return 1;
}

static void print_copy(const char *what, uint32_t addr, int r) {
    vga_write("[test] ");
    vga_write(what);
    vga_putchar('(');
    print_hex32(addr);
    vga_write(", 4) = ");
    print_code(r);
}

static void print_pte_bits(uint32_t pte) {
    vga_write(pte & PG_PRESENT ? "P " : "- ");
    vga_write(pte & PG_USER ? "U " : "- ");
    vga_write(pte & PG_WRITE ? "W" : "-");
}

/* ⓪ 載入之後每一段的權限：回 1 = text 唯讀、data 與堆疊可寫。
 *  Step 35 起 text 與 data 用到才讀：替程式碰一下（讀一個 byte），頁才會在 */
static int loader_protects_text(void) {
    int err;
    struct file *f = file_new("COUNTER.ELF", 0, &err);
    struct elf_image img;
    static const struct exec_args none;              /* 沒有參數（Step 24）：只載入、不執行 */
    struct vm *vm = vm_create();
    int loaded = vm && f && elf_load(f, vm, &none, &img) == 0;
    if (f) file_put(f);
    if (!loaded) {
        vga_write("[test] cannot load COUNTER.ELF\n");
        if (vm) vm_destroy(vm);
        return 0;
    }
    const uint32_t addr[3] = { 0x40000000u, 0x40001000u, 0x403FF000u };
    const char *name[3] = { "text ", ", data ", ", stack " };
    const uint32_t want[3] = { PG_PRESENT | PG_USER, PG_PRESENT | PG_USER | PG_WRITE, PG_PRESENT | PG_USER | PG_WRITE };
    int ok = !(pd_lookup(vm->pd, addr[0]) & PG_PRESENT);     /* 還沒碰：不該在 */
    vga_write("[test] COUNTER.ELF after loading: ");
    for (int i = 0; i < 3; i++) {
        uint32_t irq = irq_save();
        paging_switch(vm->pd);
        if (i < 2) ok &= vm_fault(vm, addr[i], 0) == 0;
        paging_switch(task_pd(task_current()));
        irq_restore(irq);
        uint32_t pte = pd_lookup(vm->pd, addr[i]);
        vga_write(name[i]);
        print_hex32(addr[i]);
        vga_putchar(' ');
        print_pte_bits(pte);
        ok &= (pte & (PG_PRESENT | PG_USER | PG_WRITE)) == want[i];
    }
    vga_putchar('\n');
    vm_destroy(vm);
    return ok;
}

static int uaccess_selftest(void) {
    int loaded_ok = loader_protects_text();
    uint32_t pd = pd_create();
    uint32_t ro = pmm_alloc_frame(), rw = pmm_alloc_frame();
    int mapped_ro = pd && ro && pd_map(pd, UA_RO, ro, PG_USER) == 0;              /* 沒有 PG_WRITE：唯讀 */
    int mapped_rw = pd && rw && pd_map(pd, UA_RW, rw, PG_USER | PG_WRITE) == 0;
    if (!mapped_ro && ro) pmm_free_frame(ro);    /* 映射進去的頁由 pd_destroy 還；沒映射的自己還 */
    if (!mapped_rw && rw) pmm_free_frame(rw);
    if (!mapped_ro || !mapped_rw) {
        vga_write("[test] cannot map the user pages\n");
        if (pd) pd_destroy(pd);
        return 0;
    }
    vga_write("[test] user pages: ");
    print_hex32(UA_RO);
    vga_write(" read-only, ");
    print_hex32(UA_RW);
    vga_write(" writable\n");

    uint32_t val = 0xC0FFEE18, back = 0, junk = 0;
    uint32_t irq = irq_save();               /* 切到 pd 的這段時間不能被換走（schedule 會換回別人的 CR3）*/
    paging_switch(pd);
    wp_pd = pd;                                                     /* ① */
    wp_old = isr_set_handler(14, wp_probe);
    *(volatile uint32_t *)UA_RO = 0x11111111u;
    isr_set_handler(14, wp_old);
    uint32_t pte = pd_lookup(pd, UA_RO);
    pd_map(pd, UA_RO, pte, pte & 0xFFF & ~PG_WRITE);                /* 改回唯讀 */
    int r_ro   = copy_to_user(UA_RO, &val, 4);                      /* ② */
    int r_rw   = copy_to_user(UA_RW, &val, 4);                      /* ③ */
    int r_back = copy_from_user(&back, UA_RW, 4);
    int r_kern = copy_from_user(&junk, 0x00100000u, 4);             /* ④ */
    int r_edge = copy_to_user(UA_RW + PAGE_SIZE - 2, &val, 4);
    paging_switch(task_pd(task_current()));
    irq_restore(irq);

    vga_write("[test] kernel writes ");
    print_hex32(UA_RO);
    vga_write(" directly -> ");
    if (wp_err == NO_FAULT) {
        vga_write("no #PF (CR0.WP is off: the write went through)\n");
    } else {
        vga_write("#PF (");
        vga_write(wp_err & 1 ? "protection, " : "not-present, ");
        vga_write(wp_err & 2 ? "write, " : "read, ");
        vga_write(wp_err & 4 ? "user)\n" : "kernel)\n");
    }
    int ok = wp_err == 3;                    /* present + write + kernel */

    print_copy("copy_to_user", UA_RO, r_ro);
    vga_write(" (read-only page)\n");
    print_copy("copy_to_user", UA_RW, r_rw);
    if (r_back == 0 && back == val) {
        vga_write(", copy_from_user reads it back\n");
    } else {
        vga_write(", copy_from_user reads ");
        print_hex32(back);
        vga_putchar('\n');
    }
    print_copy("copy_from_user", 0x00100000u, r_kern);
    vga_write(" (kernel page)\n");
    print_copy("copy_to_user", UA_RW + PAGE_SIZE - 2, r_edge);
    vga_write(" (runs into an unmapped page)\n");
    ok &= r_ro == -EFAULT && r_rw == 0 && r_back == 0 && back == val && r_kern == -EFAULT && r_edge == -EFAULT;

    /* ⑤ sys_write 走一般的 system call 入口（syscall_handler）：從可寫頁的最後 4 bytes 寫 8 bytes，
     *    前 4 bytes 印得出來、回傳 4；長度 0 配 kernel 的位址還是 -14 */
    struct regs wr = { 0 };
    irq = irq_save();
    paging_switch(pd);
    copy_to_user(UA_RW + PAGE_SIZE - 4, "abcd", 4);
    vga_write("[test] write(1, ");
    print_hex32(UA_RW + PAGE_SIZE - 4);
    vga_write(", 8) printed \"");
    wr.eax = SYS_WRITE; wr.ebx = 1; wr.ecx = UA_RW + PAGE_SIZE - 4; wr.edx = 8;
    syscall_handler(&wr);
    int32_t w_part = (int32_t)wr.eax;
    wr.eax = SYS_WRITE; wr.ebx = 1; wr.ecx = 0x00100000u; wr.edx = 0;
    syscall_handler(&wr);
    int32_t w_zero = (int32_t)wr.eax;
    paging_switch(task_pd(task_current()));
    irq_restore(irq);
    vga_write("\" and returned ");
    print_code(w_part);
    vga_write("\n[test] write(1, 0x00100000, 0) = ");
    print_code(w_zero);
    vga_putchar('\n');
    ok &= w_part == 4 && w_zero == -EFAULT;

    pd_destroy(pd);
    return ok && loaded_ok;
}

/* -----------------------------------------------------------------------------
 * files_selftest：Step 19 的驗收。FILES.ELF 自己印出它的測試（open、read、close 與各種錯誤），
 *  kernel 這邊看兩件事：結束碼是 0，以及 heap 回到原本的樣子——它結束時還開著 5 個 fd，
 *  task_exit 的 file_close_all 要把 5 個開檔物件都還回去。
 * --------------------------------------------------------------------------- */
static int files_selftest(void) {
    uint32_t b0, fb0, free0, pg0, b1, fb1, free1, pg1;
    heap_walk(&b0, &fb0, &free0, &pg0);
    uint32_t pid;
    int32_t code;
    if (process_run("FILES.ELF", 0, &pid, &code) != 0) {
        vga_write("[test] cannot run FILES.ELF\n");
        return 0;
    }
    heap_walk(&b1, &fb1, &free1, &pg1);
    int same = b1 == b0 && free1 == free0;
    vga_write("[test] FILES.ELF (pid ");
    print_dec(pid);
    vga_write(") exited with code ");
    print_code(code);
    vga_write(same ? "; heap blocks and free bytes as before\n" : "; heap is NOT as before (files leaked?)\n");
    return code == 0 && same;
}

/* -----------------------------------------------------------------------------
 * spawn_selftest：Step 20 的驗收。SPAWN.ELF 自己 spawn、wait、試錯誤（輸出是它印的）；
 *  它最後 spawn 一個子行程、不等就結束，結束碼是那個子行程的 pid。父行程不在了，沒有人會 wait 它：
 *  kernel 把它標成孤兒、交給 pid 0，pid 0 用 process_reap_orphans 收。這裡收到它從行程表消失，再比較空頁框數：
 *  SPAWN 與它的五個子行程（包括孤兒）的頁全部還了。
 * --------------------------------------------------------------------------- */
static int spawn_selftest(void) {
    uint32_t before = memory_left();
    uint32_t pid;
    int32_t code;
    if (process_run("SPAWN.ELF", 0, &pid, &code) != 0) {
        vga_write("[test] cannot run SPAWN.ELF\n");
        return 0;
    }
    uint32_t t0 = pit_ticks();
    while (code > 0 && process_exists((uint32_t)code) && pit_ticks() - t0 < 200) {
        process_reap_orphans();          /* pid 0 收孤兒：已經結束的就 wait 它 */
        task_yield();                    /* 還沒結束的：讓它跑 */
    }
    int reaped = code > 0 && !process_exists((uint32_t)code);
    vga_write("[test] SPAWN.ELF (pid ");
    print_dec(pid);
    vga_write(") exited with code ");
    print_code(code);
    vga_write("; its orphan ");
    print_code(code);
    vga_write(reaped ? " was adopted and reaped by pid 0\n" : " is still in the process table (leaked)\n");
    uint32_t after = memory_left();
    vga_write("[test] free frames after SPAWN.ELF and its children: ");
    if (after == before) {
        vga_write("all returned\n");
    } else {
        print_dec(before - after);
        vga_write(" missing\n");
    }
    return reaped && after == before;
}

/* ---------------------------------------------------------------------------
 * abi_selftest：Step 21 的四個新 system call 不信任使用者給的指標與個數。直接呼叫 syscall_handler
 *  （和 Step 18 的 ⑤ 一樣），從 pid 0 呼叫：pid 0 沒有使用者區，任何指標都進不去。
 * --------------------------------------------------------------------------- */
static int32_t call3(uint32_t n, uint32_t a, uint32_t b) {
    struct regs r;
    for (uint32_t i = 0; i < sizeof r; i++) {
        ((char *)&r)[i] = 0;
    }
    r.eax = n;
    r.ebx = a;
    r.ecx = b;
    syscall_handler(&r);
    return (int32_t)r.eax;
}

static int abi_selftest(void) {
    int32_t rd = call3(SYS_READDIR, 0x00100000, 0);
    int32_t si = call3(SYS_SYSINFO, 0x00100000, 0);
    int32_t pl = call3(SYS_PS, 0x00100000, 4);
    int32_t neg = call3(SYS_PS, 0x00100000, (uint32_t)-1);
    vga_write("[test] readdir, sysinfo, ps with a kernel address = ");
    print_code(rd);
    vga_putchar(' ');
    print_code(si);
    vga_putchar(' ');
    print_code(pl);
    vga_write("; ps(max -1) = ");
    print_code(neg);
    vga_putchar('\n');
    return rd == -EFAULT && si == -EFAULT && pl == -EFAULT && neg == -EINVAL;
}

/* ---------------------------------------------------------------------------
 * fatw_selftest：Step 23 的驗收（kernel 這一半；shell 的 echo > 與 rm 在 tests/boot.keys）。
 *  ① 建 BIG.TXT，分兩次寫（1000 + 300 bytes，第二次從檔尾接著寫）：1300 bytes 要 3 個 512 bytes 的 cluster；
 *     重新打開（從目錄項拿大小與第一個 cluster）、整檔讀回來比對。
 *  ② 硬碟上的兩份 FAT 讀出來比對：都寫了才會一樣。
 *  ③ 刪掉：找不到它了，空的 cluster 數回到開始的數字。
 * --------------------------------------------------------------------------- */
static uint8_t fw_data[1300], fw_back[1300];

/* journal_errors_ok：Step 39。寫硬碟出錯的時候，一批還是要「全有或全無」。mkdir 是一批 4 個磁區：
 *  第 1 次是日誌、第 2 次是 flush，到這裡算數；第 3 次起是真正的位置 */
static int half_there(void) {                    /* 走進去看：目錄自己的 cluster 也要是對的 */
    struct fat_file f;
    return fat_open(0, "half", &f) == 0 && fat_open(0, "half/..", &f) == 0;
}

static int journal_errors_ok(void) {
    uint32_t free0 = fat_free_clusters();
    struct fat_file f;
    int ok = 1, r[5];
    for (uint32_t nth = 1; nth <= 2; nth++) {    /* 算數之前：要說失敗，而且什麼都沒變，下次開機也不能重做它 */
        disk_fail_write(nth, 1, 1);
        r[nth - 1] = fat_mkdir(0, "half");
        disk_fail_write(0, 0, 0);
        ok &= !half_there() && fat_free_clusters() == free0 && journal_pending() == 0;
    }
    disk_fail_write(3, 1, 0);                    /* 算數之後：動作成功。真正的位置還沒寫，讀得到日誌裡的；下一個動作先把它寫完 */
    r[2] = fat_mkdir(0, "half");
    disk_fail_write(0, 0, 0);
    ok &= half_there() && journal_pending() == 4;
    ok &= fat_create(0, "half", &f) == -EISDIR && half_there() && journal_pending() == 0;   /* 這一個自己失敗了，前一個不能跟著不算 */
    ok &= fat_rmdir(0, "half") == 0 && fat_free_clusters() == free0;
    disk_fail_write(1, 9, 1);                    /* 日誌寫失敗、連標記都清不掉：不知道下次開機會不會重做，從此不能寫 */
    r[3] = fat_mkdir(0, "half");
    disk_fail_write(0, 0, 0);
    r[4] = fat_mkdir(0, "other");
    ok &= !half_there();
    ok &= fat_mount() == 0;                      /* 重新掛上去（等於重開機）就好了 */
    ok &= !half_there() && fat_free_clusters() == free0;

    static uint8_t one[SECTOR_SIZE], back[SECTOR_SIZE];     /* 一批最多 15 個磁區；同一個寫兩次只算一個，讀到後面那一次的 */
    int room = journal_begin() == 0 && journal_write(100, one) == 0;
    one[0] = 1;
    for (uint32_t i = 0; i < JOURNAL_MAX; i++) room &= journal_write(100 + i, one) == 0;
    room &= journal_write(100 + JOURNAL_MAX, one) == -1 && journal_read(100, back) == 0 && back[0] == 1;
    journal_abort();

    vga_write("[test] journal: write errors: before the commit");
    for (int i = 0; i < 5; i++) {
        vga_write(i == 2 ? "; after it" : i == 3 ? "; cannot clear the mark" : "");
        vga_putchar(' ');
        print_code(r[i]);
    }
    vga_write(ok ? "; all or nothing every time" : "; HALF DONE");
    vga_write(room ? "; 15 sectors fit, 16 do not\n" : "; the batch is WRONG\n");
    return ok && room && r[0] == -EIO && r[1] == -EIO && r[2] == 0 && r[3] == -EIO && r[4] == -EIO;
}

static int fatw_selftest(void) {
    uint32_t free0 = fat_free_clusters();
    for (uint32_t i = 0; i < sizeof fw_data; i++) {
        fw_data[i] = (uint8_t)('a' + i % 26);
    }
    struct fat_file f, notes;
    int ok = fat_open(0, "NOTES.TXT", &notes) == 0 && fat_create(0, "big.txt", &f) == 0;
    ok = ok && fat_write(&f, 0, fw_data, 1000) == 1000;
    ok = ok && fat_write(&f, 1000, fw_data + 1000, 300) == 300;
    uint32_t used = free0 - fat_free_clusters();
    uint32_t want = (sizeof fw_data + fat_cluster_bytes() - 1) / fat_cluster_bytes();   /* 一個 cluster 512 bytes 時是 3 */
    struct fat_file g;
    fat_create(0, "none.txt", &g);               /* Step 39：一個 byte 都沒寫成，手上的大小與第一個 cluster 也不能變 */
    disk_fail_write(1, 1, 1);
    ok = ok && fat_write(&g, 0, fw_data, 100) == -1 && g.size == 0 && g.cluster == 0;
    disk_fail_write(0, 0, 0);
    ok = ok && fat_write(&g, 0, fw_data, 300) == 300;
    int torn = 0;
    for (uint32_t nth = 1; nth <= 3; nth++) {    /* 接 512 bytes，要多一個 cluster。中間讀不出來：不能長了一個 cluster、大小卻只到上一個 */
        fat_read(&notes, 0, fw_back, 100);
        disk_fail_read(nth);
        fat_write(&g, g.size, fw_data, 512);
        disk_fail_read(0);
        uint32_t have = 0;
        fat_refresh(&g);
        for (uint16_t c = g.cluster; c >= 2 && c < FAT_EOC; c = fat_next(c)) have++;
        torn += have != (g.size + 511) / 512;
    }
    ok = ok && torn == 0 && fat_unlink(0, "none.txt") == 0;
    g.size = 0;
    int found = ok && fat_open(0, "BIG.TXT", &g) == 0;
    int same = found && g.size == sizeof fw_data &&
               fat_read(&g, 0, fw_back, sizeof fw_back) == (int)sizeof fw_back;
    for (uint32_t i = 0; same && i < sizeof fw_data; i++) {
        same = fw_back[i] == fw_data[i];
    }
    vga_write("[test] fat write: BIG.TXT ");
    print_dec(found ? g.size : 0);
    vga_write(" bytes in ");
    print_dec(used);
    vga_write(used == 1 ? " cluster, read back: " : " clusters, read back: ");
    vga_write(same ? "same\n" : "DIFFERENT\n");

    int agree = fat_copies_agree();             /* 硬碟上每一份 FAT 的每一個磁區都和記憶體裡的一樣 */
    vga_write(agree ? "[test] fat write: the two FAT copies on the disk agree\n"
                    : "[test] fat write: the two FAT copies on the disk DIFFER\n");

    int gone = fat_unlink(0, "BIG.TXT") == 0 && fat_open(0, "BIG.TXT", &g) != 0;
    uint32_t free1 = fat_free_clusters();
    vga_write(gone ? "[test] fat unlink: BIG.TXT is gone, free clusters back to " : "[test] fat unlink: BIG.TXT is still there, free clusters ");
    print_dec(free1);
    vga_write(free1 == free0 ? "\n" : " (leaked)\n");

    int right = 0, eio = 0;                      /* Step 37：第 1、2……次讀硬碟失敗，都試一次 */
    for (uint32_t nth = 1; nth <= 4; nth++) {
        fat_read(&notes, 0, fw_back, 100);       /* 目錄的磁區不在緩衝區裡了，開檔要重讀 */
        int err;
        disk_fail_read(nth);
        struct file *h = file_new("NOTES.TXT", O_CREATE | O_APPEND, &err);
        disk_fail_read(0);
        if (h) file_put(h);
        eio += err == -EIO;
        right += (h || err == -EIO) && fat_open(0, "NOTES.TXT", &g) == 0 && g.size == notes.size;
    }
    int twins = 0;                               /* 清空一個已經有的檔：讀不出目錄時也不能再建一個同名的 */
    fat_create(0, "pad.txt", &f);                   /* 佔掉第一個磁區裡刪掉的那一格，twin.txt 才會在第二個磁區 */
    fat_create(0, "twin.txt", &f);
    for (uint32_t nth = 1; nth <= 20; nth++) {
        int err;
        fat_read(&notes, 0, fw_back, 100);
        disk_fail_read(nth);
        struct file *h = file_new("twin.txt", O_CREATE | O_TRUNC, &err);
        disk_fail_read(0);
        if (h) {                                 /* 開成了：後面不會再有讀取可以失敗。每次都清空的話，慢硬碟的測試跑不完 */
            file_put(h);
            break;
        }
    }
    while (twins < 8 && fat_unlink(0, "twin.txt") == 0) twins++;
    fat_unlink(0, "pad.txt");
    fat_read(&notes, 0, fw_back, 100);
    disk_fail_read(1);
    int lost = fat_mkdir(0, "docs");             /* Step 38：建目錄也一樣，讀不出來不能當成沒有 */
    disk_fail_read(0);
    vga_write("[test] fat: a read error while opening for append: ");
    vga_write(eio ? "-5" : "NO ERROR");
    vga_write(right == 4 ? ", NOTES.TXT still has " : ", NOTES.TXT is DAMAGED: ");
    print_dec(g.size);
    vga_write(" bytes; while emptying a file: ");
    print_dec((uint32_t)twins);
    vga_write(twins == 1 ? " file of that name" : " files of the SAME name");
    vga_write("; in mkdir: ");
    print_code(lost);
    vga_putchar('\n');
    return journal_errors_ok() && twins == 1 && lost == -EIO && ok && same && used == want && agree && gone && free1 == free0 && eio && right == 4;
}

/* wfile_selftest：Step 23 的 ring 3 那一半。WFILE.ELF（user/wfile.c）建檔、兩個 fd 寫同一個檔、
 *  開著的時候刪不掉、名字不合不准建（輸出是它印的）；它最後把 T.TXT 刪了，空的 cluster 數要和開始一樣 */
static int wfile_selftest(void) {
    uint32_t free0 = fat_free_clusters();
    uint32_t pid;
    int32_t code;
    if (process_run("WFILE.ELF", 0, &pid, &code) != 0) {
        vga_write("[test] cannot run WFILE.ELF\n");
        return 0;
    }
    uint32_t free1 = fat_free_clusters();
    vga_write("[test] WFILE.ELF (pid ");
    print_dec(pid);
    vga_write(") exited with code ");
    print_code(code);
    vga_write(free1 == free0 ? "; free clusters as before\n" : "; free clusters changed (leaked)\n");
    return code == 0 && free1 == free0;
}

/* ---------------------------------------------------------------------------
 * argv_selftest：Step 24 的參數。kernel 用 args_add 做一份 {"ARGS.ELF", "-t"} 交給 ARGS.ELF（user/args.c），
 *  它再用 spawnv 啟動別人、試各種錯誤（輸出是它印的）。kernel 這邊看結束碼與 heap：
 *  每一條失敗的路都要把 exec_args 還掉。
 * --------------------------------------------------------------------------- */
static int argv_selftest(void) {
    uint32_t b0, fb0, free0, pg0, b1, fb1, free1, pg1;
    heap_walk(&b0, &fb0, &free0, &pg0);
    struct exec_args *a = kmalloc(sizeof *a);
    if (!a) {
        vga_write("[test] no memory for the arguments\n");
        return 0;
    }
    a->argc = a->len = 0;
    args_add(a, "ARGS.ELF");
    args_add(a, "-t");
    uint32_t pid;
    int32_t code;
    int r = process_run("ARGS.ELF", a, &pid, &code);
    kfree(a);
    if (r != 0) {
        vga_write("[test] cannot run ARGS.ELF\n");
        return 0;
    }
    heap_walk(&b1, &fb1, &free1, &pg1);
    int same = b1 == b0 && free1 == free0;
    vga_write("[test] ARGS.ELF (pid ");
    print_dec(pid);
    vga_write(") exited with code ");
    print_code(code);
    vga_write(same ? "; kernel heap as before\n" : "; kernel heap is NOT as before (arguments leaked?)\n");
    return code == 0 && same;
}

/* ---------------------------------------------------------------------------
 * uheap_selftest：Step 24 的使用者 heap。
 *  ① 頁框分兩區：使用者的頁從 4 MB 以上配，page table 用的從 4 MB 以下配。
 *  ② 使用者的頁框拿到一個都拿不到為止：4 MB 以下要還留著 PMM_LOW_KEEP 個給 page table。
 *     接著還 5 個、要 10 頁 → sbrk 失敗：-ENOMEM，5 個都還空著、break 沒動、沒有多的映射。用掉的頁框記在一張 bitmap 裡（從 heap 拿），測完一個一個還。
 *     Step 34：改要 5 頁 → 答應了，一個頁框都沒少；fork 要再答應一份，不行；kernel 自己一直拿，也拿不到答應過的那 5 個；最後 5 頁都寫得進去。
 *     全程關中斷、站在一份暫時的位址空間裡（vm_fault 看目前這個 task 的 vm）。
 *  ③ HEAP.ELF（user/heap.c）跑兩次：第二次拿到第一次寫滿 0xA5 的頁框，要是全 0；跑完頁框全部收回。
 * --------------------------------------------------------------------------- */
#define SHORT_FRAMES 5u

static void take_frame(uint32_t *taken, uint32_t f) { taken[f / 32] |= 1u << (f % 32); }

static int promise_ok(void) {
    uint32_t total = pmm_total_frames();
    uint32_t bytes = (total + 31) / 32 * 4;
    uint32_t *taken = kmalloc(bytes);
    uint32_t start = memory_left();
    struct vm *vm = vm_create();
    const struct vm_area heap = { .start = USER_SPACE_START, .end = USER_SPACE_START, .flags = VM_WRITE };
    uint32_t brk0 = USER_SPACE_START, kept = 0, left = 0, mapped = 0, spent = 0, held = 0, grabbed = 0, wrote = 0, end = 0;
    int32_t r = 0, r5 = 0;
    int refused = 0;
    /* 先長一頁、寫它：把這一區的 page table 配好，下面量到的就只有資料頁 */
    uint32_t irq = irq_save();
    int ready = taken && vm && vm_add(vm, VM_HEAP, &heap) == 0;
    if (ready) {
        task_current()->proc->vm = vm;
        paging_switch(vm->pd);
        ready = vm_sbrk(vm, PAGE_SIZE) == (int32_t)brk0 && copy_to_user(brk0, "x", 1) == 0;
        brk0 += PAGE_SIZE;
    }
    if (ready) {
        for (uint32_t i = 0; i < bytes / 4; i++) taken[i] = 0;
        uint32_t f, last[SHORT_FRAMES] = { 0 };
        for (uint32_t n = 0; (f = pmm_alloc_user_frame() / PAGE_SIZE) != 0; n++) {
            take_frame(taken, f);                      /* 4 MB 以上用完之後會往下拿 */
            last[n % SHORT_FRAMES] = f;
        }
        kept = pmm_free_count();
        for (uint32_t i = 0; i < SHORT_FRAMES; i++) {  /* 最後拿到的 5 個還回去：現在剛好剩 5 個能給使用者 */
            taken[last[i] / 32] &= ~(1u << (last[i] % 32));
            pmm_free_frame(last[i] * PAGE_SIZE);
        }
        r = vm_sbrk(vm, 10 * PAGE_SIZE);
        left = pmm_free_count() - kept;
        for (uint32_t i = 0; i < 10; i++) {
            mapped += (pd_lookup(vm->pd, brk0 + i * PAGE_SIZE) & PG_PRESENT) != 0;
        }
        mapped += vm->area[VM_HEAP].end != brk0;       /* break 沒動 */

        uint32_t p0 = pmm_promised();
        r5 = vm_sbrk(vm, SHORT_FRAMES * PAGE_SIZE);
        spent = kept + left - pmm_free_count();
        held = pmm_promised() - p0;
        struct vm *copy = vm_fork(vm);
        refused = !copy;
        if (copy) vm_destroy(copy);
        for (; (f = pmm_alloc_frame() / PAGE_SIZE) != 0; grabbed++) take_frame(taken, f);
        for (uint32_t i = 0; i < SHORT_FRAMES; i++) {
            wrote += copy_to_user(brk0 + i * PAGE_SIZE, "x", 1) == 0;
        }
        end = pmm_free_count();
        for (f = 0; f < total; f++) {
            if (taken[f / 32] & (1u << (f % 32))) pmm_free_frame(f * PAGE_SIZE);
        }
    }
    task_current()->proc->vm = 0;
    paging_switch(task_pd(task_current()));
    irq_restore(irq);
    if (vm) vm_destroy(vm);
    uint32_t back = memory_left();
    kfree(taken);
    if (!ready) {
        vga_write("[test] cannot set up the sbrk test\n");
        return 0;
    }
    vga_write("[test] user pages ran out with ");
    print_dec(kept);
    vga_write(" frames below 4 MB kept for page tables\n");
    vga_write("[test] sbrk of 10 pages with 5 user frames left = ");
    print_code(r);
    vga_write(", ");
    vga_write(left == SHORT_FRAMES ? "all " : "only ");
    print_dec(left);
    vga_write(mapped == 0 ? " still free, break unchanged\n" : " still free, break or mappings CHANGED\n");
    vga_write("[test] sbrk of 5 pages: ");
    print_dec(spent);
    vga_write(" frames taken, ");
    print_dec(held);
    vga_write(refused ? " promised; fork refused\n" : " promised; fork was NOT refused\n");
    vga_write("[test] the kernel takes all it can get: ");
    print_dec(grabbed);
    vga_write(wrote == SHORT_FRAMES ? " frames; the 5 promised pages can still be written, " : " frames; some promised pages CANNOT be written, ");
    print_dec(end);
    vga_write(" frames left\n");
    vga_write(back == start && pmm_promised() == 0 ? "[test] all the frames taken for this test are back\n" : "[test] some frames taken for this test are MISSING\n");
    return kept == PMM_LOW_KEEP && r == -ENOMEM && left == SHORT_FRAMES && mapped == 0 && back == start &&
           r5 == (int32_t)brk0 && spent == 0 && held == SHORT_FRAMES && refused && grabbed == PMM_LOW_KEEP && wrote == SHORT_FRAMES &&
           end == 0 && pmm_promised() == 0;
}

static int uheap_selftest(void) {
    uint32_t user = pmm_alloc_user_frame(), low = pmm_alloc_frame();
    vga_write("[test] user frame -> ");
    print_hex32(user);
    vga_write(low && low < IDENTITY_LIMIT ? ", kernel frame below 4 MB\n" : ", kernel frame NOT below 4 MB\n");
    int ok = user >= IDENTITY_LIMIT && low && low < IDENTITY_LIMIT;
    pmm_free_frame(user);
    pmm_free_frame(low);
    ok &= promise_ok();

    uint32_t before = memory_left();
    for (int i = 0; i < 2; i++) {
        uint32_t pid;
        int32_t code;
        if (process_run("HEAP.ELF", 0, &pid, &code) != 0) {
            vga_write("[test] cannot run HEAP.ELF\n");
            return 0;
        }
        vga_write("[test] HEAP.ELF (pid ");
        print_dec(pid);
        vga_write(") exited with code ");
        print_code(code);
        vga_putchar('\n');
        ok &= code == 0;
    }
    uint32_t after = memory_left();
    vga_write("[test] free frames after both runs: ");
    if (after == before) {
        vga_write("all returned\n");
    } else {
        print_dec(before - after);
        vga_write(" missing\n");
        ok = 0;
    }
    return ok;
}

/* -----------------------------------------------------------------------------
 * Step 25：睡著與叫醒
 * --------------------------------------------------------------------------- */
static void run_others(uint32_t ticks) {       /* pid 0 讓別人跑 ticks 個 tick */
    uint32_t t0 = pit_ticks();
    while (pit_ticks() - t0 < ticks) {
        uint32_t flags = irq_save();
        task_idle();
        irq_restore(flags);
    }
}

static volatile uint32_t nap_ticks, nap_child;

static void nap_task(void) {
    uint32_t t0 = pit_ticks();
    call3(SYS_SLEEP, 500, 0);
    nap_ticks = pit_ticks() - t0;
}

static void short_nap(void) { task_sleep(10); }

static void parent_task(void) {
    int32_t code;
    struct task *t = task_spawn("child", short_nap, 1);
    if (t) {
        nap_child = t->pid;
        task_wait(t->pid, &code);
    }
}

/* 建一個 joinable 的 task，跑 look 個 tick 之後看它的狀態，等它結束，回傳它被換進來幾次（0 = 建不起來）*/
static uint32_t watch(const char *name, void (*fn)(void), uint32_t look, uint32_t *pid, int *blocked) {
    struct task *t = task_spawn(name, fn, 1);
    if (!t) {
        return 0;
    }
    *pid = t->pid;
    run_others(look);
    *blocked = t->state == TASK_BLOCKED;
    while (task_alive(*pid)) {
        run_others(1);
    }
    uint32_t runs = t->runs;                   /* joinable：PCB 還在，直到下面 task_wait 收走 */
    int32_t code;
    task_wait(*pid, &code);
    return runs;
}

static int wait_selftest(void) {
    uint32_t nap = 0, parent = 0;
    int nap_blocked = 0, parent_blocked = 0;
    uint32_t nap_runs = watch("nap", nap_task, 10, &nap, &nap_blocked);
    uint32_t parent_runs = watch("parent", parent_task, 5, &parent, &parent_blocked);
    vga_write("[test] sleep(500): pid ");
    print_dec(nap);
    vga_write(nap_blocked ? " is blocked, switched in " : " is NOT blocked, switched in ");
    print_dec(nap_runs);
    vga_write(nap_ticks >= 50 ? " times, woke up after 50 ticks or more\n" : " times, woke up TOO EARLY\n");
    vga_write("[test] wait: pid ");
    print_dec(parent);
    vga_write(parent_blocked ? " is blocked while pid " : " is NOT blocked while pid ");
    print_dec(nap_child);
    vga_write(" runs, switched in ");
    print_dec(parent_runs);
    vga_write(" times\n");
    return nap_blocked && nap_runs == 2 && nap_ticks >= 50 && nap_ticks < 60 && parent_blocked && parent_runs == 2;
}

/* 共用的數字：讀出、讓出、加一寫回。讓出是故意的：把「剛好在中間被換走」變成每次都發生 */
static struct mutex sum_lock;
static volatile int use_lock;
static volatile uint32_t sum;

static void adder(void) {
    for (int i = 0; i < 100; i++) {
        if (use_lock) mutex_lock(&sum_lock);
        uint32_t v = sum;
        task_yield();
        sum = v + 1;
        if (use_lock) mutex_unlock(&sum_lock);
    }
}

static uint32_t add_with(int lock) {
    use_lock = lock;
    sum = 0;
    struct task *a = task_create("add1", adder), *b = task_create("add2", adder);
    uint32_t pa = a ? a->pid : 0, pb = b ? b->pid : 0;
    while ((pa && task_alive(pa)) || (pb && task_alive(pb))) {
        run_others(1);
    }
    return sum;
}

#define ITEMS 10
#define SLOTS 4
static uint8_t slot[SLOTS], got[ITEMS];
static struct semaphore empty = { SLOTS, { 0, 0 } }, full, go;
static volatile uint32_t put_n, got_n;

static void producer(void) {
    for (uint8_t i = 0; i < ITEMS; i++) {
        sem_down(&empty);
        slot[put_n % SLOTS] = i;
        put_n++;
        sem_up(&full);
    }
}

static void consumer(void) {
    while (got_n < ITEMS) {
        sem_down(&full);
        got[got_n] = slot[got_n % SLOTS];
        got_n++;
        sem_up(&empty);
    }
}

static volatile uint32_t woke;
static void go_waiter(void) {
    sem_down(&go);
    woke = task_current()->pid;
}

static int sync_selftest(void) {
    uint32_t bare = add_with(0), locked = add_with(1);
    vga_write("[test] 2 tasks x 100 additions: ");
    vga_write(bare < 200 ? "fewer than 200" : "200 or more");
    vga_write(" without a mutex, ");
    print_dec(locked);
    vga_write(" with it\n");

    struct task *p = task_spawn("producer", producer, 1);
    if (!p) {
        return 0;
    }
    run_others(3);                             /* 還沒有消費者：放滿 4 格就該睡著 */
    uint32_t filled = put_n;
    int stopped = p->state == TASK_BLOCKED;
    struct task *c = task_spawn("consumer", consumer, 1);
    if (!c) {
        return 0;
    }
    int32_t code;
    task_wait(p->pid, &code);
    task_wait(c->pid, &code);
    int ordered = 1;
    for (uint32_t i = 0; i < ITEMS; i++) {
        ordered &= got[i] == i;
    }
    vga_write("[test] producer: ");
    print_dec(filled);
    vga_write(stopped ? " items in 4 slots, then blocked; consumer: " : " items in 4 slots, NOT blocked; consumer: ");
    print_dec(got_n);
    vga_write(ordered ? " items in order\n" : " items OUT OF ORDER\n");

    struct task *w1 = task_create("sleeper1", go_waiter), *w2 = task_create("sleeper2", go_waiter);
    if (!w1 || !w2) {
        return 0;
    }
    uint32_t pid2 = w2->pid;
    run_others(2);
    task_kill(w1->pid);
    task_yield();                              /* 換走一次：schedule 裡的 reap 把 w1 的 PCB 還掉 */
    sem_up(&go);
    run_others(2);
    vga_write("[test] killed the first sleeper, the second one ");
    vga_write(woke == pid2 ? "still woke up\n" : "NEVER woke up\n");
    return bare < 200 && locked == 200 && filled == SLOTS && stopped && ordered && woke == pid2;
}

/* PMM 的競爭：在 pmm_alloc_frame 的第 k 條指令之後「來了一個 IRQ0、換另一個 task 也來要一頁」。
 * 真的 IRQ0 剛好落在那幾條指令上的機會很小，所以用 CPU 的單步（EFLAGS.TF = 1：每執行完一條指令就 #DB），
 * 走到第 k 條時在 #DB 的 handler 裡要一頁。IF = 0 的地方 IRQ0 進不來，就不算。 */
#define EFL_TF 0x100u
#define EFL_IF 0x200u
static volatile uint32_t db_left, db_frame;

static int db_probe(struct regs *r) {
    if (db_left && --db_left == 0 && (r->eflags & EFL_IF)) {
        db_frame = pmm_alloc_frame();
    }
    if (db_left == 0) {
        r->eflags &= ~EFL_TF;                  /* 這一輪已經插隊過了：不再單步。irq_save 可能存下了 TF = 1，popf 又打開它，會再來一次 */
    }
    return 1;
}

static int pmm_race_ok(void) {
    uint32_t free0 = pmm_free_count();
    int same = 0, done = 0;
    exc_handler_t old = isr_set_handler(1, db_probe);
    for (uint32_t k = 1; k < 2000 && !done; k++) {
        db_left = k;
        db_frame = 0;
        __asm__ volatile ("pushf; orl $0x100, (%%esp); popf" ::: "cc", "memory");
        uint32_t mine = pmm_alloc_frame();
        __asm__ volatile ("pushf; andl $~0x100, (%%esp); popf" ::: "cc", "memory");
        done = db_left != 0;                   /* 還沒走到第 k 條就回來了：每一條都試過了 */
        same += db_frame == mine;
        pmm_free_frame(mine);
        if (db_frame && db_frame != mine) {
            pmm_free_frame(db_frame);
        }
    }
    isr_set_handler(1, old);
    vga_write("[test] pmm: another task allocates after every instruction of pmm_alloc_frame: ");
    if (same) {
        vga_write("the SAME frame twice, ");
        print_dec((uint32_t)same);
        vga_write(" times\n");
    } else {
        vga_write(pmm_free_count() == free0 ? "always different frames\n" : "the free count is WRONG\n");
    }
    return done && !same && pmm_free_count() == free0;
}

/* FAT 的競爭：讀完一個磁區就讓出（只在 IF = 1 的地方：IRQ0 本來就可能在那裡把 CPU 搶走）*/
static void yield_after_read(void) {
    uint32_t flags = irq_save();
    irq_restore(flags);
    if (flags & EFL_IF) {
        task_yield();
    }
}

static volatile int stop_opening;
static volatile uint32_t opens, bad_opens;

static void opener(void) {
    while (!stop_opening) {
        int fd = file_open(task_current(), "notes.txt", 0);
        if (fd < 0 || task_current()->proc->files[fd]->f.size != 1600) {
            bad_opens++;
        }
        if (fd >= 0) {
            file_close(task_current(), fd);
        }
        opens++;
        task_yield();
    }
}

static int fat_race_ok(void) {
    struct task *o = task_create("opener", opener);
    if (!o) {
        return 0;
    }
    uint32_t opid = o->pid, pid = 0, waits0 = fat_lock.waits;
    int32_t code = -1;
    process_set_verbose(0);
    disk_set_probe(yield_after_read);
    int r = process_spawn("COUNTER.ELF", 0, &pid);
    disk_set_probe(0);
    process_set_verbose(1);
    stop_opening = 1;
    if (r == 0) {
        process_wait(pid, &code);
    }
    while (task_alive(opid)) {
        task_yield();
    }
    vga_write("[test] fat: ");
    if (r != 0 || bad_opens) {
        vga_write("loading COUNTER.ELF while another task opens files went WRONG: spawn ");
        print_code(r);
        vga_write(", bad opens ");
        print_dec(bad_opens);
        vga_putchar('\n');
        return 0;
    }
    vga_write("loaded COUNTER.ELF (pid ");
    print_dec(pid);
    vga_write(") while pid ");
    print_dec(opid);
    vga_write(fat_lock.waits > waits0 ? " wanted to open a file: it waited for the lock, exit code "
                                      : " opened files WITHOUT waiting, exit code ");
    print_code(code);
    vga_putchar('\n');
    return opens && fat_lock.waits > waits0 && code == (int32_t)pid;   /* 沒有人等過鎖的話，這個測試什麼都沒測到 */
}

/* -----------------------------------------------------------------------------
 * Step 26：copy-on-write 與 fork
 * --------------------------------------------------------------------------- */
#define COW_TEXT  0x40000000u
#define COW_DATA  0x40001000u
#define COW_STACK 0x403FF000u
#define PG_BITS   (PG_PRESENT | PG_USER | PG_WRITE | PG_COW)

/* smp_selftest（Step 40）：每一顆自己讀回來的，該一樣的要一樣、該不同的要不同 */
static int smp_selftest(void) {
    const struct cpu *me = smp_cpu(0);
    int ok = 1;
    for (uint32_t i = 1; i < smp_count(); i++) {
        const struct cpu *c = smp_cpu(i);
        ok &= c->own_id == c->apic_id && c->cr0 == me->cr0 && c->cr3 == paging_kernel_pd();
        ok &= c->gdt == me->gdt && c->idt == me->idt && c->tr == TSS_SEL + 8 * i;
        ok &= c->esp > (uint32_t)c->stack && c->esp < (uint32_t)c->stack + CPU_STACK;
        for (uint32_t j = 0; j < i; j++) {
            ok &= smp_cpu(j)->apic_id != c->apic_id && smp_cpu(j)->stack != c->stack;
        }
    }
    if (me->up) {                              /* 沒有 ACPI 的表就沒有映射 local APIC，送不了 */
        struct cpu nobody = { .apic_id = 254 };
        uint32_t b0, f0, p0, b1, f1, p1;
        kfree(kmalloc(CPU_STACK + PAGE_SIZE));             /* heap 要長大就現在長，前後才比得起來 */
        ok &= heap_report(&b0, &f0, &p0) == 0;
        int gone = smp_start(MAX_CPUS - 1, &nobody, 2) == -1;
        gone &= heap_report(&b1, &f1, &p1) == 0 && b1 == b0 && f1 == f0 && p1 == p0;
        vga_write("[test] smp: nobody answers at APIC ID 254: ");
        vga_write(gone ? "gave up, the heap is as before\n" : "NOT as expected\n");
        ok &= gone;
    }
    return ok;
}

static uint32_t cow_word(uint32_t pd) {        /* 在 pd 裡看，data 頁的第一個 word 是多少 */
    paging_switch(pd);
    uint32_t v = 0;
    copy_from_user(&v, COW_DATA, 4);
    return v;
}

static int cow_selftest(void) {
    uint32_t start = pmm_free_count(), one = 1, two = 2;
    uint32_t pa = pd_create(), pb = 0;
    uint32_t va[3] = { COW_TEXT, COW_DATA, COW_STACK };
    int ok = pa != 0;
    for (int i = 0; i < 3 && ok; i++) {
        uint32_t f = pmm_alloc_user_frame();
        ok = f && pd_map(pa, va[i], f, PG_USER | (i ? PG_WRITE : 0)) == 0;
    }
    uint32_t irq = irq_save();                 /* 借用別人的 CR3：這一段不能被換走 */
    if (ok) {
        paging_switch(pa);
        ok = copy_to_user(COW_DATA, &one, 4) == 0 && copy_to_user(COW_STACK, &one, 4) == 0;   /* 寫過：TLB 裡有「可寫」的翻譯 */
    }
    uint32_t before = pmm_free_count();
    if (ok) {
        pmm_promise(2);                        /* Step 34：data 與堆疊兩頁的複本；真的 fork 由 vm_fork 答應 */
        pb = pd_fork(pa);
    }
    uint32_t tables = before - pmm_free_count();
    if (!pb) {
        paging_switch(0);
        irq_restore(irq);
        if (pa) pd_destroy(pa);
        vga_write("[test] cow: cannot set up the test\n");
        return 0;
    }
    /* CR3 還是 pa，不換：直接寫（像 ring 3 那樣，不經過 copy_to_user）。TLB 沒清的話，這一筆會寫進共用的頁 */
    *(volatile uint32_t *)COW_STACK = 2;
    paging_switch(pb);
    uint32_t seen = *(volatile uint32_t *)COW_STACK;
    int bits = 1;
    for (int k = 0; k < 2; k++) {
        uint32_t pd = k ? pb : pa;
        bits &= (pd_lookup(pd, COW_TEXT) & PG_BITS) == (PG_PRESENT | PG_USER);
        bits &= (pd_lookup(pd, COW_DATA) & PG_BITS) == (PG_PRESENT | PG_USER | PG_COW);
        paging_switch(pd);
        bits &= !user_range_ok(COW_TEXT, 4, 1);
    }
    uint32_t f0 = pmm_free_count();
    int w1 = copy_to_user(COW_DATA, &two, 4);  /* 現在是 pb */
    uint32_t f1 = pmm_free_count();
    int w2 = copy_to_user(COW_DATA + 4, &two, 4);
    uint32_t f2 = pmm_free_count();
    int apart = w1 == 0 && w2 == 0 && cow_word(pb) == 2 && cow_word(pa) == 1;
    paging_switch(pa);
    pd_destroy(pb);
    uint32_t f3 = pmm_free_count();
    int alone = copy_to_user(COW_DATA, &two, 4) == 0 && pmm_free_count() == f3 && cow_word(pa) == 2 &&
                (pd_lookup(pa, COW_DATA) & PG_BITS) == (PG_PRESENT | PG_USER | PG_WRITE);
    paging_switch(0);
    irq_restore(irq);
    pd_destroy(pa);
    int back = pmm_free_count() == start;

    vga_write("[test] cow: forking a space with 3 user pages took ");
    print_dec(tables);
    vga_write(" frames (page directory and page table)\n");
    vga_write(bits ? "[test] cow: text P U - -, data P U - COW in both\n" : "[test] cow: the page flags are WRONG\n");
    vga_write(seen == 1 ? "[test] cow: the parent writes right after fork: the child does not see it\n"
                        : "[test] cow: the parent writes right after fork: the child SEES it (stale TLB)\n");
    vga_write("[test] cow: the first write took ");
    print_dec(f0 - f1);
    vga_write(" frame, the second ");
    print_dec(f1 - f2);
    vga_write(apart ? ", the parent still reads the old value\n" : ", the two sides are NOT separate\n");
    vga_write(alone ? "[test] cow: after the child is gone, the parent writes without copying\n"
                    : "[test] cow: the last user of a page did NOT get it back writable\n");
    vga_write(back ? "[test] cow: all the frames are back\n" : "[test] cow: frames are MISSING\n");
    return tables == 2 && seen == 1 && bits && f0 - f1 == 1 && f1 == f2 && apart && alone && back;
}

/* 跑一個自己會檢查的程式（FORK.ELF、PIPE.ELF、SIGNAL.ELF、SOCK.ELF）：結束碼 0，而且結束之後記憶體一點都沒少 */
static int run_with(const char *name, const struct exec_args *args) {
    uint32_t pid, start = memory_left(), promised = pmm_promised();
    int32_t code;
    process_set_verbose(0);
    int r = process_run(name, args, &pid, &code);
    process_set_verbose(1);
    if (r != 0) {
        vga_write("[test] cannot run ");
        vga_write(name);
        vga_putchar('\n');
        return 0;
    }
    int same = memory_left() == start && pmm_promised() == promised;   /* Step 34：答應的也要還清 */
    vga_write("[test] ");
    vga_write(name);
    vga_write(" (pid ");
    print_dec(pid);
    vga_write(") exited with code ");
    print_code(code);
    vga_write(same ? "; frames and heap as before\n" : "; frames or heap are NOT as before\n");
    return code == 0 && same;
}

static int run_checked(const char *name) {
    return run_with(name, 0);
}

/* order_selftest（Step 43）：先拿排在後面的，再拿前面的。這一次還沒有人在等，所以不會真的卡住，可是要抓得到 */
static int order_selftest(void) {
    static struct spinlock first = { .rank = RANK_PIPE }, second = { .rank = RANK_SCHED };
    uint32_t irq = irq_save();
    int caught[2];
    for (int wrong = 0; wrong < 2; wrong++) {
        struct spinlock *a = wrong ? &second : &first, *b = wrong ? &first : &second;
        lock_trap = 1;
        spin_lock(a);
        spin_lock(b);
        caught[wrong] = lock_trap == 2;
        spin_unlock(b);
        spin_unlock(a);
    }
    lock_trap = 0;
    irq_restore(irq);
    int ok = !caught[0] && caught[1];
    vga_write(ok ? "[test] locks: the wrong order is caught, the right one is not\n" : "[test] locks: the wrong order is NOT caught, or the right one is\n");
    return ok;
}

/* unmap_test（Step 43）：第 1 顆讀過一頁，TLB 記住了；第 0 顆把那一頁解除映射；第 1 顆再讀，要 #PF，不能讀到舊的 */
#define GONE 0xC0002000u
static volatile int peek_go, peek_faults;
static uint32_t peek_frame;
static volatile uint32_t peek[2];

static int peek_fault(struct regs *r) {
    uint32_t addr;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(addr));
    if (addr != GONE) {
        return wp_old(r);
    }
    peek_faults++;
    map_page(GONE, peek_frame, PG_WRITE);      /* 映射回去，讓那條指令做得完 */
    return 1;
}

static void peeker(void) {
    uint32_t irq = irq_save();
    peek[0] = *(volatile uint32_t *)GONE;
    peek_go = 1;
    klock_release();
    while (peek_go == 1) __asm__ volatile ("pause");
    klock_acquire();                           /* 第 0 顆這時在等我們走到這裡 */
    peek[1] = *(volatile uint32_t *)GONE;
    peek_go = 3;
    irq_restore(irq);
}

static int unmap_test(void) {
    uint32_t left = memory_left(), tasks = task_count();
    peek_frame = pmm_alloc_frame();
    if (!peek_frame || map_page(GONE, peek_frame, PG_WRITE) != 0) {
        return 0;
    }
    *(volatile uint32_t *)GONE = 43;
    uint32_t irq = irq_save();                 /* 第 0 顆自己不讓出，所以 peeker 一定在別顆上 */
    wp_old = isr_set_handler(14, peek_fault);
    int made = task_create("peeker", peeker) != 0;
    klock_release();
    while (made && peek_go == 0) __asm__ volatile ("pause");
    klock_acquire();
    peek_go = 2;
    unmap_page(GONE);
    irq_restore(irq);
    while (task_count() > tasks) {
        task_yield();
        task_sleep(1);
    }
    isr_set_handler(14, wp_old);
    unmap_page(GONE);
    pmm_free_frame(peek_frame);
    int ok = made && peek[0] == 43 && peek_faults == 1 && memory_left() == left;
    vga_write(ok ? "[test] locks: a kernel page unmapped by one CPU: the other one gets #PF\n"
                 : "[test] locks: a kernel page unmapped by one CPU: the other one still READS it\n");
    return ok;
}

/* locks_selftest（Step 41）：每一顆 CPU 同時做同一件事 */
#define ADDS 1000000u
static struct spinlock add_lock;
static int add_locked, calls_bad;
static volatile uint32_t sum, ready, finished, team;     /* team = 這一次有幾顆一起做 */

/* 每顆把 sum 加 ADDS 次。先放掉大鎖：拿著的話一次只有一顆在這裡 */
static void add_many(void) {
    uint32_t irq = irq_save();
    ready++;
    klock_release();
    while (ready < team) {              /* 等大家都到了才一起開始 */
        __asm__ volatile ("pause");
    }
    for (uint32_t i = 0; i < ADDS; i++) {
        uint32_t flags = irq_save();
        if (add_locked) spin_lock(&add_lock);
        sum++;
        if (add_locked) spin_unlock(&add_lock);
        irq_restore(flags);
    }
    klock_acquire();
    finished++;
    irq_restore(irq);
}

/* 每顆跑一份 CALLS.ELF：在 ring 3，一直進 kernel */
static void call_many(void) {
    uint32_t pid;
    int32_t code = -1;
    int r = process_run("CALLS.ELF", 0, &pid, &code);
    calls_bad |= r != 0 || code != 0;
    finished++;
}

/* 別顆在這裡睡著，由第 0 顆叫醒；叫醒之後再回頭叫第 0 顆 */
static struct semaphore wake_them, wake_me;
static void wait_across(void) {
    if (task_current()->pid == 0) {
        task_sleep(3);                         /* 讓別顆都睡著：沒有人給事做時，idle 要看得到之後的叫醒 */
        for (uint32_t i = 1; i < team; i++) sem_up(&wake_them);
        for (uint32_t i = 1; i < team; i++) sem_down(&wake_me);
    } else {
        sem_down(&wake_them);
        sem_up(&wake_me);
    }
    finished++;
}

/* on_every_cpu：有幾顆 CPU 就有幾個 task 一起跑 fn（自己是其中一個），等大家都做完、task 也收乾淨 */
static int on_every_cpu(void (*fn)(void)) {
    uint32_t tasks = task_count(), made = 1;
    ready = finished = 0;
    team = smp_count();
    uint32_t irq = irq_save();                 /* 自己走到 fn 之前不能被換走：fn 可能要等大家都到，別人佔住第 0 顆的話，pid 0 就到不了 */
    for (uint32_t i = 1; i < smp_count(); i++) {
        made += task_create("worker", fn) != 0;
    }
    team = made;                               /* 有人建不起來就不等他：這一次算錯，但是不能停在這裡 */
    fn();
    irq_restore(irq);
    while (finished < made || task_count() > tasks) {
        task_yield();                          /* schedule 裡的 reap 收掉做完的 */
        task_sleep(1);
    }
    return made == smp_count();
}

static int locks_selftest(void) {
    uint32_t all = ADDS * smp_count(), left = memory_left(), promised = pmm_promised();
    int ok = 1;
    for (add_locked = 0; add_locked < 2; add_locked++) {
        sum = 0;
        ok &= on_every_cpu(add_many);
        vga_write(add_locked ? "[test] locks: with a spinlock:    " : "[test] locks: only interrupts off: ");
        print_dec(sum);
        vga_write(" of ");
        print_dec(all);
        vga_putchar('\n');
        ok &= !add_locked || sum == all;       /* 沒有鎖的那一次不算錯：少了多少每次不一樣，運氣好也可能沒少 */
    }
    uint32_t t0 = pit_ticks();
    ok &= on_every_cpu(wait_across);
    int quick = pit_ticks() - t0 < 50;
    ok &= unmap_test();
    vga_write(quick ? "[test] locks: woken by another CPU, both ways\n" : "[test] locks: woken by another CPU, but far too LATE\n");
    ok &= quick;
    calls_bad = 0;
    process_set_verbose(0);
    int called = on_every_cpu(call_many) && !calls_bad;
    process_set_verbose(1);
    int same = memory_left() == left && pmm_promised() == promised;
    vga_write(called ? "[test] locks: CALLS.ELF on every CPU at once: all exited with code 0" : "[test] locks: CALLS.ELF on every CPU at once: WRONG");
    vga_write(same ? "; frames and heap as before\n" : "; frames or heap are NOT as before\n");
    return ok && called && same;
}

/* together_selftest（Step 42）：每顆的時鐘、叫醒閒著的 CPU 要多久、兩份計算一起跑有沒有比較快 */
#define WAKES 20
static struct semaphore ping_up;
static volatile uint32_t pings;
static void one_ping(void) {
    pings++;
}
static void pinger(void) {
    for (int i = 0; i < WAKES; i += 2) {
        sem_down(&ping_up);
        pings++;
    }
}

/* 給別顆事做 20 次，一次是叫醒睡著的 task，一次是新建一個。自己關著中斷等，所以只有別顆能跑它們。
 *  數它們收到幾次 VEC_KICK，不量時間：別顆等到自己的下一個 tick 也會發現有事做，只是慢，而主機很忙時什麼都慢。
 *  偶爾它自己的 tick 剛好先到，那一次會算到後面去，所以只要求一半 */
static uint32_t all_kicks(void) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < smp_count(); i++) n += task_cpu_kicks(i);
    return n;
}

static int gets_kicked(void) {
    uint32_t tasks = task_count(), kicks[2] = { 0, 0 };          /* [0] 叫醒的，[1] 新建的 */
    pings = 0;
    int made = task_create("pinger", pinger) != 0;
    task_sleep(2);
    uint32_t irq = irq_save();
    for (uint32_t i = 0; made && i < WAKES; i++) {
        for (uint32_t n = 1; n < smp_count(); n++) {
            while (!task_cpu_halted(n)) {      /* 等大家都睡下去：還沒睡的自己會看到，不用叫 */
                klock_release();
                __asm__ volatile ("pause");
                klock_acquire();
            }
        }
        uint32_t before = all_kicks();
        if (i & 1) made = task_create("one", one_ping) != 0;
        else sem_up(&ping_up);
        klock_release();
        while (made && pings == i) __asm__ volatile ("pause");
        klock_acquire();
        kicks[i & 1] += all_kicks() - before;
    }
    irq_restore(irq);
    for (int i = 0; !made && i < WAKES; i++) sem_up(&ping_up);   /* 建不起來：讓 pinger 也做完，不然下面等不到它 */
    while (task_count() > tasks) {             /* 做完的要有人呼叫 schedule 才會被收走 */
        task_yield();
        task_sleep(1);
    }
    return kicks[0] >= WAKES / 4 && kicks[1] >= WAKES / 4;
}

static int together_selftest(void) {
    uint32_t from[MAX_CPUS], t0 = pit_ticks();
    for (uint32_t n = 0; n < smp_count(); n++) from[n] = task_cpu_ticks(n);
    task_sleep(PIT_HZ);
    int clocks = 1;
    for (uint32_t n = 0; n < smp_count(); n++) {
        uint32_t got = (task_cpu_ticks(n) - from[n]) * 100 / (pit_ticks() - t0);
        clocks &= got >= 80 && got <= 120;
    }
    vga_write(clocks ? "[test] smp: every CPU has its own clock, all at 100 ticks a second\n" : "[test] smp: some CPU's clock has the WRONG speed\n");

    int kicked = gets_kicked();
    vga_write(kicked ? "[test] smp: a sleeping CPU is called when there is work\n" : "[test] smp: a sleeping CPU is NOT called when there is work\n");
    return run_checked("TWO.ELF") && clocks && kicked;
}

/* split_selftest（Step 43）：同樣的工作兩份一起做，全部靠大鎖一次、拆開之後一次 */
static struct exec_args *busy_args(const char *what, const char *copies) {
    struct exec_args *a = kmalloc(sizeof *a);
    if (a) {
        a->argc = a->len = 0;
        args_add(a, "busy");
        args_add(a, what);
        args_add(a, copies);
    }
    return a;
}

static uint32_t busy(const char *what, const char *copies, int *bad) {
    struct exec_args *a = busy_args(what, copies);
    uint32_t pid, t0 = pit_ticks();
    int32_t code = -1;
    *bad |= !a || process_run("BUSY.ELF", a, &pid, &code) != 0 || code != 0;
    kfree(a);
    return pit_ticks() - t0;
}

static const char *why_name(uint32_t why) {
    switch (why) {
    case SYS_EXIT:   return "exit";
    case SYS_READ:   return "read";
    case SYS_WRITE:  return "write";
    case SYS_WAIT:   return "wait";
    case SYS_FORK:   return "fork";
    case SYS_GETPID: return "getpid";
    case SYS_MMAP:   return "mmap";
    case SYS_MUNMAP: return "munmap";
    case SYS_SBRK:   return "sbrk";
    case 64 + 14:    return "#PF";
    case 64 + 32:    return "IRQ0";
    }
    return "other";
}

/* 這個行程碰過幾頁：PTE 的 A 位元。clear = 1：順便清掉 */
static uint32_t touched(struct vm *vm, int clear) {
    uint32_t n = 0;
    for (int i = 0; i < VM_AREAS; i++) {
        for (uint32_t v = vm->area[i].start; v < vm->area[i].end; v += PAGE_SIZE) {
            uint32_t pte = pd_lookup(vm->pd, v);
            if ((pte & (PG_PRESENT | PG_ACCESSED)) == (PG_PRESENT | PG_ACCESSED)) {
                n++;
                if (clear) pd_set(vm->pd, v, pte & ~PG_ACCESSED);
            }
        }
    }
    return n;
}

/* cow_race_test：一頁兩個人用，只多答應了一個頁框，兩顆 CPU 同時寫它。
 *  一個拿新的、另一個用舊的，兩邊都要成功，答應的剛好用完。單數的那幾次，別顆不是寫，是不要那一頁了：
 *  看它走的時候還有沒有別人，用掉答應的那個，或還掉。做很多次，因為要剛好撞在一起 */
#define RACES 300
static volatile int race_go, race_r;
static int race_drop;
static uint32_t race_pd;

static void racer(void) {
    uint32_t irq = irq_save();
    klock_release();
    while (race_go >= 0) {
        if (race_go != 1) {
            __asm__ volatile ("pause");
            continue;
        }
        paging_switch(race_pd);
        race_go = 2;
        while (race_go == 2) __asm__ volatile ("pause");
        if (race_drop) {
            race_r = pd_unmap(race_pd, COW_RACE);
            pmm_unpromise((uint32_t)race_r);
        } else {
            race_r = cow_break(COW_RACE);
        }
        paging_switch(0);
        race_go = 0;
    }
    klock_acquire();
    race_go = 0;
    irq_restore(irq);
}

static int cow_race_test(void) {
    struct vm_area a = { .start = COW_RACE, .end = COW_RACE + PAGE_SIZE, .flags = VM_WRITE };
    uint32_t promised = pmm_promised(), tasks = task_count();
    int killed = 0, lost = 0, done = 0;
    race_go = 0;
    uint32_t irq = irq_save();                         /* 不讓出這一顆：racer 一定在別顆上 */
    int ok = task_create("racer", racer) != 0;
    for (int i = 0; ok && i < RACES; i++) {
        struct vm *vm = vm_create(), *child = 0;
        if (vm) {
            paging_switch(vm->pd);
            if (vm_add(vm, 0, &a) == 0 && vm_fault(vm, COW_RACE, 1) == 0) child = vm_fork(vm);
        }
        if (child) {
            race_pd = child->pd;
            race_drop = i & 1;
            race_r = -99;
            klock_release();
            race_go = 1;
            while (race_go == 1) __asm__ volatile ("pause");
            race_go = 3;
            int r = cow_break(COW_RACE);
            while (race_go == 3) __asm__ volatile ("pause");
            klock_acquire();
            killed += r != 0 || (!race_drop && race_r != 0);
            lost += pmm_promised() != promised;
            if (race_drop) pmm_promise(1);             /* 那一頁又變成「還沒配」：child 結束時會還掉它 */
            done++;
        }
        paging_switch(0);
        if (child) vm_destroy(child);
        if (vm) vm_destroy(vm);
    }
    race_go = -1;
    irq_restore(irq);
    while (task_count() > tasks) {
        task_yield();
        task_sleep(1);
    }
    ok = done == RACES && !killed && !lost && pmm_promised() == promised;
    vga_write("[test] split: two CPUs write or drop one shared page, ");
    print_dec(RACES);
    vga_write(ok ? " times: one copy each time\n" : " times: ");
    if (!ok) {
        print_dec(killed);
        vga_write(" would be KILLED, ");
        print_dec(lost);
        vga_write(" promises LOST\n");
    }
    return ok;
}

/* still_test：兩個行程隔著 pipe 一來一往，都不拿大鎖。挑正在睡的那一個，照 swap 的做法說「要動它的頁了」（task_stop）。
 *  另一個這時會叫醒它、換它上來：在我們放掉大鎖之前，它一頁都不能碰 */
static int still_test(void) {
    struct exec_args *a = busy_args("talk", "1");
    uint32_t pid, moved = 0, tries = 0;
    int32_t code = -1;
    int ok = a && process_spawn("BUSY.ELF", a, &pid) == 0;
    kfree(a);
    for (uint32_t t0 = pit_ticks(), k = 0; ok && tries < 100 && pit_ticks() - t0 < 500; k++) {
        uint32_t irq = irq_save(), last = 0;
        struct task *me = task_current(), *it = 0;
        for (struct task *t = me->next; t != me; t = t->next) {
            if (task_vm(t) && t->pid > pid + 1 - (k & 1) && t->state == TASK_BLOCKED && t->pid > last) {   /* pid 自己在 wait，後面兩個在說話 */
                it = t;
                last = t->pid;
            }
        }
        if (it) {
            task_stop(task_vm(it));
            touched(task_vm(it), 1);
            for (int i = 0; i < 5000; i++) __asm__ volatile ("pause");
            moved += touched(task_vm(it), 0) != 0;
            tries++;
            task_stop(0);
        }
        klock_release();                       /* 沒有別人在等這一顆的話，task_yield 不會放掉它 */
        for (int i = 0; i < 5000; i++) __asm__ volatile ("pause");
        klock_acquire();
        irq_restore(irq);
        task_yield();
    }
    int ran = ok && process_wait(pid, &code) == 0 && code == 0 && tries > 20;
    vga_write(moved ? "[test] split: while its pages are being moved, a program that is woken up USES them\n"
              : ran ? "[test] split: while its pages are being moved, a program that is woken up waits\n"
                    : "[test] split: the two programs did not run long enough to try\n");
    return ran && moved == 0;
}

/* 讓別人等最久的那三個 */
static void print_blockers(void) {
    uint32_t used[3] = { LOCK_WHY, LOCK_WHY, LOCK_WHY };
    vga_write("kept the other CPU waiting (M cycles):");
    for (int k = 0; k < 3; k++) {
        uint32_t top = LOCK_WHY, most = 0;
        for (uint32_t i = 0; i < LOCK_WHY; i++) {
            if (i != used[0] && i != used[1] && lock_measured(i).waited > most) {
                most = lock_measured(i).waited;
                top = i;
            }
        }
        if (top == LOCK_WHY) break;
        used[k] = top;
        vga_putchar(' ');
        vga_write(why_name(top));
        vga_putchar(' ');
        print_dec(most >> 10);
    }
    vga_putchar('\n');
}

/* 量的時候每次拿鎖都要多讀兩次時間，所以「為了什麼在等」與「花了多久」分開跑 */
static int split_selftest(void) {
    static const char *const work[] = { "memory", "heap", "fork", "pipe", "getpid" };
    uint32_t left = memory_left(), promised = pmm_promised();
    int bad = !cow_race_test(), slow = 0;
    process_set_verbose(0);
    for (int k = 0; k < 5; k++) {
        klock_only = 1;
        lock_measure(1);
        busy(work[k], "2", &bad);
        lock_measure(0);
        vga_write("busy ");
        vga_write(work[k]);
        vga_write(": ");
        print_blockers();
        uint32_t big = 0, small = 1;
        int must = k < 4;                      /* getpid 只看不管：它拿著鎖的時間太短，差別比主機的忙閒還小 */
        for (int tries = 0; tries < (must ? 5 : 1) && small * 8 > big * 7; tries++) {   /* 要快八分之一；主機忙的時候會量不準，多試幾次 */
            klock_only = 1;
            big = busy(work[k], "2", &bad);
            klock_only = 0;
            small = busy(work[k], "2", &bad);
            vga_write("busy ");
            vga_write(work[k]);
            vga_write(", two at once: ");
            print_dec(big);
            vga_write(" ticks with only the big lock, ");
            print_dec(small);
            vga_write(" with smaller ones\n");
        }
        slow |= must && small * 8 > big * 7;
    }
    int before = bad;
    busy("talk", "2", &bad);
    vga_write(bad == before ? "[test] split: 2 pairs talk through pipes, 20000 times each: nobody was left asleep\n" : "[test] split: 2 pairs talk through pipes: WRONG\n");
    before = bad;
    busy("crowd", "1", &bad);
    vga_write(bad == before ? "[test] split: 2 writers and 2 readers on one pipe: every byte once\n" : "[test] split: 2 writers and 2 readers on one pipe: WRONG\n");
    bad |= !still_test();
    process_set_verbose(1);
    if (slow) vga_write("[test] split: NOT faster than with only the big lock\n");
    int same = memory_left() == left && pmm_promised() == promised;
    vga_write(same ? "[test] split: frames and heap as before\n" : "[test] split: frames or heap are NOT as before\n");
    return !bad && !slow && same;
}

/* kernel 自己一直拿頁框，拿到拿不到為止；留下幾個。拿到的放在 took，回傳拿了幾個 */
static uint32_t take_all(uint32_t *took) {
    uint32_t n = 0;
    while ((took[n] = pmm_alloc_frame()) != 0) n++;
    return n;
}

#define SWAP_TEST 0x50000000u

/* 頁框不夠時 kernel 要留幾個，兩種情形：有頁答應出去了、有頁在硬碟上。
 *  第二種再試 fork：連 page table 都放不下，就要說 fork 失敗，不能少抄一段 */
static int swap_floor_test(void) {
    uint32_t *took = kmalloc(pmm_total_frames() * 4), promised = 99, onto_disk = 99, child = 1;
    struct vm *vm = vm_create();
    struct vm_area a = { .start = SWAP_TEST, .end = SWAP_TEST + PAGE_SIZE, .flags = VM_WRITE };
    if (took && vm && pmm_promise(40) == 0) {
        uint32_t irq = irq_save(), n = take_all(took);
        promised = pmm_free_count();
        while (n) pmm_free_frame(took[--n]);
        pmm_unpromise(40);
        paging_switch(vm->pd);
        if (vm_add(vm, 0, &a) == 0 && vm_fault(vm, SWAP_TEST, 1) == 0 && swap_make_room() == 0) {
            n = take_all(took);
            onto_disk = pmm_free_count();
            pmm_free_frame(took[0]);           /* 剛好夠一張 page directory；最低的那一個，kernel 才碰得到 */
            child = pd_fork(vm->pd);
            if (child) pd_destroy(child);
            while (n > 1) pmm_free_frame(took[--n]);
        }
        paging_switch(0);
        irq_restore(irq);
    }
    if (vm) vm_destroy(vm);
    kfree(took);
    vga_write("[test] swap: the kernel takes all it can get, frames left: ");
    print_dec(promised);
    vga_write(" (40 pages promised), ");
    print_dec(onto_disk);
    vga_write(child ? " (one page on the disk), fork: a child WITHOUT that page\n" : " (one page on the disk), fork: refused\n");
    return promised == PMM_FLOOR && onto_disk == 1 && child == 0;
}

/* Step 36：SWAP.ELF 要寫滿比全部的頁框還多的記憶體，只在記憶體少的機器上跑（tests/swap.expect 用 8 MB）。
 *  一般的 128 MB：到這裡為止一頁都不該搬過 */
/* Step 42：寫一頁共用過的頁 → #PF（那時頁在，err_code 說「不准寫」）→ 在大鎖外面等 → 別顆把那一頁搬到硬碟 → 才輪到 handler。
 *  真的發生的機會很小，所以自己排出這個順序：先搬走，再拿當時的 err_code 去叫 handler */
static int swap_late_fault_test(void) {
    struct vm *vm = vm_create();
    struct vm_area a = { .start = SWAP_TEST, .end = SWAP_TEST + PAGE_SIZE, .flags = VM_WRITE };
    uint32_t promised = pmm_promised();
    int ok = 0;
    if (vm) {
        uint32_t irq = irq_save();
        paging_switch(vm->pd);
        task_current()->proc->vm = vm;               /* handler 看的是現在這個行程的 */
        if (vm_add(vm, 0, &a) == 0 && vm_fault(vm, SWAP_TEST, 1) == 0) {
            *(volatile uint32_t *)SWAP_TEST = 42;
            if (swap_make_room() == 0 && !(pd_lookup(vm->pd, SWAP_TEST) & PG_PRESENT)) {
                struct regs r = { .int_no = 14, .err_code = 7 };   /* 頁在、寫、ring 3 */
                exc_handler_t h = isr_set_handler(14, 0);
                isr_set_handler(14, h);
                __asm__ volatile ("mov %0, %%cr2" : : "r"(SWAP_TEST));
                ok = h(&r) == 1 && *(volatile uint32_t *)SWAP_TEST == 42;
            }
        }
        task_current()->proc->vm = 0;
        paging_switch(0);
        irq_restore(irq);
    }
    if (vm) vm_destroy(vm);
    ok &= pmm_promised() == promised;
    vga_write(ok ? "[test] swap: a page moved out between a write fault and its handler: brought back\n"
                 : "[test] swap: a page moved out between a write fault and its handler: the program would be KILLED\n");
    return ok;
}

/* 只有自己在用的一頁 COW，頁框又快用完了：寫它的時候要先騰位子，而搬得走的只有這一頁。讀回來再寫，不是停機（Step 43）*/
static int swap_cow_test(void) {
    struct vm *vm = vm_create(), *child = 0;
    struct vm_area a = { .start = SWAP_TEST, .end = SWAP_TEST + PAGE_SIZE, .flags = VM_WRITE };
    uint32_t *took = kmalloc(pmm_total_frames() * 4), n = 0;
    int ok = 0;
    if (vm && took) {
        uint32_t irq = irq_save(), out = swap_stats.out;
        paging_switch(vm->pd);
        task_current()->proc->vm = vm;
        if (vm_add(vm, 0, &a) == 0 && vm_fault(vm, SWAP_TEST, 1) == 0) {
            *(volatile uint32_t *)SWAP_TEST = 42;
            child = vm_fork(vm);
        }
        if (child) {
            vm_destroy(child);
            while (!pmm_low() && (took[n] = pmm_alloc_frame()) != 0) n++;
            struct regs r = { .int_no = 14, .err_code = 3 };   /* 頁在、寫、ring 0 */
            exc_handler_t h = isr_set_handler(14, 0);
            isr_set_handler(14, h);
            __asm__ volatile ("mov %0, %%cr2" : : "r"(SWAP_TEST));
            ok = h(&r) == 1 && swap_stats.out > out && *(volatile uint32_t *)SWAP_TEST == 42;
            while (n) pmm_free_frame(took[--n]);
        }
        task_current()->proc->vm = 0;
        paging_switch(0);
        irq_restore(irq);
    }
    kfree(took);
    if (vm) vm_destroy(vm);
    vga_write(ok ? "[test] swap: a write to a page that is moved out to make room for it: brought back\n"
                 : "[test] swap: a write to a page that is moved out to make room for it: NOT handled\n");
    return ok;
}

/* promise_race_test（Step 43）：一顆把一頁搬出去、讀回來，另一顆不拿大鎖一直問「可以再答應這麼多嗎」。
 *  總數沒有變，所以每一次都要說可以；搬到一半的時候少算一個，就會有程式莫名其妙要不到記憶體 */
static volatile int ask_stop;
static volatile uint32_t ask_n, asked, refused;

static void asker(void) {
    uint32_t irq = irq_save();
    klock_release();
    while (!ask_stop) {
        if (pmm_promise(ask_n) == 0) pmm_unpromise(ask_n);
        else refused++;
        asked++;
        if (klock_mine()) klock_release();
    }
    klock_acquire();
    irq_restore(irq);
}

static int promise_race_test(void) {
    struct vm *vm = vm_create();
    struct vm_area a = { .start = SWAP_TEST, .end = SWAP_TEST + PAGE_SIZE, .flags = VM_WRITE };
    uint32_t tasks = task_count();
    int moved = 0, made = 0;
    if (smp_count() < 2 || !vm) {
        if (vm) vm_destroy(vm);
        return 1;
    }
    uint32_t irq = irq_save();
    paging_switch(vm->pd);
    if (vm_add(vm, 0, &a) == 0 && vm_fault(vm, SWAP_TEST, 1) == 0) {
        ask_stop = 0;
        asked = refused = 0;
        made = task_create("asker", asker) != 0;
        ask_n = pmm_free_count() + swap_free_slots() - pmm_promised() - PMM_LOW_KEEP;   /* 剛好到上限 */
        for (int i = 0; made && i < 40; i++) {
            uint32_t before = asked;
            klock_release();
            while (asked == before) __asm__ volatile ("pause");
            klock_acquire();
            moved += swap_make_room() == 0 && !(pd_lookup(vm->pd, SWAP_TEST) & PG_PRESENT) && vm_fault(vm, SWAP_TEST, 1) == 0;
        }
        ask_stop = 1;
    }
    paging_switch(0);
    irq_restore(irq);
    while (task_count() > tasks) {
        task_yield();
        task_sleep(1);
    }
    vm_destroy(vm);
    int ok = moved == 40 && refused == 0;
    vga_write(ok ? "[test] swap: another CPU asks for all that is left while a page goes out and back: never refused\n"
                 : "[test] swap: another CPU asks for all that is left while a page goes out and back: REFUSED\n");
    return ok;
}

static int swap_selftest(void) {
    int quiet = swap_stats.out + swap_stats.dropped == 0;
    if (pmm_total_frames() > 16 * 256) {
        vga_write(quiet ? "[test] swap: enough memory, nothing was moved\n" : "[test] swap: enough memory, but pages WERE moved\n");
        return quiet;
    }
    int floor = swap_floor_test(), late = swap_late_fault_test() & swap_cow_test() & promise_race_test();
    uint32_t free0 = swap_free_slots();
    int ok = run_checked("SWAP.ELF") && floor && late;
    vga_write(swap_free_slots() == free0 ? "[test] swap: every slot is free again\n" : "[test] swap: some slots are still TAKEN\n");
    return ok && swap_free_slots() == free0;
}

/* -----------------------------------------------------------------------------
 * Step 29：PCI。清單對不對由 scripts/pci-check.py 和 QEMU 的 info pci 比；這裡看 kernel 自己看得出來的
 * --------------------------------------------------------------------------- */
static int pci_selftest(void) {
    int ok = 1;
    const struct pci_dev *nic = pci_find(E1000_VENDOR, E1000_DEVICE);
    if (nic) {
        uint32_t bar = pci_read(nic->dev, nic->func, PCI_BAR0), cmd = pci_read(nic->dev, nic->func, PCI_COMMAND);
        uint32_t size = pci_bar_size(nic, PCI_BAR0), base = bar & ~0xFu;
        vga_write("pci: network card 00:");
        print_hex8(nic->dev);
        vga_putchar('.');
        print_dec(nic->func);
        vga_write(" is an e1000 (82540EM): BAR0 = memory ");
        print_hex32(base);
        vga_write(" - ");
        print_hex32(base + size - 1);
        vga_write(", ");
        print_dec(size / 1024);
        vga_write(" KB, IRQ ");
        print_dec(nic->irq);
        vga_putchar('\n');
        ok = pci_read(nic->dev, nic->func, PCI_BAR0) == bar && pci_read(nic->dev, nic->func, PCI_COMMAND) == cmd;
        vga_write(ok ? "[test] pci: BAR0 and the command register are as before the size probe\n"
                     : "[test] pci: the size probe CHANGED the configuration\n");
        ok &= size != 0 && base != 0;      /* BIOS 沒有給位址：上面那一行印得出來，不是量大小的錯 */
    } else {
        vga_write("pci: no e1000 network card\n");
    }
    uint32_t slot = 31, id;                /* 從最後面找一個空的：00:1f.0 在很多機器上是 ISA 橋接器 */
    while ((id = pci_read(slot, 0, PCI_ID)) != 0xFFFFFFFFu && slot > 0) {
        slot--;
    }
    vga_write("[test] pci: empty slot 00:");
    print_hex8((uint8_t)slot);
    vga_write(".0 reads ");
    print_hex32(id);
    vga_putchar('\n');
    return ok && id == 0xFFFFFFFFu && pci_find(0xFFFF, 0xFFFF) == 0;
}

/* -----------------------------------------------------------------------------
 * Step 30：e1000。送一個寫死的封包、收它的回覆；線上真的有沒有，由 scripts/pcap-check.py 看 QEMU 存下來的
 * --------------------------------------------------------------------------- */
#define NIC_ROUNDS 100u

/* 「10.0.2.2 是誰？請告訴 10.0.2.15」。每個 byte 的意思下一步才講；我們的 MAC（兩處）送之前換成網卡真正的 */
static uint8_t arp_ask[42] = {
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff,   0x52, 0x54, 0x00, 0x12, 0x34, 0x56,   0x08, 0x06,
    0x00, 0x01, 0x08, 0x00, 0x06, 0x04, 0x00, 0x01,
    0x52, 0x54, 0x00, 0x12, 0x34, 0x56,   10, 0, 2, 15,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,   10, 0, 2, 2,
};
static uint8_t  first_reply[16];
static uint32_t first_len;
static volatile uint32_t replies;

static void keep_reply(const uint8_t *frame, uint32_t len) {
    if (len < 42 || frame[12] != 0x08 || frame[13] != 0x06 || frame[21] != 2) {
        return;                            /* 不是 ARP 的回覆：別人的廣播 */
    }
    if (replies == 0) {
        first_len = len;
        for (uint32_t i = 0; i < sizeof first_reply; i++) first_reply[i] = frame[i];
    }
    replies++;
}

static void receiver(void) {
    while (replies < 1 + NIC_ROUNDS) {
        uint32_t flags = irq_save();
        while (!e1000_rx_ready()) {
            sleep_on(&e1000_rxq);
        }
        irq_restore(flags);
        e1000_poll(keep_reply);
    }
}

static void print_bytes(const uint8_t *p, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) {
        vga_putchar(' ');
        print_hex8(p[i]);
    }
    vga_putchar('\n');
}

/* pid 0 等到收到 n 個，最多 3 秒（打開接收後的第一秒，QEMU 還不交封包）*/
static int wait_replies(uint32_t n) {
    uint32_t t0 = pit_ticks();
    while (replies < n && pit_ticks() - t0 < 3 * PIT_HZ) {
        run_others(1);
    }
    return replies >= n;
}

/* 階段八補審：BIOS 沒有給 BAR0 位址的卡要放棄，而且不能留著 DMA 的權限。先把設定改成那樣，試完放回去 */
static int e1000_refuses(void) {
    const struct pci_dev *nic = pci_find(E1000_VENDOR, E1000_DEVICE);
    if (!nic) {
        return 1;
    }
    uint32_t bar = pci_read(nic->dev, nic->func, PCI_BAR0), cmd = pci_read(nic->dev, nic->func, PCI_COMMAND) & 0xFFFF;
    pci_write(nic->dev, nic->func, PCI_COMMAND, (cmd & ~(uint32_t)PCI_CMD_MEMORY) | PCI_CMD_MASTER);
    pci_write(nic->dev, nic->func, PCI_BAR0, 0);
    int r = e1000_init();
    int dma = (pci_read(nic->dev, nic->func, PCI_COMMAND) & PCI_CMD_MASTER) != 0;
    pci_write(nic->dev, nic->func, PCI_BAR0, bar);
    pci_write(nic->dev, nic->func, PCI_COMMAND, cmd);
    vga_write(dma ? "[test] e1000: a card without an address is refused, but may STILL use DMA\n"
                  : "[test] e1000: a card without an address is refused, and may not use DMA\n");
    return r == -1 && !dma;
}

static int e1000_selftest(uint32_t frames_before) {
    const struct pci_dev *nic = pci_find(E1000_VENDOR, E1000_DEVICE);
    if (!e1000_present()) {
        return nic == 0;                   /* 沒有網卡的機器也是正常的機器；有卻不能用就不是 */
    }
    for (int i = 0; i < 6; i++) {
        arp_ask[6 + i] = arp_ask[22 + i] = e1000_mac()[i];
    }
    uint32_t took = frames_before - pmm_free_count(), left = memory_left();
    struct task *t = task_spawn("receiver", receiver, 1);
    if (!t) {
        return 0;
    }
    uint32_t pid = t->pid;
    run_others(2);
    int blocked = t->state == TASK_BLOCKED;
    vga_write("[test] e1000: receiver pid ");
    print_dec(pid);
    vga_write(blocked ? " is blocked, waiting for a packet\n" : " is NOT blocked\n");

    struct e1000_stats s0, s1;
    e1000_get_stats(&s0);
    int ok = e1000_send(arp_ask, sizeof arp_ask) == 0;
    vga_write("[test] e1000: sent 42 bytes:");
    print_bytes(arp_ask, 16);
    if (!wait_replies(1)) {
        vga_write("[test] e1000: NOTHING came back in 3 s\n");
        task_kill(pid);
        int32_t code;
        task_wait(pid, &code);
        return 0;
    }
    vga_write("[test] e1000: received ");
    print_dec(first_len);
    vga_write(" bytes:");
    print_bytes(first_reply, 16);

    uint32_t done = 0;
    while (done < NIC_ROUNDS && e1000_send(arp_ask, sizeof arp_ask) == 0 && wait_replies(2 + done)) {
        done++;
    }
    e1000_get_stats(&s1);
    uint32_t irqs = s1.irqs - s0.irqs;
    if (done < NIC_ROUNDS) {
        task_kill(pid);
    }
    int32_t code;
    task_wait(pid, &code);
    task_yield();                          /* 讓 schedule 把 receiver 回收掉：留著的話，它的堆疊會變成 heap 中間的一個洞 */
    int same = memory_left() == left;
    vga_write("[test] e1000: ");
    print_dec(NIC_ROUNDS);
    vga_write(" more round trips, ");
    print_dec(done);
    vga_write(" replies, ");
    print_dec(s1.rx_missed);
    vga_write(" missed; IRQ ");
    print_dec(nic->irq);
    vga_write(irqs >= 1 + NIC_ROUNDS ? " woke the receiver every time\n" : " did NOT come for every packet\n");
    vga_write("[test] e1000: it took ");
    print_dec(took);
    vga_write(" frames: 21 for rings and buffers, 1 page table\n");
    return ok && blocked && done == NIC_ROUNDS && irqs >= 1 + NIC_ROUNDS && s1.rx_missed == 0 && took == 22 && same;
}

/* -----------------------------------------------------------------------------
 * Step 31：睡著但有期限、Ethernet、ARP
 * --------------------------------------------------------------------------- */
static struct wait_queue nap_q;
static volatile int nap[2];

static void napper(void) {
    uint32_t flags = irq_save();
    nap[0] = sleep_on_until(&nap_q, pit_ticks() + 5 * PIT_HZ);    /* pid 0 會來叫 */
    nap[1] = sleep_on_until(&nap_q, pit_ticks() + PIT_HZ / 5);    /* 沒有人會來 */
    irq_restore(flags);
}

static int deadline_selftest(void) {
    struct task *t = task_spawn("napper", napper, 1);
    if (!t) {
        return 0;
    }
    uint32_t pid = t->pid, t0 = pit_ticks();
    int32_t code;
    run_others(PIT_HZ / 10);
    uint32_t flags = irq_save();
    wake_all(&nap_q);
    irq_restore(flags);
    task_wait(pid, &code);
    task_yield();                          /* 回收它（見 e1000_selftest）*/
    uint32_t took = pit_ticks() - t0;
    vga_write("[test] net: sleep_on_until: woken after 100 ms -> ");
    print_code(nap[0]);
    vga_write("; nobody came for 200 ms -> ");
    print_code(nap[1]);
    vga_putchar('\n');
    return nap[0] == 0 && nap[1] == -ETIMEDOUT && took >= PIT_HZ * 3 / 10 && took < PIT_HZ;
}

/* input_selftest（Step 53）：事件的佇列與滑鼠的三個 byte。不換成圖形，只讓按鍵與滑鼠走事件那條路。
 *  佇列滿了、少收一個 byte，用真的鍵盤與滑鼠很難剛好碰到，所以直接餵 */
static int drain_pairs(uint32_t *events, uint32_t *moved) {
    static uint8_t held[256];
    struct event e;
    int ok = 1;
    for (*events = 0; input_take(&e); ++*events) {
        if (e.type == EV_MOVE) {
            *moved += (uint32_t)e.x;
        } else if (e.x == EV_AGAIN) {
            ok &= held[e.code];
        } else {
            ok &= held[e.code] == (e.x == EV_UP);          /* 按下之前是放開的，放開之前是按著的 */
            held[e.code] = e.x == EV_DOWN;
        }
    }
    for (int i = 0; i < 256; i++) ok &= !held[i];          /* 全部放開了 */
    return ok;
}

static void feed3(uint8_t a, uint8_t b, uint8_t c) {
    mouse_byte(a);
    mouse_byte(b);
    mouse_byte(c);
}

/* 請 8042 假裝收到一個 byte，再用「另一條線」的 handler 去收：先到的中斷，讀到的可能是別人的 */
static void other_line(int from_mouse, uint8_t b, uint8_t irq) {
    struct regs r = { .int_no = 32u + irq };
    ps2_pretend(from_mouse, b);
    irq_get_handler(irq)(&r);
}

static int key_is(uint32_t code, int what) {
    struct event e;
    return input_take(&e) && e.type == EV_KEY && e.code == code && e.x == what;
}

/* 換模式的那一下，鍵盤上可能正按著什麼、0xE0 可能剛說到一半 */
static int switch_selftest(void) {
    struct event e;
    keyboard_byte(0x2A);                                   /* 文字模式按下 Shift，到了圖形模式還按著：鍵盤一直重送 */
    keyboard_set_graphic(1);
    keyboard_byte(0x2A);
    keyboard_byte(0xAA);
    int held = !input_take(&e);                            /* 不是在這裡按下的，重送與放開都不說 */
    keyboard_byte(0x2A);
    held &= key_is(0x2A, EV_DOWN);
    keyboard_byte(0xAA);
    held &= key_is(0x2A, EV_UP);
    keyboard_byte(0xE0);                                   /* 方向鍵的前一半在圖形模式、後一半在文字模式 */
    keyboard_set_graphic(0);
    keyboard_byte(0xC8);
    keyboard_set_graphic(1);
    keyboard_byte(0x10);
    held &= key_is(0x10, EV_DOWN);                         /* 下一個普通的鍵還是它自己 */
    keyboard_byte(0x90);
    held &= key_is(0x10, EV_UP);
    vga_write(held ? "[test] input: keys held while switching are not pressed again\n" : "[test] input: switching modes made up a KEY\n");
    return held;
}

/* 一個鍵好幾個 byte（Step 57）：一次只拿一個的人，中間問「還有嗎」要說有，不然方向鍵看起來像 Esc */
static int keys_selftest(void) {
    static const char up[] = "\033[A";
    int ok = 1;
    keyboard_byte(0xE0);
    keyboard_byte(0x48);
    for (int i = 0; i < 3; i++) ok &= keyboard_ready() && keyboard_getchar() == up[i];
    ok &= !keyboard_ready();
    keyboard_byte(0xE0);                                   /* 放開：沒有字 */
    keyboard_byte(0xC8);
    ok &= !keyboard_ready() && keyboard_getchar() < 0;
    vga_write(ok ? "[test] keyboard: an arrow is three bytes, and the last two are not forgotten\n" : "[test] keyboard: part of an arrow key is LOST\n");
    return ok;
}

/* 打開滑鼠的時候剛好有人按鍵盤：那個 byte 不能被當成 8042 的回答 */
static int start_selftest(void) {
    if (!irq_get_handler(12)) {
        return 1;
    }
    ps2_pretend(0, 0x1E);
    int ok = mouse_start() == 0 && key_is(0x1E, EV_DOWN);
    ps2_pretend(0, 0x9E);
    __asm__ volatile ("sti");                              /* 設定檔被寫壞的話，IRQ1 從此不來 */
    for (uint32_t i = 0; i < 100000 && !input_ready(); i++) inb(0x80);
    irq_save();
    ok &= key_is(0x1E, EV_UP);
    vga_write(ok ? "[test] mouse: a key pressed while it was being switched on is still a key\n" : "[test] mouse: switching it on broke the KEYBOARD\n");
    return ok;
}

static int input_selftest(void) {
    uint32_t n, moved = 0, lost = input_dropped();
    struct event e;
    uint32_t irq = irq_save();
    int held = keys_selftest() & switch_selftest();
    for (uint32_t i = 0; i < 1000; i++) input_move(3, -2);
    int merged = input_take(&e) && e.type == EV_MOVE && e.x == 3000 && e.y == -2000 && !input_take(&e);
    /* 一千次按下與放開，最多同時按著 8 個，中間夾著移動，都沒有人讀 */
    for (uint32_t i = 0; i < 1000; i++) {
        input_key(i * 7 % 101, 1);
        input_move(1, 0);
        if (i >= 8) input_key((i - 8) * 7 % 101, 0);
        if (i % 5 == 0) input_key(i * 7 % 101, 1);         /* 重送 */
    }
    for (uint32_t i = 992; i < 1000; i++) input_key(i * 7 % 101, 0);
    int pairs = drain_pairs(&n, &moved);
    lost = input_dropped() - lost;
    vga_write(merged ? "[test] input: 1000 moves nobody read became one; " : "[test] input: moves were NOT merged; ");
    vga_write(pairs && lost && n == 256 ? "a full queue dropped some, and every key that went down came up\n" : "a full queue left a key DOWN\n");

    feed3(0x08, 5, 3);                                     /* 往右 5、往上 3 */
    int plain = input_take(&e) && e.x == 5 && e.y == -3;
    feed3(0x39, 0xFE, 0xFF);                               /* 左鍵按下，往左 2、往下 1 */
    plain &= input_take(&e) && e.type == EV_MOVE && e.x == -2 && e.y == 1;
    plain &= input_take(&e) && e.type == EV_BUTTON && e.code == 0 && e.x == EV_DOWN;
    feed3(0x18, 0x38, 0);                                  /* 往左 200：一個有號的 byte 放不下，正負號在第一個裡面 */
    plain &= input_take(&e) && e.type == EV_MOVE && e.x == -200;
    plain &= input_take(&e) && e.type == EV_BUTTON && e.x == EV_UP;
    feed3(0x09, 0, 0);
    plain &= input_take(&e) && e.type == EV_BUTTON && e.x == EV_DOWN;
    feed3(0x48, 200, 0);                                   /* 動太多了：整個不算，按鈕等下一次再說 */
    plain &= !input_take(&e);
    feed3(0x08, 0, 0);
    plain &= input_take(&e) && e.type == EV_BUTTON && e.x == EV_UP && !input_take(&e);
    mouse_byte(5);                                         /* 掉了第一個：剩下的兩個不像開頭，丟掉 */
    mouse_byte(3);
    feed3(0x08, 7, 0);
    int lined = input_take(&e) && e.x == 7 && e.y == 0 && !input_take(&e);
    mouse_byte(0xFF);                                      /* 一直往左 1，掉了一個開頭：−1 的 bit 3 也是 1，不能被當成開頭（三個鍵都按下了）*/
    mouse_byte(0);
    feed3(0x18, 0xFF, 0);
    feed3(0x18, 0xFF, 0);
    lined &= input_take(&e) && e.type == EV_MOVE && e.x == -2 && !input_take(&e);
    mouse_byte(0x08);                                      /* 掉了最後一個：等一下之後，從頭開始 */
    mouse_byte(9);
    pic_set_mask(1);                                           /* 等的時候真的有人動鍵盤滑鼠的話，會混進來 */
    pic_set_mask(12);
    irq_restore(irq);
    run_others(6);
    irq = irq_save();
    pic_clear_mask(1);
    if (irq_get_handler(12)) pic_clear_mask(12);
    feed3(0x08, 11, 0);
    lined &= input_take(&e) && e.x == 11 && e.y == 0 && !input_take(&e);
    int shared = 1;
    if (irq_get_handler(12)) {                             /* 沒有滑鼠的機器就不試 */
        other_line(1, 0x08, 1);
        other_line(1, 2, 1);
        other_line(1, 0, 1);
        shared &= input_take(&e) && e.type == EV_MOVE && e.x == 2;
        other_line(0, 0x1E, 12);
        other_line(0, 0x9E, 12);
        shared &= input_take(&e) && e.type == EV_KEY && e.code == 0x1E && e.x == EV_DOWN;
        shared &= input_take(&e) && e.type == EV_KEY && e.code == 0x1E && e.x == EV_UP;
        other_line(0, 0xE0, 12);                        /* 方向鍵「上」：號碼不能和數字鍵盤的 8 一樣 */
        other_line(0, 0x48, 12);
        shared &= input_take(&e) && e.type == EV_KEY && e.code == 0xC8 && !input_take(&e);
    }
    int started = start_selftest();
    keyboard_set_graphic(0);
    feed3(0x08, 5, 3);
    plain &= !input_take(&e);                              /* 文字模式沒有人要 */
    irq_restore(irq);
    vga_write(plain ? "[test] mouse: three bytes make a move, buttons come after it; " : "[test] mouse: three bytes came out WRONG; ");
    vga_write(lined ? "a lost byte spoils one move, not the rest\n" : "a lost byte spoils EVERYTHING after it\n");
    vga_write(shared ? "[test] mouse: either interrupt line takes the other one's bytes\n" : "[test] mouse: a byte on the other interrupt line was LOST\n");
    return held && merged && pairs && lost && plain && lined && shared && started;
}

#define LOST_IP IP4(10, 0, 2, 99)      /* 這個網段沒有這台機器 */
static volatile int lost_code[2];
static volatile uint32_t lost_runs;

static void ask_lost(void) {
    uint8_t mac[6];
    static volatile int turn;
    int me = turn++;
    lost_code[me] = arp_resolve(LOST_IP, mac);
    lost_runs += task_current()->runs;
}

static uint32_t packets_sent(void) {
    struct e1000_stats s;
    e1000_get_stats(&s);
    return s.sent;
}

static int show_resolve(uint32_t ip, const char *want) {
    uint8_t mac[6];
    int r = arp_resolve(ip, mac);
    vga_write("[test] arp: ");
    net_print_ip(ip);
    if (r != 0) {
        vga_write(" -> ");
        print_code(r);
        vga_putchar('\n');
        return 0;
    }
    vga_write(" is at ");
    net_print_mac(mac);
    vga_putchar('\n');
    int ok = 1;
    for (int i = 0; i < 6; i++) ok &= mac[i] == (uint8_t)want[i];
    return ok;
}

static int lost_ok(void) {
    uint8_t mac[6];                        /* 階段八補審：表先塞滿問了沒有人答的，閘道又最久沒用。要趕走的是它們，不是閘道 */
    for (uint32_t i = 0; i < 6; i++) arp_lookup(IP4(10, 0, 2, 100) + i, mac);
    run_others(PIT_HZ + 2);
    uint32_t pid[2], sent = packets_sent(), t0 = pit_ticks();
    int blocked = 1;
    struct task *t[2];
    for (int i = 0; i < 2; i++) {
        t[i] = task_spawn("asker", ask_lost, 1);
        if (!t[i]) {
            return 0;
        }
        pid[i] = t[i]->pid;
    }
    run_others(PIT_HZ / 2);
    for (int i = 0; i < 2; i++) blocked &= t[i]->state == TASK_BLOCKED;
    vga_write("[test] arp: pid ");
    print_dec(pid[0]);
    vga_write(" and pid ");
    print_dec(pid[1]);
    vga_write(" both ask for 10.0.2.99 and are ");
    vga_write(blocked ? "blocked\n" : "NOT blocked\n");
    int32_t code;
    task_wait(pid[0], &code);
    task_wait(pid[1], &code);
    task_yield();
    uint32_t took = pit_ticks() - t0, asked = packets_sent() - sent;
    vga_write("[test] arp: 10.0.2.99 -> ");
    print_code(lost_code[0]);
    vga_write(" and ");
    print_code(lost_code[1]);
    vga_write(" after ");
    print_dec(took / PIT_HZ);
    vga_write(" s, ");
    print_dec(asked);
    vga_write(" packets sent\n");
    return blocked && lost_code[0] == -EHOSTUNREACH && lost_code[1] == -EHOSTUNREACH && took >= 3 * PIT_HZ &&
           took < 4 * PIT_HZ && asked == 3 && lost_runs <= 10;    /* 各醒來三次，不是一直回來看 */
}

/* 直接塞給 net_input：user 網路裡沒有人會主動問我們，也沒有人會寄壞的來 */
static int strange_packets_ok(void) {
    uint8_t good[60] = { 0 }, bad[60], mac[6] = { 0 }, gw[6] = { 0 };
    const uint8_t him[6] = { 0x02, 0, 0, 0, 0, 0x77 };
    for (int i = 0; i < 42; i++) good[i] = arp_ask[i];     /* Step 30 那 42 bytes，改成 10.0.2.77 問我們 */
    for (int i = 0; i < 6; i++) good[6 + i] = good[22 + i] = him[i];
    good[31] = 77;
    good[41] = 15;
    uint32_t sent = packets_sent();
    net_input(good, sizeof good);
    int answered = packets_sent() == sent + 1;
    int known = arp_resolve(IP4(10, 0, 2, 77), mac) == 0 && packets_sent() == sent + 1;
    vga_write("[test] arp: 10.0.2.77 asked for us: we ");
    vga_write(answered ? "answered, and " : "did NOT answer, and ");
    vga_write(known ? "now know " : "do NOT know ");
    net_print_mac(mac);
    vga_putchar('\n');

    struct net_stats a, b;
    net_get_stats(&a);
    static const struct { uint8_t len, at, value; } wrong[] = {
        { 13, 0, 0xFF },                                   /* 連標頭都不完整 */
        { 60, 0, 0x02 },                                   /* 不是給我們的，也不是廣播 */
        { 60, 13, 0x55 },                                  /* 類型 0x0855 */
        { 41, 0, 0xFF }, { 60, 18, 7 }, { 60, 21, 7 }, { 60, 31, 15 },   /* ARP：少一個 byte、MAC 長 7、op 7、他說自己是我們 */
        { 60, 22, 0xFF },                                  /* ARP：他的 MAC 是多播位址 */
    };
    for (uint32_t i = 0; i < sizeof wrong / sizeof wrong[0]; i++) {
        for (int j = 0; j < 60; j++) bad[j] = good[j];
        bad[wrong[i].at] = wrong[i].value;
        net_input(bad, wrong[i].len);
    }
    for (int j = 0; j < 60; j++) bad[j] = good[j];         /* 沒問過就來的回答：10.0.2.2 搬家了（格式都對，所以不算在丟掉的裡面）*/
    bad[21] = 2;
    bad[31] = 2;
    net_input(bad, sizeof bad);
    int kept = arp_resolve(NET_GATEWAY, gw) == 0 && gw[0] == 0x52;
    vga_write(kept ? "[test] arp: an answer nobody asked for did not move 10.0.2.2\n"
                   : "[test] arp: an answer nobody asked for MOVED 10.0.2.2\n");
    bad[21] = 1;                                           /* 同一句話改成問我們：回答他，但是 10.0.2.2 還是原來那一個 */
    net_input(bad, sizeof bad);
    int still = arp_resolve(NET_GATEWAY, gw) == 0 && gw[0] == 0x52;
    vga_write(still ? "[test] arp: a question from someone who says he is 10.0.2.2 did not move it either\n"
                    : "[test] arp: a question from someone who says he is 10.0.2.2 MOVED it\n");
    net_get_stats(&b);
    uint32_t s = b.too_short - a.too_short, n = b.not_ours - a.not_ours, u = b.unknown_type - a.unknown_type, p = b.bad_arp - a.bad_arp;
    int works = packets_sent() == sent + 2;                /* 壞的一個都沒有回答 */
    vga_write("[test] net: dropped ");
    print_dec(s);
    vga_write(" too short, ");
    print_dec(n);
    vga_write(" not for us, ");
    print_dec(u);
    vga_write(" of unknown type, ");
    print_dec(p);
    vga_write(works ? " bad ARP, answered none of them\n" : " bad ARP, but ANSWERED some\n");
    return answered && known && mac[0] == 0x02 && kept && still && s == 1 && n == 1 && u == 1 && p == 5 && works;
}

static int arp_selftest(void) {
    if (!e1000_present()) {
        return 1;
    }
    int ok = show_resolve(NET_GATEWAY, "\x52\x55\x0a\x00\x02\x02");
    ok &= show_resolve(NET_DNS, "\x52\x55\x0a\x00\x02\x03");
    uint8_t mac[6];
    uint32_t sent = packets_sent(), known, asking;
    int again = arp_resolve(NET_GATEWAY, mac) == 0 && mac[5] == 2 && packets_sent() == sent;
    vga_write(again ? "[test] arp: asked again for 10.0.2.2: the same answer, no packet sent\n"
                    : "[test] arp: asked again for 10.0.2.2: NOT from the table\n");
    ok &= again & lost_ok();
    arp_count(&known, &asking);
    vga_write("[test] arp: ");
    print_dec(known);
    vga_write(asking ? " addresses in the table, some are STILL being asked\n" : " addresses in the table, none still being asked\n");
    ok &= known == 2 && asking == 0;
    return strange_packets_ok() && ok;
}

/* -----------------------------------------------------------------------------
 * Step 33：UDP。正常的收送由 SOCK.ELF（自己送給自己）與 tests/dns.*（和主機上的假 DNS）測，這裡塞壞的
 * --------------------------------------------------------------------------- */
static uint32_t udp_test_sum(const uint8_t *udp, uint32_t len, uint32_t from, uint32_t proto) {   /* 另外寫一次：不用 udp.c 的來驗 udp.c */
    uint32_t sum = 0x0A00 + 0x0200 + from + 0x0A00 + 0x020F + proto + len;    /* 10.0.2.from、10.0.2.15、協定、長度 */
    for (uint32_t i = 0; i < len; i += 2) sum += (uint32_t)udp[i] << 8 | (i + 1 < len ? udp[i + 1] : 0);
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return ~sum & 0xFFFF;
}

static int udp_selftest(void) {
    /* 算出來剛好是 0 的檢查和要送 0xFFFF：先送內容 0 看檢查和是多少，把那個數字當內容，總和就剛好是全 1 */
    uint8_t f[60] = { 0 };
    struct udp_hdr *h = (struct udp_hdr *)(f + IP_SPACE);
    uint16_t *body = (uint16_t *)(h + 1), sum[2];
    for (int i = 0; i < 2; i++) {
        *body = i ? sum[0] : 0;
        udp_send(NET_IP, 1, 2, f, 2);      /* 送給自己、沒有人在聽的 port：只為了看它填了什麼 */
        sum[i] = h->sum;
    }
    vga_write(sum[1] == 0xFFFF && sum[0] ? "[test] udp: a checksum of 0 is sent as ffff\n" : "[test] udp: a checksum of 0 is WRONG\n");

    struct socket *s;
    uint32_t left = memory_left();
    if (sock_create(SOCK_UDP, 0, &s) != 0) {   /* 開機後第一個：port 49152 */
        return 0;
    }
    sock_connect(s, NET_GATEWAY, 53);
    struct net_stats a, b;
    net_get_stats(&a);
    int took = 0;
    for (int i = 0; i < 7; i++) {      /* 10.0.2.2 的 port 53 寄來 5 bytes */
        h->src_port = htons(i == 5 ? 54 : 53);         /* 5：不是我連的那個 port */
        h->dst_port = htons(i == 6 ? 49153 : 49152);   /* 6：沒有人在用的 port */
        h->len = htons(i == 2 ? 14 : i == 3 ? 7 : 13); /* 2：說有 14，只到得了 13；3：比標頭還短 */
        for (int j = 0; j < 5; j++) f[IP_SPACE + UDP_HLEN + j] = (uint8_t)('a' + j);
        h->sum = 0;
        if (i == 0 || i > 3) h->sum = htons((uint16_t)udp_test_sum((uint8_t *)h, 13, 2, IP_UDP));   /* 1：寄的人沒有算，也要收。2、3 也不算：只有長度的檢查擋得下它們 */
        if (i == 4) f[IP_SPACE + UDP_HLEN] ^= 1;       /* 4：路上壞了一個位元 */
        uint32_t used = memory_left();
        udp_input(NET_GATEWAY, (uint8_t *)h, 13);
        took |= (memory_left() != used) << i;
    }
    net_get_stats(&b);
    sock_close(s);
    vga_write("[test] udp: 2 good packets ");
    vga_write(took == 3 ? "delivered; dropped " : "NOT delivered; dropped ");
    print_dec(b.bad_udp - a.bad_udp);
    vga_write(" broken, ");
    print_dec(b.nobody - a.nobody);
    vga_write(" for nobody\n");
    return sum[0] && sum[1] == 0xFFFF && took == 3 && b.bad_udp - a.bad_udp == 3 && b.nobody - a.nobody == 2 && memory_left() == left;
}

/* Step 44：TCP。10.0.2.77 寄給我們沒有人在用的 port 9。一條連線從頭到尾怎麼走，由 tests/net/test_tcp.c（主機上）
 * 與 TCP.ELF 測；這裡只看「沒有人」與壞掉的封包，回的 RST 在線上對不對由 scripts/pcap-check.py 看 */
static int tcp_selftest(void) {
    static const uint8_t flags[] = { TCP_SYN, TCP_ACK, TCP_FIN | TCP_ACK, TCP_RST | TCP_ACK };
    struct { struct tcp_hdr h; uint8_t body[4]; } m;
    uint32_t left = memory_left(), sent[11];
    struct net_stats a, b;
    if (!e1000_present()) {
        return 1;
    }
    net_get_stats(&a);
    for (int i = 0; i < 10; i++) {
        uint32_t len = i == 2 ? 23 : 20;       /* 2：FIN 前面還有 3 bytes；回的 RST 用他確認過的序號，和長度無關 */
        m.h = (struct tcp_hdr){ .src_port = htons(7777), .dst_port = htons(9), .seq = htonl(1000), .ack = htonl(i ? 5000 : 0),
                                .off = 5 << 4, .flags = flags[i < 4 ? i : 1] };
        m.body[0] = m.body[1] = m.body[2] = m.body[3] = 'x';
        if (i == 4) m.h.off = 4 << 4;          /* 標頭說自己只有 16 bytes */
        if (i == 5) m.h.off = 6 << 4;          /* 說有 24，只到得了 20 */
        if (i == 6) m.h.off = 0;
        if (i == 7) len = 19;                  /* 連標頭都不完整 */
        m.h.sum = htons((uint16_t)udp_test_sum((uint8_t *)&m, len, 77, IP_TCP));
        if (i == 8) m.h.seq ^= 1;              /* 路上壞了一個位元 */
        if (i == 9) m.h.sum = 0;               /* UDP 的 0 是「沒有算」，TCP 沒有這回事 */
        sent[i] = packets_sent();
        tcp_input(IP4(10, 0, 2, 77), (uint8_t *)&m, len);
    }
    sent[10] = packets_sent();
    net_get_stats(&b);
    int ok = sent[3] - sent[0] == 3 && sent[4] == sent[3];
    vga_write("[test] tcp: 10.0.2.77 talks to a port nobody has: ");
    vga_write(ok ? "SYN, ACK and FIN each get a RST, a RST gets nothing\n" : "WRONG answers\n");
    vga_write("[test] tcp: dropped ");
    print_dec(b.bad_tcp - a.bad_tcp);
    vga_write(sent[10] == sent[4] ? " broken segments, answered none of them\n" : " broken segments, and ANSWERED some\n");
    return ok && b.bad_tcp - a.bad_tcp == 6 && sent[10] == sent[4] && memory_left() == left;
}

/* -----------------------------------------------------------------------------
 * Step 32：IP 與 ICMP。自己組封包塞給 net_input：user 網路裡沒有人會主動 ping 我們，也沒有人會寄壞的來。
 * 一般的收送（socket、read、write）由 ring 3 的 SOCK.ELF 測
 * --------------------------------------------------------------------------- */
#define ECHO_BODY 5u                   /* 奇數，而且整個封包比 60 bytes 短：檢查和與「補的 0」都會測到 */

/* 10.0.2.77 問我們的一個 echo，放在 f，補 0 到 60 bytes */
static struct ip_hdr *echo_from_77(uint8_t *f) {
    for (int i = 0; i < 60; i++) f[i] = 0;
    struct eth_hdr *e = (struct eth_hdr *)f;
    for (int i = 0; i < 6; i++) e->dst[i] = e1000_mac()[i];
    e->src[0] = 2;
    e->src[5] = 0x77;
    e->type = htons(ETH_IP);
    struct ip_hdr *h = (struct ip_hdr *)(f + ETH_HLEN);
    h->ver_len = 0x45;
    h->len = htons(IP_HLEN + ICMP_HLEN + ECHO_BODY);
    h->ttl = 64;
    h->proto = IP_ICMP;
    h->src = htonl(IP4(10, 0, 2, 77));
    h->dst = htonl(NET_IP);
    struct icmp_hdr *c = (struct icmp_hdr *)(f + IP_SPACE);
    c->type = ICMP_REQUEST;
    c->id = htons(0x7777);
    c->seq = htons(3);
    for (uint32_t i = 0; i < ECHO_BODY; i++) f[IP_SPACE + ICMP_HLEN + i] = (uint8_t)('a' + i);
    return h;
}

static void sign(uint8_t *f) {         /* 內容改完了才算檢查和 */
    struct ip_hdr *h = (struct ip_hdr *)(f + ETH_HLEN);
    struct icmp_hdr *c = (struct icmp_hdr *)(f + IP_SPACE);
    c->sum = 0;
    c->sum = sum_end(sum_add(0, c, ICMP_HLEN + ECHO_BODY));
    h->sum = 0;
    h->sum = sum_end(sum_add(0, h, IP_HLEN));
}

static int ip_selftest(void) {
    /* RFC 1071 之後大家都拿來對的例子：4500 0073 0000 4000 4011 (檢查和) c0a8 0001 c0a8 00c7 → b861 */
    static const uint8_t known[20] = { 0x45, 0, 0, 0x73, 0, 0, 0x40, 0, 0x40, 0x11, 0, 0, 0xC0, 0xA8, 0, 1, 0xC0, 0xA8, 0, 0xC7 };
    uint16_t sum = ntohs(sum_end(sum_add(0, known, 20)));
    vga_write("[test] ip: checksum of a known header = 0x");
    print_hex8((uint8_t)(sum >> 8));
    print_hex8((uint8_t)sum);
    vga_putchar('\n');
    if (!e1000_present()) {
        return sum == 0xB861;
    }

    uint8_t f[60];
    uint32_t left = memory_left(), sent = packets_sent();
    echo_from_77(f);
    sign(f);
    net_input(f, sizeof f);
    int answered = packets_sent() == sent + 1;
    vga_write(answered ? "[test] icmp: 10.0.2.77 pinged us: we answered\n" : "[test] icmp: 10.0.2.77 pinged us: we did NOT answer\n");

    struct net_stats a, b;
    net_get_stats(&a);
    for (int i = 0; i < 13; i++) {
        struct ip_hdr *h = echo_from_77(f);
        struct icmp_hdr *c = (struct icmp_hdr *)(f + IP_SPACE);
        switch (i) {                   /* 先改內容、再算檢查和：檢查和是對的，錯的只有那一處 */
        case 0: h->ver_len = 0x65; break;                       /* 版本 6 */
        case 1: h->ver_len = 0x44; break;                       /* 標頭只有 16 bytes */
        case 2: h->len = htons(47); break;                      /* 說自己有 47 bytes，其實只到得了 46 */
        case 3: h->len = htons(19); break;                      /* 比標頭還短 */
        case 5: h->dst = htonl(NET_GATEWAY); break;             /* 給別人的 */
        case 6: h->src = htonl(NET_IP); break;                  /* 從線上來，卻說是我們自己寄的 */
        case 7: h->frag = htons(0x2000); break;                 /* 後面還有 */
        case 8: h->frag = htons(3); break;                      /* 不是第一片 */
        case 9: h->proto = 89; break;                           /* OSPF：我們不會 */
        case 10: h->src = htonl(IP4(10, 0, 2, 88)); break;      /* 不知道他的 MAC：這一個不回，但是要問（下面）*/
        case 12: c->type = ICMP_REPLY; break;                   /* 沒有人問過的回答 */
        }
        sign(f);
        if (i == 4) h->ttl ^= 1;                                /* 檢查和算完才被改了一個位元 */
        if (i == 11) f[IP_SPACE + ICMP_HLEN] ^= 1;
        net_input(f, sizeof f);
    }
    net_get_stats(&b);
    uint32_t n[] = { b.bad_ip - a.bad_ip, b.not_our_ip - a.not_our_ip, b.fragment - a.fragment, b.unknown_proto - a.unknown_proto,
                     b.no_mac - a.no_mac, b.bad_icmp - a.bad_icmp, b.nobody - a.nobody };
    static const char *const what[] = { " bad headers, ", " not for us, ", " fragments, ", " of unknown protocol, ", " we cannot answer, ",
                                        " bad ICMP, ", " answers nobody asked for\n" };
    static const uint8_t want[] = { 5, 2, 2, 1, 1, 1, 1 };
    int ok = sum == 0xB861 && answered && packets_sent() == sent + 2;   /* 一個回答、一個「10.0.2.88 是誰」*/
    vga_write("[test] ip: dropped ");
    for (int i = 0; i < 7; i++) {
        print_dec(n[i]);
        vga_write(what[i]);
        ok &= n[i] == want[i];
    }

    /* 階段八補審：10.0.2.88 的第一個 ping 沒有回，是因為不知道他的 MAC。他回答了我們的詢問之後，第二個就要回 */
    uint8_t arp[60] = { 0 };
    for (int i = 0; i < 42; i++) arp[i] = arp_ask[i];
    for (int i = 0; i < 6; i++) {
        arp[i] = arp[32 + i] = e1000_mac()[i];
        arp[6 + i] = arp[22 + i] = i == 0 ? 2 : i == 5 ? 0x88 : 0;
    }
    arp[21] = 2;
    arp[31] = 88;
    arp[41] = 15;
    net_input(arp, sizeof arp);
    echo_from_77(f)->src = htonl(IP4(10, 0, 2, 88));
    sign(f);
    net_input(f, sizeof f);
    int second = packets_sent() == sent + 3;
    vga_write(second ? "[test] icmp: 10.0.2.88 was a stranger: we asked for its MAC and answered its second ping\n"
                     : "[test] icmp: 10.0.2.88 was a stranger: its second ping is NOT answered either\n");
    ok &= second;

    /* 他換了網卡：答案太舊之後，回他的時候順便重新問（假裝 60 秒過了）*/
    arp_ttl = 0;
    net_input(f, sizeof f);
    arp[11] = arp[27] = 0x89;
    net_input(arp, sizeof arp);
    arp_ttl = ARP_TTL;
    uint8_t mac[6];
    int moved = packets_sent() == sent + 5 && arp_lookup(IP4(10, 0, 2, 88), mac) && mac[5] == 0x89;
    vga_write(moved ? "[test] arp: 10.0.2.88 has a new card: we asked again once the answer was old\n"
                    : "[test] arp: 10.0.2.88 has a new card: we did NOT notice\n");
    ok &= moved;

    /* 開機後的第一個 socket，識別碼是 1。回答的識別碼對、寄的人不對：不收 */
    struct socket *s;
    if (sock_create(SOCK_PING, 0, &s) != 0) {
        return 0;
    }
    sock_connect(s, NET_GATEWAY, 0);
    int took[2];
    for (int i = 0; i < 2; i++) {
        struct ip_hdr *h = echo_from_77(f);
        struct icmp_hdr *c = (struct icmp_hdr *)(f + IP_SPACE);
        c->type = ICMP_REPLY;
        c->id = htons(1);
        if (i) h->src = htonl(NET_GATEWAY);
        sign(f);
        uint32_t used = memory_left();
        net_input(f, sizeof f);
        took[i] = memory_left() != used;   /* 收下的那一份從 heap 拿 */
    }
    sock_close(s);
    vga_write("[test] icmp: an answer with the right id: from 10.0.2.77 ");
    vga_write(took[0] ? "DELIVERED" : "dropped");
    vga_write(took[1] ? ", from 10.0.2.2 delivered\n" : ", from 10.0.2.2 NOT delivered\n");
    return ok && !took[0] && took[1] && memory_left() == left;
}

void kernel_main(void) {
    klock_acquire();                    /* Step 41：在 ring 0 就拿著大鎖 */
    vga_init();

    vga_set_color(VGA_LIGHT_CYAN, VGA_BLACK);
    vga_write("vibeOS -- multitasking (Step 13)\n");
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
    mouse_init();                       /* Step 53：同一顆 8042 的第二個埠 */
    vga_write("kbd: PS/2 keyboard on IRQ1 (scancode set 1), ring buffer ");
    print_dec(KBD_BUF_SIZE);
    vga_write(" bytes.\n");

    __asm__ volatile ("sti");
    vga_write("sti: interrupts enabled.\n");
    print_result("spurious irq", spurious_selftest());
    vga_putchar('\n');

    pmm_init();                         /* 印出 E820 地圖、bitmap 的位置與空頁框數 */
    print_result("pmm", pmm_selftest());

    paging_init();                      /* 建頁表、一對一映射前 4 MB、開 CR0.PG */

    print_result("paging", paging_selftest());
    paging_windows_init();              /* Step 50 */

    heap_init();                        /* heap 在 0xE0000000，先映射一頁 */
    print_result("heap", heap_selftest());

    task_init();                        /* kernel_main 自己變成 pid 0 */
    vga_write("tasks: pid 0 = kernel (boot stack), round-robin, time slice ");
    print_dec(TASK_SLICE);
    vga_write(" ticks\n");
    print_result("tasks", tasks_selftest());
    pmm_share_init();                   /* Step 26：每個頁框「多出來的使用者數」，放在 heap */

    gdt_init();                         /* Step 14：新的 GDT（加上 ring 3 的段與 TSS）、ltr */
    vga_write("gdt: kernel code 0x08, data 0x10; user code 0x1b, data 0x23; TSS 0x28 loaded\n");
    print_result("user mode", usermode_selftest());

    ata_init();                         /* Step 22：IDENTIFY 主通道的 master，印出型號與大小 */
    print_result("ata", ata_selftest());
    disk_init();                        /* 檔案系統在 FS_LBA 起的 FS_SECTORS 個磁區 */
    print_result("fat", fat_mount() == 0 && fat_selftest());
    print_result("fat write", fatw_selftest());   /* Step 23：建檔、寫、兩份 FAT、刪檔 */

    syscall_init();                     /* Step 15：IDT 的 0x80 號門，DPL 3 */
    vga_write("syscall: int 0x80 gate (DPL 3): exit write getpid yield open read close spawn wait readdir sysinfo ps reboot unlink sbrk sleep fork exec pipe dup2\n");
    print_result("syscall", syscall_selftest());   /* Step 17 起 hello 從檔案系統來，所以排在 FAT 之後 */

    print_result("elf", elf_selftest());           /* Step 17：ELF、各自的位址空間 */
    print_result("uaccess", uaccess_selftest());   /* Step 18：CR0.WP、copy_from_user / copy_to_user */
    print_result("files", files_selftest());       /* Step 19：open、read、close、fd 表 */
    print_result("spawn", spawn_selftest());       /* Step 20：spawn、wait、孤兒交給 pid 0 */
    print_result("abi", abi_selftest());           /* Step 21：readdir、sysinfo、ps 不信任指標與個數 */
    print_result("wfile", wfile_selftest());       /* Step 23：ring 3 寫檔、兩個 fd、開著不准刪 */
    print_result("argv", argv_selftest());         /* Step 24：argc、argv 排進新程式的堆疊 */
    print_result("user heap", uheap_selftest());   /* Step 24：sbrk、malloc、頁框分兩區 */
    print_result("wait", wait_selftest());         /* Step 25：睡著的不佔 CPU，時間到、子行程結束才叫醒 */
    print_result("sync", sync_selftest());         /* Step 25：mutex、semaphore、殺掉睡著的 task */
    int pmm_ok = pmm_race_ok();                    /* Step 25：兩個一直都在、只是沒抓到過的競爭 */
    print_result("races", fat_race_ok() && pmm_ok);
    print_result("lock order", order_selftest());
    smp_init();                         /* Step 40：叫醒其他的 CPU */
    print_result("smp", smp_selftest());
    if (smp_count() > 1) {              /* Step 41：spinlock 與大鎖，要兩顆才測得出來 */
        print_result("locks", locks_selftest());
        print_result("smaller locks", split_selftest());
        print_result("two at once", together_selftest());   /* Step 42：從這裡起，後面的測試都可能跑在任何一顆上 */
    }
    int cow_ok = cow_selftest();                   /* Step 26：共用頁框、寫的時候才複製 */
    print_result("fork", run_checked("FORK.ELF") && cow_ok);   /* Step 26：fork、exec、共用的 fd */
    print_result("pipe", run_checked("PIPE.ELF"));   /* Step 27：檔尾、EPIPE、比緩衝區大的資料、dup2 */
    print_result("signal", run_checked("SIGNAL.ELF"));   /* Step 28：處理函式、叫醒睡著的、sigreturn 不相信使用者 */
    pci_init();                         /* Step 29：匯流排 0 上有哪些裝置 */
    print_result("pci", pci_selftest());
    screen_init();                      /* Step 52：有沒有能畫像素的顯示卡。換模式要等有人開 */
    print_result("input", input_selftest());   /* Step 53 */
    int refuses = e1000_refuses();
    uint32_t before_nic = pmm_free_count();
    e1000_init();                       /* Step 30：映射暫存器、架環、開中斷 */
    print_result("e1000", e1000_selftest(before_nic) && refuses);
    int deadline_ok = deadline_selftest();   /* Step 31：sleep_on_until */
    net_init();                         /* Step 31：netd 從這裡開始收封包 */
    print_result("arp", arp_selftest() && deadline_ok);
    print_result("ip", ip_selftest());  /* Step 32：檢查和、回 ping、壞的封包 */
    print_result("udp", udp_selftest());   /* Step 33：假的標頭、0 送成 0xFFFF、壞的封包 */
    print_result("socket", !e1000_present() || run_checked("SOCK.ELF"));   /* Step 32：ring 3 用 socket 收送 */
    int tcp_ok = tcp_selftest();
    print_result("tcp", run_checked("TCP.ELF") && tcp_ok);   /* Step 44：不靠外面的部分；跟主機連線的在 tests/tcp.keys */
    swap_init();                        /* Step 36：之前的測試都在「沒有 swap」的機器上 */
    print_result("vm", run_checked("VM.ELF"));   /* Step 34：用到才配頁、會長的堆疊 */
    disk_set_probe(task_yield);         /* Step 35：每讀一次硬碟就讓出，等於「讀硬碟會睡」：該拿的鎖沒拿好、先算好再睡的，在這裡都會出事 */
    int mmap_ok = run_checked("MMAP.ELF");
    static struct exec_args slow;
    args_add(&slow, "threads");
    args_add(&slow, "slow");
    int threads_ok = run_with("THREADS.ELF", &slow);   /* Step 49：兩條執行緒等同一頁。其他的在 tests/thread.keys */
    disk_set_probe(0);
    print_result("mmap", mmap_ok);
    print_result("threads", threads_ok);
    if (smp_count() > 1) {              /* Step 50：同一個行程的兩條真的同時跑。把「看完」到「去做」之間拉長，再照平常的樣子跑一次 */
        uint32_t refused = kfree_refused;   /* 同一塊還了兩次的話，heap 只會印一行 */
        race_spin = 3000;
        int slow_ok = run_checked("RACES.ELF");
        race_spin = 0;
        print_result("parallel", run_checked("RACES.ELF") && slow_ok && kfree_refused == refused);
    }
    print_result("swap", swap_selftest());   /* Step 36 */
    init_run();                         /* Step 21：pid 0 變成 init，shell 在 ring 3：不會返回 */
}
