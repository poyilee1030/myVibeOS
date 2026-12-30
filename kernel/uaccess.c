/* =============================================================================
 * uaccess.c — copy_from_user / copy_to_user（Step 18）
 * =============================================================================
 *  檢查交給 user_range_ok（paging.c），這裡只負責「檢查過了才複製」。
 *  CR0.WP 打開之後，就算這裡漏了 write 的檢查，kernel 寫唯讀頁也會 #PF（在 ring 0、整台停下）；
 *  兩層一起：軟體先擋下、回 -EFAULT，硬體是最後一道防線。
 * ========================================================================== */

#include "uaccess.h"
#include "paging.h"
#include "pmm.h"
#include "syscall_nr.h"

/* Step 36：先整段檢查（有一頁不合法就一個 byte 都不碰），再一頁一頁做：弄進來、抄完，才看下一頁。
 *  全部弄進來再抄的話，弄第二頁時可能把第一頁搬走。弄進來到抄完之間沒有會睡的事，也沒有人要頁框。 */
static uint32_t in_page(uint32_t uaddr, uint32_t left) {
    uint32_t room = PAGE_SIZE - (uaddr & (PAGE_SIZE - 1));
    return left < room ? left : room;
}

int copy_from_user(void *dst, uint32_t usrc, uint32_t len) {
    if (!user_range_ok(usrc, len, 0)) {
        return -EFAULT;
    }
    uint8_t *d = dst;
    while (len) {
        uint32_t n = in_page(usrc, len);
        if (user_page_in(usrc, 0) != 0) {
            return -EFAULT;                /* 位址是對的，但是硬碟讀不出來 */
        }
        const uint8_t *s = (const uint8_t *)usrc;
        for (uint32_t i = 0; i < n; i++) {
            d[i] = s[i];
        }
        d += n;
        usrc += n;
        len -= n;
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
    while (len) {
        uint32_t n = in_page(udst, len);
        if (user_page_in(udst, 1) != 0) {
            return -EFAULT;
        }
        uint8_t *d = (uint8_t *)udst;
        for (uint32_t i = 0; i < n; i++) {
            d[i] = s[i];
        }
        s += n;
        udst += n;
        len -= n;
    }
    return 0;
}
