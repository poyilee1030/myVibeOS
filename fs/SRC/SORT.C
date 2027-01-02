/* bubble sort: cc lib.c src/sort.c sort.elf */
#define MANY 12

int numbers[MANY] = { 170, 45, -75, 90, 802, 24, 2, 66, 45, 0, -3, 17 };
char *names[] = { "pear", "apple", "fig", "banana", "cherry" };

void sort_numbers(int *a, int n) {
    for (int end = n - 1; end > 0; end--) {
        int swapped = 0;
        for (int i = 0; i < end; i++) {
            if (a[i] <= a[i + 1]) continue;
            int t = a[i];
            a[i] = a[i + 1];
            a[i + 1] = t;
            swapped = 1;
        }
        if (!swapped) break;
    }
}

void sort_names(char **a, int n) {
    for (int i = 0; i < n; i++) {
        for (int k = i + 1; k < n; k++) {
            if (strcmp(a[i], a[k]) > 0) {
                char *t = a[i];
                a[i] = a[k];
                a[k] = t;
            }
        }
    }
}

int main() {
    int n = sizeof names / sizeof(char *);
    sort_numbers(numbers, MANY);
    for (int i = 0; i < MANY; i++) {
        putd(numbers[i]);
        putc(' ');
    }
    putc('\n');
    sort_names(names, n);
    for (int i = 0; i < n; i++) {
        puts(names[i]);
        putc('\n');
    }
    return 0;
}
