#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
typedef struct { char *k; long *v; long n, cap; } G;
#define CAP 16384
static G T[CAP];
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 1000000;
    long x = 7; char b[32]; long adet = 0;
    for (long i = 0; i < n; i++) {
        x = (x * 1103515245 + 12345) % 2147483648; snprintf(b, sizeof b, "g%ld", (x >> 8) % 5000);
        uint64_t h = 1469598103934665603ULL; for (char *p = b; *p; p++) { h ^= (unsigned char)*p; h *= 1099511628211ULL; }
        size_t j = h & (CAP - 1); while (T[j].k && strcmp(T[j].k, b) != 0) j = (j + 1) & (CAP - 1);
        G *g = &T[j]; if (!g->k) { g->k = strdup(b); adet++; }
        if (g->n == g->cap) { g->cap = g->cap ? g->cap * 2 : 4; g->v = realloc(g->v, g->cap * sizeof(long)); }
        g->v[g->n++] = i;
    }
    long s = 0, enb = 0;
    for (int j = 0; j < CAP; j++) { if (T[j].n > enb) enb = T[j].n; for (long q = 0; q < T[j].n; q++) s += T[j].v[q] % 1000; }
    printf("%ld %ld %ld\n", adet, enb, s);
}
