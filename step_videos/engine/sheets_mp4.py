"""從成品 MP4 抽圖檢查：每一場的結尾（end*.jpg，3x5），和 scenes.js 動畫每句旁白的中段（mid*.jpg，4x6，左上角標場名與提示）
用法 sheets_mp4.py <章> [MP4]"""
import json,os,re,shutil,subprocess,sys
from concurrent.futures import ThreadPoolExecutor
from common import chapter
D,m=chapter(sys.argv[1]); os.chdir(D); V=sys.argv[2] if len(sys.argv)>2 else m.OUT
S=json.load(open('build/timeline.json'))['scenes']; sc=open('scenes.js').read(); sp=open('spec.js').read()
anim=[s for s in S if re.search(r'(?m)^\s*(?:scenes\.)?["\']?'+re.escape(s['name'])+r'["\']?\s*(?:\(|:|=)',sc) and not re.search(r'(?m)(?:^|[,{]\s*)'+re.escape(s['name'])+r'\s*:\s*\{\s*t:',sp)]
O='build/recheck'; shutil.rmtree(O,ignore_errors=True); os.makedirs(O)
end=[(s['start']+s['dur']-.35,s['name']) for s in S]
mid=[]
for s in anim:
    q=sorted(set([v for v in s['cues'].values()]))+[s['dur']]
    mid+=[(s['start']+a+(b-a)*.6,s['name']) for a,b in zip(q,q[1:]) if b-a>.8]
FF="fontfile='C\\:/Windows/Fonts/consola.ttf':" if os.name=='nt' else ''
def g(a):
    k,i,(t,n),w=a; subprocess.run(['ffmpeg','-y','-loglevel','error','-ss',f'{t:.3f}','-i',V,'-frames:v','1','-vf',f"scale={w}:-1,drawtext={FF}text='{n} {t:.0f}s':x=4:y=2:fontsize=13:fontcolor=yellow",f'{O}/{k}{i:03}.png'],check=True)
with ThreadPoolExecutor(10) as ex: list(ex.map(g,[('e',i,x,640) for i,x in enumerate(end)]+[('m',i,x,480) for i,x in enumerate(mid)]))
for k,t,f in (('e','3x5','end'),('m','4x6','mid')): subprocess.run(f'ffmpeg -y -loglevel error -framerate 1 -i {O}/{k}%03d.png -vf tile={t} -q:v 3 {O}/{f}%d.jpg',shell=True,check=True)
print(sys.argv[1],len(end),'場 ｜動畫',len(anim),'場',len(mid),'格',sorted(x for x in os.listdir(O) if x.endswith('jpg')))
