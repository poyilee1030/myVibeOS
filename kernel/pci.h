/* =============================================================================
 * pci.h — PCI 設定空間：這台機器上插了什麼（Step 29）
 * =============================================================================
 *  每個 PCI 裝置有 256 bytes 的「設定空間」，用（匯流排、裝置、功能）三個號碼找到它。
 *  裡面寫著它是誰（vendor、device）、是哪一類、暫存器放在哪個位址（BAR）、用哪一條中斷線。
 *  驅動不寫死這些數字：開機時 BIOS 配好、寫在設定空間裡，驅動來這裡讀。
 * ========================================================================== */
#ifndef PCI_H
#define PCI_H

#include "types.h"

/* 設定空間裡的位置（都是 4 的倍數：一次讀寫 32 位元）*/
#define PCI_ID        0x00    /* 低 16 位元 vendor、高 16 位元 device */
#define PCI_COMMAND   0x04    /* 低 16 位元 命令、高 16 位元 狀態 */
#define PCI_CLASS     0x08    /* 最高 8 位元 類別、再下來 8 位元 子類別 */
#define PCI_HEADER    0x0C    /* 第 16–23 位元 標頭類型 */
#define PCI_BAR0      0x10
#define PCI_INTERRUPT 0x3C    /* 低 8 位元 中斷線、第 8–15 位元 中斷腳（0 = 不用中斷）*/

/* 命令暫存器的位元 */
#define PCI_CMD_MEMORY  0x2   /* 回應記憶體位址（BAR 才有作用）*/
#define PCI_CMD_MASTER  0x4   /* bus master：准它自己讀寫記憶體（DMA）*/

struct pci_dev {
    uint8_t  dev, func;       /* 都在匯流排 0 */
    uint8_t  class, subclass;
    uint8_t  irq;             /* 中斷線；0xFF = 不用中斷 */
    uint16_t vendor, device;
};

void pci_init(void);                                             /* 掃描匯流排 0，每個裝置印一行 */
const struct pci_dev *pci_find(uint16_t vendor, uint16_t device);   /* 沒有回 0 */
uint32_t pci_read(uint32_t dev, uint32_t func, uint32_t off);    /* 那裡沒有裝置：0xFFFFFFFF */
void pci_write(uint32_t dev, uint32_t func, uint32_t off, uint32_t value);
uint32_t pci_bar_size(const struct pci_dev *d, uint32_t off);    /* 記憶體 BAR 佔幾個 byte；不是記憶體 BAR 或沒有用到回 0 */

#endif /* PCI_H */
