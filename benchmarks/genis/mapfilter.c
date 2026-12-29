#include <stdio.h>
#include <stdlib.h>
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 20;
    const long m = 1000000; long *xs = malloc(m * sizeof(long)); for (long i = 0; i < m; i++) xs[i] = i;
    long s = 0;
    for (long k = 0; k < n; k++) {
        long *a = malloc(m * sizeof(long)), *b = malloc(m * sizeof(long)), c = 0, t = 0;
        for (long i = 0; i < m; i++) a[i] = xs[i] * (k + 3) + 1;
        for (long i = 0; i < m; i++) if (a[i] % 3 != 0) b[c++] = a[i];
        for (long i = 0; i < c; i++) t += b[i] % 1000;
        free(a); free(b); s = (s + t) % 1000000007;
    }
    printf("%ld\n", s);
}
