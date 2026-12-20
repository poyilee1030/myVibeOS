# setup: make
# timeout: 60
# ---
file build/fs.img
od -A d -t x1 -j 512 -N 48 build/fs.img
od -A d -c -j 1536 -N 160 build/fs.img
