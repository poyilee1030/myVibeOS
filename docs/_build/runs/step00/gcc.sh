# rev: 2ccc31d
# path: system
# env: HOME=/tmp/s0home
# timeout: 5400
# start: 上一段的 binutils 已經裝好
# ---
export PATH="$HOME/opt/cross/bin:$PATH"
time bash scripts/build-gcc.sh
