int fib(int n) {
    if (n < 2) return n;
    return fib(n - 1) + fib(n - 2);
}

int main() {
    int i = 0;
    while (i <= 20) {
        putn(fib(i));
        space();
        i = i + 1;
    }
    newline();
    return 0;
}
