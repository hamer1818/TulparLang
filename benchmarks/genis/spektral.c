#include <stdio.h>
#include <stdlib.h>
#include <math.h>
static double a(long i, long j) { return 1.0 / ((i + j) * (i + j + 1) / 2 + i + 1); }
static void av(double *x, double *y, long n) { for (long i = 0; i < n; i++) { double t = 0; for (long j = 0; j < n; j++) t += a(i, j) * x[j]; y[i] = t; } }
static void atv(double *x, double *y, long n) { for (long i = 0; i < n; i++) { double t = 0; for (long j = 0; j < n; j++) t += a(j, i) * x[j]; y[i] = t; } }
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 700;
    double *u = malloc(n * 8), *v = calloc(n, 8), *w = calloc(n, 8); for (long i = 0; i < n; i++) u[i] = 1;
    for (int k = 0; k < 10; k++) { av(u, w, n); atv(w, v, n); av(v, w, n); atv(w, u, n); }
    double p = 0, q = 0; for (long i = 0; i < n; i++) { p += u[i] * v[i]; q += v[i] * v[i]; }
    printf("%ld\n", (long)(sqrt(p / q) * 1000000000.0));
}
