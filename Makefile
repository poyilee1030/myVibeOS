# =============================================================================
# Makefile — Bootloader 建置腳本
# =============================================================================
#
# 【建置流程】
#  .S 原始碼
#    │  as（GNU Assembler）—— 組譯成目的檔
#    ▼
#  .o 目的檔（ELF 格式，位址從 0 開始）
#    │  ld（GNU Linker）+ boot.ld —— 連結並重新定位到 0x7C00
#    ▼
#  .elf 可執行檔（ELF 格式，含 section header、debug 資訊等）
#    │  objcopy -O binary —— 只取純機器碼，去掉所有 ELF metadata
#    ▼
#  .bin 純二進位檔（512 bytes，可直接寫入磁碟或交給 QEMU）
#
# 【常用指令】
#  make        — 建置 bootloader（產生 build/boot.bin）
#  make run    — 建置後用 QEMU 執行
#  make clean  — 刪除所有建置產出物
# =============================================================================

# 工具鏈
AS      = as                    # GNU Assembler（組譯器）
LD      = ld                    # GNU Linker（連結器）
QEMU    = qemu-system-x86_64    # QEMU x86_64 模擬器

# 檔案路徑
BOOT_SRC = boot/boot.S          # 組合語言原始碼
BOOT_OBJ = build/boot.o         # 組譯後的目的檔（ELF）
BOOT_ELF = build/boot.elf       # 連結後的執行檔（ELF，含位址資訊）
BOOT_BIN = build/boot.bin       # 最終純二進位檔（512 bytes，交給 QEMU）

.PHONY: all run clean

# 預設目標：建置 boot.bin
all: $(BOOT_BIN)

# 步驟 1：組譯 .S → .o
#   --32 表示產生 32-bit ELF 目的檔（i386 ABI），
#   因為我們寫的是 x86 16-bit 程式碼，需要用 32-bit ELF 格式來承載它
$(BOOT_OBJ): $(BOOT_SRC)
	@mkdir -p build
	$(AS) --32 -o $@ $<

# 步驟 2：連結 .o → .elf
#   -m elf_i386 — 使用 i386 ELF 格式
#   -T boot/boot.ld — 套用我們的 linker script（把程式放在 0x7C00）
$(BOOT_ELF): $(BOOT_OBJ)
	$(LD) -m elf_i386 -T boot/boot.ld -o $@ $<

# 步驟 3：擷取純二進位 .elf → .bin
#   objcopy -O binary — 去掉所有 ELF header/section，只留機器碼
#   最後驗證大小是否剛好 512 bytes（MBR 規格要求）
$(BOOT_BIN): $(BOOT_ELF)
	objcopy -O binary $< $@
	@size=$$(stat -c%s $@); \
	if [ $$size -ne 512 ]; then echo "ERROR: boot.bin is $$size bytes, expected 512"; exit 1; fi
	@echo "Built $@ (512 bytes)"

# 用 QEMU 執行
#   -drive format=raw,file=... — 把 boot.bin 當作一顆原始磁碟掛進去
#   -nographic — 不開視窗，所有輸出（包含 BIOS 訊息）直接印在 terminal
#   離開方式：Ctrl-A 然後按 X
run: $(BOOT_BIN)
	$(QEMU) -drive format=raw,file=$(BOOT_BIN) -nographic

# 清除所有建置產出物
clean:
	rm -rf build
