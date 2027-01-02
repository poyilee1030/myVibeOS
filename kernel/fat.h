/* =============================================================================
 * fat.h — FAT12 驅動（Step 16 唯讀；Step 23 起可以寫；Step 38 子目錄與路徑）
 * =============================================================================
 *  Step 23 起可以寫：建檔、寫入、刪檔。下面一層是 disk_read（以磁區為單位；Step 22 起是 ATA 硬碟），上面一層是 readdir 與 open / read
 *  （Step 17 起 ELF 檔也經過它讀進來）。
 *  Step 38：收路徑的函式第一個參數 cwd 是「從哪個目錄走起」，「/」開頭的路徑不看它。
 *  一個目錄用它的第一個 cluster 代表，0 = 根目錄。錯誤一律是負的 errno。
 * ========================================================================== */
#ifndef FAT_H
#define FAT_H

#include "types.h"
#include "wait.h"

#define FAT_EOC  0xFF8                 /* FAT12 的項目 ≥ 0xFF8：這是檔案的最後一個 cluster */

#define FAT_ATTR_DIR 0x10

struct fat_file {
    char     name[13];                 /* "NOTES.TXT"（8.3 去掉填充的空白，最多 12 個字 + 0）*/
    uint32_t size;                     /* bytes */
    uint16_t cluster;                  /* 第一個 cluster；大小 0 的檔案是 0 */
    uint8_t  attr;                     /* 屬性：FAT_ATTR_DIR = 是目錄（Step 38）*/
    uint16_t dir;                      /* 在哪個目錄裡：它的第一個 cluster，0 = 根目錄（Step 38）*/
    uint16_t entry;                    /* 那個目錄的第幾項（Step 23；寫入時要回去改大小與第一個 cluster）*/
};

/* Step 25：fat.c 的磁區緩衝區與記憶體裡的 FAT 是大家共用的，一次只能有一個 task 在用。
 *  鎖在「外面一層」拿（file.c、sys_readdir），fat.c 自己不拿。拿著它的時候不可以碰使用者的記憶體（Step 35）：
 *  那一頁可能是還沒讀進來的檔案，#PF 會回頭來拿同一把鎖。
 *  開機測試只有 pid 0 一個 task 在用 FAT，直接呼叫、不拿鎖。 */
extern struct mutex fat_lock;

int      fat_mount(void);                                  /* 檢查 BPB、讀進 FAT。成功 0，不認得就 -1 */
int      fat_dir(uint16_t dir, uint32_t index, struct fat_file *f);   /* 目錄 dir 的第 index 項（從 0 起），含 . 與 ..。有 1、沒有了 0、讀不出來 -EIO */
int      fat_open(uint16_t cwd, const char *path, struct fat_file *f);
                                                           /* 找檔案或目錄，不分大小寫。找到 0、沒有 -ENOENT、讀不出來 -EIO（不知道有沒有，不能當成沒有）*/
int      fat_path(uint16_t dir, char *out, uint32_t max);  /* 目錄 dir 的完整路徑（Step 38）。回傳幾個字；放不下 -ERANGE */
int      fat_read(const struct fat_file *f, uint32_t off, void *buf, uint32_t len);
                                                           /* 從 off 起讀最多 len bytes，回傳讀了幾個；FAT 壞了 -1 */
uint16_t fat_next(uint16_t cluster);                       /* FAT 裡這個 cluster 的下一個 */

/* Step 23：寫入。都是「寫穿」：回傳的時候已經在硬碟上，斷電也在。Step 39：每一個動作不是全有就是全無 */
int      fat_create(uint16_t cwd, const char *path, struct fat_file *f);   /* 建檔；已經有就清成 0 bytes */
int      fat_mkdir(uint16_t cwd, const char *path);        /* 建一個空的目錄（Step 38）*/
int      fat_rmdir(uint16_t cwd, const char *path);        /* 刪掉一個空的目錄（Step 38）；有沒有人在裡面由呼叫的人看 */
int      fat_write(struct fat_file *f, uint32_t off, const void *buf, uint32_t len);
                                                           /* 從 off（≤ 大小）起寫 len bytes，需要就配 cluster。回傳寫了幾個；一個都沒寫成 -1 */
int      fat_unlink(uint16_t cwd, const char *path);       /* 刪檔：目錄項標成刪除、cluster 還回去 */
int      fat_rename(uint16_t cwd, const char *from, const char *to);   /* 同一個目錄裡換名字；to 已經是檔案就換掉它（Step 57）*/
int      fat_refresh(struct fat_file *f);                  /* 從目錄項重新讀大小與第一個 cluster（別的 fd 可能改過）*/
uint32_t fat_cluster_bytes(void);                          /* 一個 cluster 幾個 bytes */
int      fat_copies_agree(void);                           /* 硬碟上每一份 FAT 都和記憶體裡的一樣：1 */
uint32_t fat_free_clusters(void);                          /* FAT 裡值是 0 的 cluster 有幾個 */

#endif /* FAT_H */
