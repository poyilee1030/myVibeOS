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
 *     啟動不了 shell 的話，印出原因，停在「收孤兒、hlt」的迴圈裡。
 *
 *  等 shell 的方式不是直接 process_wait（那會一直等到 shell 結束，中間不能收孤兒），而是
 *  「shell 還活著就收孤兒、hlt」，它變成 zombie 之後才 process_wait 收它的結束碼。
 * ========================================================================== */

#include "init.h"
#include "process.h"
#include "task.h"
#include "vga.h"
#include "print.h"

static void print_code(int32_t code) {
    if (code < 0) {
        vga_putchar('-');
        code = -code;
    }
    print_dec((uint32_t)code);
}

void init_run(void) {
    for (;;) {
        uint32_t pid;
        if (process_spawn(INIT_SHELL, &pid) != 0) {
            vga_write("init: cannot start " INIT_SHELL "; nothing will read the keyboard\n");
            for (;;) {
                process_reap_orphans();
                __asm__ volatile ("hlt");
            }
        }
        vga_write("init: started " INIT_SHELL " (pid ");
        print_dec(pid);
        vga_write(")\n");
        while (task_alive(pid)) {
            process_reap_orphans();          /* 等的空檔收孤兒（Step 20 在 kernel shell 的 wait_char 裡做）*/
            __asm__ volatile ("hlt");        /* 睡到下一個中斷；IRQ0 會把 CPU 換給 shell */
        }
        int32_t code = 0;
        process_wait(pid, &code);            /* 它已經是 zombie：不用等，收結束碼、回收 PCB、還頁 */
        vga_write("init: " INIT_SHELL " (pid ");
        print_dec(pid);
        vga_write(") exited with code ");
        print_code(code);
        vga_write("; starting a new one\n");
    }
}
