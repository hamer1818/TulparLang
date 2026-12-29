#include <stdio.h>
#include <stdlib.h>
static long *h, hn, hc;
static void ekle(long v) {
    if (hn == hc) { hc = hc ? hc * 2 : 8; h = realloc(h, hc * sizeof(long)); }
    h[hn++] = v; long i = hn - 1;
    while (i > 0) { long u = (i - 1) / 2; if (h[u] <= h[i]) return; long t = h[u]; h[u] = h[i]; h[i] = t; i = u; }
}
static long cikar(void) {
    long enk = h[0], son = h[--hn]; if (hn == 0) return enk;
    h[0] = son; long i = 0;
    for (;;) { long k = 2 * i + 1; if (k >= hn) break; if (k + 1 < hn && h[k + 1] < h[k]) k++; if (h[i] <= h[k]) break; long t = h[k]; h[k] = h[i]; h[i] = t; i = k; }
    return enk;
}
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 1000000;
    long x = 11, s = 0;
    for (long i = 0; i < n; i++) { x = (x * 1103515245 + 12345) % 2147483648; ekle((x >> 8) % 1000000); if (i % 3 == 2) s = (s * 31 + cikar()) % 1000000007; }
    while (hn > 0) s = (s * 31 + cikar()) % 1000000007;
    printf("%ld\n", s);
}
