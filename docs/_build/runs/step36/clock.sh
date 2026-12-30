# setup: make
# timeout: 170
# ---
cat > user/loop.c <<'C'
#include "ulib.h"
#define PAGE 4096
static struct sysinfo a, b;
int main(void) {
    char *hot = (char *)mmap(-1, 60 * PAGE, 0);
    sysinfo(&a);
    int n = (int)(a.free_frames - a.promised) + 300, back = 0;   /* 比頁框多 300 頁 */
    char *p = (char *)mmap(-1, n * PAGE, 0);
    for (int i = 0; i < 5 * n; i++) {
        p[i % n * PAGE] = 1;                            /* 從頭到尾繞 5 圈 */
        if (i % 30) continue;
        sysinfo(&a);
        for (int k = 0; k < 60; k++) hot[k * PAGE]++;   /* 每 30 頁就回來用一次這 60 頁 */
        sysinfo(&b);
        back += (int)(b.swapped_in - a.swapped_in);     /* 其中有幾頁要從硬碟讀回來 */
    }
    puts("clock: the 60 busy pages were used "); putd((5 * n + 29) / 30); puts(" times, read back from the disk: "); putd(back); puts(" pages\n");
    return 0;
}
C
printf 'waitfor vibeOS> \nsendkey l\nsendkey o\nsendkey o\nsendkey p\nsendkey ret\nwaitfor from the disk\nsleep 1\nquit\n' > build/x.keys
try() {
    make > /dev/null 2>&1
    scripts/qemu-check.sh -m 8 -n none -t 75 -k build/x.keys -l build/x.log tests/slow-disk.expect > /dev/null
    tr -d '\r' < build/x.log | grep '^clock:'
}
try
sed -i 's/if (pte & PG_ACCESSED) {/if (0) {/' kernel/swap.c   # 不看 A：繞到誰就是誰
try
git checkout kernel/ user/
