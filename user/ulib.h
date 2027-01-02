/* =============================================================================
 * ulib.h — 使用者程式的小函式庫：system call 的包裝與印數字（Step 15）
 * =============================================================================
 *  沒有 libc。每個 system call 就是一條 int 0x80：號碼放 eax、參數放 ebx、ecx、edx，
 *  回傳值從 eax 拿（負數 = -errno）。號碼與錯誤碼來自 kernel/syscall_nr.h（編譯時 -Ikernel）。
 * ========================================================================== */
#ifndef ULIB_H
#define ULIB_H

#include "syscall_nr.h"

/* 參數用 long：在 i386 上和 int 一樣大；tests/user/ 在主機（64 位元）上跑這些程式時，指標才放得下 */
#ifdef HOST_TEST
int syscall3(int n, long a, long b, long c);              /* 假的 kernel：tests/user/test_user.c */
#else
static inline int syscall3(int n, long a, long b, long c) {
    int ret;
    __asm__ volatile ("int $0x80" : "=a"(ret) : "a"(n), "b"(a), "c"(b), "d"(c) : "memory");
    return ret;
}
#endif

static inline int write(int fd, const char *buf, int len) { return syscall3(SYS_WRITE, fd, (long)buf, len); }
static inline int getpid(void)                            { return syscall3(SYS_GETPID, 0, 0, 0); }
static inline int yield(void)                             { return syscall3(SYS_YIELD, 0, 0, 0); }
static inline int open(const char *name)                  { return syscall3(SYS_OPEN, (long)name, 0, 0); }   /* Step 19 */
static inline int read(int fd, char *buf, int len)        { return syscall3(SYS_READ, fd, (long)buf, len); }
static inline int close(int fd)                           { return syscall3(SYS_CLOSE, fd, 0, 0); }
static inline int spawn(const char *name)                 { return syscall3(SYS_SPAWN, (long)name, 0, 0); }   /* Step 20 */
static inline int wait(int pid, int *code)                { return syscall3(SYS_WAIT, pid, (long)code, 0); }
static inline int readdir(const char *path, int i, struct dirent *d) { return syscall3(SYS_READDIR, (long)path, i, (long)d); }   /* Step 21、38 */
static inline int sysinfo(struct sysinfo *info)           { return syscall3(SYS_SYSINFO, (long)info, 0, 0); }
static inline int ps(struct psent *list, int max)         { return syscall3(SYS_PS, (long)list, max, 0); }
static inline int reboot(void)                            { return syscall3(SYS_REBOOT, 0, 0, 0); }
static inline int creat(const char *name)                 { return syscall3(SYS_OPEN, (long)name, O_CREATE | O_TRUNC, 0); }   /* Step 23 */
/* Step 37：append 開來接在後面寫（沒有就建）；lseek 移動位移，回傳新的位移 */
static inline int append(const char *name)                { return syscall3(SYS_OPEN, (long)name, O_CREATE | O_APPEND, 0); }
static inline int lseek(int fd, int off, int whence)      { return syscall3(SYS_LSEEK, fd, off, whence); }
static inline int unlink(const char *name)                { return syscall3(SYS_UNLINK, (long)name, 0, 0); }
static inline int rename(const char *from, const char *to) { return syscall3(SYS_RENAME, (long)from, (long)to, 0); }   /* Step 57 */
/* Step 38：目錄。每個收檔名的地方都可以給路徑：「/」開頭從根目錄走起，不然從目前的目錄 */
static inline int mkdir(const char *path)                 { return syscall3(SYS_MKDIR, (long)path, 0, 0); }
static inline int rmdir(const char *path)                 { return syscall3(SYS_RMDIR, (long)path, 0, 0); }
static inline int chdir(const char *path)                 { return syscall3(SYS_CHDIR, (long)path, 0, 0); }
static inline int getcwd(char *buf, int len)              { return syscall3(SYS_GETCWD, (long)buf, len, 0); }

/* Step 24：argv 以 0 結尾；argv[0] 照慣例是程式的名字。上面的 spawn(name) 不給 argv，新程式只有 argv[0] = 檔名 */
static inline int spawnv(const char *name, char *const argv[]) { return syscall3(SYS_SPAWN, (long)name, (long)argv, 0); }
/* sbrk：heap 往上長 n bytes，回傳「原本的」break（新的空間從那裡開始）；負數 = 失敗。sbrk(0) 只問現在在哪裡 */
static inline int sbrk(int n)                             { return syscall3(SYS_SBRK, n, 0, 0); }
static inline int sleep(int ms)                           { return syscall3(SYS_SLEEP, ms, 0, 0); }     /* Step 25：毫秒 */
static inline int fork(void)                              { return syscall3(SYS_FORK, 0, 0, 0); }       /* Step 26 */
static inline int execv(const char *name, char *const argv[]) { return syscall3(SYS_EXEC, (long)name, (long)argv, 0); }   /* 成功就不回來 */
static inline int pipe(int fds[2])                        { return syscall3(SYS_PIPE, (long)fds, 0, 0); }   /* Step 27 */
static inline int dup2(int from, int to)                  { return syscall3(SYS_DUP2, from, to, 0); }
static inline void exit(int code)                         { syscall3(SYS_EXIT, code, 0, 0); }
static inline int kill(int pid, int sig)                  { return syscall3(SYS_KILL, pid, sig, 0); }      /* Step 28 */
static inline int setpgid(int pid, int pgid)              { return syscall3(SYS_SETPGID, pid, pgid, 0); }
static inline int tcsetpgrp(int pgid)                     { return syscall3(SYS_TCSETPGRP, pgid, 0, 0); }

/* Step 32：網路。timeout 是 read 最多等幾毫秒（0 = 一直等）；ip 用 parse_ip 或 IP4 */
static inline int socket(int kind, int timeout)           { return syscall3(SYS_SOCKET, kind, timeout, 0); }
static inline int connect(int fd, unsigned ip, int port)  { return syscall3(SYS_CONNECT, fd, (int)ip, port); }

/* Step 48：等人來連。accept 給的 fd 才能讀寫，原來的那個只能再 accept；讀寫的期限和原來的一樣 */
static inline int bind(int fd, int port)                  { return syscall3(SYS_BIND, fd, port, 0); }
static inline int listen(int fd, int most)                { return syscall3(SYS_LISTEN, fd, most, 0); }
static inline int accept(int fd)                          { return syscall3(SYS_ACCEPT, fd, 0, 0); }

static inline int netstat(struct connent *list, int max)  { return syscall3(SYS_NETSTAT, (long)list, max, 0); }   /* Step 44 */

/* Step 35：把檔案（或 fd = -1：一塊全是 0 的記憶體）變成一段位址，之後直接用指標讀寫。寫了不會回到檔案。
 *  回傳位址，或負的錯誤碼（使用者區在 0x80000000 以下，位址一定是正的）*/
static inline int mmap(int fd, int len, int flags)        { return syscall3(SYS_MMAP, fd, len, flags); }
static inline int munmap(int addr)                        { return syscall3(SYS_MUNMAP, addr, 0, 0); }
/* Step 52：換成圖形模式。font 要放得下 FONT_BYTES。回傳代表畫面的 fd：mmap(fd, 列數 × row_bytes, MAP_SHARED) 拿到像素。
 *  所有拿著它的人（fork 出來的也算）都關掉或結束之後，畫面自己換回文字 */
static inline int screen_open(struct screeninfo *info, unsigned char *font) { return syscall3(SYS_SCREEN_OPEN, (long)info, (long)font, 0); }
static inline int shm(int size)                           { return syscall3(SYS_SHM, size, 0, 0); }        /* Step 55：再 mmap(fd, size, MAP_SHARED) */
static inline int pty(int fds[2])                         { return syscall3(SYS_PTY, (long)fds, 0, 0); }        /* Step 56：fds[0] 終端機、fds[1] 程式 */
static inline int poll(struct pollent *list, int n, int ms) { return syscall3(SYS_POLL, (long)list, n, ms); }

/* touch_all：把自己的 text、data、.bss 都碰一遍。Step 35 起它們用到才讀進來，要數頁框或磁區的程式先呼叫它，
 * 不然剛好第一次跑到的那一頁也會算進去。sbrk(0) 還沒長之前就是 .bss 的結尾 */
static inline void touch_all(void) {
    for (int v = 0x40000000, end = sbrk(0); v < end; v += 4096) (void)*(volatile char *)v;
}

/* Step 49：執行緒。下面四個是 system call；平常用的是 user/thread.c 的 thread_start 與 thread_end（Makefile 裡多連一個 thread.o）。
 *  fn 從 top 下面開始用堆疊，不能 return：要自己呼叫 thread_exit */
static inline int thread_create(void *fn, void *arg, void *top) { return syscall3(SYS_THREAD_CREATE, (long)fn, (long)arg, (long)top); }
static inline void thread_exit(int value)                 { syscall3(SYS_THREAD_EXIT, value, 0, 0); }
static inline int thread_join(int tid, int *value)        { return syscall3(SYS_THREAD_JOIN, tid, (long)value, 0); }
static inline int gettid(void)                            { return syscall3(SYS_GETTID, 0, 0, 0); }
struct thread {
    int tid;                                              /* kernel 給的號碼 */
    int (*fn)(void *);
    void *arg;
    int base;                                             /* 它的堆疊那一段從哪裡開始 */
};
struct thread *thread_start(int (*fn)(void *), void *arg);/* 開不起來回 0 */
/* Step 51：user/lock.c。全部填 0 就是剛開始的樣子（沒有人拿著、沒有人在等、0 份）。沒有人搶就不進 kernel */
struct mutex { volatile int state; };
struct cond  { volatile int turn, waiting; };
struct sem   { volatile unsigned value; };               /* 低 16 位元：還有幾份（最多 65535）；高 16 位元：幾個人在等 */
void mutex_lock(struct mutex *m);
void mutex_unlock(struct mutex *m);
void cond_wait(struct cond *c, struct mutex *m);          /* 拿著 m 呼叫；等的條件要放在 while 裡，醒來再看一次 */
void cond_signal(struct cond *c);                         /* 叫醒一個；也要拿著同一把 m */
void cond_broadcast(struct cond *c);                      /* 全部叫醒 */
void sem_down(struct sem *s);
void sem_up(struct sem *s);
static inline int futex_wait(volatile int *at, int val)   { return syscall3(SYS_FUTEX_WAIT, (long)at, val, 0); }
static inline int futex_wake(volatile int *at, int n)     { return syscall3(SYS_FUTEX_WAKE, (long)at, n, 0); }

int thread_end(struct thread *t, int *value);             /* 等它結束、還它的堆疊；之後 t 就不能用了 */

#define IP4(a, b, c, d) ((unsigned)(a) << 24 | (unsigned)(b) << 16 | (unsigned)(c) << 8 | (unsigned)(d))

/* 處理函式做完 ret 到這裡：kernel 把它的位址放在使用者堆疊上當返回位址（Step 28）。
 * 此刻 esp 指著 signal 的號碼，後面就是被打斷時的現場，sigreturn 從那裡拿回去。
 * naked：不能有編譯器加的 push %ebp，esp 一動就找不到現場了 */
static void __attribute__((naked, unused)) sig_return(void) {
    __asm__ ("mov %0, %%eax; int $0x80" : : "i"(SYS_SIGRETURN));
}

/* signal：收到 sig 的時候怎麼辦。fn 是處理函式、(void *)SIG_DFL 或 (void *)SIG_IGN；三種都用整數傳進 kernel */
#define signal(sig, fn) syscall3(SYS_SIGNAL, (sig), (long)(fn), (long)sig_return)
void *malloc(unsigned size);                              /* user/malloc.c：要的話 Makefile 裡多連一個 malloc.o */
void free(void *p);

/* Step 33：user/dns.c。查到回 0；不然是下面的其中一個，或 kernel 的錯誤碼 */
int resolve(const char *name, unsigned *ip);
const char *resolve_error(int e);
#define DNS_NO_NAME    (-1001)         /* 名稱伺服器說沒有這個名字 */
#define DNS_NO_ADDRESS (-1002)
#define DNS_TIMEOUT    (-1003)         /* 問了三次都沒有回答 */
#define DNS_REFUSED    (-1004)
#define DNS_BAD        (-1005)         /* 回答是壞的 */
#define DNS_TOO_LONG   (-1006)         /* 超過 512 bytes，要改用 TCP 問（我們沒有）*/
#define DNS_NUMBERS    (-1007)         /* 只有數字和點：是位址，不是名字，沒有拿去問 */

static inline unsigned now_ms(void) {                     /* 開機到現在幾毫秒，準到一個 tick */
    struct sysinfo s;
    sysinfo(&s);
    return s.ticks * (1000 / s.hz);
}

static inline int strlen(const char *s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

/* emit：印到標準輸出，記下第一個錯誤（Step 27：fd 1 可能是檔案或 pipe，寫得進去不再是理所當然的事）。
 * 內容比什麼都重要的程式，結束前看一下 out_error：0 = 全部寫出去了，不然是負的錯誤碼 */
static int out_error __attribute__((unused));

static inline void emit(const char *buf, int len) {
    int n = write(1, buf, len);
    if (n != len && !out_error) {
        out_error = n < 0 ? n : -ENOSPC;       /* 只寫了一部分：磁碟滿了 */
    }
}

static inline void puts(const char *s) {
    emit(s, strlen(s));
}

/* eputs：印到標準錯誤（fd 2）。接上管線或重導向之後，錯誤訊息還是會出現在畫面上，不會混進資料裡（Step 27）*/
static inline void eputs(const char *s) {
    write(2, s, strlen(s));
}

/* int_text：有號整數 → buf 的結尾（負數前面加 -），回傳從第幾格開始 */
static inline int int_text(int v, char *buf, int size) {
    int i = size;
    unsigned u = v < 0 ? -(unsigned)v : (unsigned)v;
    do {
        buf[--i] = (char)('0' + u % 10);
        u /= 10;
    } while (u);
    if (v < 0) buf[--i] = '-';
    return i;
}

static inline void putd(int v) {
    char buf[12];
    int i = int_text(v, buf, sizeof buf);
    emit(buf + i, (int)sizeof buf - i);
}

static inline void eputd(int v) {
    char buf[12];
    int i = int_text(v, buf, sizeof buf);
    write(2, buf + i, (int)sizeof buf - i);
}

/* parse_ip："10.0.2.2" → 0x0A000202。一定要四個數字、每個 0–255、中間剛好一個點；不對回 0（0.0.0.0 本來就不能當目的地）*/
static inline unsigned parse_ip(const char *s) {
    unsigned ip = 0;
    for (int i = 0; i < 4; i++) {
        unsigned v = 0;
        int digits = 0;
        for (; *s >= '0' && *s <= '9' && digits < 4; s++, digits++) v = v * 10 + (unsigned)(*s - '0');
        if (digits == 0 || v > 255 || *s != (i < 3 ? '.' : 0)) return 0;
        ip = ip << 8 | v;
        s++;
    }
    return ip;
}

static inline void putip(unsigned ip) {
    for (int shift = 24; shift >= 0; shift -= 8) {
        putd((int)(ip >> shift & 255));
        if (shift) puts(".");
    }
}

#endif /* ULIB_H */
