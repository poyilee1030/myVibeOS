# setup: make
# timeout: 90
# ---
cat > user/loop.c <<'C'
#include "ulib.h"
int main(void) {                                       /* 兩個行程，每個都要 3.5 MB，再一頁一頁寫 */
    for (int i = 1; i <= 2; i++) {
        int pid = fork(), code = -99;
        if (pid == 0) {
            char *p = (char *)sbrk(7 << 19);
            puts("process "); putd(i); puts(": sbrk(3.5 MB) = "); puts((int)p > 0 ? "ok\n" : "-12\n");
            if ((int)p < 0) return 1;
            for (int k = 0; k < 896; k++) p[k * 4096] = 1;
            puts("process "); putd(i); puts(": wrote all of it\n");
            sleep(3000);                               /* 拿著不放 */
            return 0;
        }
        if (i == 2) { wait(pid, &code); puts("process 2 ended with "); putd(code); puts("\n"); }
        else sleep(500);
    }
    return 0;
}
C
cat > build/x.keys <<'K'
waitfor vibeOS>
sendkey l
sendkey o
sendkey o
sendkey p
sendkey ret
waitfor process 2 ended
sleep 1
quit
K
sed 's/-display none/-m 8 -display none/' scripts/qemu-check.sh > build/check-8mb.sh   # 8 MB 的機器
run() {
    make > /dev/null 2>&1
    bash build/check-8mb.sh -t 60 -k build/x.keys -l build/x.log tests/slow-disk.expect
    tr -d '\r' < build/x.log | sed -n '/^vibeOS> loop/,$p' | grep 'process\|fault'
}
run
echo '--- Linux-style: promise anything'
sed -i 's/    int ok = n == 0 ||  /    int ok = 1 ||  /; s/free_frames > promised ?/free_frames ?/' kernel/pmm.c
run
git checkout kernel/ user/
