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
#include "syscall_nr.h"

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

#define USER_STACK_TOP  0x40400000u /* 使用者堆疊頁的頂；Step 24 起 argv 放在這下面，進入時的 esp 在 argv 之下 */
#define USER_STACK_PAGE 0x403FF000u /* 使用者堆疊那一頁 */
#define USER_HEAP_LIMIT 0x403FE000u /* 段與 heap 都不能超過這裡（Step 24）：堆疊前空一頁不映射，堆疊用超過一頁就 #PF */

/* 要交給新程式的參數（Step 24）。字串一個接一個放在 text 裡，off[i] 是第 i 個從哪裡開始。
 * 放在 kernel 的 heap：呼叫者的 argv 在「它的」位址空間，換到新程式的 CR3 之後就讀不到了，
 * kernel 的 heap 則是每一份 page directory 都看得到。 */
struct exec_args {
    uint32_t argc;
    uint32_t len;                   /* text 用了幾 bytes（含每一個結尾的 0）*/
    uint32_t off[ARG_COUNT_MAX];
    char text[ARG_BYTES_MAX];
};

/* 載入的結果：開始執行與之後長 heap 要知道的事 */
struct elf_image {
    uint32_t entry;                 /* 進入點 */
    uint32_t segments;              /* 載了幾個 PT_LOAD 段 */
    uint32_t esp;                   /* 進入時的 esp：[esp] = argc，往上是 argv[]、0、字串（Step 24）*/
    uint32_t brk;                   /* 最後一段結尾之後的第一個頁邊界：heap 的起點（Step 24）*/
};

/* 讀檔案 f、驗證、把每個 PT_LOAD 段放進 pd 這個位址空間（配頁、映射、複製、清 .bss），也替它配好堆疊頁。
 * args 排進堆疊頁的頂端（Step 24）。成功回 0、填好 *img；失敗印出原因、回 ELF_BAD 或 ELF_NO_MEMORY。
 * 失敗時已經映射的頁留在 pd 裡，呼叫的人用 pd_destroy 一起收回。 */
#define ELF_BAD        (-1)         /* 不是能執行的 ELF（任何一個欄位不合格）*/
#define ELF_NO_MEMORY  (-2)         /* 頁框不夠 */
int elf_load(const struct fat_file *f, uint32_t pd, const struct exec_args *args, struct elf_image *img);

#endif /* ELF_H */
