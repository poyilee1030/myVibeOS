int fact(int n) {
    if (n == 0) return 1;
    return n * fact(n - 1);
}

int main() {
    int i = 0;
    while (i <= 12) {
        putn(i);
        syscall(1, 1, "! = ", 4);
        putn(fact(i));
        newline();
        i = i + 1;
    }
    return fact(5);
}
