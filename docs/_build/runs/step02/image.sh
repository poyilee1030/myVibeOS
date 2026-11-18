# setup: make
# ---
ls -l build/*.bin build/os.img | awk '{print $5, $9}'
xxd -s 510 -l 2 build/os.img
xxd -s 512 -l 16 build/os.img
xxd -s 1024 -l 32 build/os.img
