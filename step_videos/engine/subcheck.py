"""字幕和念法內容不一致的句子（手寫念法時容易只改一邊）。把字幕照念法表換過再比，相似度低於門檻就列出。用法 subcheck.py <章> …"""
import difflib,re,sys
from common import chapter
from saynum import say
from pypinyin import lazy_pinyin
n=lambda s:[x for w in re.findall(r"[A-Za-z]+|[\u4e00-\u9fff]+",s) for x in (lazy_pinyin(w) if w[0]>"z" else [w.lower()])]
for c in sys.argv[1:]:
    _,m=chapter(c)
    for _,sc in m.PARTS:
        for name,_,L in sc:
            for x in L:
                if x[0]=="PAUSE" or not x[2]: continue
                a,b=n(say(x[0],m.SAY)),n(x[2]); r=difflib.SequenceMatcher(None,a,b,autojunk=False).ratio()
                if r<.86: print(f"字幕≠念法 {c} [{name}] {r:.2f}\n   字幕 {x[0]}\n   念法 {x[2]}")
