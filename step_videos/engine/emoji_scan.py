"""找念法裡會被 edge-tts 當成表情符號的「冒號＋字母」。用法 emoji_scan.py ch01 ch02 …"""
import re,sys
from common import chapter
for c in sys.argv[1:]:
    D,m=chapter(c); n=0
    for _,sc in m.PARTS:
        for s in sc:
            for x in s[2]:
                t=x[2] if len(x)>2 else x[0]
                if isinstance(t,str) and re.search(r'[：:;；]\s*[PDO](?![A-Za-z])',t): n+=1; print(c,s[0],t)
    if n: print(c,'↑ 冒號後面的單獨 P／D／O 會念成表情符號：改成逗號')
