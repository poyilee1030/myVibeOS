/* =============================================================================
 * file.h — 開檔物件與每個行程的 fd 表（Step 19）
 * =============================================================================
 *  fd（file descriptor）是一個小整數，代表「這個行程開著的一個檔案」。kernel 在 struct process 裡放一張表：
 *      process->files[fd] → struct file（開檔物件：哪個檔案、讀到哪裡）
 *  0、1、2 是標準輸入、輸出、錯誤，一開始都指到主控台；Step 27 起它們也在表裡，換得掉。open 給最小的空號。
 *  使用者只拿得到數字，拿不到 kernel 的指標：每次呼叫 kernel 都重新查表、檢查範圍。
 * ========================================================================== */
#ifndef FILE_H
#define FILE_H

#include "types.h"
#include "fat.h"
#include "wait.h"

enum file_kind { FILE_CONSOLE, FILE_FAT, FILE_PIPE_READ, FILE_PIPE_WRITE, FILE_SOCKET, FILE_SCREEN, FILE_SHM, FILE_PTY_MASTER, FILE_PTY_SLAVE };

struct pipe;
struct socket;
struct shm;
struct pty;
struct tty;

struct file {                          /* 開檔物件，從 heap 拿（主控台那一個是靜態的）*/
    enum file_kind kind;               /* Step 27：fd 指到哪一種東西；讀寫照它分派 */
    int running;                       /* 1 = 有行程在執行它（file_run；Step 35）*/
    int append;                        /* 1 = 每次 write 都從檔尾寫起（O_APPEND；Step 37）*/
    uint32_t refs;                     /* 幾個人在用：fd（fork、dup2 之後共用同一個；Step 26），與對到它的 VMA（Step 35）*/
    struct fat_file f;                 /* FAT：哪一個檔案（名字、大小、第一個 cluster）*/
    uint32_t off;                      /* FAT：目前讀到哪裡，read 讀多少就往前推多少 */
    struct file *next_open;            /* FAT：所有開著的檔案串在一起（Step 38）*/
    struct mutex pos;                  /* FAT：一次 read 或 write 從頭到尾拿著，off 不會被插隊（Step 35）*/
    union {
        struct pipe *pipe;             /* pipe 的某一端 */
        struct socket *sock;           /* Step 32 */
        struct shm *shm;               /* Step 55 */
        struct pty *pty;               /* Step 56 */
    };
};

struct process;
struct task;
struct screeninfo;

/* 下面三個回傳 0 以上 = 成功（open 回 fd、read 回讀了幾個 byte）；負數 = -errno */
int  file_open(struct task *t, const char *name, uint32_t flags); /* name 已經在 kernel 裡；flags：O_CREATE、O_TRUNC、O_APPEND（Step 23、37）*/
int  file_read(struct task *t, int fd, uint32_t ubuf, uint32_t len);   /* ubuf 是使用者的位址 */
int  file_write(struct task *t, int fd, uint32_t ubuf, uint32_t len);  /* Step 23：寫穿到硬碟 */
int  file_lseek(struct task *t, int fd, int32_t off, uint32_t whence);  /* Step 37：移動位移；回新的位移 */
int  file_rename(const char *from, const char *to);         /* 換名字；兩邊有一邊開著就 -EBUSY（Step 57）*/
int  file_unlink(const char *name);                                     /* Step 23：開著的不准刪（-EBUSY）*/
int  file_mkdir(const char *path);                                      /* Step 38：目錄 */
int  file_rmdir(const char *path);                                      /* 有人的目前目錄在這裡：-EBUSY */
int  file_chdir(const char *path);
int  file_getcwd(char *buf, uint32_t max);                              /* buf 在 kernel 裡 */
int  file_readdir(const char *path, uint32_t index, struct fat_file *f);   /* 有 1、沒有了 0 */
int  file_close(struct task *t, int fd);
void file_share(struct process *to, const struct process *from, int n);   /* 抄前 n 個 fd：同一個開檔物件，多一個人用。fork 全部，spawn 只有 0–2（Step 27）*/
void file_close_all(struct process *p);                             /* 行程結束：關掉全部 */
void file_init(struct process *p);                                  /* pid 0：fd 0–2 指到主控台（Step 27）*/
int  file_is_pipe(struct task *t, int fd);                  /* 這個 fd 是一條 pipe 的一端嗎（Step 43）*/
int  file_pipe(struct task *t, int fds[2]);                       /* 建一條 pipe、佔兩個 fd；0 或 -errno */
int  file_socket(struct task *t, int kind, uint32_t timeout_ms);  /* Step 32：開一個 socket、佔一個 fd；回 fd 或 -errno */
int  file_connect(struct task *t, int fd, uint32_t ip, uint32_t port);
int  file_bind(struct task *t, int fd, uint32_t port);   /* Step 48 */
int  file_listen(struct task *t, int fd, uint32_t most);
int  file_accept(struct task *t, int fd);                /* 新的 fd，或 -errno */
int  file_dup2(struct task *t, int from, int to);                 /* 讓 to 指到 from 指的東西（to 原本開著就先關）；回 to */

/* Step 35：不經過 fd 用一個檔案：載入程式、mmap */
struct file *file_new(const char *name, uint32_t flags, int *err);  /* 開檔物件，refs = 1；失敗回 0，*err 是 -errno */
void file_run(struct file *f);                                     /* 要執行它了：到 f 關掉為止，別人不能寫這個檔案 */
void file_hold(struct file *f);                                    /* 多一個人用 */
void file_put(struct file *f);                                     /* 少一個人用；最後一個走了才真的關 */
int  file_read_at(struct file *f, uint32_t off, void *buf, uint32_t len);   /* 從 off 讀進 kernel 的緩衝區，不動 f->off。讀了幾個，壞了 -1 */
int  file_screen(struct task *t, struct screeninfo *info, uint8_t *font);   /* Step 52：換成圖形模式，佔一個 fd；回 fd 或 -errno */
int  file_pty(struct task *t, int fds[2]);                  /* Step 56：一對，佔兩個 fd：終端機那一頭、程式那一頭；0 或 -errno */
int  file_has_pty(const struct process *p, const struct pty *pty);   /* 它拿著程式那一頭嗎 */
struct tty *file_tty(const struct process *p);             /* 它的終端機：fd 0、1、2 裡第一個 pty，都不是就是主控台 */
void file_say(const struct process *p, const char *s);     /* 它在 pty 裡的話，印在那裡；在主控台就什麼都不做 */
int  file_shm(struct task *t, uint32_t size);               /* Step 55：一塊共用記憶體，佔一個 fd；回 fd 或 -errno */
int  file_ready(struct task *t, int fd, int want);          /* want 裡哪些現在不用等；沒開著的 fd 是 POLL_BAD（poll.c；Step 55）*/
int  file_has_screen(const struct process *p);              /* 它拿著畫面嗎：fd 或 mmap（Step 53）*/
int  file_to_map(struct task *t, int fd, struct file **f, uint32_t *size);  /* fd 是硬碟上的檔案嗎：0 或 -errno；size 是現在的大小。成功時多拿了一份參考，用完要 file_put（Step 49）*/

#endif /* FILE_H */
