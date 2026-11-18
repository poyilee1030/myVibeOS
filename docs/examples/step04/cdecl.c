/* cdecl.c：三個參數的函式與呼叫它的地方，看 cdecl 怎麼傳參數、放回傳值、誰清堆疊 */
__attribute__((noinline)) int add3(int a, int b, int c) {
    return a + b + c;
}

int caller(void) {
    return add3(1, 2, 3) + 10;
}
