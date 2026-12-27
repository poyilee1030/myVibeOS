#!/bin/bash
# Step 15 的實驗（真的 i686-elf-gcc）：位址溢位、int 0x0E、號碼不檢查、不清堆疊頁、DF。用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); T=$(mktemp -d); mkdir $T/o; git -C "$R" archive 60cbf26 | tar x -C $T/o
b(){ cp -r $T/o $T/$1; cd $T/$1; }
main(){ python3 - "$1" <<'P'
import sys
s=open('user/hello.c').read(); a=s.index('int main(void) {'); open('user/hello.c','w').write(s[:a]+'int main(void) {\n'+sys.argv[1]+'\n    return 7;\n}\n')
P
}
q(){ make 2>&1 | grep rror; timeout 7 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:s.log >/dev/null 2>&1; sed -n '/^syscall:/,/^shell:/p' s.log | tr -d '\r' | sed 1d | grep -v '^shell' | head -${1:-6}; }
( b ovf; main '    puts("write(1, 0xFFFFFFF0, 32) = "); putd(write(1, (const char *)0xFFFFFFF0, 32)); puts("\n");'; q > $T/1 ) &
( b gate; main '    puts("int 0x0E ...\n"); __asm__ volatile ("int $0x0E");'; q > $T/2 ) &
( b nr; main '    puts("syscall 99 = "); putd(syscall3(99, 0, 0, 0)); puts("\n");'; sed -i 's/(n < SYS_COUNT \&\& table\[n\]) ? (uint32_t)table\[n\](r) : (uint32_t)-ENOSYS/(uint32_t)table[n](r)/' kernel/syscall.c; q > $T/3 ) &
( b df; main '    puts("std\n"); __asm__ volatile ("std"); int p = getpid(); __asm__ volatile ("cld"); puts("pid "); putd(p); puts("\n");'; q > $T/4 ) &
wait
echo '== write(1, 0xFFFFFFF0, 32)：位址加長度溢位'; cat $T/1; echo '== ring 3 執行 int 0x0E'; cat $T/2; echo '== 不檢查號碼，呼叫 99 號'; cat $T/3; echo '== std 之後呼叫 getpid'; cat $T/4
rm -rf $T
