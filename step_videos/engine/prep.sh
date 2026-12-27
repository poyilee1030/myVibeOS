#!/bin/bash
# prep0.sh 的外層：輸出存成 build/prep.log 再印出來（go.sh 靠它判斷要不要重跑）
L="$(dirname "$0")/../$1/build/prep.log"; timeout 170 bash "$(dirname "$0")/prep0.sh" $1 > $L.tmp 2>&1; r=$?; mv $L.tmp $L; cat $L; exit $r
