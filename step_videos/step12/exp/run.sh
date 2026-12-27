#!/bin/bash
# Step 12 的實驗：重設次數、空行 Backspace、參數太多、指令跑很久時的按鍵。用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); T=$(mktemp -d); mkdir $T/o; git -C "$R" archive 9ee6b97 | tar x -C $T/o
# keys "文字"：文字變成 sendkey；^ 是 Enter、< 是 Backspace、空白是 spc、~ 是停一秒
keys(){ echo 'sleep 3'; python3 - "$1" <<'P'
import sys
for c in sys.argv[1]:
    print('sleep 1' if c=='~' else 'sendkey '+{'^':'ret','<':'backspace',' ':'spc'}.get(c,c))
print('sleep 1')
P
}
# t 名字 按鍵 sed 指令：在自己的目錄改、建、跑，印出 shell: 之後的部分
t(){ cp -r $T/o $T/$1; ( cd $T/$1; [ -n "$3" ] && { sed -i "$3" kernel/shell.c; cmp -s kernel/shell.c $T/o/kernel/shell.c && echo 沒改到; }; make 2>&1 | grep rror; keys "$2" > k; echo shell: > e
 scripts/qemu-check.sh -t ${4:-20} -k k -l log e >/dev/null; sed -n '/^shell:/,$p' log | tr -d '\r' ) > $T/$1.out 2>&1; }
r(){ cp -r $T/o $T/$1; ( cd $T/$1; make >/dev/null 2>&1; ( sleep 4; for k in $2; do echo "sendkey $k"; sleep .1; done; sleep 2; [ -z "$2" ] && echo quit; sleep 1 ) | timeout 12 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:s.log -monitor stdio $3 -d cpu_reset -D reset.log >/dev/null 2>&1; grep -a -c 'CPU Reset' reset.log ) > $T/$1.out; }
r r0 "" -no-reboot & r r1 "r e b o o t ret" -no-reboot & r r2 "r e b o o t ret" "" &
wait
B='s|^                if (len > 0) { .*$|                if (1) {|'
t bs 'echo hi^<mem^mem^' "$B" & t bs0 'echo hi^<mem^' '' &
t argv 'echo 1 2 3 4 5 6 7 8 9 a b c d e f g h i j k l m n o^mem^' 's|^        if (argc == SHELL_ARGS_MAX) {|        if (0) {|' &
wait
S='s|^static void cmd_echo(int argc, char \*\*argv) {$|&\n    uint32_t t0 = pit_ticks(); while (pit_ticks() - t0 < 1000) __asm__ volatile ("hlt");  /* 實驗：這個指令要跑 10 秒 */|'
t slow 'echo^aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa~~~~~~~~~' "$S" 40 &
wait
echo '== CPU Reset 的次數（-d cpu_reset）'
echo "開機後直接 quit：$(cat $T/r0.out)"; echo "打 reboot（-no-reboot）：$(cat $T/r1.out)"; echo "打 reboot（真的重開）：$(cat $T/r2.out)"
echo '== 空行按 Backspace，再打 mem（原本的程式）'; cat $T/bs0.out
echo '== 拿掉 len > 0：空行按 Backspace，再打 mem、Enter，再打一次'; cat -v $T/bs.out
echo '== parse 不檢查參數個數，打 25 個參數'; cat $T/argv.out
echo '== 指令跑 10 秒，期間打 40 個 a（80 個 scancode）'; python3 -c 'import re,sys;print(re.sub(r"a{10,}",lambda m:"<%d 個 a>"%len(m[0]),open(sys.argv[1]).read()))' $T/slow.out
rm -rf $T
