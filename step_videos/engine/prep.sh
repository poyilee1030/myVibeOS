#!/bin/bash
# prep0.sh 的外層：邊跑邊印，也存成 build/prep.log（go.sh 靠它判斷要不要重跑）。
# 時限含等別章渲染完的時間，所以給得寬；要改就設 PREP_TIMEOUT（秒）
cd "$(dirname "$0")"; mkdir -p ../$1/build; L=../$1/build/prep.log; N=${PREP_TIMEOUT:-1800}
timeout $N bash prep0.sh $1 2>&1 | tee $L.tmp; r=${PIPESTATUS[0]}; mv $L.tmp $L
[ $r = 124 ] && echo "準備超過 $N 秒，被中斷（不是檢查沒過）。可能在等別章渲染，或機器太慢：等一下再跑，或把 PREP_TIMEOUT 調大"
exit $r
