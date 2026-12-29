#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
typedef struct { long a, b, c; } I;
static void *say(void *p) { I *w = p; long c = 0; for (long i = w->a; i < w->b; i++) { if (i < 2) continue; int asal = 1; for (long d = 2; d * d <= i; d++) if (i % d == 0) { asal = 0; break; } c += asal; } w->c = c; return NULL; }
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 2000000;
    pthread_t t[16]; I w[16]; long s = 0;
    for (int k = 0; k < 16; k++) { w[k] = (I){n / 16 * k, n / 16 * (k + 1), 0}; pthread_create(&t[k], NULL, say, &w[k]); }
    for (int k = 0; k < 16; k++) { pthread_join(t[k], NULL); s += w[k].c; }
    printf("%ld\n", s);
}
