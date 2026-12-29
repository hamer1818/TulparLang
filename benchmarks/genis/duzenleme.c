#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static long uzaklik(const char *a, const char *b) {
    long na = strlen(a), nb = strlen(b); long *o = malloc((nb + 1) * 8), *s = malloc((nb + 1) * 8);
    for (long j = 0; j <= nb; j++) o[j] = j;
    for (long i = 1; i <= na; i++) { s[0] = i; for (long j = 1; j <= nb; j++) { long m = o[j] + 1; if (s[j - 1] + 1 < m) m = s[j - 1] + 1; long c = o[j - 1] + (a[i - 1] != b[j - 1]); if (c < m) m = c; s[j] = m; } long *t = o; o = s; s = t; }
    long r = o[nb]; free(o); free(s); return r;
}
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 1000;
    char (*k)[16] = malloc(n * 16); long x = 23;
    for (long i = 0; i < n; i++) { x = (x * 1103515245 + 12345) % 2147483648; int boy = 5 + (x >> 8) % 8; for (int j = 0; j < boy; j++) { x = (x * 1103515245 + 12345) % 2147483648; k[i][j] = 97 + (x >> 8) % 6; } k[i][boy] = 0; }
    long s = 0, y = 0;
    for (long i = 0; i < n; i++) for (long j = i + 1; j < n; j++) { long u = uzaklik(k[i], k[j]); s += u; if (u <= 3) y++; }
    printf("%ld %ld\n", s, y);
}
