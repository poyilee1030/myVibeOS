# setup: make
# ---
nm -n build/boot.elf
readelf -S build/boot.elf | grep -A1 ' .text'
