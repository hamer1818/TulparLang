#include <stdio.h>
#include <stdlib.h>
static char *uret(long n, long x) { char *s = malloc(n + 1); for (long i = 0; i < n; i++) { x = (x * 1103515245 + 12345) % 2147483648; s[i] = 97 + (x >> 8) % 4; } s[n] = 0; return s; }
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 5000;
    char *a = uret(n, 1), *b = uret(n, 2);
    int **d = malloc((n + 1) * sizeof(int *)); for (long i = 0; i <= n; i++) d[i] = calloc(n + 1, sizeof(int));
    for (long i = 1; i <= n; i++) for (long j = 1; j <= n; j++) {
        if (a[i - 1] == b[j - 1]) d[i][j] = d[i - 1][j - 1] + 1;
        else if (d[i - 1][j] >= d[i][j - 1]) d[i][j] = d[i - 1][j]; else d[i][j] = d[i][j - 1];
    }
    printf("%d\n", d[n][n]);
}
