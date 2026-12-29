#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
int main(void) {
    const char *e = getenv("BENCH_N"); long n = e ? atol(e) : 0; if (n <= 0) n = 100000;
    const char *govde = "{\"id\":7,\"ad\":\"Ada Lovelace\",\"aktif\":true,\"bakiye\":1250.75,\"etiketler\":[\"admin\",\"editor\",\"kurucu\"],\"adres\":{\"sehir\":\"Ankara\",\"posta\":\"06100\",\"kat\":4},\"notlar\":[1,2,3,4,5,6,7,8]}";
    long toplam = 0;
    for (long i = 0; i < n; i++) {
        cJSON *o = cJSON_Parse(govde);
        cJSON_SetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "id"), (double)i);
        char *s = cJSON_PrintUnformatted(o);
        toplam += strlen(s) + cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(o, "etiketler"))
            + cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(o, "adres"), "kat")->valueint;
        free(s); cJSON_Delete(o);
    }
    printf("%ld\n", toplam);
}
