# setup: make
# timeout: 60
# ---
timeout 4 qemu-system-x86_64 -m 512 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log > /dev/null 2>&1
grep -a -E '^  \[3\]|^pmm: ' build/serial.log
timeout 4 qemu-system-x86_64 -m 5G -drive format=raw,file=build/os.img -display none -serial file:build/serial.log > /dev/null 2>&1
grep -a -E '^e820|^  \[|^pmm: ' build/serial.log
