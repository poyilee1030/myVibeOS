#!/bin/bash
# prep 全過才渲染；prep 通過之後檔案都沒改，就沿用那次結果。渲染失敗或成品不合格，結束碼不是 0。用法 go.sh <章> [場名…]
cd "$(dirname "$0")"; . ./py.sh; D=../$1; L=$D/build/prep.log; new=0
# 引擎的任何一支都可能影響念法、版面或檢查；快取還在，重跑 prep 很便宜
for f in $D/narr.py $D/spec.js $D/body.js ../prelude.js ../../docs/$1.html *.py *.js film.html; do [ $f -nt $L ] && new=1; done
ok(){ grep -q '版面檢查全部通過' $L && grep -q '對不上 0 行' $L; }
if [ $new = 1 ] || ! ok; then
  bash prep.sh $1 | grep -v --line-buffered sheet; r=${PIPESTATUS[0]}
  [ $r = 0 ] || { echo "準備沒有完成（結束碼 $r），不渲染"; exit 1; }
fi
ok || { echo 檢查沒過，不渲染; exit 1; }
bash finish.sh $1 || exit 1
$PY toc.py $1 "${@:2}"; bash rk.sh $1
