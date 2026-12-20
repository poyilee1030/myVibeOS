/* =============================================================================
 * process.h — 執行一個使用者程式：映射、複製、進 ring 3、等它結束、收回（Step 15）
 * =============================================================================
 *  這一步只有一份頁表，使用者區（0x40000000–0x403FFFFF）同一時間只能放一個程式。
 *  Step 17 才讓每個程式有自己的 page directory、從檔案系統載入 ELF。
 * ========================================================================== */
#ifndef PROCESS_H
#define PROCESS_H

#include "types.h"

#define USER_CODE_BASE  0x40000000u   /* 程式連結在這裡（user/user.ld）*/
#define USER_STACK_PAGE 0x403FF000u   /* 使用者區的最後一頁當堆疊；esp 從 0x40400000 往下長 */

struct user_prog {
    const char *name;
    const uint8_t *start, *end;       /* 平面二進位（.incbin 進來的）*/
};

const struct user_prog *user_prog_find(const char *name);
/* 跑完才返回：pid 與結束碼寫進 *pid、*code；0 = 成功，-1 = 沒有記憶體或使用者區正在用 */
int process_run(const struct user_prog *p, uint32_t *pid, int32_t *code);

#endif /* PROCESS_H */
