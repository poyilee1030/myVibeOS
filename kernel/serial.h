/* =============================================================================
 * serial.h — 序列埠 (COM1) 輸出的公開介面
 * =============================================================================
 *  進 protected mode 後，VGA 寫的是記憶體 0xB8000，在 QEMU 的 -nographic 下看不到。
 *  把 kernel 的輸出同時送一份到序列埠，-nographic / headless / CI 就能直接在
 *  terminal 看到、或用程式擷取來驗證。
 * ========================================================================== */
#ifndef SERIAL_H
#define SERIAL_H

void serial_init(void);          /* 初始化 COM1（8N1、38400 bps）*/
void serial_putchar(char c);     /* 送一個字元到序列埠（'\n' 會自動補成 "\r\n"）*/

#endif /* SERIAL_H */
