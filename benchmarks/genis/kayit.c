#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { char *ad; long yas; double maas; } K;
static int cmp(const void *a, const void *b) { return strcmp(((const K *)a)->ad, ((const K *)b)->ad); }
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 200000;
    K *k = NULL; long cap = 0; char b[32]; long x = 5;
    for (long i = 0; i < n; i++) {
        x = (x * 1103515245 + 12345) % 2147483648;
        if (i == cap) { cap = cap ? cap * 2 : 8; k = realloc(k, cap * sizeof(K)); }
        sprintf(b, "kisi%ld", (x >> 8) % 1000000); k[i] = (K){strdup(b), 18 + (x >> 5) % 50, (double)(x % 10000)};
    }
    qsort(k, n, sizeof(K), cmp);
    K *g = malloc(n * sizeof(K)); long c = 0; for (long i = 0; i < n; i++) if (k[i].yas < 30) g[c++] = k[i];
    double t = 0; for (long i = 0; i < c; i++) t += g[i].maas;
    printf("%ld %.0f %s %s\n", c, t, k[0].ad, k[n - 1].ad);
}
