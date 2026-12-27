#!/bin/bash
# Step 24 的實驗（真的 i686-elf-gcc）：換了 CR3 才讀 argv、不檢查 argv 裡的指標、malloc 進 kernel 幾次、堆疊跳過空的那一頁。
# 用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); T=$(mktemp -d); mkdir $T/o; git -C "$R" archive a864165 | tar x -C $T/o
b(){ cp -r $T/o $T/w$1; cd $T/w$1; }
run(){ make 2>&1 | grep -E 'rror' ; { sleep 8; for k in "$@"; do echo "sendkey $k"; sleep .15; done; sleep 2; echo quit; } | timeout 40 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -monitor stdio -serial file:s.log >/dev/null 2>&1; tr -d '\r' < s.log > s.txt; }
AO="a r g s spc o n e ret"
late(){ python3 - "$1" <<'P'
import sys
p='kernel/syscall.c'; s=open(p).read()
s=s.replace("static int args_from_user(struct exec_args *a, uint32_t uargv) {\n","uint32_t late_uargv;\nstatic int args_from_user(struct exec_args *a, uint32_t uargv) {\n    late_uargv = uargv;\n",1)
if sys.argv[1]=='str': s=s.replace("        a->off[i] = a->len;","        extern uint32_t late_p[9]; late_p[i] = p;\n        a->off[i] = a->len;",1)
open(p,'w').write(s)
p='kernel/elf.c'; s=open(p).read()
if sys.argv[1]=='all':
    c='''extern uint32_t late_uargv;
static uint32_t push_args(struct exec_args *a) {
    if (late_uargv) {      /* 換了 CR3 才讀呼叫者的 argv */
        a->argc = a->len = 0;
        for (uint32_t *v = (uint32_t *)late_uargv; *v; v++) {
            const char *q = (const char *)*v;
            a->off[a->argc++] = a->len;
            do { a->text[a->len++] = *q; } while (*q++);
        }
    }
'''
else:
    c='''uint32_t late_p[9]; extern uint32_t late_uargv;
static uint32_t push_args(struct exec_args *a) {
    if (late_uargv) {      /* 指標先讀好了，字串換了 CR3 才讀 */
        a->len = 0;
        for (uint32_t i = 0; i < a->argc; i++) {
            const char *q = (const char *)late_p[i];
            a->off[i] = a->len;
            do { a->text[a->len++] = *q; } while (*q++ && a->len < 200);
        }
    }
'''
s=s.replace("static uint32_t push_args(const struct exec_args *a) {\n",c,1).replace("push_args(args)","push_args((struct exec_args *)args)",1)
open(p,'w').write(s)
P
}
hello(){ python3 - "$1" <<'P'
import sys
s=open('user/hello.c').read(); a=s.index('int main(void) {'); open('user/hello.c','w').write(s[:a]+sys.argv[1])
P
}
sh_(){ sed -n '/^vibeOS> /,$p' s.txt | head -${1:-4} | cut -c1-110; }
( b 1; late all; run $AO; sh_ ) > $T/1 2>&1 &
( b 2; late str; run $AO; sh_ 3; tail -n 1 s.txt ) > $T/2 2>&1 &
EV='int main(void) {\n    char *v[] = { "args", (char *)ADDR, 0 };\n    int p = spawnv("ARGS.ELF", v), c = 0;\n    if (p > 0) wait(p, \&c); else { puts("spawnv = "); putd(p); puts("\\n"); }\n    return 7;\n}\n'
ev(){ make > /dev/null 2>&1; A=$(python3 -c "
d=open('build/stage2.bin','rb').read(); print(hex(0x7e00+d.index(b'task_exit: PANIC')))"); hello "$(printf "$(echo "$EV" | sed "s/ADDR/$A/; s/\\\\&/\&/; s/\\\\\"/\"/g; s/\\\\\\\\n/\\\\\\\\n/g")")"; }
nochk(){ sed -i 's|int n = copy_str_from_user(a->text + a->len, p, ARG_BYTES_MAX - a->len);|int n = 0; while ((a->text[a->len + n] = ((const char *)p)[n])) n++;|' kernel/syscall.c; }
( b 3; ev; run h e l l o ret; sh_ 3 ) > $T/3 2>&1 &
( b 4; nochk; ev; run h e l l o ret; sh_ 3 ) > $T/4 2>&1 &
( b 5; python3 - <<'P'
import re
p='user/malloc.c'; s=open(p).read(); s=s.replace("sbrk((int)","(puts(\"[sbrk] \"), sbrk)((int)"); n=s.count('[sbrk]')
if not n: s=re.sub(r"= sbrk\(",'= (puts("[sbrk] "), sbrk)(',s)
open(p,'w').write(s)
P
run; grep -aE '^(\[sbrk\] )*heap: (malloc|free the middle|free all)' s.txt | head -5 ) > $T/5 2>&1 &
ST='static char *top;
static void __attribute__((noinline)) deep(int n) { volatile char a[9000]; for (int i = 0; i < n; i++) a[i] = 7; }
static void __attribute__((noinline)) small(int n) { volatile char a[1000]; a[0] = (char)n; if (n) small(n - 1); a[1] = 1; }
int main(int argc, char **argv) {
    (void)argv; top = (char *)0x403fe000; sbrk((int)(top - (char *)sbrk(0))); for (int i = 1; i <= 100; i++) top[-i] = 85;
    if (argc > 1) { puts("recursion: 1000 bytes each\n"); small(20); }
    else { deep(500); int bad = 0; for (int i = 1; i <= 2048; i++) bad += top[-i] == 7; puts("one 9000-byte array: "); putd(bad); puts(" bytes of the heap overwritten\n"); }
    return 7;
}
'
( b 6; hello "$ST"; run h e l l o ret h e l l o spc x ret; sed -n '/^vibeOS> hello/,$p' s.txt | cut -c1-110 ) > $T/6 2>&1 &
wait
echo '== argv 換了 CR3 才讀'; cat $T/1; echo '== 指標先讀、字串換了 CR3 才讀'; cat $T/2; echo '== 原本：argv[1] 指到 kernel'; cat $T/3; echo '== 不檢查 argv 裡的指標'; cat $T/4
echo '== malloc 什麼時候進 kernel'; cat $T/5; echo '== 堆疊和 heap 之間空的那一頁'; cat $T/6
rm -rf $T
