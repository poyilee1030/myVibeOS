/* console.h — 主控台的讀與寫（Step 27）。ubuf 是使用者的位址；回傳 bytes 數或 -errno */
#ifndef CONSOLE_H
#define CONSOLE_H

#include "types.h"

int console_read(uint32_t ubuf, uint32_t len);    /* 沒有按鍵就睡；到 Enter 為止，不等湊滿 len */
int console_write(uint32_t ubuf, uint32_t len);

#endif /* CONSOLE_H */
