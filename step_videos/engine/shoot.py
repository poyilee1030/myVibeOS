"""渲染完整版（<章> 是章的資料夾）。
  shoot.py <章> audit [場名…]           每一場在每個提示之後與結尾檢查版面（重疊、超出），約幾秒
  shoot.py <章> sheet [場名…|場名:提示…]   每一場結尾的定格，拼成 build/sheet*.jpg
  shoot.py <章> film      只重畫內容有變的場，再接起來、放進章節標記"""
import base64, glob, hashlib, json, os, re, shutil, subprocess, sys
from concurrent.futures import ProcessPoolExecutor
from playwright.sync_api import sync_playwright
from common import chapter, heavy, launch, uri, ENG
HERE,NARR=chapter(sys.argv[1]); os.environ['CH']=sys.argv[1]; FPS=30; CHUNK=240
def nproc(top):
    """依可用記憶體決定開幾個瀏覽器（每個估 0.7 GB，另外留 3 GB 給別人），免得記憶體不足被系統停掉"""
    try: free=int(re.search(r'MemAvailable:\s+(\d+)',open('/proc/meminfo').read())[1])/1048576
    except (OSError,TypeError): return top
    return max(2,min(top,int((free-3)/.7)))
WORKERS=nproc(max(2,min(11,(os.cpu_count() or 4)//2+1))); A8=nproc(8)
D=json.load(open(f"{HERE}/build/timeline.json")); TL=D["scenes"]; BY={s["name"]:s for s in TL}
class Page:
    def __enter__(s):
        s.p=sync_playwright().start(); s.b=launch(s.p); s.errs=[]
        s.pg=s.b.new_page(viewport=dict(width=1920,height=1080)); s.pg.on("pageerror",lambda e:s.errs.append(str(e)))
        s.pg.goto(uri(ENG+"/film.html")+"?dir="+os.path.basename(HERE)); s.pg.evaluate("document.fonts.ready.then(()=>1)"); s.cdp=s.pg.context.new_cdp_session(s.pg); s.last=None; return s
    def __exit__(s,*a): s.b.close(); s.p.stop()
    def load(s,n): s.last=None; s.pg.evaluate("([s,p,st])=>{globalThis.STEP=st;load(s,p)}",[BY[n],D["parts"],D["step"]])
    def shot(s,t):
        svg=s.pg.evaluate("t=>{render(t);return V.innerHTML}",t)
        if s.last and s.last[0]==svg: return s.last[1]
        for k in range(6):
            try: d=base64.b64decode(s.cdp.send("Page.captureScreenshot",dict(format="jpeg",quality=95,optimizeForSpeed=True))["data"]); break
            except Exception:
                if k==5: raise
                s.pg.wait_for_timeout(200)
        s.last=(svg,d); return d
def last(s): return s["dur"]-(.8 if s["last"] else .35)  # 淡出之前的最後一刻
def audit(names):
    out=[]
    with Page() as p:
        for n in names:
            try:
                p.load(n); s=BY[n]; seen=set(); out+=[f"[{n}] {m}" for m in p.pg.evaluate("n=>cueCheck(n)",n)]
                for t in sorted({min(v+x,last(s)) for v in s["cues"].values() for x in (.6,1.6,2.8)}|{last(s)}):
                    p.pg.evaluate("t=>render(t)",t)
                    for m in p.pg.evaluate("audit()"):
                        if m not in seen: seen.add(m); out.append(f"[{n} {t:.1f}s] {m}")
            except Exception as e: out.append(f"[{n}] 錯誤 {str(e)[:300]}")
        return out+p.errs
def still(names):
    with Page() as p:
        for i,x in names:
            n,_,c=x.partition(":"); p.load(n); s=BY[n]; open(f"{HERE}/build/stills/{i:03}.jpg","wb").write(p.shot(min(s["cues"][c]+1.6,last(s)) if c else last(s)))
def keys():
    common=b"".join(open(f,"rb").read() for f in (ENG+"/core.js",ENG+"/templates.js",ENG+"/film.html",HERE+"/figs.js"))
    extra=open(HERE+"/scenes.js").read().split("Object.assign(scenes")[0]
    with Page() as p: src={n:p.pg.evaluate("n=>sceneKey(n)",n) for n in BY}
    return {n:hashlib.sha256((extra+src[n]+json.dumps([{k:v for k,v in BY[n].items() if k!="start"},D["parts"],D["step"]])).encode()+common).hexdigest()[:20] for n in BY}
PG=None
def page():  # 每個程序只開一次瀏覽器，片段之間沿用
    global PG
    if PG is None: PG=Page().__enter__()
    return PG
def chunk(a):
    n,i0,i1,out=a
    ff=subprocess.Popen(["ffmpeg","-y","-loglevel","error","-f","image2pipe","-c:v","mjpeg","-framerate",str(FPS),"-i","-","-c:v","libx264","-threads","2","-preset","veryfast","-tune","animation","-crf","18","-pix_fmt","yuv420p","-vf","scale=out_color_matrix=bt709:out_range=tv","-colorspace","bt709","-color_primaries","bt709","-color_trc","bt709","-video_track_timescale","15360","-f","mp4",out+".tmp"],stdin=subprocess.PIPE)
    p=page(); p.load(n)
    for i in range(i0,i1): ff.stdin.write(p.shot(i/FPS))
    ff.stdin.close(); assert ff.wait()==0; e=list(p.errs)
    if not e: os.replace(out+".tmp",out)
    return e
if __name__=="__main__":
    mode=sys.argv[2]
    if mode=="audit":
        N=sys.argv[3:] or list(BY)
        with ProcessPoolExecutor(A8) as ex: r=sum(ex.map(audit,[N[i::8] for i in range(8) if N[i::8]]),[])
        print("\n".join(sorted(r)) or f"{len(N)} 段版面檢查全部通過")
    elif mode=="sheet":
        N=sys.argv[3:] or list(BY); shutil.rmtree(f"{HERE}/build/stills",ignore_errors=True); os.makedirs(f"{HERE}/build/stills"); [os.remove(x) for x in glob.glob(f"{HERE}/build/sheet*.jpg")]
        with ProcessPoolExecutor(A8) as ex: list(ex.map(still,[list(enumerate(N))[i::8] for i in range(8) if N[i::8]]))
        subprocess.run(["ffmpeg","-y","-loglevel","error","-framerate","1","-i",f"{HERE}/build/stills/%03d.jpg","-vf","scale=960:-1,tile=2x5",f"{HERE}/build/sheet%d.jpg"],check=True)
    else:
        d=f"{HERE}/build/seg"; os.makedirs(d,exist_ok=True); K=keys(); jobs=[(s["name"],i,min(s["frames"],i+CHUNK),f"{d}/{K[s['name']]}-{i:05}.mp4") for s in TL for i in range(0,s["frames"],CHUNK)]
        todo=[j for j in jobs if not os.path.exists(j[3])]; print("要畫",len(todo),"/",len(jobs),"個片段",flush=True)
        with heavy("渲染"), ProcessPoolExecutor(WORKERS) as ex: e=sum(ex.map(chunk,todo),[])
        assert not e,e
        use={os.path.basename(j[3]) for j in jobs}; [os.remove(x) for x in glob.glob(d+"/*.mp4") if os.path.basename(x) not in use]
        open(f"{d}/list","w",newline="\n").write("".join(f"file '{os.path.basename(j[3])}'\n" for j in jobs))
        open(f"{d}/meta","w",newline="\n").write(";FFMETADATA1\n"+"".join(f"[CHAPTER]\nTIMEBASE=1/1000\nSTART={int(s['start']*1000)}\nEND={int((s['start']+s['dur'])*1000)}\ntitle={D['parts'][s['part']]}｜{s['title']}\n" for s in TL))
        subprocess.run(["ffmpeg","-y","-loglevel","error","-f","concat","-safe","0","-i",f"{d}/list","-i",f"{HERE}/build/voice.wav","-i",f"{d}/meta","-map","0:v","-map","1:a","-map_metadata","2","-c:v","copy","-c:a","aac","-b:a","160k","-movflags","+faststart",f"{HERE}/{NARR.OUT}"],check=True)
