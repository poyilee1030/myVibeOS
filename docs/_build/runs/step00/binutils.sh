# rev: 2ccc31d
# path: system
# env: HOME=/tmp/s0home
# timeout: 3600
# start: 還沒有 cross toolchain，需要網路下載原始碼
# ---
export PREFIX="$HOME/opt/cross"
export TARGET=i686-elf
export PATH="$PREFIX/bin:$PATH"
mkdir -p "$HOME/src" "$PREFIX"
cd "$HOME/src"
curl -sSO https://ftp.gnu.org/gnu/binutils/binutils-2.45.tar.xz
tar xf binutils-2.45.tar.xz
rm -rf build-binutils && mkdir build-binutils && cd build-binutils
../binutils-2.45/configure --target="$TARGET" --prefix="$PREFIX" \
    --with-sysroot --disable-nls --disable-werror > configure.log 2>&1
make -j"$(nproc)" > make.log 2>&1
make install > install.log 2>&1
i686-elf-as --version | head -1
i686-elf-ld --version | head -1
ls "$PREFIX/bin"
