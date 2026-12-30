/* =============================================================================
 * e1000.h — Intel 82540EM 網卡（Step 30）
 * =============================================================================
 *  收和送都是整個 Ethernet 封包（從目的地 MAC 開始，不含最後 4 bytes 的 CRC：那是網卡自己加、自己檢查的）。
 *  驅動不看內容，只負責把 bytes 搬上線、搬下線。
 * ========================================================================== */
#ifndef E1000_H
#define E1000_H

#include "types.h"
#include "wait.h"

#define E1000_VENDOR   0x8086
#define E1000_DEVICE   0x100E
#define E1000_BUF_SIZE 2048u           /* 每一格緩衝區；一個 Ethernet 封包最多 1514 bytes */
#define ETH_MAX        1514u

struct e1000_stats {
    uint32_t sent, received;
    uint32_t tx_busy;                  /* 7 個都還沒送完（8 格要留一格），丟掉的 */
    uint32_t rx_bad;                   /* 網卡說有錯、或一格裝不下的 */
    uint32_t rx_missed;                /* 給網卡的 31 格都滿了（32 格要留一格），它自己丟掉的 */
    uint32_t irqs;
};

int e1000_init(void);                  /* 0 = 可以用了；-1 = 沒有這張卡，或不能用（中斷線、位址、重置、記憶體，原因會印出來）*/
int e1000_present(void);
const uint8_t *e1000_mac(void);        /* 6 bytes */
int e1000_send(const void *frame, uint32_t len);   /* 抄進緩衝區就返回；0，或 -1 = 太長、環滿了、沒有網卡 */

/* 收：睡在 e1000_rxq 上，被叫醒（或 e1000_rx_ready 是 1）之後呼叫 e1000_poll。
 *  它把環裡現有的封包一個一個交給 fn；fn 返回之後那一格就還給網卡，要留的內容自己抄走。回傳處理了幾個。
 *  同一時間只能有一個 task 呼叫。 */
extern struct wait_queue e1000_rxq;
int      e1000_rx_ready(void);
uint32_t e1000_poll(void (*fn)(const uint8_t *frame, uint32_t len));

void e1000_get_stats(struct e1000_stats *out);

#endif /* E1000_H */
