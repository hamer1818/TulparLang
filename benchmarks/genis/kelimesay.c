#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define CAP 2048
static const char *K[CAP]; static long V[CAP]; static int cnt;
static long *yer(const char *s) {
    uint64_t h = 1469598103934665603ULL;
    for (const char *p = s; *p; p++) { h ^= (unsigned char)*p; h *= 1099511628211ULL; }
    size_t i = h & (CAP - 1);
    while (K[i] && strcmp(K[i], s) != 0) i = (i + 1) & (CAP - 1);
    if (!K[i]) { K[i] = strdup(s); cnt++; }
    return &V[i];
}
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 5000000;
    char **w = malloc(1000 * sizeof(char *)); char b[32];
    for (int i = 0; i < 1000; i++) { sprintf(b, "kelime%d", i * 13); w[i] = strdup(b); }
    long x = 42;
    for (long i = 0; i < n; i++) { x = (x * 1103515245 + 12345) % 2147483648; (*yer(w[(x >> 8) % 1000]))++; }
    long s = 0; for (int i = 0; i < 1000; i++) s = (s * 31 + *yer(w[i])) % 1000000007;
    printf("%d %ld\n", cnt, s);
}
