#!/bin/bash
# prep 全過才渲染；prep 通過之後檔案都沒改，就沿用那次結果。用法 go.sh <章> [場名…]
cd "$(dirname "$0")"; D=../$1; L=$D/build/prep.log; new=0
for f in $D/narr.py $D/spec.js $D/body.js ../prelude.js saybook.py; do [ $f -nt $L ] && new=1; done
ok(){ grep -q '版面檢查全部通過' $L && grep -q '對不上 0 行' $L; }
{ [ $new = 0 ] && ok; } || { bash prep.sh $1 | grep -v sheet; }
ok || { echo 檢查沒過，不渲染; exit 1; }
bash finish.sh $1; ../venv/bin/python toc.py $1 "${@:2}"; bash rk.sh $1
