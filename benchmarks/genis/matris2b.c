#include <stdio.h>
#include <stdlib.h>
static double **olustur(long n, double k) { double **m = malloc(n * sizeof(double *)); for (long i = 0; i < n; i++) { m[i] = malloc(n * sizeof(double)); for (long j = 0; j < n; j++) m[i][j] = (i * j % 10) * k; } return m; }
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 300;
    double **a = olustur(n, 0.5), **b = olustur(n, 0.25), **c = malloc(n * sizeof(double *));
    for (long i = 0; i < n; i++) { c[i] = malloc(n * sizeof(double)); for (long j = 0; j < n; j++) { double t = 0; for (long k = 0; k < n; k++) t += a[i][k] * b[k][j]; c[i][j] = t; } }
    double iz = 0; for (long i = 0; i < n; i++) iz += c[i][i];
    printf("%.17g\n", iz);
}
