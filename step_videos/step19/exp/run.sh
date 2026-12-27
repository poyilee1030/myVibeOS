#!/bin/bash
# Step 19 的實驗（真的 i686-elf-gcc）：fd 不檢查範圍、fd 表沒清、fat_read 直接寫使用者的位址。用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); T=$(mktemp -d); mkdir $T/o; git -C "$R" archive feb17c0 | tar x -C $T/o
b(){ cp -r $T/o $T/$1; cd $T/$1; }
q(){ make 2>&1 | grep rror; timeout 12 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:s.log >/dev/null 2>&1; tr -d '\r' < s.log > s.txt; sed -n '/^elf: FILES.ELF/,/^shell:/p' s.txt | sed 1d | grep -v ^shell; }
main(){ python3 - "$1" <<'P'
import sys
s=open('user/files.c').read(); a=s.index('int main(void) {'); open('user/files.c','w').write(s[:a]+'int main(void) {\n'+sys.argv[1]+'\n    return 0;\n}\n')
P
}
norange(){ python3 - <<'P'
p='kernel/file.c'; s=open(p).read(); a=s.index("    if ((uint32_t)fd < FD_FIRST"); e=s.index("    return t->files[fd];",a); open(p,'w').write(s[:a]+s[e:])
P
}
( b neg; norange; main '    say("close(-1) = ", close(-1));'; q | head -4 ) > $T/1 2>&1 &
( b eight; norange; main '    say("close(8) = ", close(8));'; q | head -5 ) > $T/2 2>&1 &
( b ok8; main '    say("close(-1) = ", close(-1));  say("close(8) = ", close(8));'; q | head -5 ) > $T/3 2>&1 &
( b noclr; python3 - <<'P'
import re
p='kernel/task.c'; s=open(p).read(); s2=re.sub(r"\n[^\n]*for \([^\n]*TASK_MAX_FILES[^\n]*\{\n[^\n]*files\[[^\n]*= 0;[^\n]*\n\s*\}","",s,1)
if s2==s: s2=re.sub(r"\n[^\n]*files\[[^\n]*= 0;[^\n]*","",s,1)
print('改到' if s2!=s else '沒改到'); open(p,'w').write(s2)
P
make 2>&1 | grep rror; timeout 12 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:s.log >/dev/null 2>&1; tr -d '\r' < s.log > s.txt; sed -n '/^tasks:/,$p' s.txt | grep -aE '^kfree|^#PF at|^EXC|: files$|not as|NOT as' | head -6 ) > $T/4 2>&1 &
( b direct; python3 - <<'P'
p='kernel/file.c'; s=open(p).read(); s=s.replace("fat_read(&f->f, f->off, buf, n)","fat_read(&f->f, f->off, (void *)(ubuf + done), n)",1); a=s.index("        if (copy_to_user(ubuf + done"); e=s.index("        }\n",a)+10; s=s[:a]+s[e:]
s=s.replace('copy_to_user(ubuf, "", 0) != 0','0',1); open(p,'w').write(s)
P
q | grep -aE 'text page|#PF|EXC|halted' ) > $T/5 2>&1 &
wait
echo '== 原本的程式：close(-1)、close(8)'; cat $T/3; echo '== 不檢查範圍：close(-1)'; cat $T/1; echo '== 不檢查範圍：close(8)'; cat $T/2; echo '== 新 PCB 的 fd 表沒清'; cat $T/4; echo '== fat_read 直接寫使用者的位址'; cat $T/5
rm -rf $T
