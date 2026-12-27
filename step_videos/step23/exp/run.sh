#!/bin/bash
# Step 23 的實驗（真的 i686-elf-gcc）：寫到一半「斷電」（kernel 停住），再從主機讀 disk.img；FAT 項目蓋掉隔壁、忘了接鏈。
# 用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); T=$(mktemp -d); mkdir $T/o; git -C "$R" archive 9bda72a | tar x -C $T/o
b(){ cp -r $T/o $T/w$1; cd $T/w$1; }
run(){ make 2>&1 | grep rror; cp build/os.img build/disk.img; timeout 14 qemu-system-x86_64 -drive format=raw,file=build/disk.img -display none -serial file:s.log >/dev/null 2>&1; tr -d '\r' < s.log > s.txt; }
prog(){ python3 - "$1" <<'P'
import sys
s=open('user/wfile.c').read(); a=s.index('int main(void) {'); open('user/wfile.c','w').write(s[:a]+'int main(void) {\n    static char big[600]; for (int i = 0; i < 600; i++) big[i] = (char)65;\n    int fd; (void)big; (void)fd;\n'+sys.argv[1]+'\n    return 0;\n}\n')
P
}
# 內容以 CUT 開頭的那一次 write：data-first = 原本的順序，停在 FAT 寫完、目錄項還沒改；entry-first = 先改 FAT 與目錄項，停在資料還沒寫
cut_(){ python3 - "$1" <<'P'
import sys
p='kernel/fat.c'; s=open(p).read()
H='{ vga_write("POWER CUT\\n"); for (;;) __asm__ volatile ("cli; hlt"); }'
t='((const uint8_t *)buf)[0] == 67 && len >= 3 && ((const uint8_t *)buf)[1] == 85 && ((const uint8_t *)buf)[2] == 84'
if sys.argv[1]=='data-first':
    s=s.replace("    if (off + done > f->size) f->size = off + done;\n    if (update_entry","    if ("+t+") "+H+"\n    if (off + done > f->size) f->size = off + done;\n    if (update_entry",1)
else:
    s=s.replace("    /* 走到 off 所在的 cluster；","    if ("+t+") { f->size = off + len; fat_flush(); update_entry(f); "+H+" }\n    /* 走到 off 所在的 cluster；",1)
assert 'POWER CUT' in s; open(p,'w').write(s)
P
}
look(){ python3 - "$@" <<'P'
import sys
fs=open('build/disk.img','rb').read()[129*512:385*512]; fat=fs[512:1024]
def nx(n):
    w=fat[n+n//2]|fat[n+n//2+1]<<8
    return w>>4 if n&1 else w&0xfff
used={c for c in range(2,251) if nx(c)}
for i in range(64):
    e=fs[3*512+i*32:3*512+i*32+32]
    if e[0]==0: break
    if e[0]==0xE5 or e[11]&8: continue
    name=e[:8].decode().strip()+'.'+e[8:11].decode().strip(); c=e[26]|e[27]<<8; size=int.from_bytes(e[28:32],'little'); ch=[]
    while 2<=c<251 and c not in ch: ch.append(c); c=nx(c)
    used-=set(ch)
    if name in sys.argv[1:]:
        d=b''.join(fs[(7+c-2)*512:(7+c-1)*512] for c in ch)[:size]
        print(f'{name}: {size} bytes, {len(ch)} cluster, "{d[:22].decode()}"')
print(f'沒有人用的 cluster：{len(used)} 個')
P
}
TWO='    int g = creat("b.txt"); fd = creat("a.txt"); static char bb[512]; for (int i = 0; i < 512; i++) bb[i] = 66;
    puts("two:"); for (int r = 0; r < 3; r++) { puts(" "); putd(write(fd, big, 512)); puts(" "); putd(write(g, bb, 512)); } puts("\n");'
( b 1; prog '    fd = creat("b.txt"); write(fd, "CUT new data", 12);'; cut_ data-first; run; look B.TXT ) > $T/1 2>&1 &
( b 2; prog '    fd = creat("a.txt"); write(fd, big, 500); big[0] = 67; big[1] = 85; big[2] = 84; write(fd, big, 100);'; cut_ data-first; run; look A.TXT ) > $T/2 2>&1 &
( b 3; prog '    fd = creat("a.txt"); write(fd, "old old old!", 12); fd = open("a.txt"); write(fd, "CUT new", 7);'; cut_ data-first; run; look A.TXT ) > $T/3 2>&1 &
( b 4; prog '    fd = creat("a.txt"); write(fd, "my secret password", 18); close(fd); unlink("a.txt"); fd = creat("b.txt"); write(fd, "CUT new data", 12);'; cut_ entry-first; run; look B.TXT ) > $T/4 2>&1 &
( b 5; python3 - <<'P'
p='kernel/fat.c'; s=open(p).read()
s=s.replace("w = (uint16_t)((w & 0x000F) | (v << 4));","w = (uint16_t)(v << 4);").replace("w = (uint16_t)((w & 0xF000) | (v & 0x0FFF));","w = (uint16_t)(v & 0x0FFF);"); open(p,'w').write(s)
P
run; grep -aE '^\[test\] (fat write|fat unlink|FAIL|PASS: (fat write|wfile))' s.txt; look ) > $T/5 2>&1 &
( b 7; prog "$TWO"; python3 - <<'P'
p='kernel/fat.c'; s=open(p).read()
s=s.replace("w = (uint16_t)((w & 0x000F) | (v << 4));","w = (uint16_t)(v << 4);").replace("w = (uint16_t)((w & 0xF000) | (v & 0x0FFF));","w = (uint16_t)(v & 0x0FFF);"); open(p,'w').write(s)
P
run; grep -aE '^two:' s.txt; look A.TXT B.TXT ) > $T/7 2>&1 &
( b 8; prog "$TWO"; run; grep -aE '^two:' s.txt; look A.TXT B.TXT ) > $T/8 2>&1 &
( b 6; python3 - <<'P'
import re
p='kernel/fat.c'; s=open(p).read(); a=s.index("int fat_write("); s=s[:a]+re.sub(r"\n\s*fat_set\(c, next\);[^\n]*","",s[a:]); open(p,'w').write(s)
P
run; grep -aE '^\[test\] (fat write|fat unlink|FAIL|PASS: (fat write|wfile))' s.txt; look ) > $T/6 2>&1 &
wait
echo '== 原本的順序，斷在目錄項之前：新檔案'; cat $T/1; echo '== 同上：500 bytes 的檔案再寫 100'; cat $T/2; echo '== 同上：蓋掉檔案開頭的 7 個 byte'; cat $T/3
echo '== 反過來，先改目錄項：刪掉 a.txt 之後寫 b.txt'; cat $T/4; echo '== FAT 項目不保留隔壁的 4 位'; cat $T/5; echo '== 同上，兩個檔案輪流變長'; cat $T/7; echo '== 原本的程式，兩個檔案輪流變長'; cat $T/8; echo '== 忘了把舊的最後一個接上'; cat $T/6
rm -rf $T
