"""從成品 MP4 抽 12 格拼成 build/peek.jpg，確認內容與順序。用法 peek.py <章> [場名…]"""
import json,os,shutil,subprocess,sys
from concurrent.futures import ThreadPoolExecutor
from common import chapter
D,m=chapter(sys.argv[1]); os.chdir(D); S=json.load(open('build/timeline.json'))['scenes']; B={s['name']:s for s in S}
P=[B[n] for n in sys.argv[2:]] or [S[int(i*len(S)/12)] for i in range(12)]; shutil.rmtree('build/peek',ignore_errors=True); os.makedirs('build/peek')
def g(a): subprocess.run(['ffmpeg','-y','-loglevel','error','-ss',str(a[1]['start']+a[1]['dur']*.62),'-i',m.OUT,'-frames:v','1','-vf','scale=640:-1',f'build/peek/{a[0]:02}.png'],check=True)
with ThreadPoolExecutor(6) as ex: list(ex.map(g,enumerate(P)))
subprocess.run('ffmpeg -y -loglevel error -framerate 1 -i build/peek/%02d.png -vf tile=3x4 -frames:v 1 build/peek.jpg',shell=True,check=True)
