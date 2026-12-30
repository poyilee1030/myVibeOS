# setup: make
# timeout: 90
# ---
cat > user/loop.c <<'C'
#include "ulib.h"
static struct sysinfo a, b;
static int reads(const char *name, int run) {           /* 打開它（或跑完它）讀了幾個磁區 */
    int code;
    sysinfo(&a);
    if (run) wait(spawn(name), &code); else close(open(name));
    sysinfo(&b);
    return (int)(b.disk_reads - a.disk_reads);
}
int main(void) {
    char *names[] = { "HELLO.ELF", "SHELL.ELF", "MMAP.ELF" };
    struct dirent d;
    touch_all();
    dup2(open("empty.txt"), 0);                         /* shell 讀到檔尾就結束 */
    for (int k = 0; k < 3; k++) {
        int i = 0;
        for (int same = 0; !same && readdir(i, &d); i++) {
            same = 1;
            for (int j = 0; names[k][j] || d.name[j]; j++) if (names[k][j] != d.name[j]) { same = 0; break; }
        }
        int find = reads(names[k], 0), all = reads(names[k], 1) - find;
        puts("sectors: "); puts(names[k]); puts(": the file has "); putd((int)(d.size + 511) / 512); puts(", running it read "); putd(all); puts("\n");
    }
    return 0;
}
C
sed -i 's/if (argc > 1) return 5;/if (argc == 1) return 5;/' user/mmap.c      # 不給參數就馬上結束
cat > build/x.keys <<'K'
waitfor vibeOS>
sendkey l
sendkey o
sendkey o
sendkey p
sendkey ret
waitfor sectors: MMAP.ELF
sleep 1
quit
K
make > /dev/null 2>&1
scripts/qemu-check.sh -t 60 -k build/x.keys -l build/x.log tests/slow-disk.expect
tr -d '\r' < build/x.log | grep -o 'sectors:.*'
git checkout user/
