#!/bin/bash
# 收尾：渲染 → 成品檢查、抽圖、來源比對同時跑；有一項不合格，結束碼就不是 0。用法 finish.sh <章>
cd "$(dirname "$0")"; . ./py.sh; L=../$1/build; bad=""
$PY shoot.py $1 film > $L/film.log 2>&1 || { tail -20 $L/film.log; echo "渲染失敗：資料夾裡的 mp4 如果還在，是上一次的"; exit 1; }
grep 要畫 $L/film.log
$PY check.py $1 > $L/check.log 2>&1 & c=$!; $PY sheets_mp4.py $1 > $L/sheets.log 2>&1 & s=$!; $PY check_src.py $1 > $L/src.log 2>&1 & q=$!
wait $c || bad+=" 成品檢查"; wait $s || bad+=" 抽圖"; wait $q && grep -q '對不上 0 行' $L/src.log || bad+=" 來源比對"
cat $L/check.log $L/src.log; cut -c1-200 $L/sheets.log; ls ../$1/*.mp4
[ -z "$bad" ] || { echo "成品不合格：$bad"; exit 1; }
cd $L/recheck && for f in end*.jpg mid*.jpg; do [ -e $f ] || continue; ffmpeg -y -loglevel error -i $f -vf "cropdetect=limit=10:round=2:reset=0,scale=1500:-1" -q:v 3 s_$f; done; ls s_*.jpg
