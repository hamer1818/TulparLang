# Adil dil karsilastirmasi — sonuclar

Uretildi: `benchmarks/fair/run.py` · 5 tekrar, en iyi deger · **dusuk = hizli** (ms).

Her satir ayni algoritmayi ayni veri yapisiyla kosar ve **ciktilar dogrulanir** — diller ayni sonucu basmazsa satir gecersiz sayilir.

## Olcum ortami

Sureler makineye baglidir: baska bir makinede uretilmis tablonun ms degerleriyle **dogrudan karsilastirilmaz**; ayni tablodaki oranlar okunur.

- Tarih: 2026-12-27 · Tulpar commit'i: `64cb3ec`
- Makine: Intel(R) Xeon(R) Processor, 4 cekirdek, 16 GB (sanal makine) · Linux 6.18.44-fc-v5796
- Araclar: Tulpar AOT: TulparLang 0.0.0-dev+g64cb3ec · C: gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 · C++: g++ (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 · Rust: rustc 1.100.1 (20ddd0171 2026-11-25) · Go: go version go1.27.5 linux/amd64 · C#: 10.0.116 · Java: openjdk 21.0.13.1 2026-11-17 · Node.js: v22.24.0 · Python: Python 3.13.18
- Tulpar `callfn` kod yerlesimine duyarlidir: ayni kod, yalniz adresleri kayinca 90-156 ms arasinda olculdu (2026-12-27, bu tur makinede). Tablodaki deger tek yerlesimdir; bir degisikligi `gerileme.py` ile yargilayin.

| Dil | intloop | fib | sieve | strcat | arrayiter | mandelbrot | matmul | nbody | hashmap | qsort | particles | callfn | parse |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| C (gcc -O2) | 184.3 | 4.0 | 34.9 | 67.7 | 16.4 | 203.3 | 102.9 | 130.2 | 271.3 | 80.7 | 81.4 | 132.1 | 97.6 |
| C++ (g++ -O2) | 184.3 | 3.9 | 35.5 | 34.2 | 22.2 | 203.4 | 104.6 | 130.1 | 945.0 | 82.3 | 82.0 | 131.6 | 114.7 |
| Rust (-O3) | 206.6 | 5.5 | 36.3 | 34.8 | 15.4 | 201.7 | 75.5 | 146.8 | 654.6 | 82.6 | 75.5 | 124.4 | 113.7 |
| Go | 184.7 | 9.8 | 33.8 | 69.2 | 16.8 | 208.6 | 159.5 | 203.7 | 780.8 | 82.5 | 109.2 | 151.0 | 330.7 |
| C# (.NET) | 212.9 | 30.6 | 56.3 | 51.6 | 38.8 | 226.9 | 250.9 | 345.8 | 506.1 | 178.3 | 110.0 | 165.4 | 326.4 |
| Java | 214.8 | 37.7 | 66.4 | 80.1 | 53.7 | 277.0 | 146.6 | 196.7 | 458.6 | 152.4 | 189.4 | 116.4 | 551.1 |
| Node.js | 608.8 | 36.5 | 64.1 | 266.4 | 46.1 | 239.0 | 351.7 | 273.7 | 1026.4 | 158.1 | 639.5 | 166.4 | 1362.6 |
| Python | 3454.0 | 191.2 | 739.2 | 280.2 | 506.0 | 16600.8 | 22055.7 | 10468.0 | 848.3 | 1963.2 | 8141.1 | 1943.4 | 1151.1 |
| Tulpar AOT | 190.2 | 1.3 | 35.0 | 18.8 | 9.6 | 205.7 | 84.5 | 130.7 | 351.4 | 82.0 | 93.2 | 93.8 | 104.6 |

## Tepe bellek (MB, rsswrap ile ayri bir kosumda ru_maxrss)

Dusuk = az bellek. Sure ile ayni kosumdan olculur.

| Dil | intloop | fib | sieve | strcat | arrayiter | mandelbrot | matmul | nbody | hashmap | qsort | particles | callfn | parse |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| C (gcc -O2) | 1.6 | 1.6 | 20.3 | 9.1 | 39.5 | 1.6 | 11.1 | 2.0 | 64.3 | 5.5 | 32.5 | 1.6 | 29.9 |
| C++ (g++ -O2) | 1.6 | 1.6 | 22.3 | 10.9 | 41.3 | 1.6 | 12.6 | 2.0 | 75.5 | 7.1 | 33.7 | 1.6 | 33.4 |
| Rust (-O3) | 2.2 | 2.2 | 21.1 | 9.6 | 40.1 | 2.0 | 11.4 | 2.2 | 129.0 | 5.8 | 32.5 | 2.1 | 30.2 |
| Go | 1.9 | 1.9 | 21.1 | 19.6 | 40.3 | 1.8 | 11.3 | 1.7 | 93.6 | 6.2 | 32.8 | 1.9 | 115.4 |
| C# (.NET) | 25.2 | 24.4 | 44.4 | 58.1 | 63.3 | 25.2 | 34.9 | 25.5 | 240.3 | 32.0 | 56.1 | 25.2 | 380.5 |
| Java | 41.5 | 41.2 | 60.2 | 69.8 | 80.2 | 41.0 | 51.2 | 42.3 | 218.9 | 46.7 | 91.9 | 42.1 | 439.4 |
| Node.js | 41.1 | 38.7 | 58.7 | 193.4 | 78.7 | 41.4 | 51.6 | 41.5 | 129.9 | 46.1 | 199.3 | 39.0 | 582.3 |
| Python | 11.1 | 11.1 | 48.9 | 140.8 | 202.0 | 11.1 | 58.1 | 11.3 | 116.9 | 49.4 | 202.5 | 11.1 | 307.1 |
| Tulpar AOT | 2.6 | 2.6 | 21.6 | 17.2 | 21.9 | 2.6 | 12.2 | 2.7 | 64.5 | 6.3 | 33.4 | 2.6 | 58.4 |

## Is yukleri ve cikti mutabakati

| Kiyas | BENCH_N | Ne olcer | Ortak cikti |
|---|---:|---|---|
| `intloop` | 50000000 | tamsayı aritmetiği (zincirleme bağımlılık) | `723378784` |
| `fib` | 32 | özyineleme (çağrı maliyeti) | `2178309` |
| `sieve` | 5000000 | dizi/bellek erişimi | `348513` |
| `strcat` | 2000000 | dizgi kurma + tarama | `7780000 2000000` |
| `arrayiter` | 5000000 | dizi yineleme (deyimsel uzunlukla) | `12499997500000` |
| `mandelbrot` | 2000 | kayan nokta aritmetigi (dizi YOK) | `97631088` |
| `matmul` | 640 | kayan nokta dizisi (depolama + bant genisligi) | `3027049920` |
| `nbody` | 3000000 | kayan nokta + kucuk dizi + sqrt | `-169019082` |
| `hashmap` | 1000000 | dizgi anahtarli sozluk: N ekleme + N arama | `1000000 499999500000` |
| `qsort` | 1000000 | elle hizli siralama (rastgele erisim + ozyineleme) | `0 500621 999999 735541235 0` |
| `particles` | 1000000 | struct dizisi uzerinde fizik adimi (50 adim) | `345506039590` |
| `callfn` | 20000000 | fonksiyon degeri tablosundan dolayli cagri | `336713` |
| `parse` | 5000000 | metin kur + bol + tamsayiya cevir | `5000000 249997500000` |

## Bos program taban cizgisi (ms)

Olctugumuz seyin ne kadari surec baslatma? Is yukleri bunu golgede birakacak kadar buyuk secildi.

| C (gcc -O2) | Python | Node.js | C++ (g++ -O2) | C# (.NET) | Tulpar AOT | Rust (-O3) | Go | Java |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 0.9 | 10.9 | 16.8 | 0.9 | 14.0 | 1.0 | 1.1 | 0.9 | 25.3 |

## Derleme suresi ve ikili boyutu (cekirdekler uzerinde ortanca)

| Dil | derleme (ms) | ikili (KB) | bos program ikilisi (KB) |
|---|---:|---:|---:|
| C (gcc -O2) | 79 | 16 | 15 |
| C++ (g++ -O2) | 170 | 16 | 15 |
| Rust (-O3) | 308 | 4391 | 4380 |
| Go | 200 | 2305 | 1852 |
| C# (.NET) | 1385 | 5 | — |
| Java | 386 | 1 | — |
| Node.js | — | — | — |
| Python | — | — | — |
| Tulpar AOT | 198 | 1321 | 1320 |

