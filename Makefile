# =============================================================================
# Makefile — 建置 bootloader + C kernel（Step 12：互動式 shell）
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
#  os.img = boot.bin ++ stage2.bin ++ fs.img（Step 16：fs/ 目錄做成的 FAT12 映像）++ 一個空磁區（Step 22）
#
#  Stage 1 開機後用 int 0x13 從磁區 2 起讀「stage2+kernel」進記憶體 0x7E00，
#  trampoline 切到 protected mode、設好環境後 call kernel_main。
#
# 【工具鏈】使用 Step 0 自建的 i686-elf cross-compiler（不是系統的 gcc/as/ld）。
#
# 【常用指令】 make / make run / make run-curses / make clean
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
#   --param=min-pagesize=0  （Step 9）gcc 12 起預設把 4 KB 以下的位址當成「NULL 附近、不會有物件」，
#                           讀 0x500 的 E820 地圖會報 -Warray-bounds；裸機的低位址是真的記憶體，關掉這個假設
CFLAGS  = -std=gnu99 -ffreestanding -O2 -Wall -Wextra --param=min-pagesize=0
# 額外的旗標（平常是空的）。測試用：make EXTRA_CFLAGS=-DPMM_LOW_LIMIT=0x8000 走 PMM 的另一條路（tests/pmm-high.expect）
EXTRA_CFLAGS ?=
CFLAGS += $(EXTRA_CFLAGS)

# 我們的開機映像是「程式碼+資料同在一塊、整塊載入」的扁平二進位，
# 一個 LOAD segment 同時可讀寫可執行(RWX)是必然且正確的，
# 用這個旗標關掉新版 ld 對 RWX segment 的（對我們無意義的）警告。
LDFLAGS = --no-warn-rwx-segments

# --- Stage 1（MBR，512 bytes，磁區 1）---
BOOT_SRC   = boot/boot.S
BOOT_OBJ   = build/boot.o
BOOT_ELF   = build/boot.elf
BOOT_BIN   = build/boot.bin

# --- Stage 2 trampoline + C kernel（連結成一塊，磁區 2 起）---
STAGE2_SRC = boot/stage2.S
STAGE2_OBJ = build/stage2.o
STAGE2_ELF = build/stage2.elf
STAGE2_BIN = build/stage2.bin

# C kernel：每多一個 .c（或 kernel/*.S）就在這行加一個對應的 build/*.o
KERNEL_OBJS = build/kernel.o build/vga.o build/serial.o \
              build/idt.o build/isr.o build/isr_stubs.o \
              build/pic.o build/irq.o build/pit.o \
              build/keyboard.o build/print.o build/pmm.o \
              build/paging.o build/heap.o build/init.o \
              build/task.o build/futex.o build/switch.o build/gdt.o build/user_blob.o \
              build/syscall.o build/process.o \
              build/ata.o build/disk.o build/fat.o build/journal.o build/elf.o \
              build/uaccess.o build/file.o build/wait.o build/pipe.o build/console.o build/signal.o \
              build/pci.o build/e1000.o build/net.o build/arp.o build/ip.o build/icmp.o build/udp.o build/tcp.o build/socket.o build/vm.o build/swap.o \
              build/acpi.o build/apic.o build/smp.o build/ap_boot.o build/lock.o build/screen.o build/input.o build/mouse.o build/poll.o build/shm.o build/pty.o
HEADERS     = $(wildcard kernel/*.h)

# 磁區數只寫在 kernel/layout.h（boot.S 與 kernel 也都讀那裡），這裡用 sed 讀出來：
#   STAGE2_SECTORS  stage2.bin 補零到剛好這麼多磁區（boot.S 讀這麼多到 0x7E00）
#   FS_SECTORS      檔案系統映像的大小（Step 22 起留在硬碟上，kernel 用 ATA 讀）
layout = $(shell sed -n 's/^.define $(1)  *\([0-9][0-9]*\).*/\1/p' kernel/layout.h)
STAGE2_SECTORS  := $(call layout,KERNEL_SECTORS)
FS_SECTORS      := $(call layout,FS_SECTORS)
SWAP_SECTORS    := $(call layout,SWAP_SECTORS)
ifeq ($(and $(STAGE2_SECTORS),$(FS_SECTORS),$(SWAP_SECTORS)),)
$(error cannot read KERNEL_SECTORS / FS_SECTORS / SWAP_SECTORS from kernel/layout.h)
endif

# Step 16：fs/ 目錄 → FAT12 映像（scripts/mkfat.py，只用 Python 標準函式庫）
FS_IMG     = build/fs.img
FS_FILES   = $(shell find fs)

OS_IMG     = build/os.img

.PHONY: all run run-again run-curses run-gui run-web clean user-test tcp-test edit-test cc-test

all: $(OS_IMG)

# -----------------------------------------------------------------------------
# Stage 1：boot.S → boot.bin（必須剛好 512 bytes，MBR 規格）
# -----------------------------------------------------------------------------
# Step 16：boot.S 要 #include kernel/layout.h，所以和 kernel 的 .S 一樣交給 $(CC)（先 cpp 再組譯）
$(BOOT_OBJ): $(BOOT_SRC) kernel/layout.h
	@mkdir -p build
	$(CC) -Ikernel -c -o $@ $<

$(BOOT_ELF): $(BOOT_OBJ) boot/boot.ld
	$(LD) $(LDFLAGS) -T boot/boot.ld -o $@ $<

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

# 每個 kernel/*.c 都用這條 pattern rule 編成 build/*.o（任何標頭改了就全部重編）
build/%.o: kernel/%.c $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -c -o $@ $<

# kernel 裡的組語檔（如 isr_stubs.S）。大寫 .S 慣例上代表「要先過 C preprocessor」，
# 所以用 $(CC) 而不是 $(AS)：gcc 會自動先 cpp 再組譯，.S 才能 #include 共用常數
# （isr_stubs.S 就 include 了 pic.h），所以依賴也要掛 $(HEADERS)。
build/%.o: kernel/%.S $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -c -o $@ $<

# Step 14：ring 3 的程式。連結在 0x40000000、做成平面二進位，kernel/user_blob.S 用 .incbin 包進來
build/ring3.o: user/ring3.S
	@mkdir -p build
	$(AS) -o $@ $<

build/ring3.elf: build/ring3.o user/user.ld
	$(LD) $(LDFLAGS) -T user/user.ld -o $@ $<

build/ring3.bin: build/ring3.elf
	$(OBJCOPY) -O binary $< $@

# Step 15：C 寫的使用者程式；-Ikernel 拿 syscall_nr.h
# Step 17：改連結成 ELF（user/elf.ld：text 與 data 兩個 PT_LOAD），放進檔案系統，不再編進 kernel
UCFLAGS = $(CFLAGS) -Ikernel -fno-builtin
USER_ELFS = build/hello.elf build/counter.elf build/files.elf build/spawn.elf build/echoline.elf build/shell.elf build/wfile.elf \
            build/cat.elf build/wc.elf build/args.elf build/heap.elf build/fork.elf build/pipe.elf build/signal.elf build/loop.elf \
            build/ping.elf build/sock.elf build/host.elf build/vm.elf build/mmap.elf build/swap.elf build/append.elf build/dirs.elf build/crash.elf build/calls.elf build/two.elf build/busy.elf build/tcp.elf build/get.elf build/httpd.elf build/threads.elf build/races.elf build/locks.elf build/primes.elf build/gfx.elf build/paint.elf build/desk.elf build/poll.elf build/clock.elf build/wintest.elf build/term.elf build/ptytest.elf build/edit.elf build/cc.elf

build/user_%.o: user/%.c user/ulib.h user/draw.h user/keys.h user/win.h kernel/ansi.h kernel/keymap.h kernel/syscall_nr.h
	@mkdir -p build
	$(CC) $(UCFLAGS) -c -o $@ $<

build/crt0.o: user/crt0.S
	@mkdir -p build
	$(AS) -o $@ $<

# -n（Step 28）：段在檔案裡不對齊 4 KB。loader 是用讀的、不是把檔案的頁直接映射進來，用不到對齊；
#  不加的話每個 ELF 開頭都有約 4 KB 的空白，檔案系統放不下這麼多程式
build/%.elf: build/crt0.o build/user_%.o user/elf.ld
	$(LD) $(LDFLAGS) -n -T user/elf.ld -o $@ $(filter %.o,$^)

# Step 24：用到 malloc 的程式多連一個 malloc.o（上面的規則連結所有 .o 的依賴）
build/heap.elf: build/user_malloc.o build/user_lock.o

# Step 33：會查名字的程式多連一個 dns.o
build/host.elf build/ping.elf build/get.elf: build/user_dns.o

# Step 49：開執行緒的程式多連一個 thread.o
build/threads.elf build/races.elf build/locks.elf build/primes.elf: build/user_thread.o

# Step 51：用鎖的程式多連一個 lock.o；malloc 也要
build/locks.elf build/primes.elf: build/user_lock.o
build/locks.elf: build/user_malloc.o

# Step 52：畫像素的程式多連一個 draw.o
build/gfx.elf build/paint.elf build/desk.elf: build/user_draw.o
build/desk.elf build/term.elf: build/user_keys.o
build/edit.elf build/cc.elf: build/user_malloc.o build/user_lock.o
build/clock.elf build/wintest.elf build/term.elf: build/user_win.o build/user_draw.o

# loader 的測試用：magic 改掉的 BAD.ELF、段放在 kernel 位址的 EVIL.ELF、兩段擠在同一頁的 SHARE.ELF（scripts/badelf.py）
build/bad.elf: build/hello.elf scripts/badelf.py
	python3 scripts/badelf.py magic $< $@

build/evil.elf: build/hello.elf scripts/badelf.py
	python3 scripts/badelf.py vaddr $< $@

build/share.elf: build/counter.elf scripts/badelf.py
	python3 scripts/badelf.py share $< $@

build/user_blob.o: build/ring3.bin

$(STAGE2_ELF): $(STAGE2_OBJ) $(KERNEL_OBJS) boot/stage2.ld
	$(LD) $(LDFLAGS) -T boot/stage2.ld -o $@ $(STAGE2_OBJ) $(KERNEL_OBJS)

# objcopy 取出純二進位後，補零到剛好 STAGE2_SECTORS 個磁區（boot.S 會讀這麼多）。
# 若映像已超過這個大小，代表該調大 kernel/layout.h 的 KERNEL_SECTORS。
$(STAGE2_BIN): $(STAGE2_ELF)
	$(OBJCOPY) -O binary $< $@
	@bytes=$$(stat -c%s $@); max=$$(( $(STAGE2_SECTORS) * 512 )); \
	if [ $$bytes -gt $$max ]; then \
		echo "ERROR: stage2 image is $$bytes bytes > $$max (STAGE2_SECTORS=$(STAGE2_SECTORS))."; \
		echo "       Bump KERNEL_SECTORS in kernel/layout.h."; exit 1; fi; \
	truncate -s $$max $@; \
	echo "Built $@ ($$bytes bytes payload, padded to $$max = $(STAGE2_SECTORS) sectors)"

# -----------------------------------------------------------------------------
# 磁碟映像：Stage 1 ++ (Stage 2 + kernel) ++ FAT12 檔案系統（Step 16）
# -----------------------------------------------------------------------------
# 也依賴 fs 目錄本身：刪掉一個檔案時目錄的修改時間會變，映像才會重做
$(FS_IMG): scripts/mkfat.py fs $(FS_FILES) user/lib.c kernel/layout.h $(USER_ELFS) build/bad.elf build/evil.elf build/share.elf
	@mkdir -p build
	python3 scripts/mkfat.py fs $@ $(FS_SECTORS) HELLO.ELF=build/hello.elf COUNTER.ELF=build/counter.elf \
		BAD.ELF=build/bad.elf EVIL.ELF=build/evil.elf FILES.ELF=build/files.elf \
		SPAWN.ELF=build/spawn.elf ECHOLINE.ELF=build/echoline.elf \
		SHELL.ELF=build/shell.elf WFILE.ELF=build/wfile.elf \
		CAT.ELF=build/cat.elf WC.ELF=build/wc.elf ARGS.ELF=build/args.elf HEAP.ELF=build/heap.elf \
		FORK.ELF=build/fork.elf PIPE.ELF=build/pipe.elf SIGNAL.ELF=build/signal.elf LOOP.ELF=build/loop.elf \
		PING.ELF=build/ping.elf SOCK.ELF=build/sock.elf HOST.ELF=build/host.elf VM.ELF=build/vm.elf SHARE.ELF=build/share.elf MMAP.ELF=build/mmap.elf SWAP.ELF=build/swap.elf APPEND.ELF=build/append.elf \
		DIRS.ELF=build/dirs.elf CRASH.ELF=build/crash.elf CALLS.ELF=build/calls.elf TWO.ELF=build/two.elf BUSY.ELF=build/busy.elf TCP.ELF=build/tcp.elf GET.ELF=build/get.elf HTTPD.ELF=build/httpd.elf THREADS.ELF=build/threads.elf RACES.ELF=build/races.elf LOCKS.ELF=build/locks.elf PRIMES.ELF=build/primes.elf GFX.ELF=build/gfx.elf PAINT.ELF=build/paint.elf DESK.ELF=build/desk.elf POLL.ELF=build/poll.elf CLOCK.ELF=build/clock.elf WINTEST.ELF=build/wintest.elf TERM.ELF=build/term.elf PTYTEST.ELF=build/ptytest.elf EDIT.ELF=build/edit.elf CC.ELF=build/cc.elf LIB.C=user/lib.c

$(OS_IMG): $(BOOT_BIN) $(STAGE2_BIN) $(FS_IMG)
	cat $(BOOT_BIN) $(STAGE2_BIN) $(FS_IMG) > $@
	head -c $$(( ($(SWAP_SECTORS) + 1) * 512 )) /dev/zero >> $@   # Step 36：swap 區；Step 22：最後一個磁區給 ata 的寫入測試（scripts/disk-check.py 檢查）
	@echo "Built $@ ($$(stat -c%s $@) bytes total)"

# Step 29：網卡。pc 機型預設就會插一張 e1000，這裡明講：不靠預設值，而且 id 之後拿來接封包紀錄。
# user 網路不用 root、不用設定：QEMU 自己扮演閘道 10.0.2.2 與 DNS 10.0.2.3
# 自己編的 QEMU 沒有 libslirp 的話會說沒有 user 網路：改打 make run NET='-nic none'（沒有網卡也開得了機）
NET = -netdev user,id=net0 -device e1000,netdev=net0

# 用 QEMU 執行
#   -nographic：輸出（含序列埠）直接進 terminal；離開：先按 Ctrl-A，再按 X
#   註：進 protected mode 後寫到 VGA(0xB8000) 的字在 -nographic 下看不到，
#       要看 VGA 畫面請改用有顯示的方式跑 QEMU；序列埠輸出則照常可見。
# Step 23 起 kernel 會寫硬碟：開的是 os.img 的複本 build/disk.img，os.img 一直是 make 做出來的樣子
# （scripts/qemu-check.sh 也從它複製）。要接著上一次寫的內容再開，用 make run-again
run: $(OS_IMG)
	cp $(OS_IMG) build/disk.img
	$(QEMU) -drive format=raw,file=build/disk.img $(NET) -nographic

run-again:
	$(QEMU) -drive format=raw,file=build/disk.img $(NET) -nographic

# 要打字給 kernel 時用這個（Step 8 起）
#   -nographic 把終端機接到「序列埠」：你打的字進的是 COM1，不是 PS/2 鍵盤，kernel 收不到。
#   -display curses 用終端機畫出 VGA 文字畫面，你按的鍵會變成 PS/2 鍵盤的 scancode 送進去。
#   離開：先按 Esc 再按 2 切到 QEMU monitor，打 quit 按 Enter。
#   每次都是一顆新的硬碟。要留著上一次寫的程式（Step 59），加 KEEP=1：make run-curses KEEP=1，run-gui 也一樣
KEEP ?=
run-curses: $(OS_IMG)
	$(if $(KEEP),test -f build/disk.img,cp $(OS_IMG) build/disk.img)
	$(QEMU) -drive format=raw,file=build/disk.img $(NET) -display curses

# 看圖形畫面用這個（Step 52）：QEMU 自己開一個視窗，按鍵也是打在那個視窗裡。shell 裡打 gfx
#   沒有桌面的機器：QEMU 會改成等 VNC 連進來，說「VNC server running on ...」；也可以自己指定 make run-gui SHOW='-display vnc=127.0.0.1:0'
#   make run-curses 只畫得出文字：換成圖形模式時，它只顯示一行「1024 x 768 Graphic mode」
SHOW ?=
run-gui: $(OS_IMG)
	$(if $(KEEP),test -f build/disk.img,cp $(OS_IMG) build/disk.img)
	$(QEMU) -drive format=raw,file=build/disk.img $(NET) $(SHOW)

# 讓主機的瀏覽器連進來（Step 48）：開好之後在 shell 打 httpd，再用瀏覽器打開 http://127.0.0.1:8080/
#   主機的 127.0.0.1:8080 轉給客機的 port 80。只綁 127.0.0.1，區域網路上的別人連不進來。
#   不加進 make run：主機的 8080 有人在用的話，QEMU 會直接開不了機。那時候換一個：make run-web WEB_PORT=8081
WEB_PORT ?= 8080
run-web: $(OS_IMG)
	cp $(OS_IMG) build/disk.img
	$(QEMU) -drive format=raw,file=build/disk.img -netdev user,id=net0,hostfwd=tcp:127.0.0.1:$(WEB_PORT)-:80 -device e1000,netdev=net0 -display curses

# 階段八補審：在主機上跑 ping、host 與查名字的程式，配一個假的 kernel（tests/user/test_user.c）：
#  網卡忙、回應太慢這些情況在 QEMU 裡等不到。用主機自己的 cc，不是 cross-compiler
HOSTCC ?= cc
HOST_USER = $(HOSTCC) -std=gnu99 -O1 -Wall -Wextra -ffreestanding -DHOST_TEST -Ikernel -c
user-test:
	@mkdir -p build/host
	$(HOST_USER) -Dmain=ping_main -o build/host/ping.o user/ping.c
	$(HOST_USER) -Dmain=host_main -o build/host/host.o user/host.c
	$(HOST_USER) -Dmain=get_main -o build/host/get.o user/get.c
	$(HOST_USER) -o build/host/dns.o user/dns.c
	$(HOSTCC) -std=gnu99 -O1 -Wall -Wextra -Ikernel -o build/host/test_user tests/user/test_user.c build/host/ping.o build/host/host.o build/host/get.o build/host/dns.o
	timeout 60 build/host/test_user

# Step 57：在主機上用隨機的按鍵測編輯器，和 Python 寫的另一份比（scripts/edit-test.py）
edit-test:
	@mkdir -p build/host
	$(HOST_USER) -g -fsanitize=address,undefined -fno-sanitize-recover -Dmain=edit_main -Dmalloc=test_malloc -o build/host/edit.o user/edit.c
	$(HOSTCC) -std=gnu99 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover -Ikernel -o build/host/edit_host tests/user/edit_host.c build/host/edit.o
	$(HOSTCC) -std=gnu99 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover -Ikernel -o build/host/vga_host tests/user/vga_host.c
	ASAN_OPTIONS=detect_leaks=0 python3 scripts/edit-test.py build/host/edit_host build/host/vga_host

# Step 58：在主機上測編譯器：範例、寫錯的程式、亂數產生的程式（scripts/cc-test.py）
cc-test:
	@mkdir -p build/host
	$(HOST_USER) -g -fsanitize=address,undefined -fno-sanitize-recover -Dmain=cc_main -o build/host/cc.o user/cc.c
	$(HOSTCC) -std=gnu99 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover -Ikernel -o build/host/cc_host tests/user/cc_host.c build/host/cc.o
	python3 scripts/cc-test.py build/host/cc_host

# Step 58：myVibeOS 裡的測試要用的。tests/cc 的每個程式用 Step 0 的 gcc 也編一份，和 CC 編的比；CCTEST.ELF 一個一個跑。
#  Step 59：硬碟上的範例 fs/SRC 也是，前面接上 user/lib.c（要人打字的 GUESS.C 不用）。
#  不放進 os.img，scripts/cc-disk.py 另外做一份硬碟。gcc 不喜歡把字串當成 int 傳，所以關掉那個警告
CC_TESTS = $(patsubst tests/cc/%.c,build/cc/%.elf,$(filter-out tests/cc/cctest.c,$(wildcard tests/cc/*.c))) \
           $(patsubst fs/SRC/%.C,build/cc/%.elf,$(filter-out %/GUESS.C,$(wildcard fs/SRC/*.C)))
build/cc/%.c: tests/cc/lib.inc tests/cc/%.c
	@mkdir -p build/cc
	cat $^ > $@
build/cc/%.c: user/lib.c fs/SRC/%.C
	@mkdir -p build/cc
	cat $^ > $@
build/cc/%.o: build/cc/%.c
	$(CC) $(UCFLAGS) -Wno-int-conversion -c -o $@ $<
build/cc/syscall.o: tests/cc/syscall.S
	@mkdir -p build/cc
	$(AS) -o $@ $<
build/cc/%.elf: build/crt0.o build/cc/%.o build/cc/syscall.o user/elf.ld
	$(LD) $(LDFLAGS) -n -T user/elf.ld -o $@ $(filter %.o,$^)
build/cctest.elf: build/crt0.o build/user_cctest.o
	$(LD) $(LDFLAGS) -n -T user/elf.ld -o $@ $(filter %.o,$^)
build/user_cctest.o: tests/cc/cctest.c user/ulib.h kernel/syscall_nr.h
	$(CC) $(UCFLAGS) -Iuser -c -o $@ $<
build/cc.img: $(OS_IMG) $(CC_TESTS) build/cctest.elf scripts/cc-disk.py scripts/cc_gen.py
	python3 scripts/cc-disk.py $@
.PRECIOUS: build/cc/%.c build/cc/%.o

# Step 44：在主機上跑 kernel/tcp.c，對手與時鐘都是假的（tests/net/test_tcp.c）：QEMU 太守規矩，很多路走不到
tcp-test:
	@mkdir -p build/host
	$(HOSTCC) -std=gnu99 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover -Ikernel -include tests/net/fake.h -o build/host/test_tcp tests/net/test_tcp.c
	timeout 60 build/host/test_tcp   # 有期限：測的東西壞了可能會停不下來

clean:
	rm -rf build
