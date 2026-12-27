#!/bin/bash
# 收尾：渲染 → 成品檢查、抽圖、來源比對同時跑。用法 finish.sh <章>
cd "$(dirname "$0")"; PY=../venv/bin/python; L=../$1/build
$PY shoot.py $1 film > $L/film.log 2>&1 || { tail -20 $L/film.log; exit 1; }
grep 要畫 $L/film.log
$PY check.py $1 > $L/check.log 2>&1 & $PY sheets_mp4.py $1 > $L/sheets.log 2>&1 & $PY check_src.py $1 > $L/src.log 2>&1 & wait
cat $L/check.log $L/src.log; cut -c1-200 $L/sheets.log; ls ../$1/*.mp4
cd ../$1/build/recheck && for f in end*.jpg mid*.jpg; do ffmpeg -y -loglevel error -i $f -vf "cropdetect=limit=10:round=2:reset=0,scale=1500:-1" -q:v 3 s_$f; done; ls s_*.jpg
