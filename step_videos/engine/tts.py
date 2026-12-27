"""用法 tts.py <章>。合成旁白：每一場各自的時間軸（從 0 起、長度是整數格），輸出 build/timeline.json 與 build/voice.wav。文字沒變就用快取"""
import asyncio, hashlib, json, os, re, subprocess, sys, wave
import edge_tts, numpy as np
from common import chapter, scenes as load
DIR,NARR=chapter(sys.argv[1]); os.chdir(DIR); SCENES=load(NARR); PARTS=[p for p,_ in NARR.PARTS]
VOICE,RATE,FPS=getattr(NARR,"VOICE","zh-TW-HsiaoChenNeural"),getattr(NARR,"RATE","+9%"),30
LEAD,TAIL=.45,.5; norm=lambda s: re.sub(r"[\W_]+","",s).lower(); sem=asyncio.Semaphore(14); os.makedirs("build/tts",exist_ok=True)
async def synth(text):
    k=hashlib.sha256(f"{VOICE}|{RATE}|{text}".encode()).hexdigest()[:20]; b=f"build/tts/{k}"
    if not (os.path.exists(b+".json") and os.path.exists(b+".wav")):
        async with sem:
            for n in range(4):
                try:
                    words=[]; f=open(b+".mp3","wb")
                    async for c in edge_tts.Communicate(text,VOICE,rate=RATE,boundary="WordBoundary").stream():
                        if c["type"]=="audio": f.write(c["data"])
                        elif c["type"]=="WordBoundary": words.append((c["offset"]/1e7,c["duration"]/1e7,c["text"]))
                    f.close(); assert words; break
                except Exception as e:
                    if n==3: raise
                    await asyncio.sleep(1.5*(n+1))
        tmp=f"{b}.{id(words)}.tmp.wav"
        p=await asyncio.create_subprocess_exec("ffmpeg","-y","-loglevel","error","-i",b+".mp3","-ar","48000","-ac","1",tmp)
        if await p.wait(): raise RuntimeError(f"ffmpeg 轉檔失敗（結束碼 {p.returncode}）：{b}.mp3")
        os.replace(tmp,b+".wav")
        with open(b+".json","w") as f: json.dump(words,f)   # 最後才寫：有 .json 就代表這一句完整
    return b,json.load(open(b+".json"))
def groups(ch):
    g=[[]]
    for c in ch:
        if c[0]=="PAUSE": g.append(c[1]); g.append([])
        else: g[-1].append(c)
    return g
async def main():
    jobs=[(i,j,"".join(c[1] for c in x)) for i,s in enumerate(SCENES) for j,x in enumerate(groups(s[3])) if isinstance(x,list)]
    res=dict(zip([(i,j) for i,j,_ in jobs],await asyncio.gather(*(synth(t) for *_,t in jobs))))
    scenes,pcm,start=[],[],0
    for i,(name,part,title,ch) in enumerate(SCENES):
        t=.7 if i==0 else LEAD; subs,cues,place=[],{},[]
        for j,x in enumerate(groups(ch)):
            if not isinstance(x,list): cues["p0"]=round(t+.3,3); t+=x; cues["p1"]=round(t,3); subs.append([cues["p0"],""]); continue
            b,words=res[(i,j)]; pos,table=0,[]
            for o,d,w in words: table.append((pos,o)); pos+=len(norm(w))
            tot=sum(len(norm(c[1])) for c in x)
            if pos!=tot: print("WARN 字數不合",name,pos,tot)
            q=0
            for sub,say,cue in x:
                o=min((r for r in table if r[0]>=q),key=lambda r:r[0],default=table[-1])[1]; subs.append([round(t+o,3),sub]); q+=len(norm(say))
                if cue: cues[cue]=round(t+o,3)
            place.append((t,b)); t+=words[-1][0]+words[-1][1]
        end=t; n=int(np.ceil((end+(1.9 if i==len(SCENES)-1 else TAIL))*FPS)); a=np.zeros(n*48000//FPS,np.float32)
        for at,b in place:
            with wave.open(b+".wav") as w: v=np.frombuffer(w.readframes(w.getnframes()),np.int16).astype(np.float32)
            o=int(at*48000); v=v[:len(a)-o]; a[o:o+len(v)]+=v
        pcm.append(a); scenes.append(dict(name=name,part=PARTS.index(part),title=title,frames=n,dur=n/FPS,end=round(end,3),start=start/FPS,subs=subs,cues=cues,first=i==0,last=i==len(SCENES)-1)); start+=n
    with wave.open("build/raw.wav","wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(48000); w.writeframes(np.concatenate(pcm).clip(-32768,32767).astype(np.int16).tobytes())
    subprocess.run(["ffmpeg","-y","-loglevel","error","-i","build/raw.wav","-af","loudnorm=I=-16:TP=-1.5:LRA=11","-ar","48000","-ac","1","build/voice.wav"],check=True)
    json.dump(dict(step=NARR.STEP,parts=PARTS,scenes=scenes),open("build/timeline.json","w"),ensure_ascii=False,indent=1)
    print("總長 %d:%02d"%divmod(int(start/FPS),60),len(scenes),"段"); p={}
    for s in scenes: p[PARTS[s["part"]]]=p.get(PARTS[s["part"]],0)+s["dur"]
    print({k:round(v) for k,v in p.items()})
asyncio.run(main())
