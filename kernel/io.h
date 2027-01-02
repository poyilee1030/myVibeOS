/* =============================================================================
 * io.h — 存取 I/O 埠的基本工具（inb / outb）
 * =============================================================================
 *  x86 的周邊（VGA 游標、PIC、PIT、鍵盤…）很多是透過「I/O 埠」溝通，
 *  而 C 沒有 I/O 指令，必須用 inline 組語包成函式。整個 kernel 共用這一份。
 * ========================================================================== */
#ifndef IO_H
#define IO_H

#include "types.h"

/* outb：把一個 byte 寫到指定 I/O 埠。
 *   "a"(val)   → 放進 AL（out 規定來源是 AL）
 *   "Nd"(port) → 放進 DX，或當成 0~255 的立即數 */
static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

/* inb：從指定 I/O 埠讀回一個 byte。
 *   "=a"(ret)  → 結果從 AL 取出
 *   "Nd"(port) → DX 或立即數 */
static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

/* Step 29：PCI 的設定空間一次讀寫 32 位元 */
static inline void outl(uint16_t port, uint32_t val) {
    __asm__ volatile ("outl %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint32_t inl(uint16_t port) {
    uint32_t ret;
    __asm__ volatile ("inl %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

/* Step 22：ATA 的資料暫存器是 16 位元。insw / outsw 用 rep 一次搬 n 個 word */
static inline void insw(uint16_t port, void *buf, uint32_t n) {
    __asm__ volatile ("rep insw" : "+D"(buf), "+c"(n) : "d"(port) : "memory");
}

static inline void outsw(uint16_t port, const void *buf, uint32_t n) {
    __asm__ volatile ("rep outsw" : "+S"(buf), "+c"(n) : "d"(port) : "memory");
}

/* irq_save / irq_restore（Step 13）：記下 EFLAGS（含 IF）、關中斷；之後原樣還原。
 *  單一 CPU 上的「鎖」：被 IRQ 與一般程式碼共用的資料（排程的環、heap、鍵盤的斷點）在這兩個之間改。
 *  呼叫前本來就關著中斷的（例如在 IRQ handler 裡），還原之後也還是關著——所以可以巢狀使用。 */
static inline uint32_t irq_save(void) {
    uint32_t flags;
    __asm__ volatile ("pushf; pop %0; cli" : "=r"(flags) :: "memory");
    return flags;
}

static inline void irq_restore(uint32_t flags) {
    __asm__ volatile ("push %0; popf" :: "r"(flags) : "memory", "cc");
}

static inline void outw(uint16_t port, uint16_t v) {
    __asm__ volatile ("outw %0, %1" : : "a"(v), "Nd"(port));
}

static inline uint16_t inw(uint16_t port) {
    uint16_t v;
    __asm__ volatile ("inw %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

#endif /* IO_H */
