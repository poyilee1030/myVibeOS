# Step 0 詳解 — 建立 i686-elf Cross-Compiler

> 本文記錄 vibeOS 工具鏈的完整建置過程，可重現。
> 成果：`binutils 2.45` + `gcc 15.2.0`，安裝在 `~/opt/cross`，不碰系統目錄、不需 sudo。

---

## 0. 為什麼需要 cross-compiler？

系統內建的 `gcc` 是 **host compiler**：它預設目標是「跑在 Linux 上、有 glibc、有系統呼叫」的程式。
但我們要寫的是**作業系統本身**——底層沒有任何 OS、沒有 libc、沒有系統呼叫。
若用 host gcc 編譯，它會偷偷連結 host 的函式庫、植入對 Linux 的假設，產物在裸機上必爆。

因此我們需要一個 **cross-compiler**：在這台 Linux 上執行，但產生「給 `i686-elf` 這個沒有作業系統的裸機目標」的程式碼。

**`i686-elf` target 三元組的意義：**
| 部分 | 意義 |
|------|------|
| `i686` | 32-bit x86 CPU |
| （省略 vendor） | 不限定廠商 |
| `elf` | 輸出 ELF 格式，且**底層無作業系統**（bare metal / freestanding） |

對比 `i686-linux-gnu`（有 Linux + glibc），少了 OS 名稱正是關鍵。

---

## 1. 環境前提

- OS：Ubuntu 24.04（Linux 6.17）
- host 編譯器：gcc 13.3.0
- CPU：12 核心
- 安裝位置：`$HOME/opt/cross`（PREFIX）
- 工作區：`$HOME/src`

### 全程使用的環境變數
```bash
export PREFIX="$HOME/opt/cross"   # cross-compiler 安裝位置
export TARGET=i686-elf            # 目標平台三元組
export PATH="$PREFIX/bin:$PATH"   # 讓後續步驟找得到剛裝的工具
```
> ⚠️ 注意：每個新開的 shell 都要重設這些變數（除非已寫入 `~/.bashrc`，見第 6 節）。

---

## 2. 安裝前置依賴（需 sudo，在真正的終端機執行）

```bash
sudo apt-get install -y libgmp-dev libmpfr-dev libmpc-dev libisl-dev texinfo nasm
```

| 套件 | 用途 |
|------|------|
| `libgmp-dev` | GMP 大數運算，GCC 內部常數計算必需 |
| `libmpfr-dev` | 高精度浮點運算 |
| `libmpc-dev` | 複數運算 |
| `libisl-dev` | 迴圈最佳化（Graphite），建議裝 |
| `texinfo` | 提供 `makeinfo`，產生文件時需要 |
| `nasm` | 之後寫 bootloader/kernel 組語用 |

> 💡 為什麼不能用 `!` 在 Claude Code session 裡跑？因為該 session 沒有互動式 TTY，`sudo` 無法讀密碼。必須在能輸入密碼的真正終端機執行。

驗證已安裝的編譯工具（這些 host 端工具是編 cross-compiler 的前提）：
```
gcc g++ make bison flex makeinfo  → 全部就緒
```

---

## 3. 編譯 binutils（必須先於 gcc）

binutils 提供 `as`（組譯器）、`ld`（連結器）、`objcopy` 等工具。
**gcc 編譯時會呼叫這組工具，所以順序不能反。**

```bash
export PREFIX="$HOME/opt/cross"
export TARGET=i686-elf
export PATH="$PREFIX/bin:$PATH"

mkdir -p "$HOME/src" "$PREFIX"
cd "$HOME/src"

# 下載與解壓
curl -O https://ftp.gnu.org/gnu/binutils/binutils-2.45.tar.xz
tar xf binutils-2.45.tar.xz

# out-of-tree build（在獨立目錄編譯，不汙染原始碼）
rm -rf build-binutils && mkdir build-binutils && cd build-binutils

../binutils-2.45/configure \
  --target="$TARGET" \
  --prefix="$PREFIX" \
  --with-sysroot \
  --disable-nls \
  --disable-werror

make -j"$(nproc)"
make install
```

### configure 旗標
| 旗標 | 作用 |
|------|------|
| `--target=i686-elf` | 產生「輸出 i686-elf 格式」的工具 |
| `--prefix=$HOME/opt/cross` | 裝到家目錄，免 sudo |
| `--with-sysroot` | 啟用 sysroot 支援 |
| `--disable-nls` | 關多國語言訊息，減依賴、加速 |
| `--disable-werror` | 不把警告當錯誤（新版 host gcc 常有警告，否則中斷） |

### 驗證
```bash
i686-elf-ld --version    # → GNU ld (GNU Binutils) 2.45
i686-elf-as --version    # → GNU assembler (GNU Binutils) 2.45
```
產出 16 個工具：`i686-elf-as / ld / objcopy / objdump / readelf / nm / ar / ...`

---

## 4. 編譯 gcc（本體 + libgcc）

最耗時的一步。在 12 核心上約 8–15 分鐘。實際用以下腳本（`~/src/build-gcc.sh`）：

```bash
#!/usr/bin/env bash
set -e
export PREFIX="$HOME/opt/cross"
export TARGET=i686-elf
export PATH="$PREFIX/bin:$PATH"   # ← 關鍵：gcc 編譯要呼叫 i686-elf-as / ld

JOBS="$(nproc)"

# 防呆：確認 binutils 在 PATH
command -v i686-elf-as >/dev/null || { echo "FATAL: 找不到 i686-elf-as"; exit 1; }

cd "$HOME/src"
curl -O https://ftp.gnu.org/gnu/gcc/gcc-15.2.0/gcc-15.2.0.tar.xz   # 若尚未下載
tar xf gcc-15.2.0.tar.xz                                          # 若尚未解壓

rm -rf build-gcc && mkdir build-gcc && cd build-gcc

../gcc-15.2.0/configure \
  --target="$TARGET" \
  --prefix="$PREFIX" \
  --disable-nls \
  --enable-languages=c,c++ \
  --without-headers

make -j"$JOBS" all-gcc               # 編譯器本體（最久）
make -j"$JOBS" all-target-libgcc     # libgcc 支援函式
make install-gcc
make install-target-libgcc
```

### configure 旗標（gcc 專屬）
| 旗標 | 作用 |
|------|------|
| `--without-headers` | 告訴 gcc「目標無 C 函式庫、無系統標頭」（bare metal 必備） |
| `--enable-languages=c,c++` | 只建 C/C++ 前端 |
| `--disable-nls` | 關多國語言 |

### 為什麼只建這兩個目標？
- `all-gcc` → 編譯器本體 `i686-elf-gcc`（cc1/cc1plus）
- `all-target-libgcc` → **libgcc**：編譯器會自動呼叫的低階支援函式（如 64-bit 除法 `__udivdi3`、移位等）。少了它，當下能編成功，但日後 kernel 一用到 64-bit 運算就會 undefined reference 連結失敗。

裸機上沒有 libc，所以**不能**建整包 gcc（會去編一堆不存在的依賴而失敗）。

---

## 5. 驗證 cross-compiler 真的能用

```bash
export PATH="$HOME/opt/cross/bin:$PATH"

# 版本
i686-elf-gcc --version            # → i686-elf-gcc (GCC) 15.2.0

# 實際編譯一個 freestanding C（含 64-bit 除法，驗證 libgcc）
cat > /tmp/test.c <<'EOF'
unsigned long long divtest(unsigned long long a, unsigned long long b) {
    return a / b;          /* 會用到 libgcc 的 __udivdi3 */
}
EOF
i686-elf-gcc -ffreestanding -c /tmp/test.c -o /tmp/test.o

# 確認目的檔格式
i686-elf-objdump -f /tmp/test.o   # → file format elf32-i386

# 確認 libgcc 就位
ls ~/opt/cross/lib/gcc/i686-elf/15.2.0/libgcc.a
```

實測結果：✓ 編譯成功、✓ 格式 `elf32-i386`、✓ `libgcc.a` 存在。

---

## 6. 把 PATH 永久寫入

讓以後開新終端機就能直接用：
```bash
echo '' >> ~/.bashrc
echo '# i686-elf cross-compiler (vibeOS)' >> ~/.bashrc
echo 'export PATH="$HOME/opt/cross/bin:$PATH"' >> ~/.bashrc
```
（新終端機自動生效；當前終端機可 `source ~/.bashrc` 立即生效。）

---

## 7. 常見錯誤總整理

| 錯誤 | 後果 | 正解 |
|------|------|------|
| 直接用 host `gcc` 編 kernel | 連到 host libc、裸機上爆掉 | 一定要用 cross-compiler |
| **PATH 沒含剛裝的 binutils** | gcc 編譯時找不到 `i686-elf-as`/`ld`，噴莫名錯誤 | 編 gcc 前先 `export PATH="$PREFIX/bin:$PATH"` |
| 先編 gcc 再編 binutils | gcc 編不起來 | binutils 必須先 |
| 跑 `make all`（整包） | 去編裸機上不存在的依賴而失敗 | 只 `make all-gcc` + `all-target-libgcc` |
| 漏掉 `all-target-libgcc` | 當下成功，日後 64-bit 運算連結失敗 | 一定要建並安裝 libgcc |
| 在原始碼目錄裡直接編譯 | 汙染原始碼、可能出錯 | out-of-tree build（獨立 build 目錄） |
| 在 Claude Code session 用 `!` 跑 sudo | 無 TTY 讀不到密碼 | 在真正的終端機執行 sudo |

---

## 8. 成果

```
~/opt/cross/bin/
├── i686-elf-gcc       ← C/C++ 編譯器（freestanding）
├── i686-elf-as        ← 組譯器
├── i686-elf-ld        ← 連結器
├── i686-elf-objcopy   ← 擷取純二進位
├── i686-elf-objdump   ← 反組譯/檢視
└── ... 共 19 個工具

~/opt/cross/lib/gcc/i686-elf/15.2.0/libgcc.a   ← 編譯器支援函式庫
```

> 📜 本步驟的 gcc 建置腳本已收錄於本 repo 的 [`scripts/build-gcc.sh`](../scripts/build-gcc.sh)。
> 執行前先依第 3 節編好 binutils，並把 gcc 原始碼下載解壓到 `~/src`，腳本即可直接跑。

至此 Step 0（PR #0）完成，可進入 **PR #1**（鞏固 Real Mode Bootloader）。
