#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 1000000;
    size_t cap = 64, l = 0; char *c = malloc(cap); char b[96];
    memcpy(c, "id,ad,fiyat\n", 12); l = 12;
    for (long i = 0; i < n; i++) {
        int k = snprintf(b, sizeof b, "%ld,urun%ld,%ld\n", i, i % 100, i * 3);
        if (l + k + 1 > cap) { while (l + k + 1 > cap) cap *= 2; c = realloc(c, cap); }
        memcpy(c + l, b, k); l += k;
    }
    long s = 0; for (size_t i = 0; i < l; i += 97) s = (s * 31 + (unsigned char)c[i]) % 1000000007;
    printf("%zu %ld\n", l, s);
}
