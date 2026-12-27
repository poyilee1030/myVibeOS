#!/bin/bash
# 把 recheck 的 end 圖併成一張、mid 圖併成一張（省看圖次數）。用法 rk.sh ch03
cd "$(dirname "$0")/../$1/build/recheck"; for p in end mid; do F=($(ls s_$p*.jpg)); n=${#F[@]}; I=(); S=""; for ((i=0;i<n;i++)); do I+=(-i ${F[i]}); S+="[$i]crop=iw:ih:0:0,scale=1000:-1,pad=1000:940[a$i];"; done; T=""; for ((i=0;i<n;i++)); do T+="[a$i]"; done
[ $n = 1 ] && cp ${F[0]} all_$p.jpg || ffmpeg -y -loglevel error "${I[@]}" -filter_complex "$S${T}hstack=$n" -frames:v 1 -q:v 3 all_$p.jpg; done; ls all_*.jpg
