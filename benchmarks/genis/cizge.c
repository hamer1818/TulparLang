#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { int *v; int n, cap; } L;
static void ek(L *l, int v) { if (l->n == l->cap) { l->cap = l->cap ? l->cap * 2 : 4; l->v = realloc(l->v, l->cap * sizeof(int)); } l->v[l->n++] = v; }
static long bfs(L *g, int bas, long n) {
    int *d = malloc(n * sizeof(int)), *q = malloc(n * sizeof(int)); memset(d, 0xff, n * sizeof(int));
    long i = 0, c = 0, s = 0; q[c++] = bas; d[bas] = 0;
    while (i < c) { int u = q[i++]; s += d[u]; for (int k = 0; k < g[u].n; k++) { int v = g[u].v[k]; if (d[v] < 0) { d[v] = d[u] + 1; q[c++] = v; } } }
    free(d); free(q); return s;
}
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 300000;
    L *g = calloc(n, sizeof(L)); long x = 3;
    for (long i = 0; i < n * 4; i++) { x = (x * 1103515245 + 12345) % 2147483648; int a = (x >> 4) % n; x = (x * 1103515245 + 12345) % 2147483648; int b = (x >> 4) % n; ek(&g[a], b); ek(&g[b], a); }
    long t = 0; for (int k = 0; k < 5; k++) t += bfs(g, k * 17, n);
    printf("%ld\n", t);
}
