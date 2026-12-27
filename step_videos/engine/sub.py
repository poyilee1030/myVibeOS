"""批次取代，每一條原文必須剛好出現一次。用法 sub.py 檔案 < JSON [[舊,新],…]"""
import json,sys
p=sys.argv[1]; s=open(p).read()
for a,b in json.load(sys.stdin):
    if s.count(a)!=1: sys.exit(f'{p}: 出現 {s.count(a)} 次：{a}')
    s=s.replace(a,b)
open(p,'w').write(s)
