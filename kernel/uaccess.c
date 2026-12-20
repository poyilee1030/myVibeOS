/* =============================================================================
 * uaccess.c — copy_from_user / copy_to_user（Step 18）
 * =============================================================================
 *  檢查交給 user_range_ok（paging.c），這裡只負責「檢查過了才複製」。
 *  CR0.WP 打開之後，就算這裡漏了 write 的檢查，kernel 寫唯讀頁也會 #PF（在 ring 0、整台停下）；
 *  兩層一起：軟體先擋下、回 -EFAULT，硬體是最後一道防線。
 * ========================================================================== */

#include "uaccess.h"
#include "paging.h"
#include "syscall_nr.h"

int copy_from_user(void *dst, uint32_t usrc, uint32_t len) {
    if (!user_range_ok(usrc, len, 0)) {
        return -EFAULT;
    }
    const uint8_t *s = (const uint8_t *)usrc;
    uint8_t *d = dst;
    for (uint32_t i = 0; i < len; i++) {
        d[i] = s[i];
    }
    return 0;
}

int copy_str_from_user(char *dst, uint32_t usrc, uint32_t max) {
    for (uint32_t i = 0; i < max; i++) {
        if (copy_from_user(&dst[i], usrc + i, 1) != 0) {   /* 每個 byte 都查：字串可能跨進壞頁 */
            return -EFAULT;
        }
        if (dst[i] == 0) {
            return (int)i;
        }
    }
    return -ENAMETOOLONG;
}

int copy_to_user(uint32_t udst, const void *src, uint32_t len) {
    if (!user_range_ok(udst, len, 1)) {   /* 往使用者寫：每一頁都要可寫 */
        return -EFAULT;
    }
    const uint8_t *s = src;
    uint8_t *d = (uint8_t *)udst;
    for (uint32_t i = 0; i < len; i++) {
        d[i] = s[i];
    }
    return 0;
}
