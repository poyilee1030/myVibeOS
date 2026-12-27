#!/bin/bash
# 產生影片的腳本（*.sh、check.py）的回歸測試：在暫存目錄用假的 python／ffmpeg 跑，不合成語音、不渲染，幾秒內跑完。
# 用法 bash test_pipeline.sh。改這些腳本之前，先在這裡加一個現在會失敗的案例。
E="$(cd "$(dirname "$0")" && pwd)"; REAL="${PY:-$E/../venv/bin/python}"; unset PY; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; bad=0
say(){ if [ "$1" = 0 ]; then echo "✓ $2"; else echo "✗ $2"; bad=1; fi; }
# 每個案例一個乾淨的工作目錄；bin/python 或 Scripts/python.exe 是假的
fresh(){ rm -rf $T/w; mkdir -p $T/w/engine $T/w/venv $T/w/step99 $T/docs $T/bin; cp "$E"/*.sh $T/w/engine/; touch $T/w/engine/{core,templates}.js $T/w/engine/film.html $T/w/engine/{common,saynum,saybook,tts}.py $T/w/prelude.js $T/w/step99/{narr.py,spec.js,body.js} $T/docs/step99.html
  mkdir -p $T/w/venv/$(dirname $1); cp $T/fake $T/w/venv/$1; : > $T/calls; }
# 做過一次的章：有 build/ 與 figs.js
ready(){ fresh $1; mkdir -p $T/w/step99/build; echo x > $T/w/step99/figs.js; }
cat > $T/fake <<'P'
#!/bin/bash
s=$1; D=../$2; echo "$*" >> $CALLS
case $s in
  -) cat > /dev/null;;
  figs.py) echo x > $D/figs.js;;
  check_src.py) echo "3 行，對不上 0 行"; exit ${SRC:-0};;
  tts.py) [ -n "$TTS_FAIL" ] && exit 1; echo new > $D/build/timeline.json;;
  asr_check.py) [ -n "$ASR_WAIT" ] && echo "等其他章的渲染／辨識結束再跑語音辨識…" && sleep $ASR_WAIT; echo ok;;
  shoot.py) case $3 in
    audit) [ -f $D/figs.js ] && [ -f $D/build/timeline.json ] && echo "9 段版面檢查全部通過";;
    sheet) touch $D/build/sheet1.jpg;;
    film) [ -n "$FILM_FAIL" ] && exit 1; echo "要畫 1 / 1 個片段"; echo new > $D/step99_complete.mp4;; esac;;
  check.py) exit ${CHECK:-0};;
  sheets_mp4.py) mkdir -p $D/build/recheck; touch $D/build/recheck/{end,mid}1.jpg;;
esac
P
chmod +x $T/fake; mkdir -p $T/bin; printf '#!/bin/bash\nfor x; do :; done; touch "$x"\n' > $T/bin/ffmpeg; chmod +x $T/bin/ffmpeg; export CALLS=$T/calls
go(){ (cd $T/w/engine; PATH=$T/bin:$PATH bash $1 step99) > $T/out 2> $T/err; }

fresh bin/python; go go.sh; say $? "全新 clone（沒有 build/、figs.js）可以直接 go.sh"
grep -q "^figs.py" $T/calls; say $? "prep 會重新產生 figs.js"
ready bin/python; go go.sh; : > $T/calls; go go.sh; ! grep -q "^tts.py" $T/calls; say $? "什麼都沒改：不重跑 prep"
for f in engine/saynum.py engine/common.py engine/core.js engine/templates.js engine/film.html ../docs/step99.html; do
  : > $T/calls; touch -d '+2 sec' $T/w/$f; go go.sh; grep -q "^tts.py" $T/calls; say $? "改了 $f：重跑 prep"; touch -d '-1 hour' $T/w/$f; done

ready bin/python; echo old > $T/w/step99/build/timeline.json; TTS_FAIL=1 go go.sh; r=$?
[ $r != 0 ] && [ ! -f $T/w/step99/step99_complete.mp4 ]; say $? "語音合成失敗：不渲染，結束碼不是 0"
grep -q "語音合成失敗" $T/out $T/err; say $? "語音合成失敗：說得出原因"

ready bin/python; echo old > $T/w/step99/step99_complete.mp4; FILM_FAIL=1 go go.sh; [ $? != 0 ]; say $? "渲染失敗：go.sh 的結束碼不是 0"
ready bin/python; CHECK=1 go go.sh; [ $? != 0 ]; say $? "成品檢查不合格：go.sh 的結束碼不是 0"
ready bin/python; SRC=0 go go.sh; say $? "全部正常：go.sh 的結束碼是 0"

ready bin/python; PREP_TIMEOUT=1 ASR_WAIT=3 go go.sh; r=$?; [ $r != 0 ] && grep -q "超過 1 秒" $T/out $T/err; say $? "prep 逾時：說是逾時，不是檢查沒過"
ready bin/python; PREP_TIMEOUT=2 ASR_WAIT=4 go prep.sh; grep -q "^等其他章" $T/out; say $? "在等別章的渲染：當場就說"
printf '#!/bin/bash\necho $1 > %s/limit; shift; exec "$@"\n' $T > $T/bin/timeout; chmod +x $T/bin/timeout; ready bin/python; go prep.sh; [ "$(cat $T/limit 2>/dev/null || echo 0)" -ge 1200 ]; say $? "預設時限等得完別章的渲染（≥ 20 分鐘）"; rm $T/bin/timeout

ready Scripts/python.exe; go go.sh; say $? "Windows 的 venv/Scripts/python.exe 也找得到"
ready Scripts/python.exe; go new.sh; grep -q "^readdoc.py" $T/calls; say $? "new.sh 在 Windows 的 venv 也能跑"
ready bin/python; rm -r $T/w/venv; go go.sh; [ $? != 0 ] && grep -q "setup.sh" $T/out $T/err; say $? "沒有 venv：提示先跑 setup.sh"

# 真的 check.py：30 格的影片，0.5 秒開始有聲音；時間軸說 30 格／60 格
C=$T/w/step98; mkdir -p $C/build; cp "$E"/{common,check}.py $T/w/engine/; printf 'STEP="x"\nDOC=""\nOUT="v.mp4"\nPARTS=[]\n' > $C/narr.py
printf ';FFMETADATA1\n[CHAPTER]\nTIMEBASE=1/1000\nSTART=0\nEND=1000\ntitle=a\n' > $T/meta
ffmpeg -y -loglevel error -f lavfi -i color=white:s=320x180:r=30:d=1 -f lavfi -i "aevalsrc='if(gte(t,0.5),sin(2000*t),0)':d=1" -i $T/meta -map_metadata 2 -map 0 -map 1 -pix_fmt yuv420p $C/v.mp4
tl(){ echo "{\"scenes\":[{\"name\":\"a\",\"frames\":$1,\"start\":0,\"subs\":[[0.5,\"x\"]]}]}" > $C/build/timeline.json; (cd $T/w/engine; "$REAL" check.py step98) > $T/out 2>&1; }
tl 30; say $? "check.py：格數相符，結束碼 0"; tl 60; r=$?; [ $r != 0 ] && grep -q "格數" $T/out && ! grep -q Traceback $T/out; say $? "check.py：格數不符，結束碼不是 0"
exit $bad
