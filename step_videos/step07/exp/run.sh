#!/bin/bash
# 在 repo 根目錄跑。① 除數高低 byte 寫反；② ticks 沒有 volatile，而且 pit.c 和主迴圈在同一個編譯單元
cd "$(git rev-parse --show-toplevel)"; export PATH="$HOME/opt/cross/bin:$PATH" LC_ALL=C.UTF-8; T=$(mktemp -d); R=$PWD
new(){ mkdir $T/$1; git -C $R archive a1a3f28 | tar x -C $T/$1; cd $T/$1; }
boot(){ make >make.log 2>&1 || tail -5 make.log; timeout $1 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:s.log 2>/dev/null; }
same(){ sed -i 's/build\/pit.o//' Makefile; sed -i '0,/#include "pit.h"/s//#include "pit.c"/' kernel/kernel.c; }
( new swap; python3 - <<'P'
p='kernel/pit.c'; s=open(p).read(); a='(uint8_t)(divisor & 0xFF));          /* 先低 byte */'; b='(uint8_t)((divisor >> 8) & 0xFF));   /* 後高 byte */'
assert a in s and b in s; s=s.replace(a,'@A').replace(b,a).replace('@A',b); open(p,'w').write(s)
P
boot 9; cp s.log $T/1 ) & ( new novol; same; sed -i 's/^static volatile uint32_t ticks;/static uint32_t ticks;/' kernel/pit.c; boot 7; cp s.log $T/2; i686-elf-objdump -d --no-show-raw-insn build/kernel.o > $T/2d ) & ( new vol; same; boot 7; cp s.log $T/3 ) & ( new ext; same; sed -i 's/^static volatile uint32_t ticks;/static uint32_t ticks;/' kernel/pit.c; sed -i 's/__asm__ volatile ("hlt");/__asm__ volatile ("hlt" : : );/' kernel/kernel.c; boot 7; cp s.log $T/4; i686-elf-objdump -d --no-show-raw-insn build/kernel.o > $T/4d ) & wait
echo '== ① 高低 byte 寫反：0x2E9B → 0x9B2E'; python3 -c 'print("除數", 0x9B2E, "，實際", round(1193182/0x9B2E,2), "Hz")'; echo "9 秒內印出的整秒："; grep -a 'tick=' $T/1
echo '== ② 同一個編譯單元、沒有 volatile：7 秒內'; grep -a -E 'counting|tick=|PASS' $T/2
echo '== 主迴圈（kernel_main 裡 hlt 附近）'; grep -B4 -A8 'hlt' $T/2d | head -20
echo '== ③ 同一個編譯單元、有 volatile：7 秒內'; grep -a -E 'tick=|PASS' $T/3
echo '== ④ 同 ②，但 hlt 寫成 extended asm：("hlt" : : )，7 秒內'; grep -a -E 'counting|tick=|PASS' $T/4
echo '== 主迴圈'; grep -B4 -A8 'hlt' $T/4d | head -20
rm -r $T
