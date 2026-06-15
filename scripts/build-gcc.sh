#!/usr/bin/env bash
# 編譯 i686-elf-gcc (gcc 本體 + libgcc)
# 此腳本不需要 sudo，全部裝在 $HOME/opt/cross
set -e

export PREFIX="$HOME/opt/cross"
export TARGET=i686-elf
export PATH="$PREFIX/bin:$PATH"   # ← 關鍵：讓 gcc 編譯時找得到剛裝的 i686-elf-as / i686-elf-ld

LOG="$HOME/src/build-gcc.log"
JOBS="$(nproc)"

# 出錯前先確認 binutils 在 PATH 裡（防呆）
if ! command -v i686-elf-as >/dev/null 2>&1; then
  echo "FATAL: 找不到 i686-elf-as，PATH 設定有誤" >&2
  exit 1
fi

cd "$HOME/src"
rm -rf build-gcc
mkdir build-gcc
cd build-gcc

echo "[1/5] configure gcc..."
../gcc-15.2.0/configure \
  --target="$TARGET" \
  --prefix="$PREFIX" \
  --disable-nls \
  --enable-languages=c,c++ \
  --without-headers > "$LOG" 2>&1
echo "      ✓ configure 完成"

echo "[2/5] make all-gcc -j$JOBS ... (最久的一步)"
make -j"$JOBS" all-gcc >> "$LOG" 2>&1
echo "      ✓ 編譯器本體完成"

echo "[3/5] make all-target-libgcc -j$JOBS ..."
make -j"$JOBS" all-target-libgcc >> "$LOG" 2>&1
echo "      ✓ libgcc 完成"

echo "[4/5] make install-gcc..."
make install-gcc >> "$LOG" 2>&1
echo "      ✓ 安裝編譯器"

echo "[5/5] make install-target-libgcc..."
make install-target-libgcc >> "$LOG" 2>&1
echo "      ✓ 安裝 libgcc"

echo ""
echo "=== 全部完成 ==="
"$PREFIX/bin/i686-elf-gcc" --version | head -1
