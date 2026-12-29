#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
static int64_t bitsay(uint64_t v) {
    v = v - ((v >> 1) & 0x5555555555555555ULL); v = (v & 0x3333333333333333ULL) + ((v >> 2) & 0x3333333333333333ULL);
    v = (v + (v >> 4)) & 0x0F0F0F0F0F0F0F0FULL; return (v * 0x0101010101010101ULL) >> 56;
}
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 20000000;
    uint64_t x = 88172645463325252ULL, h = 1469598103934665603ULL; int64_t b = 0;
    for (long i = 0; i < n; i++) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; h = (h ^ (x & 255)) * 1099511628211ULL; b += bitsay(x); }
    printf("%ld %ld\n", (long)h, (long)b);
}
