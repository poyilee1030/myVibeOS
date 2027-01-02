/* =============================================================================
 * types.h — 共用的基本型別
 * =============================================================================
 *  freestanding 環境其實有提供 <stdint.h>，但我們自己定義一份，理由有二：
 *    1. 名稱與用途一目了然，初學時不必去翻標準標頭。
 *    2. 確保整個 kernel 用同一組型別、寬度明確（這裡是 32-bit 目標）。
 * ========================================================================== */
#ifndef TYPES_H
#define TYPES_H

typedef unsigned char       uint8_t;    /* 8-bit  無號 */
typedef unsigned short      uint16_t;   /* 16-bit 無號 */
typedef unsigned int        uint32_t;   /* 32-bit 無號（i686 上 int = 32-bit）*/
typedef unsigned long long  uint64_t;   /* 64-bit 無號 */
typedef signed short       int16_t;
typedef int                 int32_t;    /* 32-bit 有號（Step 15：system call 的回傳值，負數 = 錯誤）*/

typedef unsigned int        size_t;     /* 尺寸/索引（32-bit）*/

#endif /* TYPES_H */
