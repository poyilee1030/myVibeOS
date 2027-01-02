/* =============================================================================
 * keymap.h — 按鍵碼（scancode set 1）對到哪個字：美式鍵盤（Step 9；Step 54 起 user/keys.c 也用）
 * ========================================================================== */
#ifndef KEYMAP_H
#define KEYMAP_H

/* -----------------------------------------------------------------------------
 * scancode → ASCII 對照表（美式鍵盤）。一列 16 格，列首註解是那一列第一格的 scancode，
 * 所以 scancode 0x1E 在「0x10 那一列」的第 0xE 格 = 'a'。0 = 這個鍵不產生字元
 * （修飾鍵、F1–F10…）。陣列開 128 格：任何 make code（0x00–0x7F）都不會讀出界。
 * --------------------------------------------------------------------------- */
static const char keymap[128] = {
/* 0x00 */  0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b', '\t',
/* 0x10 */ 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n', 0, 'a', 's',
/* 0x20 */ 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', 0, '\\', 'z', 'x', 'c', 'v',
/* 0x30 */ 'b', 'n', 'm', ',', '.', '/', 0, '*', 0, ' ', 0,
};
/*   0x1D = 左 Ctrl、0x2A = 左 Shift、0x36 = 右 Shift、0x38 = 左 Alt、0x3A = Caps Lock：表裡都是 0 */

/* 按著 Shift 時的對照表：同一個位置換成鍵帽上面那個符號 */
static const char keymap_shift[128] = {
/* 0x00 */  0,  27, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b', '\t',
/* 0x10 */ 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n', 0, 'A', 'S',
/* 0x20 */ 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~', 0, '|', 'Z', 'X', 'C', 'V',
/* 0x30 */ 'B', 'N', 'M', '<', '>', '?', 0, '*', 0, ' ', 0,
};

/* key_text：按下一個鍵，打出來的是哪幾個 byte（Step 57）。回傳幾個；0 = 打不出東西。主控台與桌面上的終端機都用它，兩邊才會一樣。
 *  code：scancode；前面有 0xE0 的加 0x80。方向鍵之類沒有字，照終端機的老規矩送「ESC [」開頭的一串。
 *  按著 Ctrl 的字母是 1 到 26（字母的低 5 個位元）*/
#define KEY_TEXT_MAX 4
static inline int key_text(int code, int shift, int caps, int ctrl, char out[KEY_TEXT_MAX]) {
    static const struct { unsigned char code; char text[KEY_TEXT_MAX + 1]; } special[] = {
        { 0xC8, "\033[A" }, { 0xD0, "\033[B" }, { 0xCD, "\033[C" }, { 0xCB, "\033[D" },      /* 上、下、右、左 */
        { 0xC7, "\033[H" }, { 0xCF, "\033[F" }, { 0xD3, "\033[3~" },                          /* Home、End、Delete */
        { 0xC9, "\033[5~" }, { 0xD1, "\033[6~" },                                             /* PgUp、PgDn */
        { 0x9C, "\n" }, { 0xB5, "/" },                                                        /* 數字鍵盤的 Enter 與 / */
    };
    if (code & 0x80) {
        for (unsigned i = 0; i < sizeof special / sizeof special[0]; i++) {
            int n = 0;
            if (special[i].code != code) continue;
            while (special[i].text[n]) out[n] = special[i].text[n], n++;
            return n;
        }
        return 0;
    }
    int letter = keymap[code] >= 'a' && keymap[code] <= 'z';
    /* 字母：Shift 和 Caps Lock 各翻一次大小寫，兩個都開就抵銷。數字與符號：只看 Shift */
    char c = (letter ? !shift != !caps : shift) ? keymap_shift[code] : keymap[code];
    out[0] = letter && ctrl ? (char)(c & 31) : c;
    return c != 0;
}

#endif /* KEYMAP_H */
