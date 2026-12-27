#!/bin/bash
# 開一章：骨架 narr.py、章的純文字、圖的座標格。用法 new.sh step03
cd "$(dirname "$0")"; PY=../venv/bin/python; D=../$1; mkdir -p $D/build; case $1 in pa) T="預備 A";; *) N0=${1#step}; T="Step $((10#$N0))";; esac
[ -f $D/narr.py ] || cat > $D/narr.py <<Y
from saynum import raw
from saybook import BOOK
STEP="$T"
DOC="docs/$1.html"
OUT="$1_complete.mp4"
SAY=[]+BOOK
RAW=[("開場",[("hook","x",[("x。","a")])])]
PARTS=raw(RAW,SAY)
Y
$PY readdoc.py $1 > $D/build/doc.txt; $PY figs.py $1 grid > $D/build/figs.txt; cut -c1-160 $D/build/figs.txt; wc -c $D/build/doc.txt
