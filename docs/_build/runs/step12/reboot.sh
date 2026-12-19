# setup: make
# timeout: 60
# ---
( sleep 4; for k in r e b o o t ret; do echo "sendkey $k"; sleep 0.1; done; sleep 3 ) | timeout 12 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log -monitor stdio -no-reboot -d cpu_reset -D build/reset.log > /dev/null 2>&1; echo "qemu exit=$?"
tail -n 2 build/serial.log
grep -a -c 'CPU Reset' build/reset.log
