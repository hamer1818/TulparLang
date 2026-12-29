#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 400000;
    const char *o[4] = {" ali veli, 34, ankara ", "ayse yilmaz, 27, izmir", " mehmet can, 41, bursa  ", "zeynep kaya, 19, antalya"};
    long toplam = 0;
    for (long i = 0; i < n; i++) {
        const char *a = o[i % 4], *b = a + strlen(a);
        while (a < b && isspace((unsigned char)*a)) a++;
        while (b > a && isspace((unsigned char)b[-1])) b--;
        char *s = malloc(b - a + 1); memcpy(s, a, b - a); s[b - a] = 0;
        char *p[3]; int k = 0; char *c = s;
        p[k++] = c; while ((c = strstr(c, ", "))) { *c = 0; c += 2; p[k++] = c; }
        for (char *q = p[0]; *q; q++) *q = *q == ' ' ? '_' : toupper((unsigned char)*q);
        size_t l0 = strlen(p[0]), l1 = strlen(p[1]), l2 = strlen(p[2]);
        char *r = malloc(l0 + l1 + l2 + 3), *w = r;
        memcpy(w, p[0], l0); w += l0; *w++ = ';'; memcpy(w, p[2], l2); w += l2; *w++ = ';'; memcpy(w, p[1], l1 + 1);
        if (r[0] == 'A') toplam += 3;
        if (strstr(r, "KAYA")) toplam += 5;
        toplam += l0 + l1 + l2 + 2 + atoi(p[1]);
        free(r); free(s);
    }
    printf("%ld\n", toplam);
}
