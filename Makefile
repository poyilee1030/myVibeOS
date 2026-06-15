# =============================================================================
# Makefile — 建置 bootloader + 第一支 C kernel（Step 4）
# =============================================================================
#
# 【建置流程】
#  boot.S              ──as/ld/objcopy──▶ boot.bin   (512 bytes，磁區 1，Stage 1)
#
#  stage2.S ──as──▶ stage2.o ┐
#                            ├─ld(stage2.ld)─▶ stage2.elf ─objcopy─▶ stage2.bin
#  kernel.c ──cc──▶ kernel.o ┘                                       (trampoline + C kernel
#                                                                     連結成一塊，磁區 2 起)
#
#  os.img = boot.bin ++ stage2.bin
#
#  Stage 1 開機後用 int 0x13 從磁區 2 起讀「stage2+kernel」進記憶體 0x7E00，
#  trampoline 切到 protected mode、設好環境後 call kernel_main。
#
# 【工具鏈】使用 Step 0 自建的 i686-elf cross-compiler（不是系統的 gcc/as/ld）。
#
# 【常用指令】 make / make run / make clean
# =============================================================================

# --- 工具鏈（Step 0 的 cross-compiler）---
AS      = i686-elf-as
CC      = i686-elf-gcc
LD      = i686-elf-ld
OBJCOPY = i686-elf-objcopy
QEMU    = qemu-system-x86_64

# freestanding：無作業系統、無標準函式庫、無 crt0
#   -ffreestanding  不假設有 hosted 環境（不會自動連 libc、不認 main 為特殊）
#   -O2 -Wall -Wextra  最佳化 + 開警告
CFLAGS  = -std=gnu99 -ffreestanding -O2 -Wall -Wextra

# --- Stage 1（MBR，512 bytes，磁區 1）---
BOOT_SRC   = boot/boot.S
BOOT_OBJ   = build/boot.o
BOOT_ELF   = build/boot.elf
BOOT_BIN   = build/boot.bin

# --- Stage 2 trampoline + C kernel（連結成一塊，磁區 2 起）---
STAGE2_SRC = boot/stage2.S
KERNEL_SRC = kernel/kernel.c
STAGE2_OBJ = build/stage2.o
KERNEL_OBJ = build/kernel.o
STAGE2_ELF = build/stage2.elf
STAGE2_BIN = build/stage2.bin

# ⚠️ 第二階段映像佔的磁區數，必須與 boot/boot.S 的 KERNEL_SECTORS 一致。
#    stage2.bin 會被補零到剛好這麼多磁區，boot.S 也讀這麼多。kernel 變大時兩邊一起調。
STAGE2_SECTORS = 8

OS_IMG     = build/os.img

.PHONY: all run clean

all: $(OS_IMG)

# -----------------------------------------------------------------------------
# Stage 1：boot.S → boot.bin（必須剛好 512 bytes，MBR 規格）
# -----------------------------------------------------------------------------
$(BOOT_OBJ): $(BOOT_SRC)
	@mkdir -p build
	$(AS) -o $@ $<

$(BOOT_ELF): $(BOOT_OBJ) boot/boot.ld
	$(LD) -T boot/boot.ld -o $@ $<

$(BOOT_BIN): $(BOOT_ELF)
	$(OBJCOPY) -O binary $< $@
	@size=$$(stat -c%s $@); \
	if [ $$size -ne 512 ]; then echo "ERROR: boot.bin is $$size bytes, expected 512"; exit 1; fi
	@echo "Built $@ (512 bytes)"

# -----------------------------------------------------------------------------
# Stage 2 trampoline（組語）+ C kernel → 連結 → stage2.bin
# -----------------------------------------------------------------------------
$(STAGE2_OBJ): $(STAGE2_SRC)
	@mkdir -p build
	$(AS) -o $@ $<

$(KERNEL_OBJ): $(KERNEL_SRC)
	@mkdir -p build
	$(CC) $(CFLAGS) -c -o $@ $<

$(STAGE2_ELF): $(STAGE2_OBJ) $(KERNEL_OBJ) boot/stage2.ld
	$(LD) -T boot/stage2.ld -o $@ $(STAGE2_OBJ) $(KERNEL_OBJ)

# objcopy 取出純二進位後，補零到剛好 STAGE2_SECTORS 個磁區（boot.S 會讀這麼多）。
# 若映像已超過這個大小，代表該調大 STAGE2_SECTORS 與 boot.S 的 KERNEL_SECTORS。
$(STAGE2_BIN): $(STAGE2_ELF)
	$(OBJCOPY) -O binary $< $@
	@bytes=$$(stat -c%s $@); max=$$(( $(STAGE2_SECTORS) * 512 )); \
	if [ $$bytes -gt $$max ]; then \
		echo "ERROR: stage2 image is $$bytes bytes > $$max (STAGE2_SECTORS=$(STAGE2_SECTORS))."; \
		echo "       Bump STAGE2_SECTORS in Makefile and KERNEL_SECTORS in boot/boot.S."; exit 1; fi; \
	truncate -s $$max $@; \
	echo "Built $@ ($$bytes bytes payload, padded to $$max = $(STAGE2_SECTORS) sectors)"

# -----------------------------------------------------------------------------
# 磁碟映像：Stage 1 ++ (Stage 2 + kernel)
# -----------------------------------------------------------------------------
$(OS_IMG): $(BOOT_BIN) $(STAGE2_BIN)
	cat $(BOOT_BIN) $(STAGE2_BIN) > $@
	@echo "Built $@ ($$(stat -c%s $@) bytes total)"

# 用 QEMU 執行
#   -nographic：輸出（含序列埠）直接進 terminal；離開：先按 Ctrl-A，再按 X
#   註：進 protected mode 後寫到 VGA(0xB8000) 的字在 -nographic 下看不到，
#       要看 VGA 畫面請改用有顯示的方式跑 QEMU；序列埠輸出則照常可見。
run: $(OS_IMG)
	$(QEMU) -drive format=raw,file=$(OS_IMG) -nographic

clean:
	rm -rf build
