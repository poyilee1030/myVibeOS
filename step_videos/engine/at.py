"""at.py 章 場名…：印那一場從幾分幾秒開始"""
import json,sys
def w(o,n):
    if isinstance(o,dict):
        if o.get('name') in n and 'start' in o: print(o['name'],f"{int(o['start']//60)}:{int(o['start']%60):02d}",o.get('title',''))
        for v in o.values(): w(v,n)
    elif isinstance(o,list):
        for v in o: w(v,n)
w(json.load(open(f'../{sys.argv[1]}/build/timeline.json')),sys.argv[2:])
