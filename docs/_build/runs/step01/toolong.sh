# timeout: 60
# ---
sed -i 's/^msg:$/msg:\n    .fill 500, 1, 0x90/' boot/boot.S
make
git checkout boot/boot.S
