/* =============================================================================
 * file.h — 開檔物件與每個行程的 fd 表（Step 19）
 * =============================================================================
 *  fd（file descriptor）是一個小整數，代表「這個行程開著的一個檔案」。kernel 在 PCB 裡放一張表：
 *      task->files[fd] → struct file（開檔物件：哪個檔案、讀到哪裡）
 *  0、1、2 是主控台（標準輸入、輸出、錯誤），不在表裡；open 從 FD_FIRST 起給最小的空號。
 *  使用者只拿得到數字，拿不到 kernel 的指標：每次呼叫 kernel 都重新查表、檢查範圍。
 * ========================================================================== */
#ifndef FILE_H
#define FILE_H

#include "types.h"
#include "fat.h"

#define FD_FIRST 3                     /* 0、1、2 是主控台 */

struct file {                          /* 開檔物件，從 heap 拿 */
    struct fat_file f;                 /* 哪一個檔案（名字、大小、第一個 cluster）*/
    uint32_t refs;                     /* 幾個 fd 指著它：fork 之後父子共用同一個（Step 26）*/
    uint32_t off;                      /* 目前讀到哪裡：read 讀多少就往前推多少 */
};

struct task;

/* 下面三個回傳 0 以上 = 成功（open 回 fd、read 回讀了幾個 byte）；負數 = -errno */
int  file_open(struct task *t, const char *name, uint32_t flags); /* name 已經在 kernel 裡；Step 23：flags 可以是 O_CREATE */
int  file_read(struct task *t, int fd, uint32_t ubuf, uint32_t len);   /* ubuf 是使用者的位址 */
int  file_write(struct task *t, int fd, uint32_t ubuf, uint32_t len);  /* Step 23：寫穿到硬碟 */
int  file_unlink(const char *name);                                     /* Step 23：開著的不准刪（-EBUSY）*/
int  file_close(struct task *t, int fd);
void file_share_all(struct task *to, const struct task *from);     /* fork：fd 表照抄，每個開檔物件多一個人用（Step 26）*/
void file_close_all(struct task *t);                              /* 行程結束：關掉全部 */
uint32_t file_count(const struct task *t);                        /* 開著幾個（觀察用）*/

#endif /* FILE_H */
