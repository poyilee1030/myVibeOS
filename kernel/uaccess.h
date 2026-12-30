/* =============================================================================
 * uaccess.h — kernel 讀寫使用者記憶體的唯一入口（Step 18）
 * =============================================================================
 *  system call 拿到的指標是使用者給的任何數字。kernel 不直接解參考它，一律經過這兩個函式：
 *    先檢查整段範圍（paging.c 的 user_range_ok：在目前的位址空間裡，每一頁 ring 3 都可以這樣用）。
 *    不通過回 -EFAULT，一個 byte 都不碰。
 *    通過了才一頁一頁做：這一頁弄進記憶體、抄完，再看下一頁（Step 36）。
 *
 *  「弄進來、再抄」成立的前提：這兩步之間那一頁不會被拿走。中間沒有會睡的事，也沒有人要頁框，
 *  而且只有一顆 CPU，所以成立。整段先弄進來就不成立：弄第二頁時可能把第一頁搬走。
 *  多核心的 kernel（例如 Linux）改成直接複製、出 #PF 時查「修正表」跳到錯誤路徑。
 * ========================================================================== */
#ifndef UACCESS_H
#define UACCESS_H

#include "types.h"

int copy_from_user(void *dst, uint32_t usrc, uint32_t len);       /* 使用者 → kernel；0 或 -EFAULT */
int copy_to_user(uint32_t udst, const void *src, uint32_t len);   /* kernel → 使用者；0 或 -EFAULT */

/* 使用者的字串（以 0 結尾）→ kernel 的 dst（Step 19）。最多看 max 個 byte（含結尾的 0）：
 * 回傳字串長度；途中碰到不能讀的頁 -EFAULT；max 個 byte 裡沒有 0 -ENAMETOOLONG。
 * 長度事先不知道，不能先檢查「整段」：一個 byte 一個 byte 檢查、複製，碰到 0 就停。 */
int copy_str_from_user(char *dst, uint32_t usrc, uint32_t max);

#endif /* UACCESS_H */
