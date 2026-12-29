#include <stdio.h>
#include <stdlib.h>
static long fannkuch(int n) {
    int *p = malloc(n * sizeof(int)), *q = malloc(n * sizeof(int)), *say = calloc(n, sizeof(int));
    for (int i = 0; i < n; i++) p[i] = i;
    long enb = 0, top = 0, sira = 0; int r = n;
    for (;;) {
        while (r > 1) { say[r - 1] = r; r--; }
        for (int i = 0; i < n; i++) q[i] = p[i];
        long c = 0; int k;
        while ((k = q[0]) != 0) { int a = 0, b = k; while (a < b) { int t = q[a]; q[a] = q[b]; q[b] = t; a++; b--; } c++; }
        if (c > enb) enb = c;
        if (sira % 2 == 0) top += c; else top -= c;
        for (;;) {
            if (r == n) return top * 1000 + enb;
            int ilk = p[0]; for (int i = 0; i < r; i++) p[i] = p[i + 1];
            p[r] = ilk; if (--say[r] > 0) break; r++;
        }
        sira++;
    }
}
int main(void) { const char *e = getenv("BENCH_N"); int n = e ? atoi(e) : 0; if (n <= 0) n = 10; printf("%ld\n", fannkuch(n)); }
