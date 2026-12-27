"""畫面上的程式碼與輸出逐行和來源比對（空白數量不計）。用法 check_src.py <章>
來源寫在 spec.js 每個 listing 的 src：repo 相對路徑，可加 @commit；多個用 | 分開。scenes.js 裡直接寫的程式碼放進 const CODE={名字:{src,lines}} 也會查"""
import html,json,os,re,subprocess,sys
from common import chapter
D,m=chapter(sys.argv[1]); REPO=m.REPO; N=lambda s:' '.join(s.split())
js='const DOC_='+json.dumps(m.DOC)+',scenes={},TPL={},V=null,KERN="",C=new Proxy({},{get:()=>""});'+open(D+'/scenes.js').read()+'\n'+open(D+'/spec.js').read()+'''
const R=Object.fromEntries(Object.entries(SPEC).filter(([k,v])=>v.lines).map(([k,v])=>[k,[v.src||null,v.lines]]));for(const k in SPEC)if(SPEC[k].t==='errata')R[k+' 引用的原句']=[SPEC[k].src||DOC_,SPEC[k].wrong];if(typeof CODE!=='undefined')for(const k in CODE)R['CODE.'+k]=[CODE[k].src,CODE[k].lines];console.log(JSON.stringify(R))'''
r=subprocess.run(['node','-'],input=js,capture_output=True,text=True)
if r.returncode: sys.exit('spec.js / scenes.js 執行失敗：'+r.stderr[-600:])
memo={}
def text(p):
    if p not in memo:
        f,_,c=p.partition('@'); s=subprocess.run(['git','-C',REPO,'show',f'{c}:{f}'],capture_output=True,text=True,check=True).stdout if c else open(REPO+f,encoding='utf-8').read()
        if f.endswith('.html'): s=html.unescape(re.sub(r'<[^>]+>','',s))
        memo[p]=N(s)
    return memo[p]
bad=n=0
for k,(src,ls) in json.loads(r.stdout).items():
    if not src: print(f'[{k}] 沒有寫 src'); bad+=1; continue
    T=' '.join(text(p) for p in src.split('|'))
    for l in ls:
        q=N(l.removeprefix('$ '))
        if q and q!='...':  # 單獨的 ... 是節錄的省略記號
            n+=1
            if q not in T: bad+=1; print(f'[{k}] 對不上：{q}')
print(f'{n} 行，對不上 {bad} 行')
