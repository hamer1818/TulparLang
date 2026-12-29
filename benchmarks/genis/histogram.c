#include <stdio.h>
#include <stdlib.h>
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 5000000;
    long *h = calloc(1024, sizeof *h), *g = calloc(1024, sizeof *g); double *f = calloc(64, sizeof *f);
    long x = 7;
    for (long i = 0; i < n; i++) {
        x = (x * 1103515245 + 12345) % 2147483648L;
        long k = (x >> 8) % 1024;
        h[k] += 1; g[h[k] % 1024]++; f[k % 64] += k * 0.5;
    }
    long s = 0; for (int i = 0; i < 1024; i++) s = (s * 31 + h[i] * 7 + g[i]) % 1000003;
    double t = 0; for (int i = 0; i < 64; i++) t += f[i];
    printf("%ld\n%ld\n", (long)t, s);
    free(h); free(g); free(f);
}
