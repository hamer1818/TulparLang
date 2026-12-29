#include <stdio.h>
#include <stdlib.h>
typedef struct N { struct N *l, *r; } N;
static N *kur(int d) { N *t = malloc(sizeof(N)); if (d == 0) t->l = t->r = NULL; else { t->l = kur(d - 1); t->r = kur(d - 1); } return t; }
static long say(N *t) { return t->l ? 1 + say(t->l) + say(t->r) : 1; }
static void sil(N *t) { if (t->l) { sil(t->l); sil(t->r); } free(t); }
int main(void) {
    const char *e = getenv("BENCH_N"); int n = e ? atoi(e) : 0; if (n <= 0) n = 16;
    N *uzun = kur(n); long s = 0;
    for (int d = 4; d <= n; d += 4) { long k = 1L << (n - d + 4); for (long i = 0; i < k; i++) { N *t = kur(d); s += say(t); sil(t); } }
    printf("%ld %ld\n", s, say(uzun));
}
