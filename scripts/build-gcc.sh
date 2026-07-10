#!/usr/bin/env bash
# =============================================================================
# build-gcc.sh — 編譯 i686-elf cross-compiler 的 gcc 本體 + libgcc
# =============================================================================
#
# 【這支腳本在 Step 0 的位置】
#  Step 0 的工具鏈分兩半：
#    1. binutils（as / ld / objcopy …）—— 請先依 docs/step0-detail.html 第 3 節手動編好。
#    2. gcc 本體 + libgcc            —— 就是這支腳本負責的部分。
#  順序不能反：gcc 編譯時會去呼叫 binutils 裡的 i686-elf-as / ld，所以 binutils 要先就位。
#
# 【為什麼要自己編 gcc，不能用系統內建的 gcc？】
#  系統 gcc 預設目標是「跑在 Linux、有 glibc、有系統呼叫」的程式；
#  但我們要編的是「作業系統本身」——底層沒有 OS、沒有 libc。
#  用系統 gcc 會偷偷連結 host 的函式庫、植入對 Linux 的假設，產物在裸機上必爆。
#  因此需要一個只認 i686-elf（bare-metal）目標的 cross-compiler。
#
# 【用法】
#  bash scripts/build-gcc.sh
#  全部裝在 $HOME/opt/cross，不需要 sudo、不碰系統目錄。在 12 核心上約 8–15 分鐘。
# =============================================================================

set -e   # 任何一行指令失敗（回傳非 0）就立刻中止，避免錯誤被忽略、繼續往下跑釀成更難查的問題

# --- 路徑與目標設定 ----------------------------------------------------------
export PREFIX="$HOME/opt/cross"   # cross-compiler 的安裝位置（裝在家目錄 → 免 sudo）
export TARGET=i686-elf            # 目標平台三元組：i686=32-bit x86、elf=ELF 格式且「無作業系統」
export PATH="$PREFIX/bin:$PATH"   # ★關鍵：讓 gcc 編譯時找得到剛裝好的 i686-elf-as / i686-elf-ld

GCC_VER=15.2.0                    # 要編譯的 gcc 版本
SRC="$HOME/src"                   # 原始碼下載與 build 的工作目錄
LOG="$SRC/build-gcc.log"          # 完整編譯輸出都導到這個 log，螢幕只留乾淨的進度訊息
JOBS="$(nproc)"                   # 用所有 CPU 核心平行編譯（make -j）

# --- 防呆：確認 binutils 已經在 PATH 裡 --------------------------------------
# gcc 的編譯過程會呼叫 i686-elf-as / i686-elf-ld。若找不到，代表 binutils 還沒編、
# 或 PATH 沒設好。先在這裡擋下並給出明確訊息，比讓 gcc 編到一半噴難懂的錯好得多。
if ! command -v i686-elf-as >/dev/null 2>&1; then
  echo "FATAL: 找不到 i686-elf-as —— 請先編好 binutils，並確認 PATH 含 $PREFIX/bin" >&2
  exit 1
fi

mkdir -p "$SRC"
cd "$SRC"

# --- 下載並解壓 gcc 原始碼（若尚未下載過）-----------------------------------
# 用 if 包起來確保「可重複執行」（idempotent）：已經有原始碼目錄就跳過，不重抓 ~90MB。
if [ ! -d "gcc-$GCC_VER" ]; then
  echo "[0/5] 下載 gcc-$GCC_VER 原始碼..."
  [ -f "gcc-$GCC_VER.tar.xz" ] || curl -O "https://ftp.gnu.org/gnu/gcc/gcc-$GCC_VER/gcc-$GCC_VER.tar.xz"
  tar xf "gcc-$GCC_VER.tar.xz"
fi

# --- out-of-tree build：在獨立目錄編譯，不汙染原始碼 -------------------------
rm -rf build-gcc
mkdir build-gcc
cd build-gcc

echo "[1/5] configure gcc..."
# configure 旗標逐一說明：
#   --target=i686-elf      產生「輸出 i686-elf 格式」的編譯器
#   --prefix=$PREFIX       裝到家目錄（免 sudo）
#   --disable-nls          關掉多國語言訊息，減少依賴、加快編譯
#   --enable-languages     只建 C/C++ 前端（其他語言用不到，省時間）
#   --without-headers      告訴 gcc「目標沒有 C 標準函式庫、沒有系統標頭」← 裸機必備
../gcc-$GCC_VER/configure \
  --target="$TARGET" \
  --prefix="$PREFIX" \
  --disable-nls \
  --enable-languages=c,c++ \
  --without-headers > "$LOG" 2>&1
echo "      ✓ configure 完成"

# 【為什麼只 build all-gcc + all-target-libgcc，而不是整包 `make`？】← 本步最重要的觀念
#  裸機目標沒有 libc，整包 make 會去編一堆不存在的依賴而失敗。我們只需要這兩個目標：
#    all-gcc            → 編譯器本體 i686-elf-gcc（cc1）
#    all-target-libgcc  → libgcc：gcc 會「自動」呼叫的低階支援函式（如 64-bit 除法
#                          __udivdi3、位移等）。少了它，當下能編成功，但日後 kernel
#                          一用到 64-bit 運算就會 undefined reference 連結失敗。
echo "[2/5] make all-gcc -j$JOBS ... (最久的一步)"
make -j"$JOBS" all-gcc >> "$LOG" 2>&1
echo "      ✓ 編譯器本體完成"

echo "[3/5] make all-target-libgcc -j$JOBS ..."
make -j"$JOBS" all-target-libgcc >> "$LOG" 2>&1
echo "      ✓ libgcc 完成"

echo "[4/5] make install-gcc..."
make install-gcc >> "$LOG" 2>&1
echo "      ✓ 安裝編譯器到 $PREFIX"

echo "[5/5] make install-target-libgcc..."
make install-target-libgcc >> "$LOG" 2>&1
echo "      ✓ 安裝 libgcc"

echo ""
echo "=== 全部完成 ==="
"$PREFIX/bin/i686-elf-gcc" --version | head -1   # 印出版本，確認編譯器真的裝好且可執行
