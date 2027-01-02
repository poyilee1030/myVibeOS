/* cc_host.c — 在主機上跑 user/cc.c，配一個假的 kernel（Step 58）：檔案是主機上真的檔案。用法和 cc 一樣。scripts/cc-test.py 用
 * 環境變數 CC_DISK=n：硬碟只剩 n 個 byte */
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include "syscall_nr.h"

int cc_main(int argc, char **argv);

static FILE *files[32];

int syscall3(int n, long a, long b, long c) {
    int fd;
    FILE *f;
    switch (n) {
    case SYS_WRITE:
        if (a > 2 && getenv("CC_DISK")) {
            static long used;
            long left = atol(getenv("CC_DISK")) - used;
            if (left == 0) return -ENOSPC;
            if (c > left) c = left;
            used += c;
        }
        return (int)fwrite((char *)b, 1, (size_t)c, a == 1 ? stdout : a == 2 ? stderr : files[a]);
    case SYS_READ:   return (int)fread((char *)b, 1, (size_t)c, files[a]);
    case SYS_LSEEK:  fseek(files[a], b, (int)c); return (int)ftell(files[a]);
    case SYS_CLOSE:  fclose(files[a]); files[a] = 0; return 0;
    case SYS_UNLINK:
        for (fd = 3; fd < 32; fd++) {                   /* 和 myVibeOS 一樣：開著的不能刪，不管名字怎麼寫 */
            struct stat x, y;
            if (files[fd] && stat((char *)a, &x) == 0 && fstat(fileno(files[fd]), &y) == 0 && x.st_ino == y.st_ino) return -EBUSY;
        }
        return remove((char *)a) == 0 ? 0 : -ENOENT;
    case SYS_EXIT:   exit((int)a);
    case SYS_OPEN:
        if (!(f = fopen((char *)a, b & O_CREATE ? "wb" : "rb"))) return -ENOENT;
        for (fd = 3; files[fd]; fd++) { }
        files[fd] = f;
        return fd;
    }
    fprintf(stderr, "cc_host: unexpected system call %d\n", n);
    exit(3);
}

int main(int argc, char **argv) {
    return cc_main(argc, argv);
}
