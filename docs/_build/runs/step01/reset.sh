# timeout: 60
# ---
printf 'info registers\nquit\n' | qemu-system-x86_64 -S -display none -monitor stdio > build-reset.log 2>&1
grep -E '^(EIP|CS |CR0)' build-reset.log
rm build-reset.log
