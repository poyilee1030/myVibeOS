# setup: make
# timeout: 200
# ---
cat > user/echoline.c <<'C'
#include "ulib.h"
int main(void) {
    char c[16];
    for (int i = 0; i < 6; i++) {
        int n = read(0, c, sizeof c);
        puts("read ");
        putd(n);
        puts(":");
        for (int k = 0; k < n; k++) {
            puts(" ");
            putd(c[k]);
        }
        puts("\n");
    }
    return 0;
}
C
make > /dev/null 2>&1
printf '%s\n' 'waitfor vibeOS> ' 'enter echoline' 'sleep 0.3' 'sendkey a' 'sendkey up' 'sendkey delete' 'sendkey ctrl-a' 'sendkey s' 'sendkey ctrl-s' 'waitfor vibeOS> ' quit > build/x.keys
echo 'vibeOS> ' > build/x.expect
scripts/qemu-check.sh -t 60 -n none -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | grep -a '^read [0-9]*:'
git checkout -q user/
