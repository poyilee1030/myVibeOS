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

#define MAX_PROCS 8

static struct {
    uint32_t pid;                      /* 0 = 這一格空著 */
    uint32_t cr3;
    uint32_t parent;                   /* 父行程的 pid（Step 20）：只有它能 wait；它先結束就改成 0 */
    int orphan;                        /* 1 = 父行程先走了，由 pid 0 的 process_reap_orphans 收 */
} procs[MAX_PROCS];

#define SLOT_RESERVED 0xFFFFFFFFu      /* process_spawn 先佔住、還沒填好的格子 */

static void user_entry(void) {
    enter_user(task_current()->arg, USER_STACK_TOP);   /* arg = ELF 的進入點；不會返回 */
}

int process_spawn(const char *name, uint32_t *pid) {
    struct fat_file f;
    if (fat_open(name, &f) != 0) {
        return PROC_NOT_FOUND;
    }
    int slot = -1;
    uint32_t irq = irq_save();         /* 找空格與佔住它之間不能被別的 task 插隊 */
    for (int i = 0; i < MAX_PROCS && slot < 0; i++) {
        if (procs[i].pid == 0) slot = i;
    }
    if (slot >= 0) {
        procs[slot].pid = SLOT_RESERVED;   /* 先佔住這一格 */
        procs[slot].orphan = 0;
    }
    irq_restore(irq);
    uint32_t pd = slot < 0 ? 0 : pd_create();
    if (!pd) {
        if (slot >= 0) procs[slot].pid = 0;
        return PROC_NO_MEMORY;
    }
    uint32_t entry, nseg;
    int r = elf_load(&f, pd, &entry, &nseg);
    if (r != 0) {
        pd_destroy(pd);                /* 載到一半失敗：已經配的頁一起還 */
        procs[slot].pid = 0;
        return r == ELF_NO_MEMORY ? PROC_NO_MEMORY : PROC_BAD_ELF;
    }
    vga_write("elf: ");
    vga_write(f.name);
    vga_write(": entry ");
    print_hex32(entry);
    vga_write(", ");
    print_dec(nseg);
    vga_write(nseg == 1 ? " PT_LOAD segment\n" : " PT_LOAD segments\n");

    struct task *t = task_spawn_in(f.name, user_entry, 1, pd, entry);
    if (!t) {
        procs[slot].pid = 0;
        pd_destroy(pd);
        return PROC_NO_MEMORY;
    }
    procs[slot].cr3 = pd;
    procs[slot].parent = task_current()->pid;
    procs[slot].pid = t->pid;          /* 最後才填 pid：填了之後 wait 才找得到它 */
    *pid = t->pid;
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
    if (slot < 0 || task_wait(pid, code) != 0) {
        return -1;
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

int process_exists(uint32_t pid) {
    for (int i = 0; i < MAX_PROCS; i++) {
        if (pid && procs[i].pid == pid) return 1;
    }
    return 0;
}

int process_run(const char *name, uint32_t *pid, int32_t *code) {
    int r = process_spawn(name, pid);
    if (r != 0) {
        return r;
    }
    return process_wait(*pid, code) == 0 ? 0 : PROC_NOT_FOUND;   /* 剛建好的行程找不到：不該發生 */
}
