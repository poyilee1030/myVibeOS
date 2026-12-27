#!/bin/bash
# 把一章的座標格圖疊成一張 build/grids.png。用法 grids.sh ch03
cd "$(dirname "$0")/../$1/build"; I=(); F=""; n=0; for f in grid_f*.png; do I+=(-i $f); F+="[$n]pad=1500:ih[a$n];"; n=$((n+1)); done; [ $n = 0 ] && exit; S=""; for ((i=0;i<n;i++)); do S+="[a$i]"; done
if [ $n = 1 ]; then cp grid_f1.png grids.png; else ffmpeg -y -loglevel error "${I[@]}" -filter_complex "$F${S}vstack=$n" -frames:v 1 grids.png; fi; for f in grid_f*.png; do ffprobe -v error -show_entries stream=height -of csv=p=0 $f; done | tr '\n' ' '
