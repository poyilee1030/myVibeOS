int is_prime(int n) {
    int d = 2;
    while (d * d <= n) {
        if (n % d == 0) return 0;
        d = d + 1;
    }
    return n > 1;
}

int main() {
    int n = 0, found = 0;
    while (n < 2000) {
        if (is_prime(n)) {
            putn(n);
            found = found + 1;
            if (found % 12 == 0) newline();
            else space();
        }
        n = n + 1;
    }
    newline();
    putn(found);
    newline();
    return 0;
}
