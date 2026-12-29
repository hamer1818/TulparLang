// cJSON (runtime/ altindaki ayni kutuphane): dinamik agac, ada gore arama.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 100;
    char *t = malloc(20000 * 96); long l = 0; t[l++] = '[';
    for (int i = 0; i < 20000; i++) l += sprintf(t + l, "%s{\"id\":%d,\"ad\":\"kisi%d\",\"yas\":%d,\"puan\":%d,\"sehir\":\"%s\"}", i ? "," : "", i, i % 97, i % 80, (i * 37) % 1000, i % 3 == 0 ? "ankara" : "izmir");
    t[l++] = ']'; t[l] = 0;
    cJSON *liste = cJSON_Parse(t); long toplam = 0, ankara = 0;
    for (long k = 0; k < n; k++) {
        cJSON *r;
        cJSON_ArrayForEach(r, liste) {
            if (strcmp(cJSON_GetObjectItemCaseSensitive(r, "sehir")->valuestring, "ankara") == 0) ankara++;
            if (cJSON_GetObjectItemCaseSensitive(r, "yas")->valueint > 18)
                toplam += cJSON_GetObjectItemCaseSensitive(r, "puan")->valueint + cJSON_GetObjectItemCaseSensitive(r, "id")->valueint % 10;
        }
    }
    printf("%d %ld %ld\n", cJSON_GetArraySize(liste), toplam, ankara);
}
