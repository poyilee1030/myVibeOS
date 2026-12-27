#!/bin/bash
# Step 22 的實驗（真的 i686-elf-gcc、QEMU 8.2.2）：不等 DRQ 時每一次讀到的是誰、少了哪些等待看不出來、
# LBA 高 4 位忘了放。用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); T=$(mktemp -d); mkdir $T/o; git -C "$R" archive 5f6fd9b | tar x -C $T/o
b(){ cp -r $T/o $T/w$1; cd $T/w$1; }
run(){ make 2>&1 | grep rror; timeout ${1:-12} qemu-system-x86_64 -drive format=raw,file=${2:-build/os.img} -display none -serial file:s.log >/dev/null 2>&1; tr -d '\r' < s.log > s.txt; }
sub(){ python3 - "$@" <<'P'
import sys
p,a,b=sys.argv[1:4]; s=open(p).read(); a=a.encode().decode('unicode_escape').encode('latin1').decode() if '\\' in a else a
assert a in s,a; open(p,'w').write(s.replace(a,b))
P
}
TRACE='            insw(ATA_DATA, p, ATA_SECTOR_SIZE / 2);
            { uint32_t h = 0; for (uint32_t q = 0; q < 512; q++) h = h * 31 + p[q]; uint32_t z = 0, g = 0; while (z < 512 && !p[z]) z++; for (uint32_t q = z; q < 512; q++) g = g * 31 + p[q];
              vga_write("RD "); print_dec(lba + i); vga_putchar(32); print_dec(h); vga_putchar(32); print_dec(z); vga_putchar(32); print_dec(g); vga_putchar(10); }'
trace(){ python3 - "$TRACE" <<'P'
import sys
p='kernel/ata.c'; s=open(p).read(); s=s.replace("            insw(ATA_DATA, p, ATA_SECTOR_SIZE / 2);",sys.argv[1],1); open(p,'w').write(s)
P
}
nodrq(){ python3 - <<'P'
p='kernel/ata.c'; s=open(p).read(); a=s.index("            if (wait_drq() != 0) {                 /* ④"); e=s.index("            }\n",a)+14; open(p,'w').write(s[:a]+s[e:])
P
}
who(){ python3 - <<'P'
img=open('build/os.img','rb').read(); m={}
def h(b):
    v=0
    for x in b: v=(v*31+x)&0xffffffff
    return v
for i in range(len(img)//512-1,-1,-1): m[h(img[i*512:i*512+512])]=i
m[0]='全部是 0'
import re
for n,x in enumerate(re.findall(r'RD (\d+) (\d+) (\d+) (\d+)\n',open('s.txt',errors='replace').read())[:7],1):
    lba,v,z,g=map(int,x); w=m.get(v)
    if w is None:
        w='混在一起，不是任何一個磁區'
        for i in range(len(img)//512):
            if z and z<512 and h(img[i*512:i*512+512-z])==g: w=f'前面 {z} 個 0，後面才是 LBA {i} 的開頭'; break
    print(f'第 {n} 次：要 LBA {lba}，拿到 '+(w if isinstance(w,str) else f'LBA {w}'))
P
}
t(){ echo "$1：$(grep -ac '^\[test\] PASS' s.txt) 項 PASS，$(grep -ac '^\[test\] FAIL' s.txt) 項 FAIL；$(python3 scripts/disk-check.py build/os.img | cut -c1-4) disk-check"; }
( b 1; trace; run; who ) > $T/1 2>&1 &
( b 3; run 14; t '原本' ) > $T/3 2>&1 &
( b 4; python3 - <<'P'
p='kernel/ata.c'; s=open(p).read(); a=s.index("static void delay400"); e=s.index("}\n}\n",a)+4; open(p,'w').write(s[:a]+"static void delay400(void) { }\n"+s[e:])
P
run 14; t '不等 400 ns' ) > $T/4 2>&1 &
( b 5; python3 - <<'P'
p='kernel/ata.c'; s=open(p).read(); s=s.replace("    if (wait_not_busy() == 0xFF) {\n        return -1;\n    }\n    outb(ATA_DRIVE","    outb(ATA_DRIVE",1); open(p,'w').write(s)
P
run 14; t '送命令前不等 BSY' ) > $T/5 2>&1 &
( b 6; sed -i 's|^    outb(ATA_COMMAND, CMD_FLUSH);||' kernel/ata.c; run 14; t '不送 flush' ) > $T/6 2>&1 &
# 9 GB 的稀疏映像：LBA 0x1000000 + 129 放一個記號
big(){ python3 - <<'P'
p='kernel/kernel.c'; s=open(p).read(); a=s.index("static int ata_selftest(void) {")+len("static int ata_selftest(void) {")
open(p,'w').write(s[:a]+'''
    ata_read(0x1000000 + FS_LBA, 1, ata_buf); ata_buf[11] = 0;
    vga_write("BIG LBA 16777345: \\""); vga_write((const char *)ata_buf + 3); vga_write("\\"\\n");
'''+s[a:])
P
make 2>&1 | grep rror; cp build/os.img big.img; truncate -s 9G big.img; printf 'xxxFAR AWAY' | dd of=big.img bs=512 seek=$((0x1000000+129)) conv=notrunc 2>/dev/null; run 8 big.img; grep -a '^BIG' s.txt; }
( b 7; big ) > $T/7 2>&1 &
( b 8; sed -i 's/0xE0 | ((lba >> 24) \& 0x0F)/0xE0/' kernel/ata.c; big ) > $T/8 2>&1 &
wait
# 不等 DRQ 有時間差，單獨跑五次
( b 2; trace; nodrq; for k in 1 2 3 4 5; do run 6; echo "-- 第 $k 遍"; who; done ) > $T/2 2>&1
echo '== 有等 DRQ'; cat $T/1; echo '== 不等 DRQ'; cat $T/2; echo '== 少一種等待，QEMU 看得出來嗎'; cat $T/3 $T/4 $T/5 $T/6
echo '== 9 GB 的硬碟，讀 8 GB 之後的磁區'; cat $T/7; echo '== 忘了 LBA 的高 4 位'; cat $T/8
rm -rf $T
