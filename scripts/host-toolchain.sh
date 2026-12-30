#!/usr/bin/env bash
# =============================================================================
# host-toolchain.sh — 用系統的 gcc / binutils 包出一組 i686-elf-* 指令（替身）
# =============================================================================
#
# 【這是什麼】Makefile 呼叫的是 Step 0 自己編的 i686-elf-gcc / -as / -ld / -objcopy。
#  從原始碼編那套工具要下載 gcc 與 binutils、花幾分鐘到半小時。CI（GitHub Actions）照 Step 0 真的編
#  （.github/workflows/boot.yml，編好的工具鏈有快取）；編不了的環境（例如連不到 ftp.gnu.org 的雲端機器）
#  就用這支腳本在指定目錄放四個同名的小腳本，
#  轉呼叫系統的 x86-64 gcc / as / ld / objcopy，並加上「當成 32-bit 裸機目標」的旗標。
#
# 【它和真的 i686-elf-gcc 差在哪】
#  - 真的 cross-compiler 預設就產生 32-bit、freestanding、不帶任何 Linux 發行版預設。
#  - 系統 gcc 預設產生 x86-64，而且 Ubuntu 預設開了 PIE、stack protector、stack clash 保護、CET（-fcf-protection）、
#    unwind 表——這些在裸機上不是用不到就是會連結失敗，所以下面逐一關掉。
#  - 版本不同（例如 gcc 13 vs 15.2），編出來的機器碼與大小可能差幾個 byte，行為應相同。
#  正式的學習路線和 CI 都以 Step 0 的真 cross-compiler 為準；這是替身環境用的。
#
# 用法：scripts/host-toolchain.sh <安裝目錄>     例：scripts/host-toolchain.sh "$HOME/opt/cross/bin"
#       之後把那個目錄放進 PATH，make 就會用到這組替身。
# =============================================================================
set -euo pipefail

DEST="${1:?用法：scripts/host-toolchain.sh <安裝目錄>}"
mkdir -p "$DEST"

# 共同的 C 旗標：32-bit、i686、關掉 Ubuntu 預設開的保護機制（裸機沒有對應的執行環境）
#   -m32 -march=i686                    產生 32-bit 的 i686 指令（真的 i686-elf-gcc 的預設）
#   -fno-pie -fno-pic                   不產生位置無關碼（我們的映像載入到固定位址）
#   -fno-stack-protector                不呼叫 __stack_chk_fail（裸機沒有這個函式）
#   -fno-stack-clash-protection         配大陣列時不要自動先碰每一頁（真的 cross-compiler 不會）：
#                                       不關的話，Step 34 的「陣列跳過空隙」在替身上看不到
#   -fcf-protection=none                不插 endbr32 與 .note.gnu.property（CET 用不到）
#   -fno-asynchronous-unwind-tables     不產生 .eh_frame（沒有 C++ 例外與 unwinder）
cat > "$DEST/i686-elf-gcc" <<'SH'
#!/bin/sh
exec gcc -m32 -march=i686 -fno-pie -fno-pic -fno-stack-protector -fno-stack-clash-protection -fcf-protection=none \
     -fno-asynchronous-unwind-tables "$@"
SH

# 組譯器：--32 產生 ELF32 / i386 目的檔
cat > "$DEST/i686-elf-as" <<'SH'
#!/bin/sh
exec as --32 "$@"
SH

# 連結器：-m elf_i386 連 32-bit；--no-warn-execstack 關掉「.S 沒有 .note.GNU-stack」的警告
#（那是 Linux 程式才在乎的堆疊可執行標記，裸機映像沒有 loader 會讀它）
cat > "$DEST/i686-elf-ld" <<'SH'
#!/bin/sh
exec ld -m elf_i386 --no-warn-execstack "$@"
SH

# objcopy 不分架構，直接轉呼叫
cat > "$DEST/i686-elf-objcopy" <<'SH'
#!/bin/sh
exec objcopy "$@"
SH

chmod +x "$DEST"/i686-elf-gcc "$DEST"/i686-elf-as "$DEST"/i686-elf-ld "$DEST"/i686-elf-objcopy
echo "installed i686-elf-{gcc,as,ld,objcopy} shims in $DEST (host $(gcc -dumpversion), binutils $(ld --version | head -1 | awk '{print $NF}'))"
