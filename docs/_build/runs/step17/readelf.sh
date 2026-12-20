# setup: make
# timeout: 60
# ---
od -A d -t x1 -N 52 build/counter.elf
i686-elf-readelf -l build/counter.elf
i686-elf-nm -n build/counter.elf
