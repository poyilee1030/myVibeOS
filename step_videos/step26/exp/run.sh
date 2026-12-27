#!/bin/bash
# Step 26 的實驗（真的 i686-elf-gcc）：抄了幾頁、exec 先拆舊的、kernel 替使用者寫時的兩道保護、refs 忘了加。
# 用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); T=$(mktemp -d); mkdir $T/o; git -C "$R" archive 5f93990 | tar x -C $T/o
b(){ cp -r $T/o $T/w$1; cd $T/w$1; }
run(){ make 2>&1 | grep -E 'rror' ; { sleep 10; for k in "$@"; do echo "sendkey $k"; sleep .15; done; sleep 2; echo quit; } | timeout 60 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -monitor stdio -serial file:s.log >/dev/null 2>&1; tr -d '\r' < s.log > s.txt; }
sh_(){ sed -n '/^vibeOS> hello/,$p' s.txt | sed 1d | head -${1:-4} | cut -c1-120; }
H="h e l l o ret"
hello(){ python3 - "$1" <<'P'
import sys
s=open('user/hello.c').read(); a=s.index('int main(void) {'); open('user/hello.c','w').write(s[:a]+sys.argv[1])
P
}
nocow(){ sed -i 's|^            cow_break(v);  .*||' kernel/paging.c; }
nowp(){ sed -i 's/^    cr0 |= CR0_WP;//' kernel/paging.c; }
pass(){ sed -i 's#^            cow_break(v);  .*#            if ((*pte \& (PG_PRESENT | PG_USER)) == (PG_PRESENT | PG_USER)) { if (v >= (last \& 0xFFFFF000u)) return 1; continue; }#' kernel/paging.c; }
rd(){ grep -aE '^fork: (child read|parent reads)|^fork: the parent|^\[test\] (FAIL|PASS): fork' s.txt; }
CNT='int main(void) {
    char *p = (char *)sbrk(100 * 4096);
    for (int i = 0; i < 100; i++) p[i * 4096] = 1;
    int pid = fork();
    if (pid == 0) { for (int i = 0; i < 3; i++) p[i * 4096] = 2; return 0; }
    wait(pid, 0);
    for (int i = 0; i < 100; i++) p[i * 4096] = 3;
    return 7;
}
'
( b 1; hello "$CNT"; python3 - <<'P'
p='kernel/paging.c'; s=open(p).read()
s=s.replace("int cow_break(uint32_t virt) {\n","uint32_t cow_n[2];\nint cow_break(uint32_t virt) {\n",1)
s=s.replace("            r = pd_map(pd, virt, old, keep); ","            if (virt < 0x40100000) cow_n[1]++;\n            r = pd_map(pd, virt, old, keep); ",1).replace("            if (frame) {\n                uint8_t *p","            if (frame) {\n                if (virt < 0x40100000) cow_n[0]++;\n                uint8_t *p",1)
open(p,'w').write(s)
p='kernel/task.c'; s=open(p).read()
s=s.replace("void task_exit(void) {\n","extern uint32_t cow_n[2];\nvoid task_exit(void) {\n    if (cow_n[0] + cow_n[1]) { vga_write(\"pid \"); print_dec(current->pid); vga_write(\": copied \"); print_dec(cow_n[0]); vga_write(\" pages, just made \"); print_dec(cow_n[1]); vga_write(\" writable\\n\"); cow_n[0] = cow_n[1] = 0; }\n",1)
if '"print.h"' not in s: s=s.replace('#include "task.h"','#include "task.h"\n#include "print.h"',1)
open(p,'w').write(s)
P
run $H; sh_ 4 ) > $T/1 2>&1 &
EX='int main(void) {
    char *none[] = { "x", 0 };
    int e = execv("nosuch.elf", none);
    puts("exec = "); putd(e); puts(", still here\n");
    int p = spawn("COUNTER.ELF"), c = 0;
    puts("spawn = "); putd(p); puts("\n");
    wait(p, &c);
    puts("still fine, code "); putd(c); puts("\n");
    return 7;
}
'
( b 2; hello "$EX"; run $H; sh_ 6 ) > $T/2 2>&1 &
( b 3; hello "$EX"; python3 - <<'P'
p='kernel/process.c'; s=open(p).read(); a=s.index("int process_exec("); h,t=s[:a],s[a:]
t=t.replace("    int e = load_image(","    pd_destroy(old);              /* 先拆舊的 */\n    int e = load_image(",1).replace("    task_exec(f.name, &u);\n    pd_destroy(old);\n","    task_exec(f.name, &u);\n",1)
open(p,'w').write(h+t)
P
sed -i 's|^    print_result("fork", .*|    (void)fork_selftest; (void)cow_ok;|' kernel/kernel.c
run $H; sh_ 7 ) > $T/3 2>&1 &
( b 4; nocow; nowp; run; rd ) > $T/4 2>&1 &
SHR='static char page[8192] __attribute__((aligned(4096)));
int main(void) {
    int pid, fd = open("notes.txt"); page[0] = 45;
    pid = fork();
    if (pid == 0) { int n = read(fd, page, 10); puts("child: read = "); putd(n); puts("\n"); return 0; }
    wait(pid, 0);
    puts("parent: my page says \""); write(1, page, 10); puts("\"\n");
    return 7;
}
'
( b 5; hello "$SHR"; pass; run $H; sh_ 3 | tr -d '\000' ) > $T/5 2>&1 &
( b 6; hello "$SHR"; pass; nowp; run $H; sh_ 3 | tr -d '\000' ) > $T/6 2>&1 &
( b 8; hello "$SHR"; run $H; sh_ 3 | tr -d '\000' ) > $T/8 2>&1 &
( b 7; sed -i 's|^            to->files\[fd\]->refs++;||' kernel/file.c; run; grep -aE '^kfree|^fork: (child read|parent reads)|^\[test\] (FAIL|PASS): fork|^EXC' s.txt | head -5 | cut -c1-110 ) > $T/7 2>&1 &
wait
echo '== 100 頁：小孩寫 3 頁、結束，爸爸再寫 100 頁'; cat $T/1; echo '== 原本：exec 失敗'; cat $T/2; echo '== exec 先拆舊的，才載新的'; cat $T/3
echo '== 不分開 ＋ 關掉 CR0.WP：read'; cat $T/4; 
echo '== 原本：小孩 read 進共用的頁'; cat $T/8; echo '== COW 直接放行（WP 開著）'; cat $T/5; echo '== COW 直接放行 ＋ 關掉 CR0.WP'; cat $T/6; echo '== refs 忘了加'; cat $T/7
rm -rf $T
