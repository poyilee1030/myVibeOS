# =============================================================================
# Makefile — Bootloader 建置腳本（Step 2：Stage 1 + Stage 2 → 磁碟映像）
# =============================================================================
#
# 【建置流程】
#  boot.S   ──as──▶ boot.o   ──ld(boot.ld)──▶   boot.elf   ──objcopy──▶ boot.bin   (512 bytes，磁區 1)
#  stage2.S ──as──▶ stage2.o ──ld(stage2.ld)──▶ stage2.elf ──objcopy──▶ stage2.bin (1024 bytes，磁區 2~3)
#
#  os.img = boot.bin ++ stage2.bin   （依磁區順序串接成一顆原始磁碟）
#
#  Stage 1 開機後用 int 0x13 從磁區 2 起讀 stage2 進記憶體 0x7E00，再跳過去。
#
# 【常用指令】
#  make        — 建置磁碟映像 build/os.img
#  make run    — 建置後用 QEMU 執行
#  make clean  — 刪除所有建置產出物
# =============================================================================

# 工具鏈
AS      = as                    # GNU Assembler（組譯器）
LD      = ld                    # GNU Linker（連結器）
QEMU    = qemu-system-x86_64    # QEMU x86_64 模擬器

# Stage 1（bootloader，512 bytes，磁區 1）
BOOT_SRC   = boot/boot.S
BOOT_OBJ   = build/boot.o
BOOT_ELF   = build/boot.elf
BOOT_BIN   = build/boot.bin

# Stage 2（被 Stage 1 載入，1024 bytes = 2 磁區，磁區 2~3）
STAGE2_SRC = boot/stage2.S
STAGE2_OBJ = build/stage2.o
STAGE2_ELF = build/stage2.elf
STAGE2_BIN = build/stage2.bin

# 最終磁碟映像
OS_IMG     = build/os.img

.PHONY: all run clean

# 預設目標：建置磁碟映像
all: $(OS_IMG)

# -----------------------------------------------------------------------------
# Stage 1：boot.S → boot.bin（必須剛好 512 bytes，MBR 規格）
# -----------------------------------------------------------------------------
$(BOOT_OBJ): $(BOOT_SRC)
	@mkdir -p build
	$(AS) --32 -o $@ $<

$(BOOT_ELF): $(BOOT_OBJ) boot/boot.ld
	$(LD) -m elf_i386 -T boot/boot.ld -o $@ $<

$(BOOT_BIN): $(BOOT_ELF)
	objcopy -O binary $< $@
	@size=$$(stat -c%s $@); \
	if [ $$size -ne 512 ]; then echo "ERROR: boot.bin is $$size bytes, expected 512"; exit 1; fi
	@echo "Built $@ (512 bytes)"

# -----------------------------------------------------------------------------
# Stage 2：stage2.S → stage2.bin（大小必須是 512 的倍數，且對齊 boot.S 的 KERNEL_SECTORS）
# -----------------------------------------------------------------------------
$(STAGE2_OBJ): $(STAGE2_SRC)
	@mkdir -p build
	$(AS) --32 -o $@ $<

$(STAGE2_ELF): $(STAGE2_OBJ) boot/stage2.ld
	$(LD) -m elf_i386 -T boot/stage2.ld -o $@ $<

$(STAGE2_BIN): $(STAGE2_ELF)
	objcopy -O binary $< $@
	@size=$$(stat -c%s $@); \
	if [ $$((size % 512)) -ne 0 ] || [ $$size -eq 0 ]; then \
		echo "ERROR: stage2.bin is $$size bytes, must be a non-zero multiple of 512"; exit 1; fi
	@echo "Built $@ ($$(stat -c%s $@) bytes = $$(( $$(stat -c%s $@) / 512 )) sectors)"

# -----------------------------------------------------------------------------
# 磁碟映像：把 Stage 1 與 Stage 2 依磁區順序串接
# -----------------------------------------------------------------------------
$(OS_IMG): $(BOOT_BIN) $(STAGE2_BIN)
	cat $(BOOT_BIN) $(STAGE2_BIN) > $@
	@echo "Built $@ ($$(stat -c%s $@) bytes total)"

# 用 QEMU 執行
#   -drive format=raw,file=... — 把 os.img 當作一顆原始磁碟掛進去
#   -nographic — 輸出直接進 terminal；離開：先按 Ctrl-A，再按 X
run: $(OS_IMG)
	$(QEMU) -drive format=raw,file=$(OS_IMG) -nographic

# 清除所有建置產出物
clean:
	rm -rf build
