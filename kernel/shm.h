/* =============================================================================
 * shm.h — 共用記憶體：頁框由一個 fd 拿著（Step 55）
 * ========================================================================== */
#ifndef SHM_H
#define SHM_H

#include "types.h"

struct shm {
    uint32_t size;                  /* 程式要的 bytes */
    uint32_t pages;
    uint32_t frame[];               /* 每一頁在哪個頁框：建的時候就全部配好、清成 0 */
};

int  shm_create(uint32_t size, struct shm **out);   /* 0、-EINVAL（0 或太大）、-ENOMEM */
void shm_free(struct shm *s);                       /* 最後一個 fd 與最後一段映射都走了（file_put）*/

#endif /* SHM_H */
