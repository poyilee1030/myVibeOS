# setup: make
# timeout: 90
# ---
printf 'waitfor vibeOS> \n' > build/x.keys
key() { for k in "$@"; do echo "sendkey $k"; done >> build/x.keys; printf 'sendkey ret\nwaitfor vibeOS> \n' >> build/x.keys; }
key c d spc d o c s spc shift-backslash spc c a t                       # cd docs | cat：每一段都是子行程
key p w d
key c d spc d o c s                                                     # 單獨一個：在 shell 自己裡面跑
key p w d
echo quit >> build/x.keys
scripts/qemu-check.sh -n none -t 60 -k build/x.keys -l build/x.log tests/slow-disk.expect
tr -d '\r' < build/x.log | sed -n '/^vibeOS> cd/,$p'
