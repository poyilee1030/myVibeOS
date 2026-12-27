"""印出 listing 裡每個「有起訖字」的反白框實際框住的文字；半個字被切開的標 ★。用法 hl_check.py ch01 ch02 …"""
import json,subprocess,sys,re
for c in [a for a in sys.argv[1:] if a!='-v']:
    D='../'+c
    js='const scenes={},TPL={},V=null,KERN="",C=new Proxy({},{get:()=>""});'+open(D+'/scenes.js').read()+'\n'+open(D+'/spec.js').read()+'''
const R=[];for(const k in SPEC)if(SPEC[k].t==='listing')for(const m of SPEC[k].marks)for(const r of m.r||[])if(r[2]!=null)R.push([k,m.cue,r,SPEC[k].lines[r[0]-1]]);console.log(JSON.stringify(R))'''
    p=subprocess.run(['node','-'],input=js,capture_output=True,text=True)
    if p.returncode: print(c,p.stderr[-300:]); continue
    for k,cue,r,l in json.loads(p.stdout):
        if len(r)>4:
            if '-v' in sys.argv: print(' ',c,k,cue,repr(r[4]))
            continue
        a,b=r[2],r[3]; w=lambda x:bool(re.match(r'[A-Za-z0-9_]',x))
        bad=(a>0 and w(l[a-1:a] or ' ') and w(l[a:a+1] or ' ')) or (b<len(l) and w(l[b-1]) and w(l[b])) or b>len(l)
        if bad or '-v' in sys.argv: print('★' if bad else ' ',c,k,cue,r,repr(l[a:b]))
