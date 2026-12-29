// C'nin karsiligi: kaydin kendisi (struct), tek tek ayrilir.
#include <stdio.h>
#include <stdlib.h>
typedef struct { long id; const char *ad; long fiyat, adet; } O;
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 500000;
    O **l = NULL; long c = 0, cap = 0;
    for (long i = 0; i < n; i++) {
        O *o = malloc(sizeof(O)); o->id = i; o->ad = "urun"; o->fiyat = i % 1000; o->adet = i % 7;
        if (c == cap) { cap = cap ? cap * 2 : 8; l = realloc(l, cap * sizeof(O *)); }
        l[c++] = o;
    }
    long t = 0; for (long i = 0; i < c; i++) t += l[i]->fiyat * l[i]->adet + l[i]->id % 3;
    printf("%ld %ld\n", c, t);
}
