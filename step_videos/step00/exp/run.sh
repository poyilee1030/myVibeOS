#!/bin/bash
# 在 repo 根目錄跑。查證 Step 0 的幾句話；輸出存成 step_videos/step00/exp/run.out
export PATH="$HOME/opt/cross/bin:$PATH" LC_ALL=C; T=$(mktemp -d); F=docs/examples/step00/freestanding.c
echo '== gcc -c 真正執行了哪幾支程式'
i686-elf-gcc -### -ffreestanding -c -o $T/fs.o $F 2>&1 | grep '^ ' | awk '{n=split($1,a,"/");print a[n]}'
echo '== 加上 -save-temps'
i686-elf-gcc -### -save-temps=obj -ffreestanding -c -o $T/fs.o $F 2>&1 | grep '^ ' | awk '{n=split($1,a,"/");print a[n], $2}'
echo '== 不加 -nostdlib，直接用 i686-elf-gcc 連結'
i686-elf-gcc -ffreestanding -o $T/fs.elf docs/examples/step00/div64.c 2>&1 | sed 's#.*/\(ld\|collect2\)#\1#'
echo '== Step 1 的 Makefile'
git show a12b06b:Makefile | grep -E '^(AS|LD|OBJCOPY|CC) '
echo '== Step 4 的 Makefile'
git show 8400964:Makefile | grep -E '^(AS|LD|OBJCOPY|CC) '
echo '== gcc 自己附的標頭（不算 intrin）'
ls "$(i686-elf-gcc -print-file-name=include)" | grep '\.h$' | grep -v intrin | tr '\n' ' '
