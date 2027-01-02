int is_odd(int n);

int is_even(int n) {
    if (n == 0) return 1;
    return is_odd(n - 1);
}

int is_odd(int n) {
    if (n == 0) return 0;
    return is_even(n - 1);
}

int main(int argc, char **argv) {
    putn(is_even(1000));
    putn(is_odd(1000));
    putn(is_even(777));
    putn(is_odd(777));
    putn(argc);
    putn(argv != 0);
    newline();
    return is_odd(7) * 100 + argc;
}
