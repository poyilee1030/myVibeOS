/* =============================================================================
 * init.c — pid 0 變成 init（Step 21）
 * =============================================================================
 *  Unix 開機之後第一個使用者行程是 init（pid 1），它啟動登入程式與 shell，並且收所有的孤兒。
 *  myVibeOS 沒有另外一個 init 程式：kernel_main 本身（pid 0）在自我測試之後就做這件事。
 *
 *  兩件事不能少：
 *   ① shell 結束（打 exit，或在 ring 3 出錯被結束）之後要再啟動一個。不然沒有任何東西在讀鍵盤，
 *     機器看起來就當掉了。
 *   ② init 自己不能結束：它是 pid 0，排程器在沒有別的 task 可跑時就回到它（Step 13）。
 *     磁碟上沒有 shell 的話，印出原因，停在「收孤兒、hlt」的迴圈裡；記憶體或行程表一時不夠，就等一秒再試。
 *   ③ shell 一啟動就結束（壞掉的 SHELL.ELF）時，不要立刻重啟：每次之間至少隔一秒，不然畫面被洗掉、機器停不下來。
 *
 *  等 shell 的方式不是直接 process_wait（那會一直等到 shell 結束，中間不能收孤兒），而是
 *  「shell 還活著就收孤兒、讓出（沒有別人可跑才 hlt）」，它變成 zombie 之後才 process_wait 收它的結束碼。
 * ========================================================================== */

#include "init.h"
#include "process.h"
#include "task.h"
#include "vga.h"
#include "print.h"
#include "pit.h"
#include "io.h"

static void print_code(int32_t code) {
    if (code < 0) {
        vga_putchar('-');
        code = -code;
    }
    print_dec((uint32_t)code);
}

/* rest（Step 25）：有別人可跑就讓出，大家都睡著了才 hlt。之前每一輪都 hlt 到下一個中斷，
 * 別的 task 明明可以跑，也要先等 pid 0 醒來 */
static void rest(void) {
    uint32_t flags = irq_save();
    task_idle();
    irq_restore(flags);
}

/* 等 ticks 個 tick，等的空檔收孤兒 */
static void idle(uint32_t ticks) {
    uint32_t start = pit_ticks();
    while (pit_ticks() - start < ticks) {
        process_reap_orphans();
        rest();
    }
}

void init_run(void) {
    process_set_verbose(0);                  /* Step 24：開機測試結束，之後載入程式不再印「elf: …」 */
    for (;;) {
        uint32_t pid;
        int r = process_spawn(INIT_SHELL, 0, &pid);
        if (r == PROC_NOT_FOUND || r == PROC_BAD_ELF) {
            /* 磁碟上沒有能執行的 shell：再試也一樣。停在這裡（不能 return：pid 0 不能結束）*/
            vga_write("init: cannot start " INIT_SHELL "; nothing will read the keyboard\n");
            for (;;) {
                idle(PIT_HZ);
            }
        }
        if (r != 0) {
            /* 記憶體或行程表不夠：可能只是一時的（還在跑的孤兒佔著格子）。收孤兒、等一秒再試 */
            vga_write("init: no memory for " INIT_SHELL "; trying again in 1 s\n");
            idle(PIT_HZ);
            continue;
        }
        uint32_t started = pit_ticks();
        vga_write("init: started " INIT_SHELL " (pid ");
        print_dec(pid);
        vga_write(")\n");
        while (task_alive(pid)) {
            process_reap_orphans();          /* 等的空檔收孤兒（Step 20 在 kernel shell 的 wait_char 裡做）*/
            rest();
        }
        int32_t code = 0;
        if (process_wait(pid, &code) != 0) { /* 它已經是 zombie：不用等，收結束碼、回收 PCB、還頁 */
            vga_write("init: cannot collect the exit code of " INIT_SHELL "\n");
        }
        vga_write("init: " INIT_SHELL " (pid ");
        print_dec(pid);
        vga_write(") exited with code ");
        print_code(code);
        vga_write("; starting a new one\n");
        if (pit_ticks() - started < PIT_HZ) {
            /* 一啟動就結束（例如 shell 一開始就出錯）：每次重啟之間至少隔一秒，不要把畫面洗掉 */
            idle(PIT_HZ);
        }
    }
}
