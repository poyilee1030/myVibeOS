/* =============================================================================
 * process.c — 執行使用者程式（Step 15 起；Step 17：ELF 與各自的位址空間）
 * =============================================================================
 *  Step 15 的版本只有一份頁表：程式編在 kernel 裡，複製到 0x40000000，同一時間只能跑一個。
 *  Step 17 起每個行程有自己的 page directory：0x40000000 這個虛擬位址在每個行程裡指向不同的頁框，
 *  schedule 換 task 時換 CR3（task->cr3）。kernel 的區域每一份都一樣，所以 system call、中斷照樣能用。
 * ========================================================================== */

#include "process.h"
#include "task.h"
#include "gdt.h"
#include "paging.h"
#include "elf.h"
#include "fat.h"
#include "io.h"
#include "print.h"
#include "vga.h"
#include "heap.h"
#include "pmm.h"
#include "isr.h"
#include "syscall_nr.h"

#define MAX_PROCS 8

static struct {
    uint32_t pid;                      /* 0 = 這一格空著 */
    uint32_t cr3;
    uint32_t parent;                   /* 父行程的 pid（Step 20）：只有它能 wait；它先結束就改成 0 */
    int orphan;                        /* 1 = 父行程先走了，由 pid 0 的 process_reap_orphans 收 */
} procs[MAX_PROCS];

#define SLOT_RESERVED 0xFFFFFFFFu      /* process_spawn 先佔住、還沒填好的格子 */

static void user_entry(void) {
    enter_user(task_current()->user_eip, task_current()->user_esp);   /* 不會返回；Step 24 起 esp 指在 argc */
}

static int verbose = 1;                /* Step 24：init 之後關掉，不然 shell 每執行一個程式都會多印一行 */

void process_set_verbose(int on) {
    verbose = on;
}

int args_add(struct exec_args *a, const char *s) {
    uint32_t n = 0;
    while (s[n]) n++;
    n++;                               /* 結尾的 0 也要放得下 */
    if (a->argc == ARG_COUNT_MAX || n > ARG_BYTES_MAX - a->len) {
        return -1;
    }
    a->off[a->argc++] = a->len;
    for (uint32_t i = 0; i < n; i++) {
        a->text[a->len++] = s[i];
    }
    return 0;
}

/* load：elf_load，但沒給參數時先做一份「只有 argv[0] = 檔名」的（C 程式都可以假設 argv[0] 存在）。
 * 那一份在建 task 之前就還掉：先配它、再配 PCB 與堆疊、最後才還它的話，heap 前面會多一個洞 */
static int load(const struct fat_file *f, const char *name, uint32_t pd,
                const struct exec_args *args, struct elf_image *img) {
    if (args && args->argc) {
        return elf_load(f, pd, args, img);
    }
    struct exec_args *own = kmalloc(sizeof *own);
    if (!own) {
        return ELF_NO_MEMORY;
    }
    own->argc = own->len = 0;
    args_add(own, name);               /* 檔名最多 12 個字：放得下 */
    int r = elf_load(f, pd, own, img);
    kfree(own);
    return r;
}

/* load_image：找檔案、建一份新的位址空間、載進去。spawn 與 exec 都要。
 *  從頭到尾拿著 fat_lock：從找到檔案到讀完它，中間不能有人刪它或改它。
 *  成功時 u 填好；失敗時什麼都沒留下（配到一半的頁都還了）。 */
static int load_image(const char *name, const struct exec_args *args, struct fat_file *f, struct user_image *u) {
    struct elf_image img;
    int r = PROC_NOT_FOUND;
    mutex_lock(&fat_lock);
    if (fat_open(name, f) == 0) {
        u->cr3 = pd_create();
        r = u->cr3 ? load(f, name, u->cr3, args, &img) : ELF_NO_MEMORY;
        if (r != 0) {
            if (u->cr3) pd_destroy(u->cr3);
            r = r == ELF_NO_MEMORY ? PROC_NO_MEMORY : PROC_BAD_ELF;
        }
    }
    mutex_unlock(&fat_lock);
    if (r != 0) {
        return r;
    }
    u->eip = img.entry;
    u->esp = img.esp;
    u->brk = img.brk;
    if (verbose) {
        vga_write("elf: ");
        vga_write(f->name);
        vga_write(": entry ");
        print_hex32(img.entry);
        vga_write(", ");
        print_dec(img.segments);
        vga_write(img.segments == 1 ? " PT_LOAD segment\n" : " PT_LOAD segments\n");
    }
    return 0;
}

/* 行程表找一格空的，先佔住；滿了回 -1。找空格與佔住它之間不能被別的 task 插隊 */
static int take_slot(void) {
    int slot = -1;
    uint32_t irq = irq_save();
    for (int i = 0; i < MAX_PROCS && slot < 0; i++) {
        if (procs[i].pid == 0) slot = i;
    }
    if (slot >= 0) {
        procs[slot].pid = SLOT_RESERVED;
        procs[slot].orphan = 0;
    }
    irq_restore(irq);
    return slot;
}

/* 佔住的那一格填上剛建好的子行程 t；t = 0（建不起來）就把格子與位址空間還回去 */
static int32_t fill_slot(int slot, const struct task *t, uint32_t cr3) {
    if (!t) {
        pd_destroy(cr3);
        procs[slot].pid = 0;
        return PROC_NO_MEMORY;
    }
    procs[slot].cr3 = cr3;
    procs[slot].parent = task_current()->pid;
    procs[slot].pid = t->pid;          /* 最後才填 pid：填了之後 wait 才找得到它 */
    return 0;
}

int process_spawn(const char *name, const struct exec_args *args, uint32_t *pid) {
    struct fat_file f;
    struct user_image u;
    int r = load_image(name, args, &f, &u);
    if (r != 0) {
        return r;                      /* 先看檔案：行程表滿的時候，沒有這個檔案還是回「沒有這個檔案」 */
    }
    int slot = take_slot();
    if (slot < 0) {
        pd_destroy(u.cr3);
        return PROC_NO_MEMORY;
    }
    uint32_t irq = irq_save();         /* Step 26：子行程一上環就可能跑、馬上 exec。那時行程表要已經填好，不然 exec 找不到自己那一格 */
    struct task *t = task_spawn_in(f.name, user_entry, 1, &u);
    if (t) *pid = t->pid;
    r = fill_slot(slot, t, u.cr3);
    irq_restore(irq);
    return r;
}

/* Step 26：位址空間抄一份映射（頁框共用），task 抄一份現場。子行程與父行程的差別只有 pid 與 fork 的回傳值 */
int32_t process_fork(const struct regs *r) {
    struct task *me = task_current();
    int slot = me->cr3 ? take_slot() : -1;     /* kernel thread 沒有自己的位址空間：沒有東西可以複製 */
    if (slot < 0) {
        return -ENOMEM;
    }
    struct user_image u = { pd_fork(me->cr3), 0, 0, me->brk };
    if (!u.cr3) {
        procs[slot].pid = 0;
        return -ENOMEM;
    }
    struct task *t = task_fork(r, &u);
    return fill_slot(slot, t, u.cr3) == 0 ? (int32_t)t->pid : -ENOMEM;
}

/* Step 26：新的位址空間整個載好了，才換過去、拆掉舊的。順序反過來的話，檔案一有問題，舊的程式已經回不去了。
 *  pid、父行程、fd 表都不動；行程表裡的 cr3 也要跟著換，不然 process_wait 會還掉錯的那一份 */
int process_exec(const char *name, const struct exec_args *args, struct regs *r) {
    struct fat_file f;
    struct user_image u;
    uint32_t old = task_current()->cr3, me = task_current()->pid;
    if (!old) {
        return PROC_NO_MEMORY;
    }
    int e = load_image(name, args, &f, &u);
    if (e != 0) {
        return e;
    }
    for (int i = 0; i < MAX_PROCS; i++) {
        if (procs[i].pid == me) procs[i].cr3 = u.cr3;
    }
    task_exec(f.name, &u);
    pd_destroy(old);
    r->edi = r->esi = r->ebp = r->ebx = r->edx = r->ecx = r->eax = 0;   /* 新程式不該看到舊程式留在暫存器裡的東西 */
    r->ds = r->es = r->fs = r->gs = 0x23;   /* 段暫存器也是：舊程式可能改過（和 enter_user 一樣的值）*/
    r->eip = u.eip;
    r->useresp = u.esp;
    r->eflags = 0x202;                 /* IF = 1，其他（方向旗標、進位……）回到剛開始的樣子 */
    return 0;
}

int process_wait(uint32_t pid, int32_t *code) {
    int slot = -1;
    uint32_t me = task_current()->pid;
    for (int i = 0; i < MAX_PROCS && slot < 0; i++) {
        if (procs[i].pid == pid && pid != 0 && pid != SLOT_RESERVED && procs[i].parent == me) {
            slot = i;                  /* Step 20：只能等自己的子行程；空格與還沒填好的格子不算 */
        }
    }
    int e = slot < 0 ? -1 : task_wait(pid, code);
    if (e != 0) {
        return e;                      /* 不是我的子行程 -1，或等到一半收到 signal -EINTR（格子還留著）*/
    }
    task_yield();                      /* 結束碼收走了：讓 schedule 的 reap 現在就回收它的 PCB 與 kernel 堆疊 */
    pd_destroy(procs[slot].cr3);       /* 它已經不會再跑，CR3 不會再指向這一份：還掉使用者區的頁與頁表 */
    procs[slot].parent = 0;
    procs[slot].orphan = 0;
    procs[slot].pid = 0;
    return 0;
}

void process_exited(uint32_t pid) {
    uint32_t irq = irq_save();
    for (int i = 0; i < MAX_PROCS; i++) {
        if (procs[i].pid && procs[i].pid != SLOT_RESERVED && procs[i].parent == pid && pid != 0) {
            procs[i].parent = 0;       /* 孤兒：交給 pid 0（Unix 交給 init）*/
            procs[i].orphan = 1;
        }
    }
    irq_restore(irq);
}

/* process_reap_orphans：pid 0 定期呼叫（Step 21 起是 init 等 shell 的迴圈裡、開機測試裡）。已經結束的孤兒才收：
 *  它是 zombie，process_wait 不用等就拿到結束碼、回收 PCB、還頁。還在跑的下一次再看。
 *  只收「孤兒」，不收 pid 0 自己 spawn、還打算自己 wait 的子行程。 */
void process_reap_orphans(void) {
    for (int i = 0; i < MAX_PROCS; i++) {
        uint32_t pid = procs[i].pid;
        if (procs[i].orphan && pid && pid != SLOT_RESERVED && !task_alive(pid)) {
            int32_t code;
            process_wait(pid, &code);
        }
    }
}

int process_is_child(uint32_t pid) {
    for (int i = 0; i < MAX_PROCS; i++) {
        if (pid && procs[i].pid == pid) return procs[i].parent == task_current()->pid;
    }
    return 0;
}

int process_exists(uint32_t pid) {
    for (int i = 0; i < MAX_PROCS; i++) {
        if (pid && procs[i].pid == pid) return 1;
    }
    return 0;
}

/* Step 24：使用者 heap。break 以下、程式段之後的每一頁都已經映射；[break, USER_HEAP_LIMIT) 沒有映射。
 *  上限在堆疊頁之前再空一頁：堆疊往下寫超過一頁時碰到的是沒映射的頁（#PF），不是 heap 的資料。
 *  loader 也用同一個上限檢查程式段，所以 *brk 一開始就不會超過它。
 *  頁當場配好，不等第一次碰到才配：system call 的 user_range_ok 只認已經存在的頁，
 *  還沒配的頁交給 read 會拿到 -14。 */
int32_t brk_grow(uint32_t pd, uint32_t *brk, uint32_t n) {
    uint32_t old = *brk;
    if (n > USER_HEAP_LIMIT - old) {
        return -ENOMEM;
    }
    uint32_t first = (old + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);        /* 第一個還沒映射的頁 */
    uint32_t end = (old + n + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    for (uint32_t v = first; v < end; v += PAGE_SIZE) {
        uint32_t frame = pmm_alloc_user_frame();
        if (!frame || pd_map(pd, v, frame, PG_USER | PG_WRITE) != 0) {
            if (frame) pmm_free_frame(frame);
            while (v > first) {        /* 要就全部、不然就都不要：已經配的還回去 */
                v -= PAGE_SIZE;
                pd_unmap(pd, v);
            }
            return -ENOMEM;
        }
        uint32_t *w = (uint32_t *)v;   /* 經過使用者的虛擬位址清 0：頁框在 4 MB 以上，不能拿實體位址當指標 */
        for (uint32_t i = 0; i < PAGE_SIZE / 4; i++) w[i] = 0;
    }
    *brk = old + n;
    return (int32_t)old;
}

int process_run(const char *name, const struct exec_args *args, uint32_t *pid, int32_t *code) {
    int r = process_spawn(name, args, pid);
    if (r != 0) {
        return r;
    }
    return process_wait(*pid, code) == 0 ? 0 : PROC_NOT_FOUND;   /* 剛建好的行程找不到：不該發生 */
}
