/* =============================================================================
 * paging.c — 兩層頁表、一對一映射、開分頁、#PF 需求分頁（Step 10）
 * =============================================================================
 *
 * 【兩層表】page directory 與 page table 都是 4 KB、1024 個 32-bit 項目，都要 4 KB 對齊
 *  （項目裡只放實體位址的高 20 bits，低 12 bits 拿去當旗標）。
 *      PDE：bits 31–12 = page table 的實體位址；bits 11–0 = 旗標
 *      PTE：bits 31–12 = 頁框的實體位址；      bits 11–0 = 旗標
 *  兩層表本身的頁框都從 Step 9 的 PMM 拿（pmm_alloc_frame）。
 *
 * 【為什麼要一對一映射（identity map）】打開 CR0.PG 的那一瞬間，下一條指令的位址就已經是
 *  虛擬位址了。如果「kernel 正在跑的位址」沒有被映射到同一個實體位址，CPU 取下一條指令
 *  就 #PF——而 #PF handler 本身也沒映射，接著 double fault、triple fault、重開機。
 *  所以先把前 4 MB 映射成虛擬 = 實體：kernel（0x7E00 起）、堆疊（0x90000 往下）、VGA（0xB8000）、
 *  E820 地圖（0x500）、bitmap（0xB000），以及 PMM 一開始配出去的頁框（0x100000 起）都在裡面。
 *
 * 【頁表要能被 kernel 自己改】改 PTE 就是寫記憶體，而開了分頁之後寫的是虛擬位址。
 *  這裡的頁表都在一對一映射的 4 MB 裡，所以「實體位址當指標用」仍然成立。
 *  ⚠ 這是一個前提：page table 用的頁框一律跟 pmm_alloc_frame 要，它由低往高配，前 768 頁（3 MB）都在 4 MB 以內。
 *  超過的話新的 page table 不在映射裡，kernel 改不到它——map_page 會檢查並拒絕。
 *  Step 24 起使用者的頁改跟 pmm_alloc_user_frame 要（4 MB 以上），那些頁框不能拿實體位址當指標用。
 * ========================================================================== */

#include "paging.h"
#include "pmm.h"
#include "io.h"
#include "isr.h"
#include "lock.h"
#include "print.h"
#include "smp.h"
#include "vga.h"
#include "vm.h"
#include "swap.h"
#include "process.h"
#include "task.h"

#define PD_INDEX(v)   ((v) >> 22)             /* 最高 10 bits：第幾個 PDE */
#define PT_INDEX(v)   (((v) >> 12) & 0x3FF)   /* 中間 10 bits：第幾個 PTE */
#define FRAME(e)      ((e) & 0xFFFFF000u)     /* 去掉低 12 bits 的旗標，剩實體位址 */

/* #PF 的 error code：CPU 推上堆疊，告訴我們這次是哪一種存取出事 */
#define PF_PRESENT    0x1   /* 0 = 那一頁不存在；1 = 存在但權限不對 */
#define PF_WRITE      0x2   /* 0 = 讀；1 = 寫 */
#define PF_USER       0x4   /* 0 = kernel（ring 0）；1 = user（ring 3）*/

#define CR0_WP        0x00010000u   /* CR0 bit 16：ring 0 也遵守唯讀（Step 18）*/

static uint32_t *page_directory;               /* 實體位址 = 虛擬位址（在一對一映射裡）*/

/* 開分頁之前出事就停在這裡：印出原因，不要帶著不完整的頁表打開 CR0.PG（那會 triple fault，什麼都印不出來）*/
static void paging_panic(const char *why) {
    vga_write("paging: PANIC: ");
    vga_write(why);
    vga_putchar('\n');
    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
}

/* 清空一頁：新的 page table 一定要先清成 0，否則裡面殘留的位元會被當成「present」*/
static void zero_page(uint32_t phys) {
    uint32_t *p = (uint32_t *)phys;
    for (int i = 0; i < 1024; i++) {
        p[i] = 0;
    }
}

/* get_table_in：pd 這份 page directory 裡，virt 所在的那一張 page table；沒有就向 PMM 要一頁新建（create=1 時）。
 *  Step 17 起不只一份 page directory，所以多一個參數；get_table 是 kernel 自己那一份。 */
static void share_kernel_pde(uint32_t index, uint32_t pde);

static uint32_t *get_table_in(uint32_t *pd, uint32_t virt, int create) {
    uint32_t *pde = &pd[PD_INDEX(virt)];
    if (*pde & PG_PRESENT) {
        return (uint32_t *)FRAME(*pde);
    }
    if (!create) {
        return 0;
    }
    uint32_t pt = pmm_alloc_frame();
    if (pt == 0 || pt >= IDENTITY_LIMIT) {
        if (pt) pmm_free_frame(pt);            /* 在 4 MB 以外：kernel 改不到它，不能拿來當 page table */
        return 0;
    }
    zero_page(pt);
    *pde = pt | PG_PRESENT | PG_WRITE;         /* PDE 開到最寬（可寫），細的權限交給 PTE 決定 */
    if (pd == page_directory) {
        share_kernel_pde(PD_INDEX(virt), *pde);   /* Step 17：kernel 新長出來的 page table，每個行程也要看得到 */
    }
    return (uint32_t *)pt;
}

static uint32_t *get_table(uint32_t virt, int create) {
    return get_table_in(page_directory, virt, create);
}

static uint32_t read_cr3(void) {
    uint32_t v;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(v));
    return v;
}

int map_page(uint32_t virt, uint32_t phys, uint32_t flags) {
    uint32_t *table = get_table(virt, 1);
    if (!table) {
        return -1;
    }
    table[PT_INDEX(virt)] = FRAME(phys) | (flags & 0xFFF) | PG_PRESENT;
    /* Step 14：ring 3 要用的頁，PDE 也要開 PG_USER。CPU 檢查權限時兩層都看，取比較嚴的那一層：
     * PTE 寫了 user、PDE 沒寫，ring 3 一樣會 #PF。PDE 一旦開了就不收回（那一區的 PTE 自己決定）。 */
    page_directory[PD_INDEX(virt)] |= (flags & PG_USER);
    /* 這一頁之前可能映射到別的地方，TLB 裡還留著舊的翻譯：清掉它（沒映射過的頁清了也無妨）*/
    __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");
    return 0;
}

/* user_range_ok（Step 15）：[addr, addr + len) 是不是每一頁 ring 3 都可以用。
 *  system call 拿到使用者的指標，先問這個函式再去碰。要擋的有三種：
 *    加法溢位（addr + len 繞回 0 附近）、kernel 的頁（沒有 PG_USER）、不是它的位址。
 *  PDE 與 PTE 的 U/S 都要是 1（和 CPU 的檢查一樣，Step 14）。len = 0 也要求 addr 本身合理。
 *  Step 18：write = 1（kernel 要往使用者的記憶體寫）時也要可寫；COW 的頁算可寫（碰之前會先分開）。
 *  Step 36：不在表裡的頁問 VMA。這裡什麼都不弄進來：檢查第二頁時去騰位子，可能搬走剛檢查過的第一頁。 */
static int page_allowed(uint32_t pd, uint32_t v, int write) {
    uint32_t pte = pd_lookup(pd, v), pde = ((uint32_t *)pd)[PD_INDEX(v)];
    if (!(pte & PG_PRESENT)) {
        return vm_allows(task_vm(task_current()), v, write);
    }
    return (pte & PG_USER) && (pde & PG_USER) && (!write || ((pte & (PG_WRITE | PG_COW)) && (pde & PG_WRITE)));
}

int user_range_ok(uint32_t addr, uint32_t len, int write) {
    uint32_t end = addr + len;
    if (end < addr) {
        return 0;                                   /* 溢位 */
    }
    uint32_t last = (len ? end - 1 : addr) & 0xFFFFF000u;
    uint32_t pd = read_cr3();                       /* Step 17：查「目前這個行程」的表，不是 kernel 那一份 */
    for (uint32_t v = addr & 0xFFFFF000u; ; v += PAGE_SIZE) {
        if (!page_allowed(pd, v, write)) {
            return 0;
        }
        if (v == last) {
            return 1;
        }
    }
}

static int fix_page(uint32_t virt, int write);

int user_page_in(uint32_t addr, int write) {
    return fix_page(addr & 0xFFFFF000u, write) == 0 ? 0 : -1;   /* kernel 等一下在 ring 0 碰它，那時的 #PF 沒有人修 */
}

/* 每一頁現在就可以碰嗎：在記憶體裡、ring 3 可以用；要寫的話已經可寫（不是 COW）*/
static int pages_ready(uint32_t pd, uint32_t first, uint32_t last, int write) {
    uint32_t want = PG_PRESENT | PG_USER | (write ? PG_WRITE : 0);
    for (uint32_t v = first; v <= last; v += PAGE_SIZE) {
        if ((pd_lookup(pd, v) & want) != want) return 0;
    }
    return first >= USER_SPACE_START && last < USER_SPACE_END;   /* 這一區的 PDE 一律是最寬的，只看 PTE 就夠 */
}

int user_pages_in(uint32_t addr, uint32_t len, int write) {
    uint32_t pd = read_cr3(), first = addr & 0xFFFFF000u, last = (len ? addr + len - 1 : addr) & 0xFFFFF000u;
    if (addr + len >= addr && pages_ready(pd, first, last, write)) {
        return 0;                                   /* 多半是這樣：看一遍就好（Step 43）*/
    }
    if (!user_range_ok(addr, len, write)) {
        return -1;
    }
    for (int tries = 0; tries < 8; tries++) {
        for (uint32_t v = first; v <= last; v += PAGE_SIZE) {
            if (user_page_in(v, write) != 0) return -1;
            race_window();
        }
        /* 剛才都弄進來了，而且沒有人為了後面的頁被搬走。Step 50：也沒有在等大鎖的時候又變回唯讀（別條執行緒 fork 了）*/
        if (pages_ready(pd, first, last, write)) return 0;
    }
    return -1;
}

/* Step 43：這裡改的是大家共用的 kernel 區。別顆的 TLB 也可能記得這一頁：先讓它們都停在大鎖外面，進來時清掉。
 *  回來之後，呼叫的人就可以把那個頁框還掉，不會有人還看得到它 */
void unmap_page(uint32_t virt) {
    uint32_t *table = get_table(virt, 0);
    if (!table) {
        return;
    }
    table[PT_INDEX(virt)] = 0;
    /* 不清 TLB 的話，CPU 可能繼續用快取裡的舊翻譯，「已經解除」的頁照樣讀得到 */
    __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");
    if (smp_count() > 1) {
        uint32_t irq = irq_save();
        klock_stop_others();
        irq_restore(irq);
    }
}

uint32_t virt_to_phys(uint32_t virt) {
    uint32_t *table = get_table(virt, 0);
    if (!table || !(table[PT_INDEX(virt)] & PG_PRESENT)) {
        return 0xFFFFFFFFu;
    }
    return FRAME(table[PT_INDEX(virt)]) | (virt & 0xFFF);
}

/* -----------------------------------------------------------------------------
 * Step 17：每個行程自己的 page directory
 *  kernel 的區域（USER_SPACE_START 之前、USER_SPACE_END 之後）所有行程共用：新的 page directory
 *  直接抄 kernel 那幾格 PDE，指向同一批 page table，kernel 改了那些 page table，每個行程都看得到。
 *  使用者區（0x40000000–0x7FFFFFFF，第 256–511 格）每個行程自己的：一開始全空，由 loader 填。
 *  page directory 與 page table 都要在一對一映射的 4 MB 裡，kernel 才能用實體位址改它們。
 * --------------------------------------------------------------------------- */
#define USER_PDE_FIRST  PD_INDEX(USER_SPACE_START)
#define USER_PDE_END    PD_INDEX(USER_SPACE_END)
#define MAX_PDS         32                     /* 比 MAX_PROCS 多一些：exec 的時候新舊兩份同時在 */

/* 還活著的行程 page directory。kernel 之後若在 kernel 區新建一張 page table（heap 長大、需求分頁），
 * pd_create 當時抄的 PDE 裡沒有它：在這裡補進每一份，不然那個行程的 CR3 底下 kernel 會碰到空的 PDE。 */
static uint32_t live_pds[MAX_PDS];

static void share_kernel_pde(uint32_t index, uint32_t pde) {
    if (index >= USER_PDE_FIRST && index < USER_PDE_END) {
        return;                                /* 使用者區的 PDE（Step 14 的測試）不分給別人 */
    }
    for (uint32_t i = 0; i < MAX_PDS; i++) {
        if (live_pds[i]) {
            ((uint32_t *)live_pds[i])[index] = pde;
        }
    }
}

uint32_t paging_kernel_pd(void) {
    return (uint32_t)page_directory;
}

uint32_t paging_current(void) {
    return read_cr3();
}

void paging_switch(uint32_t pd) {
    if (pd == 0) {
        pd = (uint32_t)page_directory;
    }
    if (read_cr3() != pd) {                    /* 寫 CR3 會清掉整個 TLB（共用的頁也要重查）：一樣就不寫 */
        __asm__ volatile ("mov %0, %%cr3" : : "r"(pd) : "memory");
    }
}

void paging_flush(void) {
    __asm__ volatile ("mov %0, %%cr3" : : "r"(read_cr3()) : "memory");
}

uint32_t pd_create(void) {
    uint32_t slot = 0, irq = irq_save();       /* Step 26：找空格與填進去之間不能被換走（pid 0 開著中斷 spawn，別人這時可以 fork）*/
    while (slot < MAX_PDS && live_pds[slot]) {
        slot++;
    }
    uint32_t pd = slot < MAX_PDS ? pmm_alloc_frame() : 0;
    if (pd == 0 || pd >= IDENTITY_LIMIT) {
        if (pd) pmm_free_frame(pd);
        irq_restore(irq);
        return 0;
    }
    uint32_t *n = (uint32_t *)pd;
    for (uint32_t i = 0; i < 1024; i++) {
        n[i] = (i >= USER_PDE_FIRST && i < USER_PDE_END) ? 0 : page_directory[i];
    }
    live_pds[slot] = pd;
    irq_restore(irq);
    return pd;
}

int pd_map(uint32_t pd, uint32_t virt, uint32_t phys, uint32_t flags) {
    if (virt < USER_SPACE_START || virt >= USER_SPACE_END) {
        return -1;                             /* 只准動私有的那一區：其他 page table 是大家共用的 kernel 的 */
    }
    uint32_t *table = get_table_in((uint32_t *)pd, virt, 1);
    if (!table) {
        return -1;
    }
    table[PT_INDEX(virt)] = FRAME(phys) | (flags & 0xFFF) | PG_PRESENT;
    ((uint32_t *)pd)[PD_INDEX(virt)] |= (flags & PG_USER);
    if (read_cr3() == pd) {
        __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");
    }
    return 0;
}

int pd_table(uint32_t pd, uint32_t virt) {
    return get_table_in((uint32_t *)pd, virt, 1) ? 0 : -1;
}

uint32_t pd_lookup(uint32_t pd, uint32_t virt) {
    uint32_t *table = get_table_in((uint32_t *)pd, virt, 0);
    return table ? table[PT_INDEX(virt)] : 0;
}

void pd_set(uint32_t pd, uint32_t virt, uint32_t pte) {
    get_table_in((uint32_t *)pd, virt, 0)[PT_INDEX(virt)] = pte;
    if (read_cr3() == pd) {
        __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");   /* 別的行程的不用清：換到它時寫 CR3，整個都會清掉 */
    }
}

/* cow_locks（Step 43）：共用一個頁框的幾個行程，可能同時在不同的 CPU 上要分開它，或一個要分開、一個要結束。
 *  「看還有沒有別人」到「照那個答案做完」之間要拿著鎖：不然兩邊都看到有別人，都去用掉一個答應過的頁框，帳就少一個。
 *  鎖照頁框的號碼分成 16 把：不同的頁框多半不會撞在一起 */
#define COW_LOCKS 16
static struct spinlock cow_locks[COW_LOCKS] = { [0 ... COW_LOCKS - 1] = { .rank = RANK_COW } };

static struct spinlock *cow_lock(uint32_t frame) {
    return &cow_locks[frame / PAGE_SIZE % COW_LOCKS];
}

/* 使用者的頁不要了。1 = 還有別人在用（所以沒有真的空出來）*/
static int user_frame_free(uint32_t frame) {
    if (!pmm_frame_shared(frame)) {
        pmm_free_frame(frame);                 /* 只有自己：不會突然多一個人，那只有自己 fork 才會 */
        return 0;
    }
    uint32_t irq = irq_save();
    spin_lock(cow_lock(frame));
    int shared = pmm_frame_shared(frame);
    pmm_free_frame(frame);
    spin_unlock(cow_lock(frame));
    irq_restore(irq);
    return shared;
}

int pd_unmap(uint32_t pd, uint32_t virt) {
    if (virt < USER_SPACE_START || virt >= USER_SPACE_END) {
        return -1;
    }
    uint32_t *table = get_table_in((uint32_t *)pd, virt, 0);
    if (table && (table[PT_INDEX(virt)] & PG_SWAPPED) && !(table[PT_INDEX(virt)] & PG_PRESENT)) {
        swap_drop(table[PT_INDEX(virt)]);      /* Step 36：在硬碟上：還的是那一格 */
        table[PT_INDEX(virt)] = 0;
        return 0;
    }
    if (!table || !(table[PT_INDEX(virt)] & PG_PRESENT)) {
        return -1;
    }
    uint32_t frame = FRAME(table[PT_INDEX(virt)]), device = table[PT_INDEX(virt)] & PG_DEVICE;
    table[PT_INDEX(virt)] = 0;
    if (read_cr3() == pd) {
        __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");
    }
    return device ? 0 : user_frame_free(frame);   /* 先拿掉翻譯、再還頁框：順序反了，別人可能拿到還看得到的頁 */
}

/* -----------------------------------------------------------------------------
 * Step 26：copy-on-write
 *  pd_fork 只抄 page table，不抄頁：兩邊的 PTE 指到同一個頁框。本來可寫的，兩邊都改成唯讀並標上 PG_COW，
 *  誰先寫誰就 #PF，到那時 cow_break 才複製那一頁。本來就唯讀的（text）直接共用，不標：寫它還是錯的。
 * --------------------------------------------------------------------------- */
uint32_t pd_fork(uint32_t from) {
    uint32_t to = pd_create();
    uint32_t *s = (uint32_t *)from, *d = (uint32_t *)to;
    for (uint32_t i = USER_PDE_FIRST; to && i < USER_PDE_END; i++) {
        if (!(s[i] & PG_PRESENT)) {
            continue;
        }
        uint32_t *st = (uint32_t *)FRAME(s[i]);
        uint32_t *dt = get_table_in(d, i << 22, 1);
        if (!dt) {
            pd_destroy(to);                        /* 沒有頁框放這張 page table：整個不算，不能少抄 4 MB 還說成功 */
            to = 0;
            break;
        }
        d[i] |= s[i] & PG_USER;
        for (uint32_t j = 0; j < 1024; j++) {
            if (!(st[j] & PG_PRESENT)) {
                if (st[j] & PG_SWAPPED) {  /* Step 36：在硬碟上的也要給：兩邊指著同一格，誰要用誰讀一份 */
                    swap_share(st[j]);
                    dt[j] = st[j];
                }
                continue;
            }
            if (!(st[j] & PG_DEVICE) && pmm_share_frame(FRAME(st[j])) != 0) {
                pd_destroy(to);                    /* 已經抄的都還回去；來源那邊標了 COW 也沒關係：寫的時候發現只剩自己，直接改回可寫 */
                to = 0;
                break;
            }
            if ((st[j] & PG_WRITE) && !(st[j] & PG_SHARED)) {   /* Step 35：MAP_SHARED 的頁兩邊都照樣可寫 */
                st[j] = (st[j] & ~PG_WRITE) | PG_COW;
            }
            dt[j] = st[j];                         /* 人數加好了才放進新的表：pd_destroy 會照表還 */
        }
    }
    if (read_cr3() == from) {                      /* 來源的 PTE 剛從可寫變唯讀：TLB 裡還有可寫的舊翻譯，整個清掉 */
        __asm__ volatile ("mov %0, %%cr3" : : "r"(from) : "memory");
    }
    return to;
}

/* 複製用的中繼站：新舊兩個頁框同一時間只有一個看得到。每顆 CPU 一份（Step 43）；第 0 顆的在這裡，其他的醒來之前從 heap 拿 */
static uint32_t first_buf[PAGE_SIZE / 4];
static uint32_t *page_buf[MAX_CPUS] = { first_buf };

void paging_cpu(uint32_t n, uint32_t *buf) {
    page_buf[n] = buf;
}

/* 窗口（Step 50）：每顆 CPU 自己一頁虛擬位址，把一個頁框接上來就能寫它，那時它還不在任何行程的表裡。
 *  新的一頁先在這裡填好，最後才寫 PTE：PTE 一寫上去，同一個行程在別顆上的執行緒馬上看得到。中斷要關著 */
uint32_t *paging_window(uint32_t frame) {
    uint32_t virt = PAGING_WINDOWS + (1 + cpu_id()) * PAGE_SIZE;
    get_table(virt, 0)[PT_INDEX(virt)] = frame | PG_PRESENT | PG_WRITE;
    __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");   /* 只有這一顆會用這個位址，所以只清自己的 */
    return (uint32_t *)virt;
}

/* 開機時先把那張 page table 配好，之後換窗口裡的頁框就不會失敗 */
void paging_windows_init(void) {
    if (!get_table(PAGING_WINDOWS, 1)) {
        paging_panic("no frame below 4 MB for the windows");
    }
}

#define COW_AGAIN 1                                /* 等鎖或騰位子的時候，這一頁變了：從頭再看一次 */
#define IS_COW(pte) (((pte) & (PG_PRESENT | PG_COW)) == (PG_PRESENT | PG_COW))

/* 拿著 vm->lock 與 cow_lock：virt 現在指著 old，是 COW */
static int split(uint32_t pd, uint32_t virt, uint32_t pte) {
    uint32_t old = FRAME(pte), keep = ((pte & 0xFFF) & ~PG_COW) | PG_WRITE, frame;
    if (!pmm_frame_shared(old)) {
        return pd_map(pd, virt, old, keep);        /* 別人都分走或結束了：這一頁只剩自己，不用抄 */
    }
    if ((frame = pmm_alloc_promised_now()) == 0) {
        return -2;
    }
    uint32_t *p = (uint32_t *)virt, *buf = page_buf[cpu_id()];   /* 一次 4 bytes：拿著鎖的時候越快越好 */
    for (uint32_t i = 0; i < PAGE_SIZE / 4; i++) buf[i] = p[i];
    int r = pd_map(pd, virt, frame, keep);         /* 先換再抄回去：別條執行緒這時都停著，看不到抄到一半的。順便 invlpg：下一行寫的就是新的頁框 */
    for (uint32_t i = 0; i < PAGE_SIZE / 4; i++) p[i] = buf[i];
    pmm_free_frame(old);                           /* 舊的少一個人用 */
    return r;
}

/* Step 50：換頁框的時候，別條執行緒不能還在跑：它的 TLB 記得舊的，會一直讀到舊的那一頁，那一頁接著可能是別人的。
 *  所以有別條的話要大鎖，讓它們停在門外、進來時清 TLB。只是從唯讀改成可寫就不用：別顆記得舊的，寫的時候 #PF，看一眼表就好了 */
int cow_break(uint32_t virt) {
    virt &= 0xFFFFF000u;
    if (virt < USER_SPACE_START || virt >= USER_SPACE_END) {
        return -1;
    }
    struct vm *vm = task_vm(task_current());
    uint32_t flags = irq_save(), pd = read_cr3(), pte = pd_lookup(pd, virt);
    int r = COW_AGAIN, stop = 0;
    if (!IS_COW(pte)) {
        /* 已經可寫了：別條剛弄好。自己的 TLB 可能還記得唯讀的，清掉再做一次（只是變寬，所以它沒有通知我）。
         *  kernel 正在寫使用者的頁時也會走到這裡，那時手上可能有 pipe 的鎖，所以在拿任何鎖之前就回去 */
        int fine = (pte & (PG_PRESENT | PG_USER | PG_WRITE)) == (PG_PRESENT | PG_USER | PG_WRITE);
        if (fine) __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");
        irq_restore(flags);
        return fine ? COW_AGAIN : -1;
    }
    if (pmm_low()) {
        pmm_make_room();                               /* 可能要等大鎖，等的時候手上不能有別的鎖。等完這一頁可能也被搬走了 */
        pte = pd_lookup(pd, virt);
    }
    if (IS_COW(pte) && vm_busy(vm) && pmm_frame_shared(FRAME(pte))) {
        klock_need();
        task_stop(vm);
        stop = 1;
    }
    race_window();
    if (vm) spin_lock(&vm->lock);
    pte = pd_lookup(pd, virt);                         /* 上面看到的都不算數了：可能等過大鎖，也可能別條先分好了 */
    if (IS_COW(pte)) {
        spin_lock(cow_lock(FRAME(pte)));               /* 從「還有沒有別人」到做完，都拿著：答應的頁框只多一個，不能兩個人都去拿 */
        if (stop || !vm_busy(vm) || !pmm_frame_shared(FRAME(pte))) r = split(pd, virt, pte);
        spin_unlock(cow_lock(FRAME(pte)));
    }
    if (vm) spin_unlock(&vm->lock);
    if (stop) task_stop(0);
    irq_restore(flags);
    return r;
}

/* fix_page（Step 43）：讓 virt 這一頁現在就可以讀（write = 1：可以寫）。0 = 好了，-1 = 不准，-2 = 沒有頁框。
 *  看的是現在的 PTE，不是出事那一刻的；中途可能等了大鎖，所以做完一步就從頭再看 */
static int fix_page(uint32_t virt, int write) {
    for (;;) {
        uint32_t pd = read_cr3(), pte = pd_lookup(pd, virt);
        if (!(pte & PG_PRESENT)) {
            if (vm_fault(task_vm(task_current()), virt, write) != 0) return -1;
            continue;                              /* Step 49：等硬碟的時候別條可能改過這一段，所以從頭再看 */
        }
        if (!write || !(pte & PG_COW)) {
            return page_allowed(pd, virt & 0xFFFFF000u, write) ? 0 : -1;
        }
        race_window();
        int r = cow_break(virt);
        if (r != COW_AGAIN) {
            return r;
        }
    }
}

uint32_t pd_destroy(uint32_t pd) {
    uint32_t *d = (uint32_t *)pd, freed = 0;
    for (uint32_t i = 0; i < MAX_PDS; i++) {
        if (live_pds[i] == pd) live_pds[i] = 0;
    }
    for (uint32_t i = USER_PDE_FIRST; i < USER_PDE_END; i++) {
        if (!(d[i] & PG_PRESENT)) {
            continue;
        }
        uint32_t *t = (uint32_t *)FRAME(d[i]);
        for (uint32_t j = 0; j < 1024; j++) {
            if ((t[j] & (PG_PRESENT | PG_DEVICE)) == PG_PRESENT) {
                user_frame_free(FRAME(t[j]));  /* 程式的頁、堆疊頁 */
                freed++;
            } else if (!(t[j] & PG_PRESENT) && (t[j] & PG_SWAPPED)) {
                swap_drop(t[j]);               /* Step 36 */
            }
        }
        pmm_free_frame(FRAME(d[i]));           /* page table 本身 */
        freed++;
    }
    pmm_free_frame(pd);                        /* page directory 本身 */
    return freed + 1;
}

/* -----------------------------------------------------------------------------
 * page_fault：14 號例外（#PF）的 handler。CR2 是出事的那個虛擬位址。
 *   回 1 = 修好了，isr_handler 直接返回，CPU 重新執行出事的那條指令；
 *   回 0 = 修不了，交給 isr_handler 印暫存器並停機。
 * --------------------------------------------------------------------------- */
static int page_fault(struct regs *r) {
    uint32_t addr;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(addr));

    /* ring 3 碰到還沒有頁框的位址（Step 34）、寫到共用中的頁（Step 26）、碰到在硬碟上的頁（Step 36）：都是正常的事，
     * 弄好、回去重做那條指令，什麼都不印。沒答應過的才是程式的錯。
     * 只收 ring 3 的：kernel 碰使用者的記憶體之前都先經過 user_range_ok，在那之後還會 #PF 就是 kernel 有 bug。
     * Step 42：看現在的 PTE，不看 err_code。等鎖的時候，別顆可能把那一頁搬走了 */
    int bad = -1;
    if (r->err_code & PF_USER) {
        bad = fix_page(addr, (r->err_code & PF_WRITE) != 0);
    } else if ((r->err_code & (PF_PRESENT | PF_WRITE)) == (PF_PRESENT | PF_WRITE)) {
        bad = cow_break(addr);             /* kernel 直接寫到共用的頁（Step 26 的測試）*/
        if (bad == COW_AGAIN) {
            bad = fix_page(addr, 1);       /* 騰位子的時候，剛好把這一頁搬走了：讀回來。或別條剛改成可寫（Step 50）*/
        }
    }
    if (bad == 0) {
        return 1;
    }
    klock_need();                          /* Step 43：下面要印字，之後還要結束這個行程 */

    vga_write("#PF at ");
    print_hex32(addr);
    vga_write(r->err_code & PF_PRESENT ? " (protection, " : " (not-present, ");
    vga_write(r->err_code & PF_WRITE ? "write, " : "read, ");
    vga_write(r->err_code & PF_USER ? "user)" : "kernel)");

    /* 需求分頁：只在約定好的範圍、而且是 kernel 的「不存在」錯誤，才當場配一頁
     * （user 的存取要配 PG_USER 的頁，這一章還沒有 user mode，先不收）*/
    if (!(r->err_code & (PF_PRESENT | PF_USER)) && addr >= DEMAND_START && addr < DEMAND_END) {
        uint32_t frame = pmm_alloc_frame();
        if (frame == 0) {
            vga_write(": out of memory\n");
            return 0;
        }
        /* 要用實體位址把它清 0，所以頁框必須在一對一映射裡（檔頭的 ⚠）*/
        if (frame < IDENTITY_LIMIT) {
            zero_page(frame);                  /* 新頁給出去前清成 0：不能讓上一個使用者的資料漏出去 */
            if (map_page(addr & 0xFFFFF000u, frame, PG_WRITE) == 0) {
                vga_write(": demand-mapped to ");
                print_hex32(frame);
                vga_putchar('\n');
                return 1;                      /* 返回後 CPU 重新執行那條寫入，這次就成功了 */
            }
        }
        pmm_free_frame(frame);
        vga_write(": no frame below 4 MB for it or its page table\n");
        return 0;
    }
    vga_write(bad == -2 ? ": copy-on-write, out of memory\n" : ": not handled\n");   /* 程式沒有錯，是沒有頁框可以複製 */
    return 0;
}

void paging_init(void) {
    uint32_t pd = pmm_alloc_frame();
    if (pd == 0 || pd >= IDENTITY_LIMIT) {
        paging_panic("no frame below 4 MB for the page directory");
    }
    page_directory = (uint32_t *)pd;
    zero_page(pd);
    vga_write("paging: page directory at ");
    print_hex32((uint32_t)page_directory);
    vga_putchar('\n');

    /* 一對一映射 0 ~ 4 MB：虛擬 = 實體，可寫 */
    for (uint32_t a = 0; a < IDENTITY_LIMIT; a += PAGE_SIZE) {
        if (map_page(a, a, PG_WRITE) != 0) {
            paging_panic("no frame below 4 MB for the identity page table");
        }
    }
    vga_write("paging: identity-mapped 0x00000000 - ");
    print_hex32(IDENTITY_LIMIT - 1);
    vga_write(" (1024 pages, page table at ");
    print_hex32(FRAME(page_directory[0]));
    vga_write(")\n");

    isr_set_handler(14, page_fault);          /* 開分頁之前先接好 #PF，第一次出事才印得出原因 */

    /* CR3 = page directory 的實體位址；再把 CR0 的 bit 31（PG）設成 1。
     * 寫 CR3 之後、設 PG 之前，CPU 還沒用分頁；設 PG 的下一條指令開始，位址都要查表。 */
    __asm__ volatile ("mov %0, %%cr3" : : "r"(page_directory) : "memory");
    uint32_t cr0;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= 0x80000000u;
    __asm__ volatile ("mov %0, %%cr0" : : "r"(cr0) : "memory");

    uint32_t cr3;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    vga_write("paging: CR3 = ");
    print_hex32(cr3);
    vga_write(", CR0.PG = ");
    print_dec(cr0 >> 31);
    vga_write(" -- paging is on\n");

    /* Step 18：CR0 的 bit 16（WP，Write Protect）。沒開時 ring 0 寫入不看 PTE 的 R/W 位元：
     * kernel 可以默默寫進使用者唯讀的頁（ELF 的 text 段）。開了之後 ring 0 也要遵守，
     * 寫唯讀的頁一樣 #PF——kernel 往使用者記憶體寫一律先經過 copy_to_user 檢查（uaccess.c）。 */
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= CR0_WP;
    __asm__ volatile ("mov %0, %%cr0" : : "r"(cr0) : "memory");
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    vga_write("paging: CR0.WP = ");
    print_dec((cr0 & CR0_WP) ? 1 : 0);
    vga_write(" -- ring 0 obeys read-only pages too\n");
}
