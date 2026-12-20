/* =============================================================================
 * process.c — 執行內建的使用者程式（Step 15）
 * =============================================================================
 *  process_run 的五步：
 *    ① 替程式配頁、映射到 0x40000000 起（PG_USER | PG_WRITE），複製二進位，剩下的清 0（.bss 也在這裡）
 *    ② 使用者區最後一頁當堆疊
 *    ③ task_create 一個 joinable 的 task，它的進入函式用 enter_user 進 ring 3
 *    ④ task_wait：等它 exit（或出錯被殺），收走結束碼
 *    ⑤ 解除映射、還頁框
 * ========================================================================== */

#include "process.h"
#include "task.h"
#include "gdt.h"
#include "paging.h"
#include "pmm.h"

extern const uint8_t hello_start[], hello_end[];   /* user_blob.S */

static const struct user_prog progs[] = {
    { "hello", hello_start, hello_end },
};

#define MAX_PAGES 8                    /* 內建程式最多 32 KB */

static int busy;                       /* 使用者區正在用（只有一份頁表）*/

static int str_eq(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

const struct user_prog *user_prog_find(const char *name) {
    for (uint32_t i = 0; i < sizeof(progs) / sizeof(progs[0]); i++) {
        if (str_eq(progs[i].name, name)) {
            return &progs[i];
        }
    }
    return 0;
}

static void user_entry(void) {
    enter_user(USER_CODE_BASE, USER_STACK_PAGE + PAGE_SIZE);   /* 不會返回 */
}

int process_run(const struct user_prog *p, uint32_t *pid, int32_t *code) {
    uint32_t size = (uint32_t)(p->end - p->start);
    uint32_t pages = (size + PAGE_SIZE - 1) / PAGE_SIZE;
    uint32_t frames[MAX_PAGES + 1];
    uint32_t n = 0;
    int ret = -1;
    if (busy || pages == 0 || pages > MAX_PAGES) {
        return -1;
    }
    busy = 1;

    /* ①② 程式的頁與堆疊頁 */
    for (; n < pages + 1; n++) {
        uint32_t virt = n < pages ? USER_CODE_BASE + n * PAGE_SIZE : USER_STACK_PAGE;
        frames[n] = pmm_alloc_frame();
        if (!frames[n] || map_page(virt, frames[n], PG_WRITE | PG_USER) != 0) {
            if (frames[n]) pmm_free_frame(frames[n]);
            goto out;
        }
    }
    uint8_t *dst = (uint8_t *)USER_CODE_BASE;
    for (uint32_t i = 0; i < pages * PAGE_SIZE; i++) {
        dst[i] = i < size ? p->start[i] : 0;
    }
    uint8_t *stk = (uint8_t *)USER_STACK_PAGE;
    for (uint32_t i = 0; i < PAGE_SIZE; i++) {
        stk[i] = 0;                    /* 頁框可能還留著 kernel 或上一個程式的資料：不能讓它讀到 */
    }

    /* ③④ 進 ring 3、等它結束 */
    struct task *t = task_spawn(p->name, user_entry, 1);   /* joinable：結束之後先別回收，要收結束碼 */
    if (!t) {
        goto out;
    }
    *pid = t->pid;
    if (task_wait(*pid, code) == 0) {
        ret = 0;
    }
    task_yield();                      /* 結束碼收走了：讓 schedule 的 reap 現在就回收它的 PCB 與 kernel 堆疊 */

out:
    /* ⑤ 收回：n 是映射成功的頁數 */
    for (uint32_t i = 0; i < n; i++) {
        unmap_page(i < pages ? USER_CODE_BASE + i * PAGE_SIZE : USER_STACK_PAGE);
        pmm_free_frame(frames[i]);
    }
    busy = 0;
    return ret;
}
