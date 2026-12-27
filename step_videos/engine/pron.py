"""列出一章裡含數字、底線、大寫縮寫的念法，寫完旁白先看一次。用法 pron.py <章>"""
import re,sys
from common import chapter,scenes
d,m=chapter(sys.argv[1]); S=scenes(m); print(len(S),'場',sum(len(c[0]) for s in S for c in s[3] if c[0]!='PAUSE'),'字')
seen=set()
for s in S:
    for c in s[3]:
        if c[0]=='PAUSE': continue
        for w in re.findall(r"[A-Za-z][A-Za-z ]*[A-Za-z]|[零一二三四五六七八九十百千萬點負兩]{3,}",c[1]):
            if w not in seen: seen.add(w); print(s[0]+':'+w,end=' ｜ ')
