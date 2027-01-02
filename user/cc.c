/* =============================================================================
 * cc.c — CC.ELF：很小的 C 編譯器（Step 58）
 * =============================================================================
 *      cc hi.c hi.elf          一個原始檔進去，一個跑得起來的 ELF 出來；沒有另外的組譯器與連結器
 *
 *  【一邊讀一邊吐】從頭讀到尾只有一次。next() 一次切下一個詞；下面照文法一層叫一層的函式看懂它，看懂一點就馬上把機器碼
 *   放進 text。中間沒有樹，也沒有組合語言。
 *
 *  【堆疊機器】每一個運算都是同一招：左邊算好在 eax，推進堆疊；右邊算好在 eax；把左邊拿回來，算，結果放 eax。
 *   很慢，可是再複雜的式子都不用想「暫存器夠不夠」。
 *
 *  【先空著】往前跳的時候還不知道要跳多遠，先留 4 個 byte，知道了再用 patch() 回來填。
 *
 *  這一步的語言：int；區域變數；+ - * / % 、比較、&& || !；if else while return；函式、參數、遞迴；字串常數（值是它的位址）。
 *  內建一個 syscall(號碼, a, b, c)。看不懂的一律說「第幾行、看到什麼」，不產生檔案。
 *
 *  呼叫的規矩（自己的，和 gcc 的 cdecl 不一樣）：參數從左到右推，所以最後一個離 ebp 最近；呼叫的人收回堆疊；結果在 eax。
 * ========================================================================== */
#include "ulib.h"

#define TEXT_AT   0x40000000              /* 程式從這裡開始；ELF 的標頭也在這一段的最前面 */
#define STRING_AT 0x40100000              /* 字串常數：另外一段，只能讀。位址先講好，吐程式的時候就不用回頭填 */
#define PART_MAX  0xFF000                 /* 每一段最多快要 1 MB：加上標頭也不能碰到下一段 */
#define DEEP_MAX  100                     /* 括號與大括號最多幾層：這個編譯器自己也是遞迴的，堆疊只有 64 KB */

static const char *file;                  /* 原始檔的名字，錯誤訊息用 */

/* ---------------------------------------------------------------- 出錯：說清楚就結束。產物還沒有建，所以不用收拾 */

/* 「hi.c:3: a'word'b」；word 可以是 0 */
static void fail(int line, const char *a, const char *word, int len, const char *b) {
    eputs(file);
    if (line) {
        eputs(":");
        eputd(line);
    }
    eputs(": ");
    eputs(a);
    if (word) {
        eputs("'");
        write(2, word, len < 40 ? len : 40);
        eputs("'");
    }
    eputs(b);
    eputs("\n");
    exit(1);
}

/* ---------------------------------------------------------------- 會長大的一塊記憶體 */

struct part {
    char *at;
    int len, room;
};
static struct part text, strings;

static void put(struct part *p, int byte) {
    if (p->len == p->room) {
        int room = p->room * 2 + 1024 < PART_MAX ? p->room * 2 + 1024 : PART_MAX;
        char *more = p->len < PART_MAX ? malloc((unsigned)room) : 0;
        if (!more) fail(0, "the program is too big", 0, 0, "");
        for (int i = 0; i < p->len; i++) more[i] = p->at[i];
        free(p->at);
        p->at = more;
        p->room = room;
    }
    p->at[p->len++] = (char)byte;
}

static void put4(struct part *p, int v) {
    for (int i = 0; i < 4; i++) put(p, v >> (8 * i));
}

/* ---------------------------------------------------------------- 切詞 */

enum {                                    /* 一個字的符號就用它自己的號碼 */
    T_END = 256, T_NUMBER, T_STRING, T_NAME, T_EQ, T_NE, T_LE, T_GE, T_AND, T_OR,
    T_INT, T_VOID, T_IF, T_ELSE, T_WHILE, T_RETURN, T_UNKNOWN
};
static const struct { const char *word; int token; } words[] = {
    { "int", T_INT }, { "void", T_VOID }, { "if", T_IF }, { "else", T_ELSE }, { "while", T_WHILE }, { "return", T_RETURN },
    { "for", T_UNKNOWN }, { "do", T_UNKNOWN }, { "switch", T_UNKNOWN }, { "case", T_UNKNOWN }, { "default", T_UNKNOWN }, { "break", T_UNKNOWN },
    { "continue", T_UNKNOWN }, { "goto", T_UNKNOWN }, { "char", T_UNKNOWN }, { "short", T_UNKNOWN }, { "long", T_UNKNOWN }, { "signed", T_UNKNOWN },
    { "unsigned", T_UNKNOWN }, { "float", T_UNKNOWN }, { "double", T_UNKNOWN }, { "struct", T_UNKNOWN }, { "union", T_UNKNOWN }, { "enum", T_UNKNOWN },
    { "typedef", T_UNKNOWN }, { "sizeof", T_UNKNOWN }, { "static", T_UNKNOWN }, { "const", T_UNKNOWN }, { "extern", T_UNKNOWN },
};

static const char *at, *end;              /* 讀到哪裡、檔案到哪裡為止 */
static int line;                          /* at 在第幾行 */
static int token;                         /* 現在看到的詞 */
static const char *word;                  /* 它在原始碼的哪裡、多長 */
static int word_len;
static int word_line, last_line;          /* 它在第幾行；前一個詞在第幾行 */
static int number;                        /* T_NUMBER 的值 */

static int is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static int is_digit(char c)  { return c >= '0' && c <= '9'; }

static int same(const char *a, int a_len, const char *b, int b_len) {
    for (int i = 0; i < a_len && i < b_len; i++) if (a[i] != b[i]) return 0;
    return a_len == b_len;
}

static void next(void) {
    static const struct { char a, b; int token; } pairs[] = {
        { '=', '=', T_EQ }, { '!', '=', T_NE }, { '<', '=', T_LE }, { '>', '=', T_GE }, { '&', '&', T_AND }, { '|', '|', T_OR },
    };
    last_line = word_line;
    while (at < end && (*at == ' ' || *at == '\t' || *at == '\r' || *at == '\n')) line += *at++ == '\n';
    word = at;
    word_line = line;
    if (at == end) {
        token = T_END;
        word_len = 0;
        return;
    }
    if (is_letter(*at)) {
        while (at < end && (is_letter(*at) || is_digit(*at))) at++;
        token = T_NAME;
        for (unsigned i = 0; i < sizeof words / sizeof words[0]; i++) {
            if (same(word, (int)(at - word), words[i].word, strlen(words[i].word))) token = words[i].token;
        }
        if (token == T_UNKNOWN) fail(line, "this compiler does not know ", word, (int)(at - word), "");
    } else if (is_digit(*at)) {
        number = 0;
        while (at < end && is_digit(*at)) {
            int d = *at++ - '0';
            if (number > (0x7FFFFFFF - d) / 10) fail(line, "the number is too big: ", word, (int)(at - word), "");
            number = number * 10 + d;
        }
        /* C 的 010 是 8：不認得，也不能默默當成 10 */
        if ((*word == '0' && at - word > 1) || (at < end && is_letter(*at))) fail(line, "only decimal numbers: ", word, (int)(at - word) + (at < end && is_letter(*at)), "");
        token = T_NUMBER;
    } else if (*at == '"') {
        for (at++; at < end && *at != '"' && *at != '\n'; at++) {
            if (*at == '\\' && at + 1 < end) at++;
        }
        if (at == end || *at != '"') fail(word_line, "the string never ends", 0, 0, "");
        at++;
        token = T_STRING;
    } else {
        token = (unsigned char)*at++;
        for (unsigned i = 0; i < sizeof pairs / sizeof pairs[0]; i++) {
            if (at < end && *word == pairs[i].a && *at == pairs[i].b) {
                token = pairs[i].token;
                at++;
                break;
            }
        }
        if (token < 33 || token == 127 || (token > 127 && token < 256)) fail(line, "a character that C does not use", 0, 0, "");
    }
    word_len = (int)(at - word);
}

/* 這裡要是 t，不然就錯。行號用「前一個詞」的：少一個 ; 的時候，看到的已經是下一行了 */
static void expect(int t, const char *what) {
    if (token != t) {
        eputs(file);
        eputs(":");
        eputd(last_line);
        eputs(": expected ");
        eputs(what);
        if (token == T_END) eputs(", found the end of the file\n");
        else {
            eputs(", found '");
            write(2, word, word_len < 40 ? word_len : 40);
            eputs("'\n");
        }
        exit(1);
    }
    next();
}

/* ---------------------------------------------------------------- 名字 */

struct function {
    const char *name;
    int len, params;
    int address;                          /* 在 text 裡的位置；-1 = 只宣告過，還沒有寫 */
    int holes;                            /* 還不知道它在哪裡的呼叫：串成一串，每個洞裡放著上一個洞的位置 */
    int line;                             /* 第一次呼叫它是第幾行；0 = 沒有人呼叫 */
};
struct local {
    const char *name;
    int len, offset;                      /* ebp 加多少 */
};
static struct function functions[256];
static struct local locals[256];
static int nfunctions, nlocals;
static int block_start;                   /* 這一對大括號裡的變數從第幾個開始 */
static int frame, frame_most;             /* 區域變數現在、最多用到幾個 byte */
static int deep;

static struct function *find_function(const char *name, int len) {
    for (int i = 0; i < nfunctions; i++) if (same(functions[i].name, functions[i].len, name, len)) return &functions[i];
    return 0;
}

/* 從後面找：裡面那一層的同名變數蓋過外面的 */
static struct local *find_local(const char *name, int len) {
    for (int i = nlocals - 1; i >= 0; i--) if (same(locals[i].name, locals[i].len, name, len)) return &locals[i];
    return 0;
}

static void add_local(int offset) {
    for (int i = block_start; i < nlocals; i++) {
        if (same(locals[i].name, locals[i].len, word, word_len)) fail(word_line, "there is already a variable ", word, word_len, " here");
    }
    if (nlocals == (int)(sizeof locals / sizeof locals[0])) fail(word_line, "too many variables", 0, 0, "");
    locals[nlocals++] = (struct local){ word, word_len, offset };
}

/* ---------------------------------------------------------------- 吐機器碼 */

/* code("89 c1")：兩個字一個 byte。寫成十六進位，才能和 objdump 印出來的對著看 */
static void code(const char *hex) {
    for (; *hex; hex++) {
        if (*hex == ' ') continue;
        int hi = *hex <= '9' ? *hex - '0' : *hex - 'a' + 10;
        hex++;
        put(&text, hi << 4 | (*hex <= '9' ? *hex - '0' : *hex - 'a' + 10));
    }
}

static void code4(const char *hex, int v) {
    code(hex);
    put4(&text, v);
}

static void fill(int where, int v) {
    for (int i = 0; i < 4; i++) text.at[where + i] = (char)(v >> (8 * i));
}

/* 往前跳：留一個洞，回傳洞在哪裡 */
static int hole(const char *jump) {
    code4(jump, 0);
    return text.len - 4;
}

/* 目的地就是現在這裡：回去把洞填好。距離從洞的後面算起 */
static void patch(int where) {
    fill(where, text.len - (where + 4));
}

/* 往回跳：已經知道目的地 */
static void jump_back(const char *jump, int to) {
    code4(jump, 0);
    fill(text.len - 4, to - text.len);
}

/* ---------------------------------------------------------------- 式子：結果在 eax */

static int is_address;                    /* eax 裡的是「東西在哪裡」，還沒有去拿。等到知道它不在 = 的左邊才拿 */

static void value(void) {
    if (is_address) code("8b 00");                       /* mov (%eax), %eax */
    is_address = 0;
}

static void assign(void);

static int hex_digit(char c) {
    return is_digit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* 字串裡的一個字；*s 走到它的後面。反斜線開頭的要翻譯 */
static int letter(const char **s) {
    static const char from[] = "ntrb\\\"'", to[] = "\n\t\r\b\\\"'";
    int c = *(*s)++, i = 0;
    if (c != '\\') return c;
    c = *(*s)++;
    while (from[i] && from[i] != c) i++;
    if (from[i]) return to[i];
    if (c >= '0' && c <= '7') {                          /* \0、\033：八進位，最多三位 */
        c -= '0';
        for (i = 1; i < 3 && **s >= '0' && **s <= '7'; i++) c = c * 8 + *(*s)++ - '0';
    } else {
        if (c != 'x' || hex_digit(**s) < 0) fail(word_line, "this compiler does not know ", *s - 2, 2, "");
        for (c = 0; hex_digit(**s) >= 0 && c < 256; (*s)++) c = c * 16 + hex_digit(**s);
    }
    if (c > 255) fail(word_line, "a character has only 8 bits: ", word, word_len, "");
    return (signed char)c;
}

/* 字串的內容放進 strings，回傳它的位址。連在一起的兩個字串是同一個 */
static int string(void) {
    int where = STRING_AT + strings.len;
    for (; token == T_STRING; next()) {
        for (const char *s = word + 1; s < word + word_len - 1; ) put(&strings, letter(&s));
    }
    put(&strings, 0);
    return where;
}

/* 名字後面有 (：呼叫。參數一個一個算好就推進去 */
static void call(const char *name, int len, int from) {
    struct function *f = find_function(name, len);
    int n = 0, builtin = same(name, len, "syscall", 7);
    if (!f && !builtin) fail(from, "there is no function ", name, len, " (it has to be written or declared above)");
    next();
    while (token != ')') {
        assign();
        value();
        code("50");                                      /* push %eax */
        n++;
        if (token != ',') break;
        next();
        if (token == ')') fail(word_line, "expected an expression, found ", word, word_len, "");
    }
    expect(')', "',' or ')'");
    if (n != (builtin ? 4 : f->params)) fail(from, "wrong number of arguments for ", name, len, "");
    if (builtin) {
        code("5a 59 5b 58 cd 80");                       /* pop %edx、%ecx、%ebx、%eax；int $0x80 */
        return;
    }
    if (!f->line) f->line = from;
    if (f->address >= 0) {
        jump_back("e8", f->address);                     /* call */
    } else {
        code4("e8", f->holes);
        f->holes = text.len - 4;
    }
    if (n) code4("81 c4", 4 * n);                        /* add $4n, %esp：參數用完了 */
}

static void unary(void) {
    if (++deep > DEEP_MAX) fail(word_line, "too many ( or { inside each other", 0, 0, "");
    is_address = 0;
    if (token == T_NUMBER) {
        code4("b8", number);                             /* mov $number, %eax */
        next();
    } else if (token == T_STRING) {
        code4("b8", string());
    } else if (token == T_NAME) {
        const char *name = word;
        int len = word_len, from = word_line;
        next();
        if (token == '(') {
            call(name, len, from);
        } else {
            struct local *l = find_local(name, len);
            if (!l) fail(from, "there is no variable ", name, len, "");
            code4("8d 85", l->offset);                   /* lea offset(%ebp), %eax */
            is_address = 1;
        }
    } else if (token == '(') {
        next();
        assign();
        expect(')', "')'");
    } else if (token == '-') {
        next();
        unary();
        value();
        code("f7 d8");                                   /* neg %eax */
    } else if (token == '!') {
        next();
        unary();
        value();
        code("85 c0 0f 94 c0 0f b6 c0");                 /* test %eax, %eax；sete %al；movzbl %al, %eax */
    } else {
        if (token == T_END) fail(last_line, "expected an expression, found the end of the file", 0, 0, "");
        fail(word_line, "expected an expression, found ", word, word_len, "");
    }
    deep--;
}

/* 兩邊都要的運算。level 越大越先算。code 執行的時候：左邊在 eax、右邊在 ecx */
static const struct { int token, level; const char *code; } binaries[] = {
    { T_OR, 1, 0 }, { T_AND, 2, 0 },
    { T_EQ, 3, "39 c8 0f 94 c0 0f b6 c0" }, { T_NE, 3, "39 c8 0f 95 c0 0f b6 c0" },        /* cmp %ecx, %eax；set? %al；movzbl */
    { '<',  4, "39 c8 0f 9c c0 0f b6 c0" }, { '>',  4, "39 c8 0f 9f c0 0f b6 c0" },
    { T_LE, 4, "39 c8 0f 9e c0 0f b6 c0" }, { T_GE, 4, "39 c8 0f 9d c0 0f b6 c0" },
    { '+',  5, "01 c8" }, { '-', 5, "29 c8" },
    { '*',  6, "0f af c1" }, { '/', 6, "99 f7 f9" }, { '%', 6, "99 f7 f9 89 d0" },          /* cltd：把 eax 的正負號延伸到 edx，再 idiv */
};
#define NBINARIES ((int)(sizeof binaries / sizeof binaries[0]))

/* 讀一個「裡面的運算都至少有 level 那麼優先」的式子。同一級的從左邊開始算：迴圈每轉一次，左邊就是到目前為止的結果 */
static void binary(int level) {
    unary();
    for (;;) {
        int i = 0;
        while (i < NBINARIES && binaries[i].token != token) i++;
        if (i == NBINARIES || binaries[i].level < level) return;
        value();
        next();
        if (!binaries[i].code) {                         /* && 與 ||：左邊就決定了的話，右邊不能算 */
            code("85 c0");                               /* test %eax, %eax */
            int skip = hole(binaries[i].token == T_AND ? "0f 84" : "0f 85");        /* je、jne */
            binary(binaries[i].level + 1);
            value();
            patch(skip);
            code("85 c0 0f 95 c0 0f b6 c0");             /* 不是 0 就是 1 */
            continue;
        }
        code("50");                                      /* push %eax */
        binary(binaries[i].level + 1);
        value();
        code("89 c1 58");                                /* mov %eax, %ecx；pop %eax */
        code(binaries[i].code);
    }
}

/* a = b = 1：右邊先算，所以這裡是自己叫自己，不是迴圈 */
static void assign(void) {
    binary(1);
    if (token != '=') return;
    if (!is_address) fail(word_line, "only a variable can be on the left of ", word, word_len, "");
    code("50");                                          /* push %eax：左邊在哪裡 */
    next();
    if (++deep > DEEP_MAX) fail(word_line, "too many ( or { inside each other", 0, 0, "");
    assign();
    deep--;
    value();
    code("59 89 01");                                    /* pop %ecx；mov %eax, (%ecx) */
}

static void expression(void) {
    assign();
    value();
}

/* ---------------------------------------------------------------- 句子 */

static void block(void);

/* ( 條件 )，不成立就跳走。回傳洞 */
static int condition(void) {
    next();
    expect('(', "'('");
    expression();
    expect(')', "')'");
    code("85 c0");                                       /* test %eax, %eax */
    return hole("0f 84");                                /* je */
}

static void statement(void) {
    if (++deep > DEEP_MAX) fail(word_line, "too many ( or { inside each other", 0, 0, "");
    if (token == '{') {
        block();
    } else if (token == T_IF) {
        int no = condition();
        statement();
        if (token == T_ELSE) {
            int done = hole("e9");                       /* jmp */
            patch(no);
            next();
            statement();
            patch(done);
        } else {
            patch(no);
        }
    } else if (token == T_WHILE) {
        int again = text.len, out = condition();
        statement();
        jump_back("e9", again);
        patch(out);
    } else if (token == T_RETURN) {
        next();
        expression();
        expect(';', "';'");
        code("c9 c3");                                   /* leave；ret */
    } else if (token == ';') {
        next();
    } else {
        expression();
        expect(';', "';'");
    }
    deep--;
}

/* int a, b = 1;  每個變數 4 個 byte，在 ebp 的下面 */
static void variables(void) {
    do {
        next();
        if (token != T_NAME) expect(T_NAME, "a name");
        int offset = -(frame + 4);
        const char *name = word;
        int len = word_len;
        add_local(offset);
        frame += 4;
        if (frame > frame_most) frame_most = frame;
        next();
        if (token == '(') fail(word_line, "a function cannot be inside another one: ", name, len, "");
        if (token == '=') {
            next();
            expression();
            code4("89 85", offset);                      /* mov %eax, offset(%ebp) */
        }
    } while (token == ',');
    expect(';', "',' or ';'");
}

static void block(void) {
    int outer = block_start, n = nlocals, was = frame;
    expect('{', "'{'");
    block_start = nlocals;
    while (token != '}') {
        if (token == T_END) expect('}', "'}'");
        if (token == T_INT) variables();
        else                statement();
    }
    next();
    nlocals = n;                                         /* 出了大括號，裡面的變數就沒有了，位子給後面的用 */
    frame = was;
    block_start = outer;
}

/* ---------------------------------------------------------------- 函式 */

static int start_call;                                   /* 開頭那一段裡，call main 的洞 */

static void function(void) {
    struct function *f;
    const char *name;
    int len, from, n = 0;
    expect(T_INT, "'int'");
    name = word;
    len = word_len;
    from = word_line;
    expect(T_NAME, "a name");
    if (token != '(') fail(word_line, "only functions can be outside of a function: ", name, len, "");
    next();
    nlocals = block_start = frame = frame_most = 0;
    if (token == T_VOID) {
        next();
    } else while (token != ')') {
        expect(T_INT, "'int' or ')'");
        if (token != T_NAME) expect(T_NAME, "a name");
        add_local(0);
        n++;
        next();
        if (token != ',') break;
        next();
        if (token == ')') expect(T_INT, "'int'");
    }
    for (int i = 0; i < n; i++) locals[i].offset = 8 + 4 * (n - 1 - i);      /* [ebp] 是舊的 ebp、[ebp+4] 是返回位址，最後一個參數在 [ebp+8] */
    expect(')', "',' or ')'");

    if (same(name, len, "syscall", 7)) {                 /* 內建的：可以宣告（gcc 要），不能自己寫 */
        if (n != 4 || token != ';') fail(from, "the compiler already has ", name, len, ", with four parameters");
        next();
        return;
    }
    if (!(f = find_function(name, len))) {
        if (nfunctions == (int)(sizeof functions / sizeof functions[0])) fail(from, "too many functions", 0, 0, "");
        f = &functions[nfunctions++];
        *f = (struct function){ name, len, n, -1, -1, 0 };
    }
    if (f->params != n) fail(from, "it was declared with a different number of parameters: ", name, len, "");
    if (token == ';') {
        next();
        return;
    }
    if (f->address >= 0) fail(from, "there are two functions ", name, len, "");
    if (same(name, len, "main", 4)) {
        if (n != 0 && n != 2) fail(from, "main has no parameters, or two", 0, 0, "");
        patch(start_call);
    }
    f->address = text.len;
    while (f->holes >= 0) {                              /* 前面已經呼叫過它的：一個一個填 */
        unsigned before = 0;
        for (int i = 3; i >= 0; i--) before = before << 8 | (unsigned char)text.at[f->holes + i];
        patch(f->holes);
        f->holes = (int)before;
    }
    code("55 89 e5");                                    /* push %ebp；mov %esp, %ebp */
    int room = hole("81 ec");                            /* sub $?, %esp：看完整個函式才知道要多少 */
    block();
    fill(room, frame_most);
    code("31 c0 c9 c3");                                 /* 走到最後都沒有 return：回 0 */
}

/* ---------------------------------------------------------------- 產物：ELF 標頭、兩個 program header、程式、字串 */

#define HEADERS (52 + 2 * 32)

static void segment(struct part *h, int offset, int vaddr, int size, int flags) {
    const int fields[8] = { 1, offset, vaddr, vaddr, size, size, flags, 4 };      /* PT_LOAD、檔案裡哪裡、放到哪裡、多長、權限、對齊 */
    for (int i = 0; i < 8; i++) put4(h, fields[i]);
}

static int save(const char *name) {
    static struct part h;
    const int magic[4] = { 0x464C457F, 0x00010101, 0, 0 };                        /* 0x7F E L F；32 位元、低位在前 */
    for (int i = 0; i < 4; i++) put4(&h, magic[i]);
    put4(&h, 2 | 3 << 16);                               /* 執行檔、i386 */
    put4(&h, 1);
    put4(&h, TEXT_AT + HEADERS);                         /* 從這裡開始跑 */
    put4(&h, 52);                                        /* program header 在檔案的哪裡 */
    put4(&h, 0);                                         /* 沒有 section */
    put4(&h, 0);
    put4(&h, 52 | 32 << 16);
    put4(&h, 2);
    put4(&h, 0);
    while (text.len % 4) put(&text, 0x90);               /* nop：讓下一段在檔案裡也對齊 4 */
    segment(&h, 0, TEXT_AT, HEADERS + text.len, 5);      /* 讀、執行 */
    segment(&h, HEADERS + text.len, STRING_AT, strings.len, 4);                   /* 只能讀 */

    const struct part *all[3] = { &h, &text, &strings };
    int fd = creat(name), r = fd < 0 ? fd : 0;
    for (int i = 0; i < 3 && r == 0; i++) {
        for (int done = 0, n; done < all[i]->len && r == 0; done += n) {
            n = write(fd, all[i]->at + done, all[i]->len - done < 4096 ? all[i]->len - done : 4096);
            if (n <= 0) r = n < 0 ? n : -ENOSPC;
        }
    }
    if (fd >= 0) close(fd);
    if (fd >= 0 && r != 0) unlink(name);                 /* 寫了一半的不能留著：看起來像編好了 */
    return r;
}

static int load(const char *name) {
    int fd = open(name), size, got = 0, n = 0;
    if (fd < 0) return fd;
    size = lseek(fd, 0, SEEK_END);
    char *s = size < 0 ? 0 : malloc((unsigned)size + 1);
    if (!s) {
        close(fd);
        return size < 0 ? size : -ENOMEM;
    }
    lseek(fd, 0, SEEK_SET);
    while (got < size && (n = read(fd, s + got, size - got)) > 0) got += n;
    /* 故意不關：開著的檔案不能刪也不能清空，所以「產物就是原始檔」不管名字怎麼寫，kernel 都會擋下來 */
    at = s;
    end = s + got;
    line = word_line = 1;
    return got == size ? 0 : -EIO;
}

static void fail_save(const char *name, int r) {
    file = name;
    fail(0, r == -ENOSPC ? "the disk is full" : r == -EBUSY ? "it is running or open, or it is the source file" : "cannot write it", 0, 0, "");
}

int main(int argc, char **argv) {
    int r;
    if (argc != 3) {
        eputs("usage: cc <file.c> <program.elf>\n");
        return 1;
    }
    int n = strlen(argv[2]);
    if (n > 2 && argv[2][n - 2] == '.' && (argv[2][n - 1] | 32) == 'c') {         /* 產物的名字寫成原始檔：不能把它蓋掉 */
        file = argv[2];
        fail(0, "the last name is the program to write, and this looks like a source file", 0, 0, "");
    }
    file = argv[1];
    if ((r = load(file)) != 0) {
        fail(0, r == -ENOENT ? "no such file" : r == -ENOMEM ? "not enough memory" : "cannot read it", 0, 0, "");
    }
    /* 上一次的產物先拿掉：這次編不出來的話，不能讓人跑到舊的 */
    if ((r = unlink(argv[2])) < 0 && r != -ENOENT) fail_save(argv[2], r);

    /* 程式從這裡開始跑：堆疊上是 argc、argv[0]、argv[1]…（kernel/elf.c 的 push_args） */
    code("58 89 e2 50 52");                              /* pop %eax；mov %esp, %edx；push %eax；push %edx */
    start_call = hole("e8");                             /* call main */
    code4("89 c3 b8", SYS_EXIT);                         /* mov %eax, %ebx；mov $SYS_EXIT, %eax */
    code("cd 80");                                       /* int $0x80 */

    for (next(); token != T_END; ) function();
    struct function *main_function = find_function("main", 4);
    if (!main_function || main_function->address < 0) fail(0, "there is no function 'main'", 0, 0, "");
    for (int i = 0; i < nfunctions; i++) {
        if (functions[i].address < 0 && functions[i].line) {
            fail(functions[i].line, "it is declared, but nobody wrote it: ", functions[i].name, functions[i].len, "");
        }
    }
    if ((r = save(argv[2])) != 0) fail_save(argv[2], r);
    return 0;
}
