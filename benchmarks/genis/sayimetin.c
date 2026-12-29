#include <stdio.h>
#include <stdlib.h>
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 1000000;
    long s = 0; double f = 0; char a[32], b[40];
    for (long i = 0; i < n; i++) {
        int l = snprintf(a, sizeof a, "%ld", i * 7919); s += atol(a) % 1000 + l;
        l = snprintf(b, sizeof b, "%.15g", i / 8.0); f += strtod(b, NULL); s += l;
    }
    printf("%ld %ld\n", s, (long)f);
}
