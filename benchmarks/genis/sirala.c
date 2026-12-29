#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int ci(const void *a, const void *b) { long x = *(long *)a, y = *(long *)b; return (x > y) - (x < y); }
static int cd(const void *a, const void *b) { return ci(b, a); }
static int cs(const void *a, const void *b) { return strcmp(*(char **)a, *(char **)b); }
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 300000;
    long *a = malloc(n * 8), *c = malloc(n * 8), x = 17; char **b = malloc(n * 8), t[32];
    for (long i = 0; i < n; i++) { x = (x * 1103515245 + 12345) % 2147483648; a[i] = x >> 4; c[i] = x >> 6; sprintf(t, "k%ld", x >> 8); b[i] = strdup(t); }
    qsort(a, n, 8, ci); qsort(b, n, 8, cs); qsort(c, n, 8, cd);
    printf("%ld %ld %s %s %ld %ld\n", a[0], a[n / 2], b[0], b[n / 2], c[0], c[n / 2]);
}
