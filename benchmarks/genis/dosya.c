#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 500000;
    char yol[512]; snprintf(yol, sizeof yol, "%s/genis_dosya_c.txt", getenv("BENCH_TMP"));
    FILE *f = fopen(yol, "w");
    for (long i = 0; i < n; i++) fprintf(f, "%s2026-01-%ld GET /urun/%ld %ld", i ? "\n" : "", 10 + i % 20, i % 500, i % 900);
    fclose(f); f = fopen(yol, "r");
    char *l = NULL; size_t cap = 0; long c = 0, sure = 0, hatali = 0;
    while (getline(&l, &cap, f) > 0) {
        char *sp = NULL; strtok_r(l, " \n", &sp); strtok_r(NULL, " \n", &sp); char *u = strtok_r(NULL, " \n", &sp), *s = strtok_r(NULL, " \n", &sp);
        c++; sure += atol(s); if (strncmp(u, "/urun/4", 7) == 0) hatali++;
    }
    fclose(f); remove(yol);
    printf("%ld %ld %ld\n", c, sure, hatali);
}
