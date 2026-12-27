#!/bin/bash
# Step 20 的實驗（真的 i686-elf-gcc）：兩個讀者搶鍵盤、先等再查指標、先拿字再查緩衝區、一直不 wait。用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); T=$(mktemp -d); mkdir $T/o; git -C "$R" archive 792329a | tar x -C $T/o
b(){ cp -r $T/o $T/$1; cd $T/$1; }
keys(){ { sleep "$1"; shift; for k in "$@"; do echo "sendkey $k"; sleep .35; done; sleep 2; echo quit; } ; }
run(){ make 2>&1 | grep rror; if [ $# -gt 0 ]; then keys "$@" | timeout 40 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -monitor stdio -serial file:s.log >/dev/null 2>&1; else timeout 12 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:s.log >/dev/null 2>&1; fi; tr -d '\r' < s.log > s.txt; }
sp(){ python3 - "$1" <<'P'
import sys
s=open('user/spawn.c').read(); a=s.index('int main(void) {'); open('user/spawn.c','w').write(s[:a]+'int main(void) {\n'+sys.argv[1]+'\n    return 0;\n}\n')
P
}
P='    int a = spawn("COUNTER.ELF"); int c = 42; int r = wait(a, (int *)0x00100000); int r2 = wait(a, &c);
    begin(); s("wait(kernel address) = "); d(r); s(", then wait again = "); d(r2); s(", code "); d(c); end();'
Z='    begin(); s("9 x spawn, no wait:"); int v[9]; for (int i = 0; i < 9; i++) v[i] = spawn("COUNTER.ELF");
    for (int i = 0; i < 9; i++) { s(" "); d(v[i]); } end();'
( b w0; sp "$P"; run; grep -a '^spawn:' s.txt ) > $T/1 2>&1 &
( b w1; sp "$P"; python3 - <<'X'
p='kernel/syscall.c'; s=open(p).read(); a=s.index("    if (ucode && !user_range_ok("); e=s.index("    }\n",a)+6; s=s[:a]+s[e:]
s=s.replace("        copy_to_user(ucode, &code, sizeof code);","        if (copy_to_user(ucode, &code, sizeof code) != 0) return -EFAULT;",1); open(p,'w').write(s)
X
run; grep -a '^spawn:' s.txt ) > $T/2 2>&1 &
( b z; sp "$Z"; run; grep -a '^spawn:' s.txt ) > $T/3 2>&1 &
bad(){ sed -i 's|^    for (;;) {|    int e = read(0, (char *)0x40000000, 16);\n    puts("echoline: read into the text page = "); putd(e); puts("\\n");\n    for (;;) {|' user/echoline.c; }
K="r u n spc e c h o l i n e ret h i spc t h e r e ret"
( b e0; bad; run 6 $K; sed -n '/^vibeOS> run echo/,$p' s.txt | grep -a echoline: ) > $T/4 2>&1 &
( b e1; bad; python3 - <<'X'
p='kernel/syscall.c'; s=open(p).read(); a=s.index("    if (!user_range_ok(ubuf, most, 1)) {"); e=s.index("    }\n",a)+6; s=s[:a]+"    (void)most;\n"+s[e:]; open(p,'w').write(s)
X
run 6 $K; sed -n '/^vibeOS> run echo/,$p' s.txt | grep -a echoline: ) > $T/5 2>&1 &
# 兩個讀者：echoline（pid 偶數的那一份）再啟動一份自己就結束，留下的孤兒和 shell 一起讀鍵盤。
# 把「讀 buf[tail]」與「tail++」之間塞兩千萬圈的空迴圈，讓 IRQ0 一定會插進來。
race(){ sed -i '0,/^int main(void) {/s||int main(void) {\n    if (getpid() % 2 == 0) { spawn("ECHOLINE.ELF"); return 0; }|' user/echoline.c
 sed -i 's|write(1, &buf\[i\], 1); .*|{ char m[3] = { (char)91, buf[i], (char)93 }; write(1, m, 3); }|' user/echoline.c
 python3 - "$1" <<'X'
import sys
p='kernel/keyboard.c'; s=open(p).read()
s=s.replace("        tail++; ","        extern volatile uint32_t slow; for (slow = 0; slow < 20000000u; slow++) { }\n        tail++; ",1)+"\nvolatile uint32_t slow;\n"
if sys.argv[1]=='0': s=s.replace("    uint32_t flags = irq_save();\n    int c = getchar_locked();\n    irq_restore(flags);","    int c = getchar_locked();",1)
open(p,'w').write(s)
X
}
KK="r u n spc e c h o l i n e ret"; A="a b c d e f g h i j k l"
for v in 0 1; do ( b race$v; race $v; make 2>&1 | grep rror; { sleep 6; for k in $KK; do echo "sendkey $k"; sleep .6; done; sleep 2; for k in $A; do echo "sendkey $k"; sleep .6; done; sleep 2; echo quit; } | timeout 60 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -monitor stdio -serial file:s.log >/dev/null 2>&1; tr -d '\r' < s.log | sed -n '/^echoline: type/,$p' | sed 1d ) > $T/r$v 2>&1 & done
wait
echo '== 原本：放結束碼的指標是壞的'; cat $T/1; echo '== 先等、再查指標'; cat $T/2; echo '== 一直 spawn、都不 wait'; cat $T/3
echo '== 原本：第一次 read 的緩衝區是壞的，打 hi there'; cat $T/4; echo '== 先拿字、再查緩衝區'; cat $T/5
echo '== 兩個讀者、不關中斷，打 a 到 l'; cat $T/r0; echo; echo '== 兩個讀者、關中斷，打 a 到 l'; cat $T/r1; echo
rm -rf $T
