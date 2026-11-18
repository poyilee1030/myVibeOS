# rev: WT
# ---
mkdir -p /tmp/s0
gcc -o /tmp/s0/hello-host docs/examples/step00/hello.c
readelf -h /tmp/s0/hello-host | grep -E 'Class|Machine'
readelf -l /tmp/s0/hello-host | grep interpreter
readelf -d /tmp/s0/hello-host | grep NEEDED
i686-elf-gcc -o /tmp/s0/hello-cross docs/examples/step00/hello.c
