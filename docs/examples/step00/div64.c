/* div64.c：在 32-bit 目標上做 64-bit 除法，編譯器會改呼叫 libgcc 的 __udivdi3 */
unsigned long long div64(unsigned long long a, unsigned long long b) {
    return a / b;
}

/* 給 linker 一個進入點，免得它另外警告找不到 _start */
void _start(void) {
}
