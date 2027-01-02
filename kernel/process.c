/* =============================================================================
 * process.c — 執行使用者程式（Step 15 起；Step 17：ELF 與各自的位址空間）
 * =============================================================================
 *  Step 15 的版本只有一份頁表：程式編在 kernel 裡，複製到 0x40000000，同一時間只能跑一個。
 *  Step 17 起每個行程有自己的 page directory：0x40000000 這個虛擬位址在每個行程裡指向不同的頁框，
 *  schedule 換 task 時換 CR3（task_pd：行程的 vm->pd）。kernel 的區域每一份都一樣，所以 system call、中斷照樣能用。
 * ========================================================================== */

#include "process.h"
#include "task.h"
#include "gdt.h"
#include "paging.h"
#include "elf.h"
#include "file.h"
#include "io.h"
#include "print.h"
#include "vga.h"
#include "heap.h"
#include "pmm.h"
#include "isr.h"
#include "syscall_nr.h"
#include "vm.h"

static struct process *procs[MAX_PROCS];   /* 使用者行程都在這裡，從建立到被 wait。kernel thread 的不在 */

struct process *process_at(uint32_t i) {
    return procs[i];
}

struct process *process_new(struct vm *vm) {
    struct process *p = kmalloc(sizeof *p), *me = task_current()->proc;
    if (p) {
        *p = (struct process){ .vm = vm, .pgid = me->pgid, .cwd = me->cwd };   /* 目錄不會剛好被刪掉：建立它的人還在那裡 */
    }
    return p;
}

void process_put(struct process *p) {
    if (--p->refs == 0) {
        file_close_all(p);             /* kernel thread 被 task_kill 殺掉的，走到這裡才關 */
        kfree(p);
    }
}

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
static int load(struct file *f, const char *name, struct vm *vm,
                const struct exec_args *args, struct elf_image *img) {
    if (args && args->argc) {
        return elf_load(f, vm, args, img);
    }
    struct exec_args *own = kmalloc(sizeof *own);
    if (!own) {
        return ELF_NO_MEMORY;
    }
    own->argc = own->len = 0;
    args_add(own, name);               /* 路徑最多 64 個字：放得下 */
    int r = elf_load(f, vm, own, img);
    kfree(own);
    return r;
}

/* load_image：找檔案、建一份新的位址空間、登記進去。spawn 與 exec 都要。
 *  Step 35 起不用整段拿著 fat_lock：開檔物件（之後是 VMA 握著的那幾份參考）在，檔案就刪不掉、也清不空。
 *  成功時 u 填好；失敗時什麼都沒留下（配到一半的頁都還了）。 */
static int load_image(const char *name, const struct exec_args *args, struct fat_file *ff, struct user_image *u) {
    struct elf_image img;
    int err;
    struct file *f = file_new(name, 0, &err);
    if (!f) {
        return err;
    }
    *ff = f->f;
    file_run(f);                       /* 先標再讀：從看標頭到跑完，內容不能變 */
    u->vm = vm_create();
    int r = u->vm ? load(f, name, u->vm, args, &img) : ELF_NO_MEMORY;
    if (r != 0) {
        if (u->vm) vm_destroy(u->vm);
        r = r == ELF_NO_MEMORY ? PROC_NO_MEMORY : PROC_BAD_ELF;
    }
    file_put(f);                       /* 每一格 VMA 各有自己的一份參考，這一份用完了 */
    if (r != 0) {
        return r;
    }
    u->eip = img.entry;
    u->esp = img.esp;
    if (verbose) {
        vga_write("elf: ");
        vga_write(ff->name);
        vga_write(": entry ");
        print_hex32(img.entry);
        vga_write(", ");
        print_dec(img.segments);
        vga_write(img.segments == 1 ? " PT_LOAD segment\n" : " PT_LOAD segments\n");
    }
    return 0;
}

/* 建一個子行程、佔住行程表的一格；滿了或 heap 不夠回 0。號碼等它的第一個 task 上環時才有，在那之前誰也找不到它。
 *  找空格與佔住它之間不能被別的 task 插隊 */
static struct process *enlist(struct vm *vm) {
    uint32_t irq = irq_save();
    struct process *p = 0;
    int slot = 0;
    while (slot < MAX_PROCS && procs[slot]) slot++;
    if (slot < MAX_PROCS && (p = process_new(vm)) != 0) {
        p->parent = task_current()->proc->pid;
        p->refs = 1;
        procs[slot] = p;
    }
    irq_restore(irq);
    return p;
}

static void unlist(const struct process *p) {
    for (int i = 0; i < MAX_PROCS; i++) {
        if (procs[i] == p) procs[i] = 0;
    }
}

/* 從行程表拿掉、位址空間拆掉。它的 task 都不會再跑了（或從來沒有過），CR3 不會再指向這一份 */
static void drop(struct process *p) {
    unlist(p);
    if (p->vm) vm_destroy(p->vm);
    process_put(p);
}

int process_spawn(const char *name, const struct exec_args *args, uint32_t *pid) {
    struct fat_file f;
    struct user_image u;
    int r = load_image(name, args, &f, &u);
    if (r != 0) {
        return r;                      /* 先看檔案：行程表滿的時候，沒有這個檔案還是回「沒有這個檔案」 */
    }
    struct process *p = enlist(u.vm);
    if (!p) {
        vm_destroy(u.vm);
        return PROC_NO_MEMORY;
    }
    uint32_t irq = irq_save();         /* 子行程一上環就可能跑完：抄下號碼之前不能換人 */
    struct task *t = task_spawn_in(f.name, user_entry, 1, p, &u);
    if (t) *pid = t->pid;
    irq_restore(irq);
    if (!t) {
        drop(p);
        return PROC_NO_MEMORY;
    }
    return 0;
}

/* Step 26：位址空間抄一份映射（頁框共用），task 抄一份現場。子行程與父行程的差別只有 pid 與 fork 的回傳值 */
int32_t process_fork(const struct regs *r) {
    struct process *me = task_current()->proc;
    struct process *p = me->vm ? enlist(0) : 0;     /* kernel thread 沒有自己的位址空間：沒有東西可以複製 */
    if (!p) {
        return -ENOMEM;
    }
    struct task *t = (p->vm = vm_fork(me->vm)) != 0 ? task_fork(r, p) : 0;
    if (!t) {
        drop(p);
        return -ENOMEM;
    }
    return (int32_t)t->pid;
}

/* Step 26：新的位址空間整個載好了，才換過去、拆掉舊的。順序反過來的話，檔案一有問題，舊的程式已經回不去了。
 *  pid、父行程、fd 表都不動 */
int process_exec(const char *name, const struct exec_args *args, struct regs *r) {
    struct fat_file f;
    struct user_image u;
    struct vm *old = task_current()->proc->vm;
    if (!old) {
        return PROC_NO_MEMORY;
    }
    struct task *me = task_current();
    struct process *p = me->proc;
    int e = load_image(name, args, &f, &u);
    if (e != 0) {
        return e;
    }
    /* Step 49：別條還在跑舊的程式，要先讓它們都走。這是最後一個會失敗的地方：走了就回不來了。
     *  載入的時候睡過，別條可能也在 exec、或已經叫整個行程結束 */
    if (!must_leave(me) && p->threads > 1) {
        task_end_others(me);
        while (p->threads > 1) sleep_on(&p->exited);
    }
    if (must_leave(me)) {
        vm_destroy(u.vm);
        return -EINTR;                 /* 回到門口就結束 */
    }
    p->ending = 0;
    p->stays = 0;
    task_release(p);
    task_reap();
    me->pid = p->pid;                  /* 剩下的這一條就是第一條了 */
    task_exec(f.name, &u);
    vm_destroy(old);
    r->edi = r->esi = r->ebp = r->ebx = r->edx = r->ecx = r->eax = 0;   /* 新程式不該看到舊程式留在暫存器裡的東西 */
    r->ds = r->es = r->fs = r->gs = 0x23;   /* 段暫存器也是：舊程式可能改過（和 enter_user 一樣的值）*/
    r->eip = u.eip;
    r->useresp = u.esp;
    r->eflags = 0x202;                 /* IF = 1，其他（方向旗標、進位……）回到剛開始的樣子 */
    return 0;
}

static struct process *by_pid(uint32_t pid) {
    for (int i = 0; i < MAX_PROCS; i++) {
        if (pid && procs[i] && procs[i]->pid == pid) return procs[i];
    }
    return 0;
}

/* Step 49：等的是「最後一條也走了」。醒來要從頭找：兩條執行緒可以等同一個子行程，先醒的那一條已經把它收走了 */
int process_wait(uint32_t pid, int32_t *code) {
    struct process *p;
    uint32_t irq = irq_save();
    while ((p = by_pid(pid)) != 0 && p->parent == task_current()->proc->pid && p->threads) {
        int e = sleep_on_intr(&p->exited);
        if (e != 0) {
            irq_restore(irq);
            return e;                  /* 等到一半收到 signal -EINTR：行程還在表裡 */
        }
    }
    if (!p || p->parent != task_current()->proc->pid) {
        irq_restore(irq);
        return -1;                     /* Step 20：只能等自己的子行程 */
    }
    *code = p->exit_code;
    unlist(p);                         /* 先從表裡拿掉：下面會讓出 CPU，別條這時找不到它，不會收第二次 */
    task_release(p);
    irq_restore(irq);
    task_yield();                      /* 讓 schedule 的 reap 現在就回收它的 PCB 與 kernel 堆疊 */
    drop(p);
    return 0;
}

void process_exited(uint32_t pid) {
    uint32_t irq = irq_save();
    for (int i = 0; i < MAX_PROCS; i++) {
        if (procs[i] && procs[i]->parent == pid && pid != 0) {
            procs[i]->parent = 0;      /* 孤兒：交給 pid 0（Unix 交給 init）*/
            procs[i]->orphan = 1;
        }
    }
    irq_restore(irq);
}

/* process_reap_orphans：pid 0 定期呼叫（Step 21 起是 init 等 shell 的迴圈裡、開機測試裡）。已經結束的孤兒才收：
 *  它是 zombie，process_wait 不用等就拿到結束碼、回收 PCB、還頁。還在跑的下一次再看。
 *  只收「孤兒」，不收 pid 0 自己 spawn、還打算自己 wait 的子行程。 */
void process_reap_orphans(void) {
    for (int i = 0; i < MAX_PROCS; i++) {
        uint32_t irq = irq_save();
        uint32_t pid = procs[i] && procs[i]->orphan && !procs[i]->threads ? procs[i]->pid : 0;
        irq_restore(irq);
        if (pid) {
            int32_t code;
            process_wait(pid, &code);
        }
    }
}

int process_is_child(uint32_t pid) {
    struct process *p = by_pid(pid);
    return p && p->parent == task_current()->proc->pid;
}

int process_exists(uint32_t pid) {
    return by_pid(pid) != 0;
}

int process_run(const char *name, const struct exec_args *args, uint32_t *pid, int32_t *code) {
    int r = process_spawn(name, args, pid);
    if (r != 0) {
        return r;
    }
    return process_wait(*pid, code) == 0 ? 0 : PROC_NOT_FOUND;   /* 剛建好的行程找不到：不該發生 */
}
