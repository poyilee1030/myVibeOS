# timeout: 150
# ---
make
scripts/qemu-check.sh -t 55 -k tests/boot.keys tests/boot.expect
sed -n '/^spawn: spawn("COUNTER/,/SPAWN.ELF and its/p' build/serial.log
sed -n '/^vibeOS> run echoline/,/^echoline exited/p' build/serial.log
