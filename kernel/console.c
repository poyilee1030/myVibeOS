/* =============================================================================
 * console.c — 主控台當成一個檔案：讀是鍵盤，寫是螢幕（Step 27 從 syscall.c 搬出來）
 * =============================================================================
 *  Step 26 之前 sys_read、sys_write 自己認得 fd 0、1、2。Step 27 起它們是 fd 表裡的一般項目，
 *  指到一個種類是「主控台」的開檔物件，file.c 照種類分派到這裡。
 * ========================================================================== */

#include "console.h"
#include "keyboard.h"
#include "paging.h"
#include "pmm.h"
#include "syscall_nr.h"
#include "uaccess.h"
#include "vga.h"

int console_write(uint32_t buf, uint32_t len) {
    if (len > 4096) {
        return -EINVAL;
    }
    /* Step 18：一段一段抄進 kernel 堆疊上的緩衝區再印，不直接讀使用者的記憶體。
     * 每一段不跨頁，所以中途抄不到的那一段一定從壞的那一頁開始：回傳已經寫出去的數量（壞頁之前的 bytes 都印了），
     * 一個都沒寫才回 -EFAULT（和 Linux 一樣）。 */
    char chunk[128];
    if (len == 0) {
        return copy_from_user(chunk, buf, 0) ? -EFAULT : 0;   /* 長度 0 也要求指標本身合理（和 Step 15 一樣）*/
    }
    uint32_t done = 0;
    while (done < len) {
        uint32_t n = len - done < sizeof chunk ? len - done : sizeof chunk;
        uint32_t room = PAGE_SIZE - ((buf + done) & 0xFFF);    /* 每段不跨頁：抄不到的那一段正好從壞的那一頁開始 */
        if (n > room) {
            n = room;
        }
        if (copy_from_user(chunk, buf + done, n) != 0) {
            return done ? (int)done : -EFAULT;
        }
        for (uint32_t i = 0; i < n; i++) {
            vga_putchar(chunk[i]);
        }
        done += n;
    }
    return (int)len;
}

/* 讀主控台 = 讀鍵盤。沒有按鍵就等。Step 25 起睡在鍵盤的 wait queue 上，IRQ1 收到按鍵時叫醒（之前是每個中斷醒來看一次）。
 *  system call 進來時中斷是關的（interrupt gate），所以「檢查完沒有按鍵」和「睡下去」之間不會漏掉 IRQ1；
 *  睡著時換成別的 task，中斷跟著它開回來。只按 Shift 之類翻不出字元的，醒來看一下、再睡。
 *  有按鍵之後，把緩衝區裡現有的都拿走（最多 len 個、到 Enter 為止），不等湊滿 len：使用者要的是「有什麼就先給我」。 */
int console_read(uint32_t ubuf, uint32_t len) {
    uint32_t most = len < 64 ? len : 64;   /* 這一次最多交出去的字數 */
    if (!user_range_ok(ubuf, most, 1)) {
        return -EFAULT;                /* 先確定放得下，才從鍵盤緩衝區拿：拿了就放不回去 */
    }
    if (len == 0) {
        return 0;
    }
    int c;
    for (;;) {
        if (user_pages_in(ubuf, most, 1) != 0) {
            return -EFAULT;            /* 每次醒來都再看：睡著的時候，別條執行緒可能把這一塊 munmap 掉了（Step 49）*/
        }
        if ((c = keyboard_getchar()) >= 0) {
            break;
        }
        if (keyboard_wait() != 0) {
            return -EINTR;             /* Step 28 */
        }
    }
    char buf[64];
    uint32_t n = 0;
    buf[n++] = (char)c;
    /* Step 21：拿到 Enter 就停（終端機的「一行一行」模式）。後面的按鍵留在緩衝區給下一次 read，
     * 可能是別的程式：shell 讀完「run echoline」那一行之後，接著打的字是 echoline 的 */
    while (n < len && n < sizeof buf && buf[n - 1] != '\n' && (c = keyboard_getchar()) >= 0) {
        buf[n++] = (char)c;
    }
    return copy_to_user(ubuf, buf, n) == 0 ? (int32_t)n : -EFAULT;
}
