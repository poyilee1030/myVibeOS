"""取出教學章的 SVG 寫成 <章>/figs.js（FIG.f1、f2…照出現順序），整份章的 CSS 一起帶過來。
用法 figs.py <章> [grid]；加 grid 時另外把每張圖加上座標格存成 build/grid_fN.png，拿來定 views 的 box / hl"""
import html,json,os,re,sys
from common import chapter, launch, uri
D,m=chapter(sys.argv[1]); s=open(m.REPO+m.DOC,encoding='utf-8').read() if m.DOC.endswith('.html') else ''; out={}  # 來源不是 HTML 時沒有圖可取，FIG 是空的
for i,x in enumerate(re.findall(r'<svg\b.*?</svg>',re.sub(r'<script\b.*?</script>','',s,flags=re.S),flags=re.S),1):
    vb=re.search(r'viewBox="([^"]+)"',x)
    if not vb: continue
    for a,b in getattr(m,'FIG_REPLACE',[]): x=x.replace(a,b)
    out[f'f{i}']=dict(vb=[float(q) for q in vb.group(1).replace(',',' ').split()],html=re.sub(r'^<svg[^>]*>|</svg>$','',x))
css=''.join(re.findall(r'<style[^>]*>(.*?)</style>',s,flags=re.S))+':root{--font-body:"Noto Sans CJK TC","Noto Sans TC";--font-mono:"Noto Sans Mono","Step Mono","Noto Sans Mono CJK TC","Noto Sans TC";--font-display:"Noto Sans CJK TC","Noto Sans TC"}'
open(D+'/figs.js','w',newline='\n').write('const FIG='+json.dumps(out,ensure_ascii=False)+';\nconst FIGCSS='+json.dumps(css)+';\n')
for k,d in out.items(): print(k,d['vb'],'｜'.join(html.unescape(t).strip() for t in re.findall(r'>([^<>]+)<',d['html']) if t.strip())[:260])
if 'grid' in sys.argv:
    from playwright.sync_api import sync_playwright
    pg0='''<!DOCTYPE html><meta charset=utf-8><style id=st></style><style>body{margin:0;padding:0;background:#0d1618}</style><body><script src="%s"></script><script>document.getElementById('st').textContent=FIGCSS;
const f=FIG['NAME'],[x,y,w,h]=f.vb;let g='';for(let i=0;i<=w;i+=50)g+=`<line x1=${i} x2=${i} y1=0 y2=${h} stroke="#ff0" stroke-opacity=${i%%100?.13:.4} />`+(i%%100?'':`<text x=${i+2} y=10 style="fill:#ff0;font-size:10px">${i}</text>`);for(let i=0;i<=h;i+=50)g+=`<line y1=${i} y2=${i} x1=0 x2=${w} stroke="#ff0" stroke-opacity=${i%%100?.13:.4} />`+(i%%100?'':`<text x=2 y=${i+11} style="fill:#ff0;font-size:10px">${i}</text>`);
document.body.insertAdjacentHTML('beforeend',`<svg id=q viewBox="${f.vb.join(' ')}" width=${w*1.4} height=${h*1.4}>${f.html}${g}</svg>`)</script>'''%uri(D+'/figs.js')
    with sync_playwright() as p:
        b=launch(p)
        for n in out: open(D+'/build/g.html','w').write(pg0.replace('NAME',n)); g=b.new_page(viewport=dict(width=1700,height=1200)); g.goto(uri(D+'/build/g.html')); g.locator('#q').screenshot(path=f'{D}/build/grid_{n}.png')
