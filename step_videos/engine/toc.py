"""用法 toc.py <章> [場名…]：各部分（與指定場）從幾分幾秒開始"""
import json,os,sys
from common import chapter
D,_=chapter(sys.argv[1]); T=json.load(open(D+"/build/timeline.json")); f=lambda s:"%d:%02d"%divmod(int(s),60); seen=set()
for s in T["scenes"]:
    if s["part"] not in seen: seen.add(s["part"]); print(T["parts"][s["part"]],f(s["start"]),end="  ")
print(); [print(s["name"],s["title"],f(s["start"])) for s in T["scenes"] if s["name"] in sys.argv[2:]]
