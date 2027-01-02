/* =============================================================================
 * edit_host.c — 在主機上跑 user/edit.c，配一個假的 kernel（Step 57）。scripts/edit-test.py 用
 * =============================================================================
 *  用法：edit_host 按鍵檔 硬碟還剩幾個byte 第幾次malloc失敗 [檔名 [第幾列]]      前兩個數字 -1 = 沒有這回事
 *  檔案是主機目前目錄裡真的檔案；編輯器畫的東西到標準輸出。
 *  按鍵檔：一段一段，每段前面一個 byte 說有多長。同一段裡的 byte 是一起到的，段和段之間 poll 會說「現在沒有」。
 *  長度是 0 的一段：這時候收到 Ctrl+C（SIGINT）。
 * ========================================================================== */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "syscall_nr.h"

int edit_main(int argc, char **argv);

static FILE *keys, *files[8];
static int part, mallocs, fail_malloc, disk_left;       /* part：這一段還有幾個 byte */
static void (*on_signal)(int);

void *test_malloc(unsigned n) {
    return ++mallocs == fail_malloc ? 0 : malloc(n);
}

static int read_keys(char *to, int n) {
    if (part == 0) {
        if ((part = fgetc(keys)) == EOF) return part = 0;
        if (part == 0) {
            on_signal(SIGINT);
            return -EINTR;
        }
    }
    if (n > part) n = part;
    part -= n;
    return (int)fread(to, 1, (size_t)n, keys);
}

/* 真的 kernel 只收 8.3：這裡只要認得「點後面太長」就夠測了 */
static int good_name(const char *name) {
    const char *dot = strrchr(name, '.');
    return !dot || strlen(dot) <= 4;
}

int syscall3(int n, long a, long b, long c) {
    int fd;
    FILE *f;
    switch (n) {
    case SYS_WRITE:
        if (a == 1 && c > 1000) {                       /* 終端機：滿了又剛好有訊號，只寫一部分，或一個都沒寫 */
            static int again;
            if (again ^= 1) return -EINTR;
            c = 1000;
        }
        if (a == 1 || a == 2) return (int)fwrite((char *)b, 1, (size_t)c, a == 1 ? stdout : stderr);
        if (disk_left == 0) return -ENOSPC;
        if (disk_left > 0 && c > disk_left) c = disk_left;
        if (disk_left > 0) disk_left -= (int)c;
        return (int)fwrite((char *)b, 1, (size_t)c, files[a]);
    case SYS_READ:   return a == 0 ? read_keys((char *)b, (int)c) : (int)fread((char *)b, 1, (size_t)c > 100 ? 100 : (size_t)c, files[a]);   /* 一次給不完 */
    case SYS_POLL:   return part > 0;
    case SYS_GETPID: return 7;
    case SYS_SIGNAL: on_signal = (void (*)(int))b; return 0;
    case SYS_LSEEK:  fseek(files[a], b, (int)c); return (int)ftell(files[a]);
    case SYS_CLOSE:  fclose(files[a]); files[a] = 0; return 0;
    case SYS_UNLINK: return remove((char *)a) == 0 ? 0 : -ENOENT;
    case SYS_RENAME: return !good_name((char *)b) ? -EINVAL : rename((char *)a, (char *)b) == 0 ? 0 : -EISDIR;
    case SYS_OPEN:
        if (strlen((char *)a) > 64) return -ENAMETOOLONG;
        if (!(f = fopen((char *)a, b & O_CREATE ? "wb" : "rb"))) return -ENOENT;
        for (fd = 3; files[fd]; fd++) { }
        files[fd] = f;
        return fd;
    }
    fprintf(stderr, "edit_host: unexpected system call %d\n", n);
    exit(3);
}

int main(int argc, char **argv) {
    if (argc < 4) return 2;
    keys = fopen(argv[1], "rb");
    disk_left = atoi(argv[2]);
    fail_malloc = atoi(argv[3]);
    argv[3] = "edit";
    return edit_main(argc - 3, argv + 3);
}
