int main() {
    int a = 1;
    while (a <= 9) {
        int b = 1;
        while (b <= 9) {
            int p = a * b;
            if (p < 10) space();
            putn(p);
            space();
            b = b + 1;
        }
        newline();
        a = a + 1;
    }
    return 0;
}
