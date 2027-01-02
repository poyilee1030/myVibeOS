/* =============================================================================
 * keyboard.c — PS/2 鍵盤驅動（Step 8）
 * =============================================================================
 *
 * 【硬體長相】鍵盤不是直接接 CPU，而是接 8042「PS/2 控制器」，CPU 透過兩個 port 跟它說話：
 *      port 0x60  資料：讀出鍵盤送來的 byte（scancode）
 *      port 0x64  狀態（讀）：bit 0 = 輸出緩衝區有資料（0x60 讀得到東西）
 *                             bit 5 = 這個 byte 來自第二個 PS/2 埠（滑鼠），不是鍵盤
 *  鍵盤每送一個 byte，控制器就把它放進 0x60 並拉 IRQ1；CPU 讀走之後才收得到下一個。
 *
 * 【scancode set 1】按下一個鍵送 make code，放開送 break code = make | 0x80：
 *      按 A：0x1E　　放 A：0x9E（0x1E | 0x80）
 *  scancode 是「鍵在鍵盤上的位置」，不是字元：A 鍵永遠是 0x1E，大寫小寫由
 *  驅動自己看 Shift / Caps Lock 決定。少數鍵（方向鍵、右 Ctrl…）前面多一個 0xE0。
 *  （鍵盤本身預設送 set 2，控制器開機時預設把它翻成 set 1 再交給 CPU；我們讀到的是 set 1。）
 *
 * 【兩半分工】
 *  - IRQ1 handler（中斷裡）：只讀 port 0x60、放進環狀緩衝區。中斷期間其他中斷都被擋住，
 *    越短越好；查表、追蹤修飾鍵、印字都不在這裡做。
 *  - keyboard_getchar()（主迴圈裡）：從緩衝區取 scancode、更新 Shift/Caps 狀態、查表成 ASCII。
 *  修飾鍵的狀態只有主迴圈這一半在讀寫，所以不必和中斷共用、不必 volatile。
 * ========================================================================== */

#include "keyboard.h"
#include "irq.h"
#include "io.h"
#include "wait.h"
#include "signal.h"
#include "syscall_nr.h"
#include "input.h"
#include "mouse.h"
#include "screen.h"

#define KBD_DATA        0x60   /* 資料 port：讀 scancode */
#define KBD_STATUS      0x64   /* 狀態 port（讀）*/
#define KBD_ST_OUTFULL  0x01   /* bit 0：0x60 有一個 byte 等著被讀 */
#define KBD_ST_AUX      0x20   /* bit 5：那個 byte 來自滑鼠埠 */

#define SC_BREAK        0x80   /* break code 的記號：bit 7 = 1 表示「放開」*/
#define SC_EXTENDED     0xE0   /* 延伸鍵的前綴（方向鍵、右 Ctrl、右 Alt…）*/
#define SC_PAUSE        0xE1   /* Pause 鍵專用的前綴（按一下送 e1 1d 45 e1 9d c5，沒有放開碼）*/
#define SC_LSHIFT       0x2A
#define SC_RSHIFT       0x36
#define SC_CAPSLOCK     0x3A
#define SC_CTRL         0x1D   /* 左 Ctrl；右 Ctrl 是 0xE0 0x1D */
#define SC_C            0x2E
#define SC_ALT          0x38   /* 左 Alt；右 Alt 是 0xE0 0x38 */
#define SC_BACKSPACE    0x0E

#define KBD_TRACE_MAX   16     /* 記下開機以來最早的幾個 scancode（驗收與教學用）*/

/* -----------------------------------------------------------------------------
 * 環狀緩衝區：IRQ1 寫、主迴圈讀（單一生產者、單一消費者）
 *   head 只有 IRQ1 會改，tail 是主迴圈在改（唯一的例外：Ctrl+C 在 IRQ1 裡把緩衝區清空，Step 28；
 *   主迴圈取字元時中斷是關著的，不會撞在一起）；兩個都是一直往上加的計數器，
 *   head - tail = 緩衝區裡的個數（無號數相減，溢位繞回也對），
 *   陣列位置用 & (KBD_BUF_SIZE - 1) 取，KBD_BUF_SIZE 必須是 2 的次方。
 *   兩邊都要 volatile：對方隨時會改它（Step 7 ticks 的同一個理由）。
 * --------------------------------------------------------------------------- */
static volatile uint8_t  buf[KBD_BUF_SIZE];
static struct wait_queue readers;  /* 等按鍵的 task（Step 25）*/
static volatile uint32_t head;      /* 下一個要寫的位置（IRQ1 寫）*/
static volatile uint32_t tail;      /* 下一個要讀的位置（主迴圈寫）*/
static volatile uint32_t dropped;   /* 緩衝區滿時丟掉的個數（IRQ1 寫）*/
static volatile uint32_t gap_at;    /* 最近一次丟 byte 時的 head：資料流在這個位置斷過（IRQ1 寫）*/
static volatile int      gap_seen;  /* 1 = 有一個斷點還沒被主迴圈走到（IRQ1 設、主迴圈清）*/

/* 主迴圈這一半的狀態（只有 keyboard_getchar 讀寫）*/
static int lshift, rshift;          /* 左右 Shift 各自記：按著右 Shift 放開左 Shift 仍是大寫 */
static int capslock;                /* Caps Lock 是切換鍵：每「按下」一次翻轉一次 */
static int capslock_down;           /* Caps Lock 現在是否按著：長按時鍵盤會一直重送 make（typematic）*/
static int extended;                /* 上一個 byte 是 0xE0，這一個是延伸鍵 */
static struct kbd_stats stats;
static uint8_t  trace[KBD_TRACE_MAX];

/* -----------------------------------------------------------------------------
 * scancode → ASCII 對照表（美式鍵盤）。一列 16 格，列首註解是那一列第一格的 scancode，
 * 所以 scancode 0x1E 在「0x10 那一列」的第 0xE 格 = 'a'。0 = 這個鍵不產生字元
 * （修飾鍵、F1–F10、方向鍵…）。陣列開 128 格：任何 make code（0x00–0x7F）都不會讀出界。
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

/* combo（Step 28；Step 53 多了 Alt）：這個 scancode 按下之後，是不是湊成一個 kernel 要認得的組合。只給中斷用，自己記 Ctrl、Alt 與 0xE0。
 *  不能等到 keyboard_getchar 才認：要用 Ctrl+C 停掉的程式，正好就是不讀鍵盤的那一種。
 *  文字與圖形模式都要呼叫：兩種模式之間按著的鍵才記得對。 */
enum { CTRL_C = 1, CTRL_ALT_BACKSPACE };
static int combo(uint8_t sc) {
    static int ctrl, alt, after_e0;     /* bit 0 = 左邊的按著、bit 1 = 右邊的 */
    int right = after_e0, bit = right ? 2 : 1;
    after_e0 = sc == SC_EXTENDED;
    int *held = (sc & ~SC_BREAK) == SC_CTRL ? &ctrl : (sc & ~SC_BREAK) == SC_ALT ? &alt : 0;
    if (held) *held = sc & SC_BREAK ? *held & ~bit : *held | bit;
    if (right) return 0;
    return ctrl && sc == SC_C ? CTRL_C : ctrl && alt && sc == SC_BACKSPACE ? CTRL_ALT_BACKSPACE : 0;
}

static int graphic;

void keyboard_set_graphic(int on) {
    graphic = on;
    input_clear();
    gap_at = head;                      /* 在一種模式按下 Shift、在另一種放開：主控台沒有看到放開，就和丟過 byte 一樣處理 */
    gap_seen = 1;
}

int keyboard_graphic(void) { return graphic; }

/* 圖形模式：一個鍵一件事。0xE0 開頭的鍵（方向鍵、右 Ctrl…）號碼加 0x80，不和別的鍵混在一起 */
static void to_event(uint8_t sc) {
    static int after_e0, skip;
    if (sc == SC_PAUSE) {               /* Pause 送 6 個 byte、沒有放開：整個略過 */
        skip = 5;
    } else if (skip) {
        skip--;
    } else if (sc == SC_EXTENDED) {
        after_e0 = 1;
    } else {
        uint32_t code = (uint32_t)(sc & ~SC_BREAK) | (after_e0 ? 0x80 : 0);
        after_e0 = 0;
        input_key(code, !(sc & SC_BREAK));
    }
}

/* -----------------------------------------------------------------------------
 * keyboard_irq：IRQ1 與 IRQ12 的 handler（中斷裡，IF = 0）。只搬資料，不翻譯。
 *   兩條線的 byte 從同一個 port 出來，先到的先出來：IRQ1 進來時，排在前面的可能是滑鼠的。所以不管是哪一條線，
 *   都看狀態的 bit 5 分給對的人（Step 53 之前是讀掉、丟掉）。
 *   EOI 由 irq.c 的 irq_handler 在這個函式回來之後統一送。
 * --------------------------------------------------------------------------- */
void keyboard_irq(struct regs *r) {
    (void)r;
    for (int i = 0; i < 16; i++) {
        uint8_t status = inb(KBD_STATUS);
        if (!(status & KBD_ST_OUTFULL)) {
            return;                     /* 沒有資料可讀：不要讀 0x60（會讀到舊值）*/
        }
        uint8_t b = inb(KBD_DATA);      /* 一定要讀走：不讀的話控制器不會再送下一個 byte */
        if (status & KBD_ST_AUX) mouse_byte(b);
        else                     keyboard_byte(b);
    }
}

void keyboard_byte(uint8_t sc) {
    int what = combo(sc);
    if (graphic) {
        if (what == CTRL_ALT_BACKSPACE) screen_kill();   /* 程式不讀事件、不結束，鍵盤又不歸 shell 管的時候，唯一的路（Step 53）*/
        else                            to_event(sc);
        return;
    }
    if (what == CTRL_C) {                /* 在「滿了就丟」之前：卡住的程式不讀鍵盤，緩衝區可能早就滿了 */
        tail     = head;                /* 之前打的字都不要了：程式卡住時亂打的，不該變成 shell 的下一行指令 */
        gap_at   = head;                /* 丟掉的可能有 Shift 的放開碼：和緩衝區滿了一樣處理 */
        gap_seen = 1;
        signal_foreground(SIGINT);
        return;                         /* 這個 C 不是字元，不進緩衝區 */
    }
    if (head - tail >= KBD_BUF_SIZE) {
        dropped++;                      /* 滿了：丟掉新的，不覆蓋還沒讀的舊資料 */
        gap_at   = head;                /* 記下斷在哪：主迴圈讀到這個位置時，丟掉的 byte 本來在這裡 */
        gap_seen = 1;
        return;
    }
    buf[head & (KBD_BUF_SIZE - 1)] = sc;
    head++;                             /* 先寫資料、再移 head：主迴圈看到 head 前進時資料已經在了 */
    wake_all(&readers);                 /* Step 25：叫醒在等按鍵的人 */
}

int keyboard_wait(void) {
    return sleep_on_intr(&readers);
}

void keyboard_init(void) {
    /* BIOS 開機時可能留了幾個 byte 在控制器裡（例如開機前按的鍵）。先讀乾淨，
     * 否則 0x60 一直是滿的，控制器不會為新按鍵拉 IRQ1。最多讀 32 次，避免壞掉的控制器卡死開機。 */
    for (int i = 0; i < 32 && (inb(KBD_STATUS) & KBD_ST_OUTFULL); i++) {
        (void)inb(KBD_DATA);
    }
    irq_set_handler(1, keyboard_irq);  /* 掛上 IRQ1 並打開遮罩（irq.c：先填表再開線）*/
}

/* resync_if_gap：主迴圈讀到斷點時，把「靠前後 byte 才知道的狀態」全部歸零。
 *  丟掉的可能是 Shift 的放開碼（不歸零的話之後一直是大寫）、或 0xE0 後面那個 byte
 *  （extended 會吃掉下一個鍵）。丟了什麼已經不知道，最安全的是當成所有修飾鍵都放開了：
 *  真的還按著的話，鍵盤長按會重送 make，狀態馬上又對了。Caps Lock 的開關狀態不動（它不是「按著」）。
 *  gap_at 與 gap_seen 是 IRQ1 寫的兩個變數，讀的時候關中斷，免得讀到一半被改。 */
static void resync_if_gap(void) {
    uint32_t flags = irq_save();
    if (gap_seen && tail == gap_at) {
        gap_seen = 0;
        lshift = rshift = 0;
        capslock_down = 0;
        extended = 0;
        stats.resyncs++;
    }
    irq_restore(flags);
}

/* translate：一個 scancode → 一個字元（-1 = 這個 scancode 不產生字元）。主迴圈這一半。 */
static int translate(uint8_t sc) {
    if (sc == SC_EXTENDED) {            /* 前綴：下一個 byte 才是鍵 */
        extended = 1;
        return -1;
    }
    if (extended) {                     /* 延伸鍵（方向鍵、右 Ctrl…）：這一步先略過 */
        extended = 0;
        return -1;
    }

    int     released = sc & SC_BREAK;   /* bit 7 = 1：放開 */
    uint8_t code     = sc & ~SC_BREAK;  /* 去掉 bit 7，得到這個鍵的 make code */

    if (code == SC_LSHIFT) { lshift = !released; return -1; }
    if (code == SC_RSHIFT) { rshift = !released; return -1; }
    if (code == SC_CAPSLOCK) {
        if (!released && !capslock_down) {
            capslock = !capslock;       /* 只在「從放開變成按下」時翻轉：放開不算，長按的重複 make 也不算 */
        }
        capslock_down = !released;
        return -1;
    }
    if (released) {
        return -1;                      /* 其他鍵的 break code：不產生字元（否則每個字會出現兩次）*/
    }

    int  shift = lshift || rshift;
    char c     = keymap[code];
    if (c >= 'a' && c <= 'z') {
        /* 字母：Shift 和 Caps Lock 各翻一次大小寫，兩個都開就抵銷（Caps 開著按 Shift 打出小寫）*/
        if (shift != capslock) {
            c = keymap_shift[code];
        }
    } else if (shift) {
        c = keymap_shift[code];         /* 數字與符號：只看 Shift，Caps Lock 不影響 */
    }
    return c ? c : -1;
}

/* Step 20：可能有兩個 task 同時要字元（例如 shell 與某個也在 read(0) 的使用者程式），
 * 被 IRQ0 換走的時機可能就在「讀了 buf[tail]、還沒 tail++」之間：同一個 scancode 被交出兩次、
 * Shift 的狀態被改到一半。所以整段關中斷：同一時間只有一個 task 在這裡面。 */
static int getchar_locked(void);

int keyboard_getchar(void) {
    uint32_t flags = irq_save();
    int c = getchar_locked();
    irq_restore(flags);
    return c;
}

static int getchar_locked(void) {
    /* 一直取到「拿到一個字元」或「緩衝區空了」為止：Shift 的 make/break 這類不產生字元的
     * scancode 在這裡就消化掉，呼叫的人只會看到字元。 */
    while (tail != head) {
        resync_if_gap();                /* 走到丟過 byte 的位置：修飾鍵狀態歸零 */
        uint8_t sc = buf[tail & (KBD_BUF_SIZE - 1)];
        tail++;                         /* 先讀資料、再移 tail：移了之後那一格才可能被 IRQ1 覆寫 */

        if (stats.scancodes < KBD_TRACE_MAX) {
            trace[stats.scancodes] = sc;
        }
        stats.scancodes++;
        if (sc != SC_EXTENDED && sc != SC_PAUSE) {  /* 兩個前綴的 bit 7 也是 1，但不是 break */
            if (sc & SC_BREAK) stats.breaks++; else stats.makes++;
        }

        int c = translate(sc);
        if (c >= 0) {
            return c;
        }
    }
    return -1;
}

void keyboard_stats(struct kbd_stats *out) {
    *out = stats;
    out->dropped = dropped;
}

uint32_t keyboard_trace(uint8_t *out, uint32_t max) {
    uint32_t n = stats.scancodes < KBD_TRACE_MAX ? stats.scancodes : KBD_TRACE_MAX;
    if (n > max) n = max;
    for (uint32_t i = 0; i < n; i++) {
        out[i] = trace[i];
    }
    return n;
}
