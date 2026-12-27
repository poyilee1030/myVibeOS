#!/bin/bash
# Step 21 的實驗（真的 i686-elf-gcc）：結構沒清、壞掉的 shell 重啟幾次、read 不在 Enter 停、刪掉 shell。用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); T=$(mktemp -d); mkdir $T/o; git -C "$R" archive 0fde07f | tar x -C $T/o
b(){ cp -r $T/o $T/w$1; cd $T/w$1; }
# run <開機後幾秒開始打> <打完再等幾秒> <每個鍵隔幾秒> 按鍵…（@N = 等 N 秒）
run(){ make 2>&1 | grep rror; { sleep $1; for k in "${@:4}"; do case $k in @*) sleep ${k#@};; *) echo "sendkey $k"; sleep $3;; esac; done; sleep $2; echo quit; } | timeout 80 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -monitor stdio -serial file:s.log >/dev/null 2>&1; tr -d '\r' < s.log > s.txt; }
hello(){ python3 - <<'P'
s=open('user/hello.c').read(); a=s.index('int main(void) {')
s=s[:a]+'''static void hex(unsigned char b) { char c[4] = { ' ', "0123456789abcdef"[b >> 4], "0123456789abcdef"[b & 15], 0 }; puts(c); }
static void rest(const char *what, const char *p, int n) { int i = 0; puts(what); for (; p[i] && i < n; i++) { char c[2] = { p[i] >= ' ' && p[i] <= '~' ? p[i] : '?', 0 }; puts(c); } puts(" +"); for (i++; i < n; i++) hex((unsigned char)p[i]); puts("\\n"); }
int main(void) {
    struct dirent d; struct psent p[1];
    readdir(0, &d); rest("readdir: ", d.name, 16);
    ps(p, 1); rest("ps state: ", p[0].state, 12); rest("ps name: ", p[0].name, 16);
    return 7;
}
'''
open('user/hello.c','w').write(s)
P
}
ro(){ sed -i 's|^static char line\[LINE_MAX + 1\];|static char line[LINE_MAX + 1] __attribute__((section(".rodata.line")));|' user/shell.c; }
die(){ sed -i 's|^    puts("shell: type help|    *(volatile int *)0 = 1;\n&|' user/shell.c; }
nowait(){ sed -i 's|if (pit_ticks() - started < PIT_HZ) {|if (0) {|' kernel/init.c; }
RUNE="r u n spc e c h o l i n e ret"; SL="s l e e p spc 2 ret"
( b 1; hello; run 5 0 .1; grep -aE '^(readdir|ps [a-z]+): ' s.txt ) > $T/1 2>&1 &
( b 2; hello; sed -i 's|^    zero(&d, sizeof d);||; s|^        zero(&e, sizeof e);||' kernel/syscall.c; run 5 0 .1; grep -aE '^(readdir|ps [a-z]+): ' s.txt ) > $T/2 2>&1 &
( b 3; ro; run 4 15 .2 l s ret; echo "打 3 個鍵，再等 15 秒：啟動了 $(grep -ac '^init: started' s.txt) 次"; tail -n 1 s.txt; echo ) > $T/3 2>&1 &
( b 4; die; run 15 0 .1; echo "一啟動就壞、每次等一秒，15 秒：啟動了 $(grep -ac '^init: started' s.txt) 次" ) > $T/4 2>&1 &
( b 5; die; nowait; run 15 0 .1; echo "一啟動就壞、不等，15 秒：啟動了 $(grep -ac '^init: started' s.txt) 次" ) > $T/5 2>&1 &
( b 6; run 5 3 .05 $SL $RUNE h i ret; sed -n '/^sleep:/,$p' s.txt | sed 1d ) > $T/6 2>&1 &
( b 7; sed -i "s/ && buf\[n - 1\] != '\\\\n' && / \&\& /" kernel/syscall.c; grep -c "buf\[n - 1\] !=" kernel/syscall.c; run 5 3 .05 $SL $RUNE h i ret; sed -n '/^sleep:/,$p' s.txt | sed 1d ) > $T/7 2>&1 &
( b 8; sed -i 's/SHELL.ELF=build\/shell.elf/XSHELL.ELF=build\/shell.elf/' Makefile; run 6 0 .1; tail -n 2 s.txt ) > $T/8 2>&1 &
wait
echo '== 原本：名字後面剩下的 byte'; cat $T/1; echo '== 沒有先清成 0'; cat $T/2; echo '== 21.6 的實驗：line 放進唯讀的段'; cat $T/3
echo '== 一啟動就壞的 shell'; cat $T/4 $T/5; echo '== 打很快：read 到 Enter 就停'; cat $T/6; echo; echo '== 打很快：read 有多少拿多少'; cat $T/7; echo; echo '== 沒有 SHELL.ELF'; cat $T/8
rm -rf $T
