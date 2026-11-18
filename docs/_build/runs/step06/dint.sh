# setup: make
# timeout: 60
# ---
timeout 3 qemu-system-x86_64 -drive format=raw,file=build/os.img -nographic -d int > build/int.log 2>&1
grep -a -E '^ +[0-9]+: v=0[03]' build/int.log | sed -E 's/.*(v=0[03]).*(IP=[^ ]+).*(SP=[^ ]+).*/\1 \2 \3/'
grep -a -A2 'EXC 0x00000000' build/int.log | tail -1
