/* =============================================================================
 * uaccess.h — kernel 讀寫使用者記憶體的唯一入口（Step 18）
 * =============================================================================
 *  system call 拿到的指標是使用者給的任何數字。kernel 不直接解參考它，一律經過這兩個函式：
 *    先檢查整段範圍（paging.c 的 user_range_ok：在目前的位址空間裡、每一頁都存在、都有 PG_USER；
 *    往使用者寫的那一邊還要 PG_WRITE），通過了才複製。不通過回 -EFAULT，一個 byte 都不碰。
 *
 *  「先檢查、再複製」成立的前提：檢查完到複製完之間，那幾頁不會被拿走。這裡只有一顆 CPU、
 *  使用者程式只有一條執行緒，在它的 system call 裡沒有人會改它的頁表，所以成立。
 *  多核心的 kernel（例如 Linux）改成直接複製、出 #PF 時查「修正表」跳到錯誤路徑。
 * ========================================================================== */
#ifndef UACCESS_H
#define UACCESS_H

#include "types.h"

int copy_from_user(void *dst, uint32_t usrc, uint32_t len);       /* 使用者 → kernel；0 或 -EFAULT */
int copy_to_user(uint32_t udst, const void *src, uint32_t len);   /* kernel → 使用者；0 或 -EFAULT */

#endif /* UACCESS_H */
