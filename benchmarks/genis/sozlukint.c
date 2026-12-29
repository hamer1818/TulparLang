#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#define CAP (1 << 20)
static long K[CAP], V[CAP];
static size_t bul(long k) { size_t i = ((uint64_t)k * 0x9E3779B97F4A7C15ULL) >> 44; while (K[i] && K[i] != k + 1) i = (i + 1) & (CAP - 1); return i; }
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 1000000;
    long x = 99, cift = 0, s = 0, adet = 0;
    for (long i = 0; i < n; i++) {
        x = (x * 1103515245 + 12345) % 2147483648; long v = (x >> 8) % 500000;
        size_t j = bul(500000 - v); if (K[j]) { cift++; s += V[j] % 100; }
        j = bul(v); if (!K[j]) { K[j] = v + 1; adet++; } V[j] = i;
    }
    printf("%ld %ld %ld\n", adet, cift, s);
}
