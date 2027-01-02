/* =============================================================================
 * syscall_nr.h — system call 的號碼與錯誤碼（Step 15）
 * =============================================================================
 *  kernel（kernel/syscall.c）與使用者程式（user/ulib.h）共用這一份：號碼一邊改、另一邊沒改，
 *  使用者呼叫 write 卻跑到 exit，這種錯誤很難查。所以只寫數字，不放任何 kernel 的型別，
 *  使用者程式編譯時用 -Ikernel 拿到它。
 *
 *  呼叫慣例（照 Linux i386 的 int 0x80）：eax = 號碼，ebx、ecx、edx = 第 1、2、3 個參數；
 *  回傳值放在 eax，負數表示錯誤（-errno）。
 * ========================================================================== */
#ifndef SYSCALL_NR_H
#define SYSCALL_NR_H

#define SYS_EXIT    0     /* exit(code)              不返回 */
#define SYS_WRITE   1     /* write(fd, buf, len)     回傳寫了幾個 byte（Step 23 起也能寫檔案）*/
#define SYS_GETPID  2     /* getpid()                回傳自己的 pid */
#define SYS_YIELD   3     /* yield()                 讓出 CPU，回傳 0 */
#define SYS_OPEN    4     /* open(name, flags)       回傳 fd（Step 19；flags 是 Step 23 加的）*/
#define SYS_READ    5     /* read(fd, buf, len)      回傳讀了幾個 byte，檔尾 0（Step 19）*/
#define SYS_CLOSE   6     /* close(fd)               回傳 0（Step 19）*/
#define SYS_SPAWN   7     /* spawn(name, argv)       回傳子行程的 pid（Step 20；argv 是 Step 24 加的，0 = 只有檔名）*/
#define SYS_WAIT    8     /* wait(pid, &code)        等子行程結束、收結束碼，回傳 0（Step 20）*/
#define SYS_READDIR 9     /* readdir(path, i, &d)    這個目錄的第 i 項：有 1、沒有了 0（Step 21；path 是 Step 38 加的）*/
#define SYS_SYSINFO 10    /* sysinfo(&info)          tick、空頁框、heap、丟掉的 scancode，回傳 0（Step 21）*/
#define SYS_PS      11    /* ps(list, max)           task 的快照，回傳抄了幾個（Step 21）*/
#define SYS_REBOOT  12    /* reboot()                重新開機，不返回（Step 21）*/
#define SYS_UNLINK  13    /* unlink(name)            刪檔，回傳 0（Step 23）*/
#define SYS_SBRK    14    /* sbrk(n)                 heap 往上長 n bytes，回傳原本的 break（Step 24）*/
#define SYS_SLEEP   15    /* sleep(ms)               睡至少這麼久，不佔 CPU，回傳 0（Step 25）*/
#define SYS_FORK    16    /* fork()                  複製自己：父行程拿到子行程的 pid，子行程拿到 0（Step 26）*/
#define SYS_EXEC    17    /* exec(name, argv)        換成另一個程式，pid 不變；成功就不回來（Step 26）*/
#define SYS_PIPE    18    /* pipe(fds)               建一條管線：fds[0] 讀、fds[1] 寫，回傳 0（Step 27）*/
#define SYS_DUP2    19    /* dup2(old, new)          讓 new 指到 old 指的東西，回傳 new（Step 27）*/
#define SYS_KILL    20    /* kill(pid, sig)          送一個 signal 給行程，回傳 0（Step 28）*/
#define SYS_SIGNAL  21    /* signal(sig, fn, ret)    收到 sig 的時候：SIG_DFL、SIG_IGN 或呼叫 fn（Step 28）*/
#define SYS_SIGRETURN 22  /* sigreturn()             fn 做完了，回到被打斷的地方；不是給程式直接呼叫的（Step 28）*/
#define SYS_SETPGID 23    /* setpgid(pid, pgid)      換到另一個 process group；0 = 自己（Step 28）*/
#define SYS_TCSETPGRP 24  /* tcsetpgrp(pgid)         Ctrl+C 從現在起送給這一組，回傳 0（Step 28）*/
#define SYS_SOCKET  25    /* socket(kind, timeout)   開一扇通到網路的門，回傳 fd；之後用 read、write、close（Step 32）*/
#define SYS_CONNECT 26    /* connect(fd, ip, port)   決定跟誰說話，回傳 0（Step 32）*/
#define SYS_MMAP    27    /* mmap(fd, len, flags)    檔案或一塊空的記憶體，變成一段位址；回傳位址（Step 35）*/
#define SYS_MUNMAP  28    /* munmap(addr)            拿掉 mmap 給的那一整段，回傳 0（Step 35）*/
#define SYS_LSEEK   29    /* lseek(fd, off, whence)  移動這個 fd 的位移，回傳新的位移（Step 37）*/
#define SYS_MKDIR   30    /* mkdir(path)             建一個空的目錄，回傳 0（Step 38）*/
#define SYS_RMDIR   31    /* rmdir(path)             刪掉一個空的目錄，回傳 0（Step 38）*/
#define SYS_CHDIR   32    /* chdir(path)             換目前的目錄，回傳 0（Step 38）*/
#define SYS_GETCWD  33    /* getcwd(buf, len)        目前的目錄叫什麼："/DOCS/DEEP"，回傳幾個字（Step 38）*/
#define SYS_NETSTAT 34    /* netstat(list, max)      TCP 連線的快照，回傳抄了幾個（Step 44）*/
#define SYS_BIND    35    /* bind(fd, port)          這個 TCP socket 用這個 port，回傳 0（Step 48）*/
#define SYS_LISTEN  36    /* listen(fd, n)           從現在起有人連得上；沒有人領的最多 n 條，回傳 0（Step 48）*/
#define SYS_ACCEPT  37    /* accept(fd)              等一個人來，回傳跟他說話用的新 fd（Step 48）*/
#define SYS_THREAD_CREATE 38 /* thread_create(fn, arg, top)  這個行程多一條執行緒，從 fn(arg) 開始；回傳它的號碼（Step 49）*/
#define SYS_THREAD_EXIT 39   /* thread_exit(value)   只有這一條結束；exit 是整個行程（Step 49）*/
#define SYS_THREAD_JOIN 40   /* thread_join(tid, &v) 等同一個行程的那一條結束，收它的值，回傳 0（Step 49）*/
#define SYS_GETTID  41    /* gettid()                這一條的號碼；第一條的和 pid 一樣（Step 49）*/
#define SYS_FUTEX_WAIT 42 /* futex_wait(addr, val)   *addr 還是 val 就睡，被叫醒回 0；不是了 -EAGAIN（Step 51）*/
#define SYS_FUTEX_WAKE 43 /* futex_wake(addr, n)     叫醒睡在 addr 上的最多 n 個，回傳叫醒幾個；只限同一個行程 */
#define SYS_SCREEN_OPEN 44 /* screen_open(&info, font)  換成圖形模式，回傳代表畫面的 fd；mmap 它拿到像素，關掉就換回文字（Step 52）*/
#define SYS_SHM     45     /* shm(size)                 建一塊共用記憶體，回傳代表它的 fd；mmap 它的人看到同一份（Step 55）*/
#define SYS_POLL    46     /* poll(list, n, ms)         等好幾個 fd，最多 ms 毫秒（負的 = 一直等）；回傳幾個好了，0 = 時間到（Step 55）*/
#define SYS_PTY     47     /* pty(fds)                  一對 fd：fds[0] 終端機那一頭、fds[1] 程式那一頭（Step 56）*/
#define SYS_RENAME  48     /* rename(old, new)          同一個目錄裡換名字；新的名字已經有檔案就換掉它，不是全有就是全無（Step 57）*/
#define SYS_COUNT   49

/* signal 的號碼（和 Linux 一樣）。只有這五個，其他的 -EINVAL */
#define SIGHUP      1     /* 終端機關了（Step 56）*/
#define SIGINT      2     /* Ctrl+C */
#define SIGKILL     9     /* 一定結束：不能忽略、不能接 */
#define SIGPIPE     13    /* 寫到沒有人讀的 pipe */
#define SIGTERM     15    /* 請它結束（shell 的 kill）*/
#define SIG_DFL     0     /* 預設：結束，結束碼 128 + 號碼 */
#define SIG_IGN     1     /* 忽略 */

/* open 的 flags：三件事，各自一個（Step 23 只有第一個，而且順便清空；Step 37 拆開）*/
#define O_CREATE    1     /* 沒有就建；有就照原樣打開 */
#define O_TRUNC     2     /* 有就清成 0 bytes。別人開著的時候不行（-EBUSY）*/
#define O_APPEND    4     /* 每次 write 都從「現在的」檔尾寫起，不管位移在哪裡 */

#define SEEK_SET    0     /* lseek 的 whence（Step 37）：從頭算 */
#define SEEK_CUR    1     /* 從目前的位移算 */
#define SEEK_END    2     /* 從檔尾算 */

#define MAP_SHARED  1     /* mmap 的 flags（Step 35）：fork 之後兩邊看到同一份。只有空的記憶體（fd = -1）可以；不給就是各寫各的 */

/* socket 的種類（Step 32）。timeout 是 read（TCP 的話還有 write，Step 48）最多等幾毫秒，0 = 一直等。位址是平常的數字：10.0.2.2 就是 0x0A000202 */
#define SOCK_PING   1     /* 收送 ICMP echo：程式寫 8 bytes 標頭與內容，kernel 填識別碼與檢查和；port 用不到 */
#define SOCK_UDP    2     /* UDP：一次 write 一個封包，最多 1472 bytes；port 是對方的，自己的由 kernel 配（Step 33）*/
#define SOCK_TCP    3     /* TCP：connect 真的去連，連上才返回；close 好好說再見（Step 44）*/

#define EPERM       1     /* 不准：pid 0 與 kernel thread 不收 signal（Step 28）*/
#define ENOENT      2     /* 沒有這個檔案（Step 19）*/
#define ESRCH       3     /* 沒有這個行程或這一組（Step 28）*/
#define EINTR       4     /* 睡到一半收到 signal，事情沒做完（Step 28）*/
#define EIO         5     /* 讀磁碟或檔案系統出錯（Step 19）*/
#define E2BIG       7     /* 參數太多或太長（Step 24）*/
#define ENOEXEC     8     /* 不是能執行的檔案（Step 20）*/
#define EBADF       9     /* 沒有這個 fd */
#define ECHILD      10    /* 不是自己的子行程（Step 20）*/
#define EAGAIN      11    /* 這個行程的執行緒太多了（Step 49）；futex 的值已經變了（Step 51）*/
#define ENOMEM      12    /* kernel 的記憶體不夠（Step 19）*/
#define EBUSY       16    /* 檔案開著，不能刪或清空（Step 23）；正在執行，不能寫（Step 35）*/
#define EFAULT      14    /* 指標指到使用者不能用的記憶體 */
#define EEXIST      17    /* 已經有這個名字了（Step 38）*/
#define EXDEV       18    /* 不在同一個目錄裡，不能只換名字（Step 57）*/
#define ENODEV      19    /* 沒有這個裝置（Step 52）*/
#define ENOTDIR     20    /* 路徑中間的那一段不是目錄（Step 38）*/
#define EISDIR      21    /* 是目錄，不能當成檔案打開、刪掉（Step 38）*/
#define EINVAL      22    /* 參數不合理 */
#define EMFILE      24    /* 這個行程的 fd 表滿了（Step 19）*/
#define ENOSPC      28    /* 磁碟滿了：沒有空的 cluster 或目錄項（Step 23）*/
#define ESPIPE      29    /* pipe、socket、主控台沒有「第幾個 byte」，不能 lseek（Step 37）*/
#define EPIPE       32    /* 寫進沒有人會讀的 pipe（Step 27）*/
#define ERANGE      34    /* 答案放不進給的緩衝區（Step 38）*/
#define ENAMETOOLONG 36   /* 檔名太長（Step 19）；整條路徑太長（Step 38）*/
#define ENOSYS      38    /* 沒有這個 system call */
#define ENOTEMPTY   39    /* 目錄裡還有東西，不能刪（Step 38）*/
#define ENOTSOCK    88    /* 這個 fd 不是 socket（Step 32）*/
#define EMSGSIZE    90    /* 一個封包放不下（Step 32）*/
#define EADDRINUSE  98    /* 那個 port 已經有人選了（Step 48）*/
#define ECONNRESET  104   /* 對方把連線切掉了（Step 44）*/
#define ENOBUFS     105   /* 網卡忙，沒送出去（Step 32）；連線表滿了（Step 44）*/
#define EISCONN     106   /* 已經連上了（Step 44）*/
#define ENOTCONN    107   /* 還沒 connect，不知道要跟誰說話（Step 32）*/
#define ETIMEDOUT   110   /* 等到期限還沒等到（Step 31）*/
#define ECONNREFUSED 111  /* 那個 port 沒有人在聽（Step 44）*/
#define EHOSTUNREACH 113  /* 問不到那個位址在哪裡（Step 31）*/

#define NAME_MAX    12    /* 8.3 檔名最多 12 個字（"ABCDEFGH.TXT"），不含結尾的 0（Step 19）*/
#define PATH_MAX    64    /* 一條路徑最多 64 個字，不含結尾的 0；每一段仍然是 8.3（Step 38）*/
#define ARG_COUNT_MAX 8   /* 一個程式最多幾個參數，含 argv[0]（Step 24）*/
#define ARG_BYTES_MAX 256 /* 所有參數字串加起來，含每一個結尾的 0（Step 24）*/

/* Step 21：kernel 交給使用者的資料。只有固定大小的數字與字元陣列，沒有指標、沒有 kernel 的型別：
 * 這是 kernel 與使用者程式之間的合約（ABI），kernel 內部的 struct 怎麼改都不影響它。
 * 欄位都是 4 bytes 或字元陣列、長度湊成 4 的倍數，中間沒有填充的空隙。 */
struct dirent {
    unsigned int size;              /* bytes；目錄是 0 */
    unsigned int dir;               /* 1 = 是目錄（Step 38）*/
    char name[16];                  /* "NOTES.TXT"，0 結尾 */
};

struct sysinfo {
    unsigned int ticks;             /* 開機以來的 PIT tick */
    unsigned int hz;                /* 一秒幾個 tick */
    unsigned int free_frames;       /* 空的實體頁框 */
    unsigned int heap_pages;        /* kernel heap 佔幾頁 */
    unsigned int heap_blocks;       /* heap 裡有幾塊（用了的加空的）*/
    unsigned int heap_free;         /* heap 裡空著的 bytes */
    unsigned int heap_ok;           /* heap 走得完：1；壞了：0 */
    unsigned int kbd_dropped;       /* 鍵盤緩衝區滿了、丟掉的 scancode 總數 */
    unsigned int promised;          /* 答應了、還沒配的頁（Step 34）*/
    unsigned int disk_reads;        /* 開機以來從檔案系統讀了幾個磁區（Step 35）*/
    unsigned int swap_pages;        /* swap 區放得下幾頁；0 = 沒有（Step 36）*/
    unsigned int swap_used;         /* 現在用了幾頁 */
    unsigned int swapped_out;       /* 開機以來寫出去幾頁 */
    unsigned int swapped_in;        /* 讀回來幾頁 */
    unsigned int text_dropped;      /* 直接丟掉幾頁 text（要用再從檔案讀）*/
    unsigned int cpus;              /* 有幾顆 CPU 在用（Step 42）*/
    unsigned int syscalls;          /* 呼叫的這一條執行緒叫過幾次 system call，含這一次（Step 51）*/
};

#define PS_MAX 392                  /* ps 最多幾格：24 個行程、每個 16 條，再加 kernel 自己的 8 條 */
struct psent {                      /* 一條執行緒一格（Step 49）*/
    unsigned int pid;               /* 哪一個行程 */
    unsigned int tid;               /* 它自己的號碼；行程的第一條和 pid 一樣 */
    int cpu;                        /* 正在第幾顆 CPU 上跑；沒在跑是 -1（Step 42）*/
    char state[12];                 /* "running"、"ready"、"blocked"、"zombie"…… */
    char name[16];
};

struct connent {                    /* 一條 TCP 連線（Step 44）*/
    unsigned int local;             /* 我們的 port */
    unsigned int peer, peer_port;   /* 對方的位址與 port */
    char state[16];                 /* "ESTABLISHED"、"TIME_WAIT"……；"LISTEN" 的沒有對方，是 0（Step 48）*/
};

struct screeninfo {                 /* 圖形模式的畫面（Step 52）*/
    unsigned int width, height;     /* 幾個像素 */
    unsigned int row_bytes;         /* 一列幾個 bytes；不一定是寬 × 4 */
};
#define FONT_BYTES  4096            /* 256 個字，每個 16 列，一列 1 byte（最左邊的點是 bit 7）*/

/* poll 的一格（Step 55）*/
struct pollent {
    int fd;
    short want;                     /* 想知道什麼：POLL_IN、POLL_OUT，可以兩個都要 */
    short ready;                    /* kernel 填：哪些現在做了不用等。0 = 都還沒有 */
};
#define POLL_IN     1               /* read 不用等：有東西、到了檔尾、或出錯了 */
#define POLL_OUT    2               /* write 不用等：pipe 至少有 POLL_ROOM 個空位，或已經沒有人在讀 */
#define POLL_BAD    4               /* 這個 fd 沒有開著。不用問也會說 */
#define POLL_MAX    64              /* 一次最多幾格 */
#define POLL_ROOM   64

/* read(畫面的 fd) 給的事件（Step 53）：一次至少一件，len 至少要放得下一件 */
struct event {
    unsigned short type;            /* 下面三種 */
    unsigned short code;            /* EV_KEY：scancode（set 1），前面有 0xE0 的加 0x80；EV_BUTTON：0 左、1 右、2 中 */
    short x, y;                     /* EV_MOVE：動了幾個像素，往右、往下是正的；其他的 x 是下面三個 */
};
#define EV_KEY      1
#define EV_BUTTON   2
#define EV_MOVE     3
#define EV_UP       0               /* 放開 */
#define EV_DOWN     1               /* 按下 */
#define EV_AGAIN    2               /* 按著不放，鍵盤又送了一次 */

#endif /* SYSCALL_NR_H */
