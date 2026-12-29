#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static long tara(const char *t, long n) {
    long kelime = 0, unlu = 0, rakam = 0, satir = 0; int ic = 0;
    for (long i = 0; i < n; i++) {
        char c = t[i];
        if (c == ' ' || c == '\n' || c == ',') { ic = 0; if (c == '\n') satir++; }
        else {
            if (!ic) { kelime++; ic = 1; }
            if (c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u') unlu++;
            else if (c >= '0' && c <= '9') rakam++;
        }
    }
    return kelime * 7 + unlu * 5 + rakam * 3 + satir;
}
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 200;
    char *t = malloc(20000 * 48); long l = 0;
    for (int i = 0; i < 20000; i++) l += sprintf(t + l, "merhaba dunya, satir %d burada\n", i);
    long s = 0;
    for (long k = 0; k < n; k++) s = (s * 31 + tara(t, l) + k) % 1000000007;
    printf("%ld %ld\n", l, s);
}
