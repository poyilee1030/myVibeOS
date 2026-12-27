#!/bin/bash
# Step 28 的實驗（真的 i686-elf-gcc）：處理時不擋同一個 signal、處理函式指到 kernel、後面沒人讀的 cat、popf 開 TF。
# 用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); T=$(mktemp -d); mkdir $T/o; git -C "$R" archive 1b8ed80 | tar x -C $T/o
b(){ cp -r $T/o $T/w$1; cd $T/w$1; }
type_(){ python3 - "$1" <<'P'
import sys
if sys.argv[1]=='^C': print('sendkey ctrl-c'); sys.exit()
m={' ':'spc','.':'dot','|':'shift-backslash','>':'shift-dot'}
for c in sys.argv[1]: print('sendkey',m.get(c,c))
print('sendkey ret')
P
}
run(){ make 2>&1 | grep -E 'rror' ; { sleep 14; for l in "$@"; do type_ "$l" | while read x; do echo "$x"; sleep .12; done; sleep 1.5; done; echo quit; } | timeout 70 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -monitor stdio -serial file:s.log >/dev/null 2>&1; tr -d '\r' < s.log > s.txt; }
sh_(){ sed -n '/^vibeOS> /,$p' s.txt | head -${1:-9} | cut -c1-120; }
hello(){ python3 - "$1" <<'P'
import sys
s=open('user/hello.c').read(); a=s.index('int main(void) {'); open('user/hello.c','w').write(s[:a]+sys.argv[1])
P
}
N='static volatile int n;
static void again(int s) { (void)s; n++; if (n < 500) kill(getpid(), SIGINT); }
int main(void) {
    signal(SIGINT, again);
    kill(getpid(), SIGINT);
    puts("handler ran "); putd(n); puts(" times, back in main\n");
    return 7;
}
'
( b 1; hello "$N"; run "run hello"; sh_ 5 ) > $T/1 2>&1 &
( b 2; hello "$N"; sed -i 's#^    t->blocked |= BIT(sig); .*##' kernel/signal.c; run "run hello"; sh_ 5 ) > $T/2 2>&1 &
( b 3; hello 'int main(void) {
    signal(SIGINT, (void (*)(int))0x00100000);
    puts("handler = 0x00100000\n");
    kill(getpid(), SIGINT);
    return 7;
}
'; run "run hello" "echo ok"; sh_ 8 ) > $T/3 2>&1 &
( b 4; run "cat notes.txt | foo" "cat notes.txt | echo hi" "wc" "^C" "echo ok"; sh_ 12 ) > $T/4 2>&1 &
( b 5; hello 'int main(void) {
    puts("popf with TF = 1\n");
    __asm__ volatile ("pushfl; orl $0x100, (%esp); popfl; nop");
    puts("still here\n");
    return 7;
}
'; run; grep -a -A8 -m1 '^popf with TF' s.txt | cut -c1-120 ) > $T/5 2>&1 &
wait
echo '== 原本：處理函式裡再送同一個 signal'; cat $T/1; echo '== 處理的時候沒有擋著'; cat $T/2; echo '== 處理函式指到 kernel'; cat $T/3
echo '== 後面沒有人讀；單獨的 wc'; cat $T/4; echo '== 使用者程式用 popf 打開 TF'; cat $T/5
rm -rf $T
