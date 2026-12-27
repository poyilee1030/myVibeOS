#!/bin/bash
# 寫完三個檔之後：語法檢查（有錯就停）→ 來源比對＋合成語音（同時）→ 版面檢查、定格圖、語音複查（同時）。用法 prep.sh <章>
cd "$(dirname "$0")"; . ./py.sh; D=../$1; mkdir -p $D/build
$PY figs.py $1 > $D/build/figs.txt || { echo "取不出章裡的圖（figs.py）"; exit 1; }  # figs.js 不入庫，docs 也可能改過，每次重新產生
cat ../prelude.js $D/body.js > $D/scenes.js
$PY check_src.py $1 > $D/build/src.log 2>&1; cut -c1-300 $D/build/src.log | head -30; grep -qE '執行失敗|Traceback' $D/build/src.log && exit 1
$PY - $1 <<'P' || exit 1
import json,subprocess,sys; from common import chapter
D,m=chapter(sys.argv[1]); names=[n for _,s in m.PARTS for n,_,_ in s]
js='let C=new Proxy({},{get:()=>""});const scenes={},TPL={},V=null,KERN="";'+open(D+'/scenes.js').read()+'\n'+open(D+'/spec.js').read()+'\nconsole.log(JSON.stringify([...Object.keys(scenes),...Object.keys(SPEC)]))'
have=json.loads(subprocess.run(['node','-'],input=js,capture_output=True,text=True,check=True).stdout)
miss=[n for n in names if n not in have]; extra=[n for n in have if n not in names]; dup=[n for n in set(names) if names.count(n)>1]
if miss or extra or dup: print('沒有畫面',miss,'多餘',extra,'重複',dup)
sys.exit(bool(miss or dup))
P
$PY emoji_scan.py $1 & $PY subcheck.py $1 & $PY hl_check.py $1 &
$PY tts.py $1 > $D/build/tts.log 2>&1 & t=$!; wait $t; r=$?; wait
[ $r = 0 ] || { tail -3 $D/build/tts.log; echo "語音合成失敗，停在這裡（build/ 裡的聲音與時間軸還是舊的）"; exit 1; }
T0=$SECONDS; tail -2 $D/build/tts.log
rm -f $D/build/sheet*.jpg; $PY shoot.py $1 audit > $D/build/audit.log 2>&1 & $PY shoot.py $1 sheet > $D/build/sheet.log 2>&1 & { A=$SECONDS; $PY asr_check.py $1 2>&1 | tee $D/build/asr.log | grep --line-buffered "^等其他章"; echo "語音複查 $((SECONDS-A)) 秒"; } & wait
cut -c1-220 $D/build/audit.log | head -40; ls $D/build/sheet*.jpg; echo "語音合成到 ${T0} 秒，全部 ${SECONDS} 秒"
