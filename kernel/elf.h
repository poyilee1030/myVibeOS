/* =============================================================================
 * elf.h — 載入 32-bit ELF 執行檔（Step 17）
 * =============================================================================
 *  只看執行時需要的部分：ELF 標頭（52 bytes）與 program header（每個 32 bytes），
 *  而且只處理 PT_LOAD 段。section header（.symtab 之類）是給連結器與除錯器看的，loader 不管。
 * ========================================================================== */
#ifndef ELF_H
#define ELF_H

#include "types.h"
#include "fat.h"

struct elf_header {                 /* Elf32_Ehdr */
    uint8_t  ident[16];             /* 7f 'E' 'L' 'F'、class（1 = 32 位元）、data（1 = 小端序）、version… */
    uint16_t type;                  /* 2 = 執行檔 */
    uint16_t machine;               /* 3 = i386 */
    uint32_t version;
    uint32_t entry;                 /* 第一條指令的虛擬位址 */
    uint32_t phoff;                 /* program header 表在檔案裡的位移 */
    uint32_t shoff;
    uint32_t flags;
    uint16_t ehsize;
    uint16_t phentsize;             /* 每個 program header 幾 bytes（32）*/
    uint16_t phnum;                 /* 幾個 */
    uint16_t shentsize, shnum, shstrndx;
} __attribute__((packed));

struct elf_phdr {                   /* Elf32_Phdr */
    uint32_t type;                  /* 1 = PT_LOAD：要放進記憶體 */
    uint32_t offset;                /* 這一段在檔案裡從哪裡開始 */
    uint32_t vaddr;                 /* 要放在哪個虛擬位址 */
    uint32_t paddr;
    uint32_t filesz;                /* 檔案裡有幾 bytes */
    uint32_t memsz;                 /* 記憶體裡佔幾 bytes；比 filesz 多的部分（.bss）清成 0 */
    uint32_t flags;                 /* PF_X 1、PF_W 2、PF_R 4 */
    uint32_t align;
} __attribute__((packed));

#define PT_LOAD  1
#define PF_W     2

#define USER_STACK_TOP 0x40400000u /* 使用者堆疊頁（0x403FF000）的頂：enter_user 的 esp */

/* 讀檔案 f、驗證、把每個 PT_LOAD 段放進 pd 這個位址空間（配頁、映射、複製、清 .bss），也替它配好堆疊頁。
 * 成功回 0，*entry = 進入點、*segments = 載了幾段；失敗印出原因、回 ELF_BAD 或 ELF_NO_MEMORY。
 * 失敗時已經映射的頁留在 pd 裡，呼叫的人用 pd_destroy 一起收回。 */
#define ELF_BAD        (-1)         /* 不是能執行的 ELF（任何一個欄位不合格）*/
#define ELF_NO_MEMORY  (-2)         /* 頁框不夠 */
int elf_load(const struct fat_file *f, uint32_t pd, uint32_t *entry, uint32_t *segments);

#endif /* ELF_H */
