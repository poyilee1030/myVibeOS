int syscall(int n, int a, int b, int c);

int putn(int n) {
    if (n < 0) {
        syscall(1, 1, "-", 1);
        if (n < -9) putn(-(n / 10));
        n = -(n % 10);
    }
    if (n > 9) putn(n / 10);
    return syscall(1, 1, "0123456789" + n % 10, 1);
}

int space() {
    return syscall(1, 1, " ", 1);
}

int newline() {
    return syscall(1, 1, "\n", 1);
}

