#!/bin/bash
# Step 27 的實驗（真的 i686-elf-gcc）：dup2 兩個一樣、後一段不讀、緩衝區變大、shell 從 pipe 讀指令、數兩邊睡了幾次。
# 用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); T=$(mktemp -d); mkdir $T/o; git -C "$R" archive 83afb12 | tar x -C $T/o
b(){ cp -r $T/o $T/w$1; cd $T/w$1; }
# type "字串"：變成 sendkey
type_(){ python3 - "$1" <<'P'
import sys
m={' ':'spc','.':'dot','|':'shift-backslash','>':'shift-dot','\n':'ret','-':'minus'}
for c in sys.argv[1]+'\n': print('sendkey',m.get(c,c)); 
P
}
run(){ make 2>&1 | grep -E 'rror' ; { sleep 10; for l in "$@"; do type_ "$l" | while read x; do echo "$x"; sleep .12; done; sleep 1.5; done; echo quit; } | timeout 60 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -monitor stdio -serial file:s.log >/dev/null 2>&1; tr -d '\r' < s.log > s.txt; }
sh_(){ sed -n '/^vibeOS> /,$p' s.txt | head -${1:-9} | cut -c1-110; }
hello(){ python3 - "$1" <<'P'
import sys
s=open('user/hello.c').read(); a=s.index('int main(void) {'); open('user/hello.c','w').write(s[:a]+sys.argv[1])
P
}
D='int main(void) {
    char b[24];
    int fd = open("readme.txt");
    int r = dup2(fd, fd);
    int fd2 = open("notes.txt");
    int n = read(fd, b, 23);
    puts("fd "); putd(fd); puts(", dup2 = "); putd(r); puts(", then open notes.txt = "); putd(fd2); puts("\n");
    puts("read(readme fd) = \""); write(1, b, n > 0 ? n : 0); puts("\"\n");
    return 7;
}
'
same(){ sed -i 's|^    if (from != to) { .*|    {|' kernel/file.c; }
wf(){ python3 - <<'P'
p='user/shell.c'; s=open(p).read(); o='        pids[started++] = pid;\n'; assert o in s
open(p,'w').write(s.replace(o,o+'        int code;\n        wait(pid, &code);\n',1))
P
}
( b 1; hello "$D"; run hello; sh_ 6 ) > $T/1 2>&1 &
( b 2; hello "$D"; same; run hello; sh_ 6 ) > $T/2 2>&1 &
( b 3; run "cat notes.txt | echo hi" "echo echo hi | shell" "exit | wc" "ps"; sh_ 22 ) > $T/3 2>&1 &
( b 4; wf; sed -i 's/^#define PIPE_SIZE .*/#define PIPE_SIZE 4096/' kernel/pipe.h; grep -h '^#define PIPE_SIZE' kernel/pipe.h; run "cat notes.txt | wc" "cat shell.elf | wc" "echo hi"; sh_ 5 ) > $T/4 2>&1 &
( b 5; python3 - <<'P'
p='kernel/pipe.c'; s=open(p).read()
s=s.replace("struct pipe *pipe_create(void) {","static uint32_t rs, ws;\nstruct pipe *pipe_create(void) {",1).replace("        sleep_on(&p->readers);","        rs++; sleep_on(&p->readers);",1).replace("            sleep_on(&p->writers);","            ws++; sleep_on(&p->writers);",1)
s=s.replace("        kfree(p);      ","        vga_write(\"[pipe: reader slept \"); print_dec(rs); vga_write(\", writer slept \"); print_dec(ws); vga_write(\"]\\n\"); rs = ws = 0;\n        kfree(p);      ",1).replace('#include "wait.h"','#include "wait.h"\n#include "vga.h"\n#include "print.h"',1)
open(p,'w').write(s)
P
run "cat notes.txt | wc"; sh_ 4 ) > $T/5 2>&1 &
( b 6; run "cat shell.elf > a.txt" "cat shell.elf > b.txt" "cat shell.elf > c.txt" "cat shell.elf > d.txt" "ls"; sh_ 40 | grep -E '> [a-d].txt|cat:|SHELL.ELF|^  [A-D].TXT' ) > $T/6 2>&1 &
wait
echo '== 原本：dup2(fd, fd)，再開另一個檔案'; cat $T/1; echo '== dup2 沒有先看兩個一不一樣'; cat $T/2; echo '== 後一段不讀、shell 從 pipe 讀、exit 在管線裡'; cat $T/3
echo '== 啟動一段就等一段，緩衝區改成 4096'; cat $T/4; echo; echo '== 兩邊各睡了幾次'; cat $T/5; echo '== 一直存，存到磁碟滿'; cat $T/6
rm -rf $T
