# Changelog

All notable changes to TulparLang are documented here. The format is based on
[Keep a Changelog](https://keepachangelog.com/), and the project follows
[Semantic Versioning](https://semver.org/): MAJOR for breaking
language/stdlib/ABI changes, MINOR for backwards-compatible features, PATCH for
fixes. Since 2026-09-21 a release is minted **automatically on every merge to
`main`** (PATCH by default; write `Surum: minor` / `Surum: major` in the PR to
ask for a bigger step) — see [RELEASING.md](RELEASING.md); a hand-pushed `v*`
tag still works;
`tulpar --version` reports the tag at release time and `git describe`
(e.g. `v3.37.16-4-gabc1234`) otherwise.

## [Unreleased]

### Hızlandı — gündelik kalıplar (metin ekleme, `a[i] += e`, `d[i][j]`, sayı↔metin, sözlük, `map`/`filter`)

- Program düzeyinde ya da `var` ile bildirilen metne ekleme (`s = s + x`) artık yerinde büyüyor: 20 bin ekleme
  1035 → 2 ms, 2,5 GB → 3,5 MB. Eskiden yalnız fonksiyon içindeki `str` böyleydi.
- `a[i] += e`, `a[i]++`, `d[i][j] += e` her turda runtime çağrısı yapıyordu; artık `a[i] = a[i] + e` kadar hızlı
  (sayaç dizisi 215 → 32 ms). Dizgi elemanda birleştirme ve hata davranışı aynı.
- `int[][]` / `float[][]` okuması ~2 kat, `t[i] == u[j]` karşılaştırması ~1,5 kat, büyük `json` sözlüğü %25'e kadar,
  `map`/`filter`/`reduce` 1,7 kat hızlı.
- `toString(float)` ve `toFloat(metin)` 18 kat, `toJson` 2 kat hızlı; yazılan metin ve okunan değer bit bit aynı.
- İç içe dizi döngüleri: `for k` içinde değişmeyen satır (`d[i]`) bir kez çözülüyor; yalnız okuyan döngüde `d[k][j]` de
  denetimi tur başında yapılarak doğrudan okunuyor (matris çarpımı 117 → 56 ms, `lcs` 206 → 135 ms).
- Lambda verilen `map` / `filter` / `reduce` sayı dizisinde çağrısız satır içi döngü (2,5 kat). `sort(d, (a, b) => a.yas - b.yas)`
  gibi alan karşılaştıran sıralama alanı eleman başına bir kez okuyor (5,6 kat); karşılaştırıcısız `sort(int[])` ve
  `sort(str[])` 3,7 kat hızlı. Sıra (kararlılık dahil) ve hatalar aynı.
- `d[toString(i)]`, `d["" + i]` ve `contains(d, toString(i))` (ve yalnız anahtar olarak okunan `str k = toString(i)`) anahtar
  metnini kurmadan arıyor: tamsayı anahtarlı sözlük 3-5 kat hızlı.
- `push` eden döngüde `int[]` okuması ve `push` satır içi; `for (v in d)` ve `return` içeren döngüler de (grafik gezme 1,3-1,7 kat).
  Döngüde değişmeyen metnin harfleri uzunluğu her turda yeniden okumuyor.
- `map` / `filter` / `reduce` zinciri, lambda'lar yan etkisizse ara dizi kurmuyor (1,5 kat hızlı, 143 → 83 MB).
- `"a" + i + "b" + x` gibi en az üç parçalı birleştirme tek ayırma yapıyor (metin üreten döngüler 1,2 kat).
- Döngüde kurulup bırakılan küçük dizi ve nesnelerin belleği yeniden kullanılıyor (`TULPAR_NO_HAVUZ=1` kapatır).
- Yeni kıyas takımı `benchmarks/genis` (26 gündelik kalıp; Tulpar, C, Rust, Go). Kapılar:
  `tests/gundelik_kaliplar.test.tpr`, `tests/gundelik_rastgele.py`, `tests/eleman_acilim_rastgele.py`,
  `tests/float_metin.sh`, `tests/dongu_surum_rastgele.py`, `tests/havuz_omru.py`, `tests/sozluk_sayi_rastgele.py`.

### Düzeltildi — `toString(kap) + f()` sırası

- `f` kabı değiştiriyorsa metin değişiklikten **sonra** alınıyordu (`toString(a) + ekle(a)`); artık soldan sağa.

### Düzeltildi — bellek güvenliği

Bunların hepsi eskiden programı çökertiyor ya da belleği sessizce bozuyordu; artık doğru sonuç ya da yakalanabilir hata
veriyor (SPEC 8.2).

- Kendini içeren (`a["ben"] = a`) ya da çok derin iç içe bir değeri global'e atamak, `persist` etmek veya thread'e geçirmek.
- Adı C kitaplığındakiyle aynı olan `int` fonksiyonlar (`func malloc(int a, int b): int`, `strlen`, `strtod`, `printf` …).
- `call(ad)`: ad veriden geliyorsa süreçteki herhangi bir C fonksiyonu çağrılabiliyordu (`call("abort")`). Artık yalnız
  Tulpar fonksiyonu bulunur.
- Dev boylar: `repeat`, `array_fill`, `range`, `replace`, `join`, `fit_width`, `sb_append` ve `+`.
- Bırakılmış, uydurma ya da başka türden `StringBuilder` / mutex / thread / TLS tutamacı.
- Aynı global diziye, `json`'a, struct dizisine ya da `StringBuilder`'a iki thread'den kilitsiz yazmak. Program artık
  çökmüyor; `push` ve yeni anahtar kaybolmuyor. Güncelleme sırası yine tanımsız: `g["n"]++` için kilit gerekir. SPEC 9.
- Mutex'le korunsa bile: bir thread'in, `fromJson(..)` / `split(..)` ile kurulmuş bir global'e yazdığı değer, thread bitince
  geçersiz kalıyordu.
- `tls_recv` beklerken başka bir thread'in `tls_close` çağırması.
- Bellek yetmediğinde büyüyen `json` nesnesi; artık yakalanabilir hata.
- `randint(0, -1)`. **Davranış değişikliği:** `alt > ust` artık hata; eskiden aralık dışı sayı dönüyordu. Geniş aralıkta
  da bütün değerler gelebilir.
- `async` fonksiyonda derin özyineleme komşu belleği eziyordu. Yığın taşması artık her yerde (ana akış, thread, `async`)
  mesajla bitiyor; Linux ve macOS.
- Aynı parçayı çok kez içeren değer (40 kez `a = [a, a]`): global'e atama / `persist` parçayı göründüğü her yerde yeniden
  kopyalıyor, bellek bitince çöküyordu. Kopyada bellek yetmezliği de artık yakalanabilir hata. **Davranış değişikliği:**
  `g = [x, x]` kopyasında iki öğe artık aynı nesne (yerel değer ve `clone` gibi); eskiden ayrılıyorlardı.

**Davranış değişikliği:** `toJson` 20 kattan derin değerin içine sessizce `"<max_depth>"` yazıyordu; artık 512 kata kadar
yazıyor, fazlası ve kendini içeren değer hata.

İçinde NUL baytı olan dizgilerde `==`, sıralama, `contains`, `indexOf`, `count`, `startsWith`, `endsWith` ve `replace` artık
metnin tamamına bakıyor; dizgi sabitiyle karşılaştırma (`x == "ab"`) da öyle.

`==` çok paylaşımlı değerde (40 kez `a = [a, a]`) bitmiyordu; artık her çifte bir kez bakıyor.

Kapılar: `tests/guvenlik.test.tpr`, `tests/libc_adlari.test.tpr`, `tests/yigin_tasmasi.sh`, `tests/yaris_bellek.sh`.

### Eklendi — veri yarışı denetimi

- Derleyici, iki thread'in ortak bir mutex olmadan eriştiği ve en az birinin yazdığı global'i uyarıyor (`DATA RACE`;
  `--strict` ile hata). Aynı işçinin iki kopyası, `push`/`pop`/`sort`, eleman ve alan yazma, iç içe çağrılar, modül
  fonksiyonları ve `serve(port, n)` / `listen_pool` ile çok thread'de koşan Wings işleyicileri dahil. Eskiden yalnız işçide
  atanıp ana akışta okunan global uyarılıyordu. SPEC 9; kapı `tests/yaris_denetimi.sh`.
- Wings: `listen_pool` / `listen_async` altında bir isteğin başlaması, başka bir thread'in süren akış yanıtını hatalı
  sonlandırabiliyordu.

### Düzeltildi — `clone` ve sayı olmayanda `++`

- **Davranış değişikliği:** `clone(v)` artık her kattaki dizi, `json` nesnesi ve struct'ı kopyalıyor. Eskiden
  `b = clone(a); b[0] = 99` dizide `a`'yı da değiştiriyordu; `json` nesnesinin içindeki dizi ve nesneler de paylaşılıyordu.
- **Davranış değişikliği:** dizgi, dizi ya da nesne tutan bir yerde `++` / `--` yakalanabilir hata veriyor. Eskiden
  `g["n"]++` değerin yerine `981202545` gibi anlamsız bir sayı yazıyordu.
- Kapı: `tests/clone_derin.test.tpr`; SPEC 8.1.

### Düzeltildi — çok bağlantıda uzun ilk bekleme

- `evented_workers(n)` ile çalışan sunucu, işçiler doluyken yeni bağlantıları tur başına tek tek alıyordu; aynı anda gelen
  1000 bağlantının sonuncusu büyük yanıtta ~1,5 sn bekliyordu. Artık ~0,25 sn. Toplam hız aynı; ağır istekler işçilere
  eskisi gibi dağılıyor.

### Düzeltildi — dizi ve `json` nesnesinde `==`

- **Davranış değişikliği:** `==` / `!=` artık iki diziyi ve iki `json` nesnesini içerikleriyle karşılaştırıyor. Eskiden
  `a == a` bile uyarısız `false`, `a != a` `true` idi. Kural struct'ınkiyle aynı ve özyinelemeli; `contains` ve `indexOf`
  da iç içe dizi/nesneyi buluyor. 5 milyonluk iki `int[]` ~2 ms'de karşılaştırılıyor.
- Kapı: `tests/dizi_esitlik.test.tpr`; SPEC 8.1'de tanımlandı.

### Hızlandı — küçük `json` nesneleri

- `{"x": i, "y": j}` gibi sabit anahtarlı literaller artık tek bellek ayırmasıyla kuruluyor, `p["x"]` arama yapmadan
  okunuyor; nesne bulunduğu yerden dışarı çıkmıyorsa hiç ayrılmıyor. Ölçülen programların çoğunda 3–7 kat, dışarı çıkmayan
  nesnede 20 kat hızlı; saklanan nesneler 2,6–5 kat az yer tutuyor. Anlam değişmedi; `fromJson`'dan gelen ya da
  boş `{}`'e eklenerek kurulan nesnelerde hız eskisi gibi.

### Hızlandı — `bool[]`

- Bütün elemanları `bool` olan diziler eleman başına 16 yerine 1 bayt tutuyor, okuma/yazma/`push` satır içi. 5M'lik
  elek 284 → 41 ms (C: 33 ms), bellek 79 → 8 MB. `bool[]` alan özyineli fonksiyonlar (DFS) ~2 kat hızlı. Anlam
  değişmedi: `bool` olmayan bir değer yazılan dizi eskisi gibi karışık olur. Kapatma: `TULPAR_NO_BOOL_DIZI=1`.

### Hızlandı — metni harf harf gezmek

- `t[i]`, `ord(t[i])`, `ord(t, i)`, `t[i] == "x"`, `c >= "a"`, `for (c in t)`, `length(t)` ve `chr(k)` artık runtime
  çağrısı değil. Harf başına 5–31 ns'den 0,6–1,7 ns'ye indi (Xeon 2.3 GHz sanal makine). Anlam değişmedi; `str` olarak
  bildirilmiş adlarda çalışır, `var t` gezilirken eski yol sürer.
- Tek harflik `substring(t, i, i + 1)` artık bellek ayırmıyor.

### Hızlandı — Wings istekleri de toplu okuyor

- Linux'ta `listen_evented` aynı anda hazır olan bağlantıların isteklerini tek `io_uring` çağrısıyla okuyor; başlık
  araması, istemci adresi ve log saati de ucuzladı. `/ping` 271k → 313k RPS, 200 bağlantıda 302k → 365k; Node
  cluster'ın 1,8–2,4 katı (4 vCPU, log kapalı). Kapatma yine `TULPAR_HTTP_URING=0`.

### Düzeltildi — Linux 5.4/5.5'te Wings bağlantı kesiyordu

- Bu çekirdekler (ör. Ubuntu 20.04) `io_uring` açıyor ama toplu gönderimi bilmiyor; v3.56.8'den beri `listen_evented`
  aynı anda gelen istekleri yanıtsız kapatabiliyordu. Artık orada eski yol koşuyor.

### Düzeltildi — ardışık istekte gövde sınırı

- Aynı bağlantıda yanıt beklemeden art arda gönderilen (pipelined) isteklerin ikincisinde `max_body` denetlenmiyordu:
  sınırı aşan gövde 413 yerine işleniyordu.

### Düzeltildi — uyarısız yanlış sonuç veren yazımlar

- JSON'dan gelen dizgi ham `int` hedefe yazılınca bellek adresi basılıyordu (`int x = j["n"]`); artık yakalanabilir hata.
- `"5" * 2`, `[1] - [1]`, `"5" > 3`, `[1] + [2]`, `max("a", "b")` sessizce 0, `false`, dizgi ya da çöp veriyordu; artık
  hata. `1 + true` 0 yerine 2: `adet += x > 3` doğru sayıyor. Tipi belli olanlarda `[typecheck]` de uyarıyor.
- `xs.length` sessizce 0 okunuyordu (döngü hiç dönmüyordu); artık hata ve `len(x)` önerisi.
- `str s; s += "a"` `"0a"` veriyordu; `str` artık boş dizgiyle başlıyor. Yazılmamış `str`/dizi struct alanı `""`/`[]`.
- Adlı fonksiyon değeri `fn(x)` diye çağrılınca ("kapanış" sanılıp) hata veriyor, `int a; a()` çöküyordu.
- `range(1, 4)` `[0]` veriyordu; `range(baş, son[, adım])` eklendi.
- Hiç fonksiyonu olmayan bir program gömülü modül import edince derleyici çökebiliyordu (`import "orm"`).
- `push` dizi olmayan değerde sessizce kayboluyordu; eksik argüman (`carp(3)`) uyarı vermiyordu.

### Hızlandı — Wings yanıtları toplu gönderiyor

- Linux'ta `listen_evented` keep-alive yanıtlarını tur sonunda tek `io_uring` çağrısıyla gönderiyor: `/ping`
  234k → 297k RPS, p99,9 1,08 → 0,88 ms, Node cluster'ın 1,34 → 1,70 katı (4 vCPU, log kapalı).
- io_uring kapalıysa (Docker'ın varsayılan profili, eski çekirdek) ve macOS/Windows'ta davranış eskisi gibi.
  Kapatma: `TULPAR_HTTP_URING=0`. Kapı: `tests/wings_toplu_gonderim_smoke.py`.

### Eklendi — veri taşıyan enum

- `enum Sekil { Daire(float r), Dik(float en, float boy), Nokta }`: `Sekil.Daire(2.0)` ile kurulur, `match` ile açılır.
  Kendini içeren enum, iç içe desen, modülden kullanım, `print` (`Sekil.Daire(2)`) ve `toJson` dahil.
- Karşılanmayan üye derleme hatası. Eski (tamsayı) enum'lar aynen çalışıyor.
- `match` artık struct öznesini belleğe kopyalamıyor (bütün kollar o struct'ın deseniyse).

### Düzeltildi — kutulu struct döndüren çağrı argüman olunca

- `str`/`json` alanlı struct için `f(mk())` parametreyi sessizce 0 okuyordu.

### Hızlandı — büyük sözlükler

- Büyük `json` sözlüğünün tabloları Linux'ta 2 MB'lık sayfalar istiyor, anahtar karşılaştırması satır içi. 1 milyon
  dizgi anahtarlı ekleme + arama (`benchmarks/fair/hashmap`) aynı makinede 280 → 187 ms, C 237 ms; bellek aynı (66 MB).

### Eklendi — dosya ve klasör işlevleri

- `delete_file`, `delete_dir` (yalnız boş), `delete_tree`, `move_file`, `copy_file`, `list_dir`, `is_dir`, `is_file`,
  `file_size`, `file_mtime`, `current_dir`, `temp_dir`. Linux, macOS ve Windows'ta aynı sözleşme: hata `false` / `-1` / `null`.
- Başka dillerin adları (`unlink`, `rename`, `mkdir`, `listdir`, …) derleme hatasında Tulpar karşılığını söylüyor.

### Hızlandı — karşılaştırıcılı `sort`

- 1 milyon `int`, `(a, b) => a - b`: 243 → 74 ms (C `qsort` 101 ms); adlı tipli işlevle 267 → 66 ms.
- 1 milyon struct, `P[]` üzerinde `(a, b) => a.x - b.x`: 3000 → 96 ms (C 161 ms).
- Aynı yol adlı karşılaştırıcıda da: `sort(ps, yasa_gore)`.

### Eklendi — döngüde kendiliğinden bellek geri alma

- Turda kurulan geçici dizgi, dizi ve nesneler her turda bırakılıyor; `@frame` yazmak gerekmiyor.
  2 milyon küçük nesne kuran döngü: 666 → 13 MB, 388 → 187 ms (aynı makinede C 93 ms).
- Dışarıdaki listeye ya da sözlüğe nesne ekleyen döngüde de geçiciler bırakılıyor, eklenen nesne paylaşılıyor.
  1 milyon satırdan 10 binini saklayan döngü: 525 → 13 MB, 313 → 127 ms (C 155 ms).
- `push(liste, p)` sonrası `p` üzerindeki değişiklik, `p` `fromJson` / `split` / `keys` sonucuysa listede görünmüyordu;
  artık `{...}` ile kurulan nesne gibi paylaşılıyor.
- Döngüde `s = s + x` / `s += x` ile büyüyen metin yerinde büyüyor; her eklemede baştan kopyalanmıyor.
  20 bin satır ekleyen program: 2132 → 1,4 ms (C 1,6 ms), 6,4 GB → 13 MB'ın altı.
- Kapatma: `TULPAR_NO_DONGU_GERI=1`, metin için `TULPAR_NO_METIN_TAMPON=1`.

### Düzeltildi — bozuk JSON, uzun girdi satırı

- **`fromJson("[}")` belleği bitene kadar büyüyordu**; `[[[[…` yığını taşırıyordu. HTTP gövdesi de bu yoldan geçtiği için
  tek bir bozuk istek sunucuyu düşürebilirdi. Artık okunabilen kısım dönüyor, iç içelik sınırı 512.
- `input()` 1023 karakterden uzun satırı sessizce kesip kalanını sonraki `input()`'a veriyordu; artık satırın tamamı.
- `ord("a")` ikinci argüman olmadan da çalışıyor (ilk bayt).

### Eklendi — yapay zeka yazım ölçümü (`benchmarks/ai/`)

- 12 görev, Tulpar ve Rust için aynı istem ve gizli testler: ilk denemede geçme, derleme kabulü, belirteç, maliyet.

### Eklendi — varsayılan parametreler

- `func bagla(str adres, int port = 80, json ayar = {})`. Değer sabit olmalı ve her çağrıda yeniden kuruluyor; `[]` ve
  `{}` çağrılar arasında paylaşılmıyor. Yöntem, içe aktarılan modül, `call`, `thread_create` ve `async` dahil.
- Zorunlu argümanı atlamak `[typecheck]` uyarısı (`--strict` ile hata).

### Düzeltildi — aynı adlı yerel kapanış

- `var f = (x) => ...` yereli, aynı adlı tamsayı fonksiyonunu sayısal ifadede gölgelemiyordu: `int z = f(4)` üst
  düzeydeki `f`yi çağırıyordu.

### Eklendi — `sort`, `map`, `filter`, `reduce`

- `sort(dizi)` yerinde ve artan; `sort(dizi, (a, b) => a - b)` kararlı, karşılaştırıcı sayı ya da `bool` döndürür.
  `map` / `filter` yeni dizi, `reduce(dizi, fn, ilk)` tek değer. Yöntem olarak da yazılır: `d.filter(f).map(g)`.
- Tipli, `json` ve struct dizilerinde çalışır; struct dizisi karşılaştırıcı ister.
- Aynı adlı kendi fonksiyonunuz varsa o kullanılır (gölgeleme uyarısıyla).
- `map(xs, upper)` gibi yerleşik işlevi değer olarak geçirmek artık nasıl sarılacağını söyleyen bir hata veriyor.

### Eklendi — çalışma zamanı hatasında satır numarası

- Yakalanmayan hata artık yerini basıyor: `Uncaught Exception: ... Division by zero` + `  --> app.tpr:12`. Dizi/json
  sınırı, sıfıra bölme, struct dizisi ve `throw` için; içe aktarılan modülde modülün kendi dosyası.
- Hız etkisi yok: 13 programın hiçbirinde gerileme ölçülmedi (en büyük fark %1,8, eşik %8).
- İş parçacığı açmış programda satır basılmaz (yarış yanlış satır verebilirdi).

### Eklendi — `tulpar check --json`

- Programı çalıştırmadan bütün tanılar (ayrıştırma, tip, kod üretimi) tek JSON nesnesinde: önem, dosya, satır, sütun,
  mesaj, ipucu, kaynak satırı. `--strict` tip uyarılarını hata sayar; çıkış kodu 0 / 1 / 2.
- `println`, `parseInt`, `append` gibi başka dillerden gelen adlarda hata Tulpar karşılığını söylüyor.
- Yalnız Türkçe basılan kod üretimi hataları artık sistem diline uyuyor.

### Düzeltildi

- **Bulunamayan `import` artık derleme hatası.** Mesaj basılıp program yine de çalışıyor, çıkış kodu 0 dönüyordu.
- `printf(...)` gibi çalışma zamanının iç C adlarını çağırmak çöküyordu; artık "fonksiyon bulunamadı" hatası.
- Kapanmayan dizgi açıldığı satırla bildiriliyor (eskiden yalnız "Expected ';'").

### Eklendi — yapay zeka kılavuzu: `tulpar guide`

- Tek sayfada dil: iş akışı, sözdizimi, sık yapılan yanlışlar, dilde **olmayan** özelliklerin karşılığı, ayrılmış Türkçe
  kelimeler (`docs/AI_GUIDE.md`, İngilizce). Derleyiciye gömülü, kurulu sürümle hep aynı.
- Kılavuzdaki her örnek test paketinde derlenip çalıştırılıyor (`tests/spec_ornekleri.py`).

### Düzeltildi — olmayan struct alanı sessizce geçiyordu

- Üst düzeyde `P p = { x: 10, zz: 5 };` gibi fazladan alanlı bir literal doğru alanları da bozuyordu (`p.x` 10 yerine 4).
  `p.zz = 3` ise sessizce kayboluyordu. İkisini de `--strict` bile söylemiyordu.
- Artık derleme hatası: `struct 'P' has no field 'zz'`, struct'ın alan listesiyle. Dizgi/dizi alanlı struct'ta literal hata,
  `k.zz` okuma/yazması `[typecheck]` uyarısı (`--strict` ile hata). **Olmayan alana yazan program artık derlenmez.**
- Yeni uyarı: dönüş tipi yazılmış ama her yolu `return` / `throw` / `exit()` ile bitmeyen fonksiyon (`--strict` ile hata).

### Düzeltildi — `evented_workers(n)`: eşzamanlı istekler aynı işçide birikiyordu

- İsteği henüz gelmemiş bir bağlantıyı alan işçi sonraki bağlantıları da alabiliyor, istekleri sırayla işlerken diğer
  işçiler boş kalıyordu (4 işçide 4 CPU yoğun istek yer yer 3–4 kat sürüyordu). Artık boşta olan işçilere dağılıyor;
  ölçülen verim değişmedi.
- Linux'ta çok işçili modda bağlantı, istemci ilk baytı gönderince kabul edilir (`TCP_DEFER_ACCEPT`).
- `tests/wings_yazma_smoke.py` dağılımı doğrudan ölçüyor; CI'da yaklaşık 20'de 1 görülen kırmızının sebebi buydu.

### Hızlandı — Wings istek yolu ve Linux'ta `try`

- Çok çekirdekli Wings (`evented_workers(4)` + `listen_evented`) Node cluster'ı geçti: 0,95× → 1,21–1,23× (erişim logu
  açık), log kapalıyken 1,33–1,43× (4 vCPU, 50 bağlantı). İstek başına sistem çağrısı 8'den 2,4'e indi. Kaynak kodda
  değişiklik gerekmez, log biçimi aynı.
- `listen_evented`'de log satırları olay döngüsünün tur sonunda topluca yazılır (sunucu beklemeye geçmeden önce).
- Linux'ta `try` artık sistem çağrısı yapmıyor: 5M `try` 444 → 29 ms.
- `benchmarks/http_vs_node.sh`: `evented_workers` çifti, log kapalı çift ve aç kalan bağlantı sayısı (`ac`).
- Kapı: `tests/wings_istek_yolu_smoke.py`.

### Düzeltildi — Windows'ta ondalık ayracı virgül olan bölge ayarı

- Türkçe Windows'ta (ayraç virgül) ondalık sabitler sessizce kesiliyordu: `0.35` → `0`, `9.5` → `9`, `1.0e-3` → `1`.
  Derleme hata vermiyordu; o makinede derlenen Android APK'leri de etkileniyordu. Çalışma zamanında `toFloat("2.75")` 2,
  `print(9.5)` ise `9,5` veriyordu. Artık ayraç bölge ayarından bağımsız olarak nokta.
- Etkilenen bir makinede daha önce derlenmiş programları yeniden derleyin.
- Kapı: `tests/ondalik_ayraci.sh`; Windows CI'ı onu `tr-TR` bölge ayarıyla da koşar.

### Eklendi — `tulpar analyze`: tipi yazılmamış struct dizisi önerisi

- `var ps = []` (ya da `json` / `array`) yalnız bir struct tutuyorsa `tulpar analyze` artık `P[] ps` yazmayı öneriyor:
  tipsiz dizide her eleman ayrı bir nesne ve alan erişimi onlarca kat yavaş. Dizi fonksiyonlardan geçiyorsa birlikte
  tiplenmesi gereken parametre, dönüş tipi ve değişkenler de satır numarasıyla yazılıyor.
- Tipi yazmak programın davranışını değiştirecekse öneri çıkmaz. Derleyici diziyi kendisi çevirmez; çıkış kodu aynı.
- Kapı: `tests/struct_dizi_oneri.sh`.

### Hızlandı — üst düzeyde sabit boyla kurulan `float[]` (N-cisim)

- `float[] x = array_fill(5, 0.0);` ya da `float[] k = [0.5, 1.0];` programda yalnız `x[i]` okuma, kesin ondalık değer
  yazma, `len`, `print` ve `toString` ile kullanılıyorsa artık C'nin `static double x[5]`i gibi sabit bellekte duruyor:
  erişimde dizi biçimi sınanmıyor. `benchmarks/fair/nbody`: 155 → 134 ms (gcc 132, clang 140). Kaynak kodda değişiklik
  gerekmez, sonuç ve hatalar aynı.
- Dizi bir fonksiyona argüman geçiyorsa, `push` / yeniden atama / `for (v in x)` / `x[i]++` varsa ya da türü kesin
  olmayan bir değer yazılıyorsa (`x[0] = 1`, `x[0] = parametre`) eski yol çalışır.
- Kapatma: `TULPAR_NO_SABIT_DIZI=1` (derlerken); `--debug`'da zaten kapalı.
- Kapı: `tests/sabit_dizi.test.tpr`, `tests/sabit_dizi.sh`.

### Düzeltildi — ondalık elemanda `a[i]++` / `a[i]--`

- `float[] a = [1.5]; a[0]++;` (ve `json` alanında `j["n"]++`) sayının bit desenini artırıp 4609434218613702657 gibi
  bir tamsayı yazıyordu. Artık 2.5.

### Hızlandı — `push`, `[5, 3]`, `range` ve `fromJson` ile kurulan sayı dizileri

- Bu diziler artık eleman başına 16 yerine 4 bayt (32 bite sığan int) ya da 8 bayt (büyük int, float) tutuyor ve
  `array_fill` ile kurulanlarla aynı hızlı yollara giriyor. Ölçülen: float literalle güncelleme 90 → 11 ms, `push` +
  toplam 103 → 35 ms (155 → 41 MB), `push` + quicksort 77 → 38 ms, `fromJson` + toplam 84 → 69 ms.
- Kaynak kodda değişiklik gerekmez, sonuç aynı. Diziye sonradan başka türden bir değer yazılırsa (`push(a, "x")`) dizi
  kendiliğinden eski biçime döner; eleman türleri korunur.
- `push(a, <sayı>)` satır içi; dizi literalleri tek çağrıyla kuruluyor.
- Kapatma: `TULPAR_NO_SAYI_DIZI=1` (çalıştırırken), `TULPAR_NO_PUSH_SATIRICI=1` (derlerken).
- Kapı: `tests/sayi_dizisi.test.tpr`, `tests/sayi_dizisi.sh`.

### Hızlandı — `int[]` alan fonksiyonlar (sıralama, ikili arama)

- `int[]` parametreli fonksiyon dizinin biçimini değiştiremiyorsa biçim yalnız girişte sınanıyor; içeride her erişimde tek
  sınır denetimi kalıyor. `benchmarks/fair/qsort`: 101 → 83 ms (C 81). Aynı makinede ekleme sıralaması 147 → 39,
  kabarcık 62 → 20, yığın 55 → 21, ikili arama 65 → 21 ms. Kaynak kodda değişiklik gerekmez, sonuç ve hatalar aynı.
- Dizinin değerleri 32 bite sığıyor olmalı. Gövdede `push`, `print`, başka diziye yazma ya da 32 bite sığdığı belli olmayan bir yazma
  (`a[i] = a[i] * 3`) varsa da eski yol.
- Kapatma: `TULPAR_NO_SABIT_SEKIL=1` (derlerken); `--debug`'da zaten kapalı.
- Kapı: `tests/sabit_sekil.test.tpr`, `tests/sabit_sekil.sh`.

### Hızlandı — `split` + `toInt`: parça dizgileri kurulmuyor

- `array p = split(s, ",")` sonrası `p` yalnız `len(p)`, `toInt(p[i])`, `toFloat(p[i])`, `len(p[i])`, `p[i] == "..."` ile
  okunuyorsa parçalar dizgi olarak kurulmaz, yalnız konumları tutulur. `benchmarks/fair/parse` (5M sayı): 160 → 96 ms,
  183 → 58 MB; C 96 ms, 29 MB. Kaynak kodda değişiklik gerekmez, sonuç aynı.
- Başka her kullanım (`print(p)`, `push`, `for (x in p)`, bir fonksiyona vermek...) bugünkü diziyi kurar.
- Kapatma: `TULPAR_NO_DILIM=1` (derlerken); `--debug`'da zaten kapalı.
- Kapı: `tests/split_dilim.test.tpr`, `tests/split_toplu.sh` 3. ayak.

### Düzeltildi — struct `==`, eksik struct argümanı, çok parametreli thread işçisi

- **Davranış değişikliği:** struct `==` / `!=` artık alanları karşılaştırıyor. Eskiden `a == a` bile uyarısız `false` idi.
  Dizgi, dizi ve iç içe struct alanları içerikle; `contains` / `indexOf` da struct buluyor (SPEC 8.1). Yalnız
  `int`/`float`/`bool` alanlı struct'ta karşılaştırma yerinde yapılır, bellek ayırmaz.
- Farklı struct tiplerini ya da struct ile skaleri karşılaştırmak typecheck uyarısı veriyor (sonuç sabit).
- Eksik bırakılan struct argümanı sıfır struct; eskiden 3. alandan sonrası yığın çöpüydü.
- `thread_create(isci, x)`: birden çok parametreli işçi çökmüyor, eksik parametreler `null` (`call()` ile aynı). Tam tipli
  çok parametreli işçi (`func f(int a, int b): int`) artık derleme hatası değil.
- Kapı: `tests/struct_esitlik.test.tpr`, `tests/typeinfer/{pass/34,fail/42}`.

### Düzeltildi — `async` fonksiyon ve `thread_create` işçisinde struct parametre/dönüş

- `async func t(P p)` parametreyi **çöp** okuyordu (`3` yerine `139938624438276`), hata vermeden 0 koduyla çıkarak; işçisi struct
  alan `thread_create(isci, p)` de öyle. Yalnız `int`/`float`/`bool` alanlı struct'lar etkileniyordu.
- `async func mk(): P` sonucu bozuyordu: `await` sonrası alan okuma hatası, 4 alanlı struct'ta SIGSEGV.
- `P[] d = [await mk()]`, `push(d, await mk())` artık derlenir; `await mk()` sonucunun struct tipi biliniyor.
- Üst düzeyde `P z = await ...`, `P z = kosul ? a : b`, `P z = match ...` alanlara çöp yazıyordu.
- Async çağrıda eksik argüman, doğrudan çağrıdaki gibi `0` (çöp işaretçi okunuyordu).
- Kapı: `tests/async_struct.test.tpr`.

### Düzeltildi — `for-in` ve `try`/`catch`/`finally` gövdeleri tip denetiminde

- Denetleyici bu gövdeleri hiç gezmiyordu: `for (x in a) { int n = "s"; }` uyarısız geçiyordu. Artık düz blok gibi
  denetleniyor; `--strict` ile derlenen bir programda yeni hatalar görünebilir. Üretilen kod değişmedi.
- Döngü değişkeni dizinin eleman tipini taşıyor (`["a"]` → `str`, `var` ile aynı kural: sonradan başka tipte değer
  atamak uyarıdır); eleman tipi bilinmiyorsa ve `catch` değişkeninde tip yok, denetim de yok.

### Düzeltildi — struct parametreyi yakalayan kapanış süreci çökertiyordu

- `func t(P p) { var f = () => p.x; print(f()); }` SIGSEGV (139) ile düşüyor ya da sessizce `0` veriyordu: `int`/`float`/
  `bool` alanlı struct parametre yakalanmıyor, kapanış başka fonksiyonun yığınını okuyordu.
- Yakalanan struct (parametre, lambda parametresi, yerel) artık yakalanmayanla aynı davranır. Yakalanan **yerelde** bunlar
  yanlıştı: `P b = a` ve `a = b` kopya değil takma addı; `v.a = 1; v.a / 2` (float alan) `0` veriyordu; `P p;` yazınca
  çöküyordu; yöntem çağrısı (`p.alan()`) ve `P[]`'ye ekleme derlenmiyordu; `print(p)` tip adını yazmıyordu.
- `(P p) => ...` lambda parametresi, adlı fonksiyondaki gibi **kopyadır**: gövdede `p.x = ...` yazmak dizi elemanını ya da
  çağıranın yakalanmış değişkenini artık değiştirmez. `str`/dizi alanlı struct referans kalır (SPEC §8.1).
- Kapı: `tests/struct_yakalama.test.tpr`.

### Hız — fonksiyon içindeki `int` ve `float` gerçek makine sayısı

- Bir fonksiyonun `int`/`float` yereli, tipi kanıtlanabiliyorsa artık 16 baytlık etiketli kutuda değil ham
  `i64`/`double` olarak duruyor; `float` parametreler de öyle geçiyor. Kod değişikliği gerekmez. Ölçüldü (Xeon 2,3 GHz,
  LLVM 18, bir önceki `main` ile yan yana): matris çarpımı 195 → 17,5 ms, mandelbrot 169 → 54, collatz 616 → 135,
  Newton karekökü 195 → 33, nbody 82 → 53.
- `s[i]` ve `chr()` her çağrıda yeni dizgi ayırmıyor (1 milyon karakter gezme 26 → 12 ms).

### Hız — struct dizileri

- `f(ps[i], ps[j])` struct elemanını nesneye kutulamadan geçiriyor: 200 bin eleman × 20 tur 2248 → 18 ms (C: 14).
- `ps[i].x += e`, `ps[i].k++` ham işlem (32 → 12 ms); `for (p in ps)` 26 → 11 ms; `float dx = a.x - b.x` gibi
  yereller artık ham `double`.
- `var ps = []` / `json ps = []` içindeki struct'lar hâlâ nesne; hız için dizinin tipini yazın: `P[] ps = [];`.

### Değişti — davranış

- **`float` bildirilen değişken gerçekten `float`:** `float x = 7; x / 2` artık `3.5` (eskiden `3`). Aynı kural
  parametre, dönüş, global ve `float[]` elemanı için de geçerli.
- **`float[]` elemanına başka bir ad üzerinden dizgi/nesne yazılıp** eleman sayı olarak okunursa artık yakalanabilir bir
  hata. `int x = nesne["k"]` gibi tipi çalışırken belli olan atamalar eskisi gibi: değer olduğu gibi saklanır.
- **Tanımsız ad ifade içinde de derleme hatası:** `int a = 5 + yok;` eskiden derlenip `0` basıyordu.

### Düzeltildi

- `contains(nesne, "anahtar")` her zaman `false` dönüyordu.
- `: int` dönen fonksiyona eksik argüman verilince çöp sayı okunuyordu; eksikler artık `0`.
- `: int` dönen fonksiyondan `float` bir globale yazılan değer kayboluyordu.

### Düzeltildi — iç kapsamdaki yerel "henüz başlatılmadı" uyarısı almıyor

- Üst düzeyde `for (int i = 0; ...) { print(i); }` ardından `int i = 5;` doğru programdı ama "'i' HENUZ BASLATILMADI"
  uyarısı alıyor, `--strict` ile derlenmiyordu; `if`/`while` gövdesindeki yereller de öyle. Denetim yalnız ada bakıyordu.
  Bildiriminden önce okunan global (blok kapandıktan sonra ya da `{ int x = x + 1; }` içinde de) hâlâ raporlanır.
  Üretilen kod değişmedi.

### Düzeltildi — import edilen modüldeki kapanışlar yakalama yapmıyordu

- Modülde yazılan kapanış, yakaladığı değişkeni sessizce `null` okuyordu; ona yazan kapanış ya da üst düzey blokta
  üretilen kapanış programı çökertebiliyordu. Artık fonksiyon içinde, üst düzey döngüde ve üst düzey blokta ana
  dosyadakiyle aynı sonucu verir; iç içe ve takma adlı (`as`) import'larda da.
- Modülün değişkenleri, ana dosyada yakalanan aynı adlı blok yereliyle karışmaz.
- Kapı: `tests/modul_kapanis.test.tpr`.

### Düzeltildi — tip denetleyicisi blok kapsamını izliyor

- İçteki bildirim (`if (s > 0) { int gz = 1; }`, `for (int gz = 0; ...)`, fonksiyon parametresi) kapsam bitince dıştaki
  aynı adlı değişkenin tipini ezmiş kalıyordu: doğru program "expected str, got int" uyarısı alıyor, `--strict` ile
  derlenmiyordu. Aynı sızıntı, kapsamdan sonraki gerçek tip hatalarını da gizleyebiliyordu; onlar artık raporlanır.
  Üretilen kod değişmedi.

### Düzeltildi — `catch` değişkeni çevreleyen kapsama sızıyordu

- `catch (e)` değişkeni try/catch bittikten sonra da (ve `finally` içinde) dıştaki aynı adlı yerel, parametre ya da
  global'i gölgeliyordu; `try` hiç fırlatmadığında okunan değer çöptü. Artık yalnız `catch` bloğunda görünür.
- **Dikkat:** `catch` değişkenini blok dışında kullanan program (`catch (e) { } print(e);`) artık derlenmez: `e`
  tanımsız değişken. Değeri dışarıda isteyen, dışarıda bildirilmiş bir değişkene atamalı.
- Kapı: `tests/catch_kapsam.test.tpr`, `tests/silent_failure_probe.py`, SPEC §4.2.

### Düzeltildi — `for (a in a)` hiç dönmüyordu

- Döngü değişkeni yinelenen diziyle aynı adı taşıyınca döngü tanısız sıfır tur atıyordu (struct dizisinde
  `index target is not a struct array`). Dizi ifadesi artık döngü değişkeninin kapsamı dışında değerlendiriliyor; yerel,
  parametre, global, struct dizisi, iç içe döngü ve lambda içinde. Döngü bitince ad yine dizidir.
- Bir kapanışın yakaladığı for-in değişkeni, fonksiyondaki aynı adlı dış değişkeni 0'a çeviriyordu
  (`var a = [5, 6]; for (a in [7, 8]) { push(fs, () => a); }` sonrası `len(a)` 0). Düzeldi.
- Kapı: `tests/forin_ayni_ad.test.tpr`; kural `docs/SPEC.md` §4.1'de.

### Düzeltildi — aynı adı gölgeleyen değişkeni kapanış yanlış yakalıyordu

- **Üst düzeyde global'le aynı adlı döngü değişkeni ya da blok yereli hiç yakalanmıyordu:**
  `var a = 1; for (a in [7, 8]) { push(fs, () => a); }` kapanışları `null null` veriyordu (doğrusu `7 8`);
  `for (int a = ...)` de öyleydi, gövdede/`try` içinde bildirilen ad süreci çökertebiliyordu. `if (true) { int a = 7; ... }`
  7'yi yakalamadan, `main`'in yığın yuvasından okuyordu — şans eseri doğruydu.
- **Fonksiyonda aynı adlı bildirimler tek yuvayı paylaşıyordu:** içteki gölge dıştaki değişkeni eziyor, kardeş
  bloklardaki `int z = 4` / `int z = 5` kapanışlarının ikisi de `5` veriyordu. Artık her bildirim ayrı bir değişken.
- `catch (e)` ve `match` deseninde bağlanan adlar kapanışlarca yakalanabiliyor (eskiden çöküyordu); `match` bağlaması
  aynı adlı dıştaki değişkeni koldan sonra ezmiyor.
- Bir değişkene yalnız **yazan** kapanış da onu yakalıyor (eskiden çöküyordu); yakalanan değişkende `+=` ailesi
  derleniyor (eskiden "bileşik atamada tanımsız").
- Global'i doğrudan okuyup yazan kapanışlar değişmedi: yakalama yapılmıyor.
- Kapı: `tests/golge_yakalama.test.tpr` (15 test; eski derleyicide paket çöküyor).

### Düzeltildi — Türkçe karakterli ya da boşluklu kullanıcı adı

- **Windows:** `C:\Users\Çağrı` altında `tulpar` derleyemiyordu (`extension not found`, `Cannot convert character
  sequence`). `argv` ve `getenv` sistemin ANSI kod sayfasından geliyor, derleyicinin geri kalanı UTF-8 bekliyordu.
  `tulpar.exe` artık `activeCodePage=UTF-8` manifesti taşıyor (Windows 10 1903 ve sonrası).
- **Windows, bağlayıcı:** MSYS2'nin `ld`'si Türkçe karakterli yolu açamıyordu; `tulpar` bağlama süresince ona
  `%ProgramData%` altında geçici, ASCII adlı bir dizin bağlantısı verir ve sonra siler.
- **Windows, üretilen programlar:** aynı manifest `libtulpar_runtime.a` ile her programa giriyor; `args()` ve `env()`
  Türkçe karakterleri artık doğru UTF-8 olarak veriyor. Kendi manifestini bağlayan programda onunki geçerli kalır.
- **Bütün platformlar:** önbellek ya da çıktı yolunda boşluk varsa (`Ad Soyad`) hiçbir program bağlanamıyordu; bağlama
  satırındaki nesne ve çıktı yolları artık tırnaklı.
- Kapı: `tests/turkce_yol.sh` (kurulum, önbellek, proje, eklenti ve çıktı `Çağrı Işık` altında), üç platformda.

### Düzeltildi — enum dizisinin elemanı enum sayılmıyordu

- `Renk[] rs = [Renk.A]; Renk t = rs[0];` doğru çalışıyor ama `expected enum Renk, got int` uyarısı veriyordu
  (`--strict` ile derlenmiyordu). Eleman enum'u artık bildirim, parametre, dönüş, dizi literali, çoklu dönüş, lambda,
  yöntem yazımı, jenerik ve `await` boyunca izleniyor. `int[]` elemanı ve başka enum'un dizisinden okunan değer hâlâ
  reddedilir; ikincisi artık gerçek adı söyler (`got enum Sekil`). Adı bilinemeyen elemana tanı verilmez.

### Eklendi — enum dizisine yazma denetleniyor

- `Renk[]`e başka enum ya da düz `int` yazmak artık uyarıdır (`--strict` ile hata): `Renk[] rs = [1, 2]`,
  `rs = sekiller`, argüman ve dönüş, `rs[0] = 5`, `rs[0] *= 2`, `push(rs, 5)` / `rs.push(5)`. Eskiden hepsi sessizdi ve
  sonraki `Renk t = rs[0]` de susuyordu. Boş literal, tipi dinamik (`json`, `array`) değer ve `Renk[]` → `int[]`
  serbest. Üretilen kod değişmedi.
- Lambda içindeki `return` artık saran fonksiyonun enum dönüş tipine göre denetlenmiyor (sahte uyarıydı).

### Düzeltildi — Android kiti NDK 27/28/29'da linklenmiyordu

- v3.48.1 ve v3.49.0'ın Android kiti (`tulpar update --android`) CI koşucusunun en yeni NDK'sıyla
  (30.0, clang 21) derlenmişti ve yalnız NDK 30'un libc++'ında bulunan
  `std::__ndk1::__hash_memory`'yi istiyordu: NDK 27 ya da 29 kurulu makinede (gerçek bir Windows PC,
  Warlords of Era) `--target=android` linkte `undefined symbol` ile düşüyordu. Arşivler artık
  **sabit taban NDK 27.0.12077973** (clang 18.0.1) ile üretiliyor; **en az NDK r27 gerekir**,
  daha yeni her NDK (28, 29, 30) çalışır (eski NDK'yla üretilen arşiv yenilerle linklenir, tersi
  linklenmez). Yerelde ölçüldü: NDK 27'yle üretilen arşiv 27.0 / 27.1 / 28.2 / 30.0'ın dördünde linklendi.
- `android/build_runtime_android.sh` varsa taban sürümü seçiyor (`TULPAR_ANDROID_NDK_SURUM` ezer;
  yoksa en yeniyi alıp görünür UYARI basar) ve MSYS2 / Git Bash'te (`windows-x86_64`) de çalışıyor.
- `TULPAR_ANDROID_LIB_DIR` artık kurulu kitten **önce** aranıyor; eskiden en sondaydı ve kurulu kit
  onu her zaman gölgeliyordu — kendi derlediği arşivleri gösteren kullanıcı yine kurulu olanları alıyordu.
- Kapı: `tests/android_ndk_taban.sh` — arşivlerin libc++ sembolleri taban NDK'da var mı + gerçek link;
  pozitif kontroller: yapay `__hash_memory` nesnesi ve v3.49.0 kiti KIRMIZI olmalı. CI'da kit
  yayınlanmadan önce (dist işi) ve Linux/Windows işlerinde koşucunun r27 NDK'sıyla zorunlu.

### Eklendi — Android hedefi Windows host'tan (tulpar-engine A8)

- Windows'ta kurulu `tulpar.exe` artık `tulpar build --target=android` derliyor: NDK araç zinciri
  `prebuilt/windows-x86_64` (`.exe` araçlar) altında aranıyor, NDK Android Studio'nun Windows
  varsayılanında (`%LOCALAPPDATA%\Android\Sdk\ndk\*`) da bulunuyor. NDK host etiketi tek
  yardımcıdan (`ndk_host_tag`) geliyor.
- Kod üretimi Win64 kararlarını (VMValue `sret`, `_setjmpex`) artık hedefe göre veriyor: Windows
  host'tan üretilen Android objesi Linux'tan üretilenle aynı ABI'de.
- `--apk` / `--aab` Windows'ta paketleme betiklerini Git for Windows ya da MSYS2 bash'iyle
  çalıştırıyor (`System32\bash.exe` — WSL başlatıcısı — atlanır; `TULPAR_BASH` ile seçilebilir).
  Bash yoksa açık hata. Betikler MSYS kipini (`cygpath`) biliyor; WSL kipi değişmedi.
- `tulpar update --android` kiti Windows'a da kuruyor (eskiden reddediyordu).
- Android staging adımlarındaki `mkdir -p` / `cp` kabuk çağrıları `std::filesystem`'e taşındı.
- Kapı: `tests/android_host_kapisi.sh` (`build.sh suites` + Windows CI işinde zorunlu kipte);
  Windows CI işi APK'yı PowerShell'den üretip `apksigner verify` ile doğruluyor.

### Kaldırıldı — eski oyun hattı: tame / arcade / scene3d, raylib, TameEngine

- `import "tame"` / `"arcade"` / `"scene3d"` ve bütün `tm_*` / `tm3_*` yerleşikleri (114) kaldırıldı;
  vendored raylib ve `libtulpar_tame*.a` arşivleri artık üretilmiyor. Oyun motoru ayrı depoda
  (tulpar-engine) ve yerel eklenti (`--ext`) olarak bağlanıyor; bu hattı kullanmıyordu.
- TameEngine sahne editörü ve sürümdeki `TameEngine-<platform>.tar.gz` paketleri artık yayınlanmıyor
  (eski sürümler varlıklarını koruyor). 68 oyun/sahne örneği, `examples/en/` ikizleri ve `web_demo/` silindi.
- Web hedefi yalnız runtime'a linkleniyor; HTML kabuğu düz bir konsol (`print` → `<pre>`).
- Android: eklenti kullanmayan programın giriş noktası artık `libtulpar_android_kabuk.a`
  (NativeActivity kabuğu); Android kiti bu arşivi de taşıyor.
- Betikler yeniden adlandırıldı: `wasm/build_tame_web.sh` → `wasm/build_runtime_web.sh`,
  `android/build_tame_android.sh` → `android/build_runtime_android.sh`.
- CI: TameEngine paketleme/yükleme adımları ve yalnız raylib için kurulan X11 paketleri kalktı.

### Eklendi — FFI: C struct'ı DEĞER olarak geçirme ve döndürme (K304)

- Bildirimde `"p: struct Nokta"` / `"returns": "struct Nokta"`; `Nokta` kutusuz (`@repr(C)`) bir Tulpar struct'ı.
  Çağrı hedefin C ABI'sine elle indirilir (x86-64 SysV, AArch64, Windows x64); Android ve web'de derleme hatası.
- `tulpar bindgen` değerle geçen C struct'larını `@repr(C)` tanımları olarak `<ad>.tpr` modülüne yazar
  (gerçek libc `div`/`ldiv`/`lldiv` ile ölçüldü).

### Değişti — `listen_evented`: bloklamayan yazma, pipelining, çok çekirdek (`evented_workers(n)`)

- Yanıtlar `http_send_queued` + `http_poll` ile bloklamadan yazılıyor: yanıtını okumayan istemci artık
  olay döngüsünü durdurmuyor. Yeni yerleşikler: `http_send_queued`, `http_send_pending`, `http_poll`.
- **Düzeltildi:** aynı bağlantıda art arda gönderilen (pipelined) ikinci istek kayboluyordu.
- `evented_workers(n)` / `TULPAR_WINGS_WORKERS=n`: n olay döngüsü aynı soketi paylaşır.
- `_wings_last_status` iş parçacığına özel (pool'da başka isteğin durum kodu loglanabiliyordu).
- `tools/wings_gecikme.py`: modların gecikme histogramı (düz ve kötü istemcili yük).

### Eklendi — dil tanımı v0 (`docs/SPEC.md`), çalıştırılabilir

- Sözcük yapısı (TR/EN anahtar kelimeler), tipler, struct/yöntem/enum/tuple/jenerik, işleç önceliği,
  deyimler, istisnalar, `match`, kapanışlar, `Result`/`?`, modül çözümü, bellek ve eşzamanlılık özeti.
  Her örnek `tests/spec_ornekleri.py` tarafından derlenip çıktısıyla karşılaştırılır.

### Eklendi — paket imzalama (Ed25519)

- `tulpar pkg keygen / sign / verify`. `tulpar.toml` `[trust] keys = ["ed25519:..."]` verilince
  `pkg install` her `url:`/kayıt defteri paketi için `<url>.sig`'i doğrular: geçersiz imza hata,
  eksik imza `require_signatures = true` ise hata. Doğrulayan anahtar `tulpar.lock` `[signatures]`'a yazılır.
- `tulpar pkg publish --sign <ozel.key>`: kaynağı imzalayıp kayıt defterine `signature` olarak gönderir
  (kayıt defteri `.../source.sig`'de sunar).

### Eklendi — profilleyici: `tulpar --profile`

- Fonksiyon başına öz %, öz/kapsayıcı süre, çağrı sayısı ve öz arena baytı; program bitince stderr'e.
  `TULPAR_PROFILE_OUT=dosya` flamegraph/speedscope için folded yığın yazar. Özyineleme, istisna,
  `exit()` ve thread'ler doğru sayılır; tipsiz fonksiyonun dağıtıcı/uzmanlaşma biçimleri tek ada katlanır.

### Eklendi — jenerikler (`func f<T>`, `struct Kutu<T>`), `Result` modülü ve `?` yayma operatörü

- `func ilk<T>(T[] xs): T`, `func cift<A, B>(A a, B b)`, `struct Kutu<T> { T deger; }`, `Kutu<int> k`.
  Tip silme: tek gövde, kodgen `T`'yi tipsiz görür. Tip denetimi çağrı yerinde `T`'yi bağlar —
  `ayni(1, "iki")` ve `str s = ilk([1, 2])` hata.
- `import "sonuc"` (`"result"`): `tamam`/`hata` (`ok`/`err`), `ac`/`unwrap`, `ac_yoksa`/`unwrap_or`,
  `donustur`/`map_ok`, `sonra`/`and_then`, `sarmala`/`try_call`; `match` nesne deseniyle açılır.
- `?`: fonksiyon gövdesinde `int x = f()?;` — `f` hata döndüyse aynı sonuç hemen döner. Bildirim,
  atama, `return` ve ifade deyiminde; uçlu `a ? b : c` etkilenmez.
- `tulpar fmt` jenerik ayraçları `ilk<T>` / `Kutu<int>` diye yazar.
- Açık tip argümanı: `ilk<int>(xs)`, `bos<str>()` (argümansız jenerikte `T` buradan bağlanır).

### Eklendi — `tulpar bindgen`: C başlığından eklenti bildirimi; `cbool` tipi

- `tulpar bindgen <başlık.h> [--prefix P] [--lib L] [-o tulpar-ext.json]` bir C başlığını okuyup
  bildirimi üretir: typedef zincirleri, enum, opak struct tutamacı, fonksiyon işaretçisi typedef'leri
  → `fn(...)`, `#include` takibi (yalnız tipler). Desteklenmeyen bildirimler gerekçesiyle raporlanır.
  zlib.h'ten 80, sqlite3.h'ten 356, SDL_video.h'ten 112 fonksiyon.
- Bildirimde `cbool`: C `bool`/`_Bool` (i8 ABI). Var olan `bool` C `int` olarak kalır.

### Eklendi — FFI: opak `ptr` tipi ve gerçek C geri çağrısı (`fn(...)`)

- Eklenti bildiriminde `ptr` (`void *`): C'de yaşayan bir nesneyi Tulpar'da tamsayı adres olarak
  tutup geri vermek için. NULL = 0.
- `"cmp: fn(ptr, ptr): i32"` parametresi: çağrı yerinde bir Tulpar fonksiyonunun adı (ya da `0`)
  verilir, derleyici o imzada bir **C-ABI trampolini** üretir. Bir C kitaplığı Tulpar'a özgü hiçbir şey
  bilmeden Tulpar fonksiyonunu çağırabilir — kapı gerçek libc `qsort`'u bir Tulpar karşılaştırıcısıyla
  koşuyor. Geri çağrıdaki `throw` RFC C2 sınırından geçer. Olmayan fonksiyon, yanlış arite ve `async`
  hedef derleme hatası.

### Düzeltildi — async görev checkpoint sınırında serbest belleği okuyordu; `thread_create("ad", x)` hiç çalışmıyordu

- `arena_save` içinde başlatılıp `arena_drop`'tan **sonra** çalışan async görevin json/dizgi argümanı,
  ve checkpoint içinde bitip dışarıda beklenen görevin sonucu, serbest bırakılmış belleği okuyordu —
  çökme yok, **sessizce yanlış değer** (ölçüldü: `girdi["v"] * 2` → `0`). Sebep: görev argümanları ve
  promise değeri yalnız `arc_retain` ile tutuluyordu; geri sarma refcount'a bakmıyor. Şimdi ikisi de
  yazma bariyerinin kuralıyla kalıcıya kopyalanıyor (yalnız geçiciyse; checkpoint yokken maliyet yok).
  **Davranış notu:** checkpoint içinde async'e verilen json kopya olarak girer — görevin ondaki
  değişikliği çağırana görünmez (thread_create ile aynı).
- `thread_create("isci", x)` — LSP imzasının önerdiği yazım — boş işaretçiyle derleniyordu: thread hiçbir
  şey çalıştırmadan bitiyor, `thread_join` `null` dönüyordu. Ad dizgi olarak da çözülüyor; çözülemeyen ad
  (ya da değişkende tutulan fonksiyon) artık derleme hatası.

### Eklendi — altın çıktı ve -O0/-O3 kapısı, sarkan işaretçi kapısı, `TULPAR_AOT_OPT`, `TULPAR_ARENA_ZEHIR`

- `tests/altin_cikti.py`: örneklerin stdout'u `tests/altin/` ile **iki optimizasyon seviyesinde**
  karşılaştırılıyor, her regresyon paketi -O0'da da aynı özeti vermeli (önceden yalnız çıkış kodu).
- `TULPAR_AOT_OPT=0|1|2|3` (varsayılan 3) optimizasyon seviyesini seçer.
- `TULPAR_ARENA_ZEHIR=1` geri sarılan arenayı 0xDB ile doldurur ve bölge kaplarını karantinaya alır:
  drop'tan sonra okunan geçici değer (Kural 2.1) ilk okumada bozuk görünür. `tests/sarkan_isaretci.sh`
  bunu bilinen desenlerde, güvenli desenlerde ve bütün paketlerde ölçer.

### Değişti — döngüde üretilen kapanışlar iterasyon başına bağlama alır (JS `let`; RFC C1, davranış değişikliği)

- **Eskiden** döngüdeki bütün kapanışlar tek yuvayı paylaşıyor ve son değeri görüyordu:
  `for (int i = 0; i < 3; i++) { push(fns, () => i * 10); }` → `30 30 30`; gövdede bildirilen
  yakalanan değişken de aynı (`20 20 20`).
- **Şimdi** her kapanış kendi iterasyonunun değerini görür: `0 10 20`. `for` init'i, `for-in`
  değişkeni ve gövde bildirimleri iterasyona özel; **döngüden önce bildirilen** yakalanan değişken eskisi
  gibi paylaşılır (`acc = 100` döngüden sonra yazılırsa her kapanışta görünür). Kapanış kendi
  iterasyonunun kopyasını değiştirebilir, diğerlerini etkilemez.
- **Değişen davranış:** paylaşılan yuvaya dayanan kod (son değeri bekleyen) etkilenir. Kasıtlı bir
  kullanım bilinmiyor; `tests/closure_edges.test.tpr` eski davranışı doğruluyordu, ters çevrildi.
- Aynı turda kapanan iki eski hata: `for (x in xs)` değişkenini yakalayan kapanış `null` okuyordu
  (değişken bildirim sayılmıyordu), ve yakalanan değişkende `i++` / `i--` **derlenmiyordu**
  (`'i' değişkeni artırılamaz — tanımlı değil`; v3.48.1'de de) — yani `for (…; i++)` döngüsünde
  bir kapanış `i`'yi yakaladığı anda program derlenmiyordu.
- Maliyet yalnız yakalanan döngü bildirimi olan döngüde (iterasyon başına bir küçük ortam dizisi +
  kopya); öteki döngülerin kodu değişmedi. Kapı `tests/dongu_kapanis.test.tpr` (12 test + üst düzey):
  for / gövde / for-in / while, dış değişken paylaşımı, iç içe, break/continue, lambda içinde döngü,
  lambda içi lambda, `++`/`--`, checkpoint kaçışı. Eski yuva ataması geri getirilince 11'i kırmızı.

### Belgelendi — eşzamanlılık sözleşmesi editörde: thread/mutex hover metinleri + nitelik hover'ı (RFC C6)

- `thread_create`, `thread_detach`, `mutex_create/lock/unlock/destroy` için LSP açıklamaları **boştu**:
  hover yalnız imzayı veriyordu, "paylaşım muteks ister" kuralı editörde hiç görünmüyordu. Artık her biri
  sözleşmeyi taşıyor: thread sınırı kopyalayarak geçilir, korumasız paylaşım tanımsız, muteks altındaki
  yazmalar sonra aynı muteksi alana görünür, aynı thread'de ikinci kilit POSIX'te kilitlenir, throw
  unlock'u atlar (`finally`), detach handle'ı tüketir. `atomic_load`/`atomic_add` metinleri
  acquire/release kuralını ve geçerli sıraları söylüyor.
- **Nitelik hover'ı:** `@thread_local`, `@frame`, `@no_alloc`, `@repr` üzerinde hover açıklama veriyor
  (eskiden hiçbir şey). Yalnız kelimenin önünde `@` varken — `frame` adlı bir değişken nitelik sanılmaz.
- README'nin thread örneği atomik sayaç ve `@thread_local` ile, sözleşme cümlesi ve
  `docs/mindmap/Concurrency.md` bağlantısıyla; yerleşik tablosu atomikleri, `arena_drop`, `@frame`,
  `persist`, `mem_stats`'ı listeliyor.
- Kapı `tests/lsp_audit.py`: yedi ad için hover sözleşme parçasını taşımalı, iki nitelik hover'ı ve
  aynı adlı değişkenin nitelik sanılmaması. v3.48.1 ikilisiyle kırmızı.

### Eklendi — `mem_stats()`: bellek sayaçları programın içinden (RFC C4)

- Sızıntı artık yalnız RSS grafiğinden değil, programdan görünür. `mem_stats()` bir json döndürür:
  `arena_used`, `arena_reserved` / `arena_blocks` (işletim sistemine geri verilmez), `region_objects`,
  `checkpoint_depth` / `checkpoint_max`, `untracked_objects` (checkpoint dışında kurulan kalıcı
  obje/dizi başlıkları), `persist_bytes` (`persist()` ve yazma bariyerinin kalıcı kopyaları),
  `heap_in_use` (ayırıcının kullanımdaki baytı; Windows ve musl'de -1). Arena, bölge ve sayaçlar
  çağıran ipliğindir.
- Bellek Sözleşmesi'nin üç deliği ölçülebilir: checkpoint'siz döngü `untracked_objects` + `arena_used`'da,
  kare başına yeniden atanan global `persist_bytes`'ta, tepe sonrası RSS `arena_reserved`'da.
- Sıcak yol maliyeti yok denecek kadar az: checkpoint dışı kap ayırmasında tek bir TLS artırması.
  glibc'de `mallinfo2` zayıf sembol (2.33'ten eski glibc'ye bağlanan program link'te düşmez).
- Kapı `tests/mem_stats.test.tpr` (5 test); sayaçlar sökülünce D1/D2 testleri kırmızı.

### Düzeltildi — `arena_save` yığın doluyken sessiz -1 yerine yakalanabilir hata (RFC C3, davranış değişikliği)

- **Açık:** 32'lik kontrol noktası yığını doluyken `arena_save` sessizce **-1** dönüyordu; ardındaki
  `arena_restore(-1)` / `arena_drop(-1)` hiçbir şey yapmıyordu. Drop'suz tekrarlanan bir `arena_save`
  (örneğin döngüde) 33. iterasyondan sonra geri sarmayı durduruyor, bellek sınırsız birikiyor, program
  ise doğru çalışmaya devam ediyordu (P14: 200k'da 23 MB, 1M'de 132 MB).
- **Şimdi:** 33. kayıt `@frame` gibi yakalanabilir bir hata atar (`arena_save: arena kontrol noktasi
  yigini dolu (32) …`); yakalanmazsa süreç `Uncaught Exception` ile çıkar. Dengeli desenler (save + drop,
  tek save + çok restore — wings, tame, arcade) etkilenmez. `@frame` kendi, fonksiyon adlı hatasını
  korur (şeker iç ad `__frame_arena_save`'i çağırıyor).
- **Değişen davranış:** drop'suz `arena_save` biriktiren kod eskiden sessizce sızdırıyordu, artık durur.
- Kapı `tests/arena_yigin_dolu.test.tpr` (4 test); eski davranış geri getirilince 2'si kırmızı.
- **S3 arena sözleşmesi kapısı düzeltildi** (`tests/arena_contract_smoke.py`): "`arena_restore` serbest
  bırakmaz" diyordu; ölçüm doğruydu ama kolu her iterasyonda `arena_save` çağırıyordu — sızan drop'suz
  save'di. Yeni kollar: tek save + her iterasyonda restore **düz** (2 832 KB, drop kolu 2 828 KB, kontrol
  44 MB); drop'suz tekrar (`arena_dropsuz_tekrar.tpr`, eski `arena_restore.tpr`) hata + çıkış 1.

### Düzeltildi — eklenti sınırı: `throw` C yığın çerçevelerinin üzerinden atlamıyor (RFC C2)

- **Açık:** C'nin geri çağırdığı Tulpar fonksiyonu (`tulpar_ext_call_f64` / `tulpar_ext_eval_f64`) `throw`
  edince, dışarıda bir Tulpar `try`'ı varsa istisna aradaki C çerçevesinin **üzerinden** `longjmp`
  yapıyordu: C'nin temizliği (kilidi bırakma, sayaç, free) hiç koşmuyordu. Ölçüldü: kilit 1, dönüş kodu
  hiç yazılmadı.
- **Şimdi:** sınırda yakalanır, istisna kalıcıya kopyalanır, C hata kodu görür (`call_f64` → **-1**,
  `eval_f64` → 0.0 + yeni `tulpar_ext_threw()`), temizliğini yapıp döner; C fonksiyonu Tulpar'a döndüğü
  anda istisna **yeniden fırlar**. İki kanca atarsa ilki kazanır. Dışarıda `try` yokken davranış aynı
  (mesaj + çıkış 1).
- Maliyet (boş kanca, 10M çağrı): `try` dışında 2.15 → 2.4–2.6 ns, `try` içinde ~5.3 ns (`setjmp`);
  Tulpar → C çağrısı değişmedi. Bunun için `eh_cur` sabitle ilkleniyor (TLS init bekçisi kalktı).
- Kapı `tests/yerel_eklenti.sh` (call / eval / iki kanca / iç yakalama / `@frame`, try yokken eski
  davranış); koruma devre dışı bırakılınca kırmızı.

### Düzeltildi — slowloris: wings istek okuma süresi sınırı + bloklamayan evented okuma

- **Açık:** `http_recv_request` recv'i sınırsız bekliyordu. Başlığı 200 ms'de bir bayt damlatan
  istemci (recv başına zaman aşımı bunu yakalamaz) işçiyi sonsuza dek tutuyordu: `listen_pool(port, N)`'de
  N yavaş istemci sunucuyu tamamen durduruyor, `listen_evented`'de **tek** yavaş istemci bütün döngüyü
  kilitliyordu.
- **`read_timeout(ms)`** (wings, varsayılan **10 000**, `0` = sınırsız, `TULPAR_WINGS_READ_TIMEOUT_MS`
  ezer): başlık bloğu — keep-alive'da yeni isteğin ilk baytını beklemek dahil — toplam `ms` içinde
  gelmeli; gövde iki okuma arasında en fazla `ms` durabilir, ilerleyen yavaş yükleme kesilmez. Bayt
  geldiyse **408**, gelmediyse sessiz kapanış. Runtime'da süreç geneli `http_read_timeout(ms)`
  (varsayılan 0: wings dışındaki `http_recv_request` çağıranların davranışı değişmedi).
- **`listen_evented` bloklamadan okuyor:** yeni `http_recv_ready(fd, max)` o an bekleyen baytları alır,
  yarım isteği fd başına tutar (`http_recv_error() == 1`); tick başında `http_recv_expired()` süresi
  dolanlara 408 yazılıp kapatılıyor. `socket_close` yarım isteği siler.
- Kapı `tests/wings_slowloris_smoke.py` (`build.sh suites`): dört mod (listen / pool / async / evented),
  yavaş istemci 408 + kapanış, diğer istekler geçer (evented'de hemen), yavaş gövde kesilmez, bosta
  bağlantı sessizce kapanır. Kontrol: süre 0 iken pool **kilitlenmeli**. Evented bloklayan okumaya geri
  döndürülünce kırmızı: 4 yavaş istemci döngüyü 4,5 s durduruyor.
- Kalan: R.U.D.Y. (gövdeyi süreden kısa aralıklarla damlatmak) bir işçiyi uzun tutabilir; `lib/router.tpr`
  ve `wings_tls` kendi okuyucularını kullanıyor, süre sınırı onlara uygulanmıyor.

### Düzeltildi — null artık null: `db_query` NULL, `fromJson` null ve `== null` (davranış değişikliği)

- **`db_query` (iki biçimi de):** SQL NULL sütun `0` yerine **null** döner (`typeof` "null", `toJson` `null`).
  Eskiden NULL olabilen bir TEXT sütunu API'de `"hero_image": 0` olarak çıkıyor, gerçek `0`'dan ayırt
  edilemiyordu. İki fonksiyonun elle tutulan kopya dönüşüm kodu tek `db_column_value`'da birleşti.
- **`==` / `!=`:** null yalnız null'a eşit. Eskiden varsayılan dala düşüyordu: `json x = null; x == null`
  bile `false`'tu, NULL sütunu `typeof` dışında sınamanın yolu yoktu. `contains` / `indexOf` aynı kuralla.
- **`fromJson`:** JSON `null` artık null (eskiden `0`); `fromJson(toJson(x))` null'u kaybetmiyor.
- **Değişen davranış:** NULL'un `0` gelmesine dayanan kod etkilenir — `toString` `"null"` verir,
  `null + 1` `0`'dır (eskiden 1). `0` isteyen sorgu `IFNULL(sutun, 0)` yazmalı. `toInt`, `length`,
  doğruluk (`if`) ve null parametre bağlama (`[null]` → SQL NULL) değişmedi. BLOB hâlâ `0` döner.
- Kapı `tests/null_degeri.test.tpr` (8 test). Üç düzeltmenin her biri tek tek geri alınınca kırmızı
  (DB: 4, `==`: 4, `fromJson`: 1 başarısız).

### Düzeltildi — `package_aab.sh` de `android_lib/` okuyor (Play paketi)

- AAB yolu kütüphane kaynaklarını (`-R`), R sınıflarını (son kimlikler) ve kütüphane dex'ini APK yoluyla
  **aynı** biçimde bağlıyor; dex'ler `base/dex/`'e girer. Eskiden AAB'de bunlar sessizce düşüyordu (manifest
  bileşenleri kalır, sınıflar yok → cihazda `ClassNotFoundException`). İlk kullanıcı: Küpler ile Küreler —
  Google Play Oyunlar kayıtlı oyun (tulpar-engine `android_google.py --profil oyunlar`).
- Kapı `tests/android_kutuphane.sh` AAB'yi de ölçer (bundletool varsa; yoksa görünür ATLANDI): `base/dex`'te
  sınıf + `R$string`, R alanı = son kimlik, `resources.pb`'de kütüphane dizgisi (7 kontrol). Pozitif kontrol:
  önceki `package_aab.sh` ile kırmızı (`PAKETLE_AAB=`).

### Eklendi — Android kütüphaneleri Gradle'sız (`android_lib/`, `package_apk.sh`)

- Staging dizininde `android_lib/` varsa `android/package_apk.sh`: `res/*.zip` (aapt2 ile derlenmiş kütüphane
  kaynakları) `-R` ile bağlanır; `paketler.txt`'teki paketlerin R sınıfları `--extra-packages` ile **son**
  kaynak kimlikleriyle üretilir, javac + d8 ile `classes*.dex` (R'siz kütüphane kodu) ile birleştirilip APK'ya
  girer. Manifesti (hasCode, bileşenler) kütüphaneyi ekleyen araç yazar. İlk kullanıcı: tulpar-engine
  `tools/android_google.py` (Credential Manager — yerli "Google ile giriş", Warlords of Era).
- Kapı `tests/android_kutuphane.sh` (4 kontrol, `build.sh`'a bağlı): kütüphane kaynağı APK'da, dex'te sınıf +
  R, R alanı = kaynak tablosundaki kimlik. Pozitif kontrol: önceki `package_apk.sh` ile 3 kırmızı.
- (`package_aab.sh` desteği: yukarıdaki düzeltme.)

### Eklendi — Android URL şeması / deep link (`[android] url_scheme`)

- `tulpar.toml` `[android] url_scheme = "woe"` (ya da `TULPAR_ANDROID_URL_SCHEME=woe`) etkinliğe
  `VIEW` + `DEFAULT` + `BROWSABLE` intent-filter'ı (`<data android:scheme="woe"/>`) ve
  `launchMode="singleTask"` yazar: tarayıcıdaki bir sayfanın `woe://...` ya da
  `intent://...#Intent;scheme=woe;package=...;end` bağlantısı **çalışan** oyunu öne getirir (OAuth dönüş
  sayfasındaki "oyuna dön" düğmesi). singleTask olmadan Chrome'un görevinde ikinci bir NativeActivity
  açılırdı. Varsayılan YOK (manifest birebir eskisi gibi); env toml'u ezer (boş dizgi kapatır).
  Geçersiz şema (büyük harf, `http`/`https`/`intent`/`file` gibi tarayıcı şemaları) derlemeyi DURDURUR.
- Kapı `tests/android_url_semasi.sh` (6 kontrol, `build.sh`'a bağlı). Pozitif kontrol: eski derleyici
  ile 4 kırmızı.

### Eklendi — Android `POST_NOTIFICATIONS` izni (`[android] bildirim`)

- `tulpar.toml` `[android] bildirim = true` (ya da `TULPAR_ANDROID_BILDIRIM=1`) manifeste
  `android.permission.POST_NOTIFICATIONS` yazar (Android 13+ yerel bildirimler için zorunlu). Varsayılan
  KAPALI; env toml'u ezer; `true/false` dışı değer satır numarasıyla HATA (`lan` ile aynı kural).
- Kapı `tests/android_bildirim_izni.sh` (7 kontrol, `build.sh`'a bağlı). Pozitif kontrol: eski derleyici
  ile 4 kırmızı.

### Düzeltildi — dizgi kaçışları `\b \f \v \a \u` ve JSON `\uXXXX` çözümü

- **Dizgi**: `"\b"` sessizce düz `b` okunuyordu (bilinmeyen kaçış = harfin kendisi). Warlords of Era'da
  metin girişinin silme karakterini `== "\b"` ile karşılaştıran kod her `b` harfinde siliyordu
  ("Merhaba" -> "Merha"). Artık `\b` (0x08), `\f`, `\v`, `\a` C anlamında; `\uXXXX` ve `\u{X..XXXXXX}`
  kod noktasını UTF-8 yazar (`"\u00fc" == "ü"`, `"\u{1F600}"` 4 bayt). t-dizgiler aynı kaçışları alır.
- **JSON** (`fromJson`): `\uXXXX` çözülmüyordu — ters bölü düşüyor, `"u00fc"` metni kalıyordu; standart
  JSON üreten her istemcinin (Python `json.dumps` varsayılanı, tarayıcılar) Türkçe harfleri sunucuda
  bozuluyordu. Artık RFC 8259 §7: `\uXXXX` -> UTF-8, UTF-16 vekil çifti birleştirilir, yalnız vekil
  U+FFFD olur; `\b \f \/` de çözülür. Çözülmüş dizgi için ayrılan alan ham uzunluk (çıktı her zaman
  girdiden kısa ya da eşit).
- Kapı `tests/kacis_dizileri.test.tpr` (3 test). Pozitif kontrol: eski derleyici (v3.44.0) ile 3/3 kırmızı
  (`expected 'güç' got 'gu00fcu00e7'`).
- Uyumluluk: `"\b"`'yi bilerek `b` harfi için yazan kod değişir (yazım hatası dışında anlamlı kullanımı yok).

### Eklendi — yerel ağ izni: `[android] lan = true` / `TULPAR_ANDROID_LAN=1` (Android)

- Aynı Wi-Fi'da UDP yayınıyla oyuncu bulan bir oyun (tulpar-engine ağ 1v1, N2a)
  `WifiManager.MulticastLock` almalı: çoğu telefonun Wi-Fi sürücüsü kilit yokken
  yayın/çoklu yayın paketlerini süzer ve bu hata vermeden olur. Kilidi almak
  `android.permission.CHANGE_WIFI_MULTICAST_STATE` ister (normal izin).
  `TULPAR_ANDROID_LAN=1` bu izni manifeste yazar; varsayılan YOK.
- `TULPAR_ANDROID_LAN=1` ile `TULPAR_ANDROID_INTERNET=0` birlikte verilirse derleme
  DURUR (izinsiz soket açılmaz). Yazım hatası (`evet`) da durdurur.
- `tulpar.toml [android] lan = true` de aynı izni yazar (2026-10-26); env toml'u
  ezer (`internet` ile aynı kural), `lan = "evet"` satır numarasıyla hata,
  `internet = false` + `lan = true` derlemeyi durdurur. Anahtar artık güvenli:
  tanınmayan toml anahtarı uyarı + atla (yukarıda, #21) — eski bir derleyici
  dosyanın gerisini düşürmez.
- Kapı: `tests/android_lan_izni.sh` (build.sh) — manifest + `aapt2 dump
  permissions`; pozitif kontroller varsayılan APK'da izin yok / INTERNET var, iki
  durduran yazım, seçenekten önceki ikili (59d5e1be) 4 maddede KIRMIZI.
  8/8 (2026-10-23, geliştirme makinesi); toml anahtarıyla 12/12, yalnız-env
  ikili (728e3538) toml maddelerinde 3 KIRMIZI (2026-10-26, Linux x86_64,
  build-tools 37).

### Eklendi — Android: `INTERNET` izni artık kaldırılabiliyor (`[android] internet = false`)

- Derleyici `android.permission.INTERNET`'i her APK'ya **koşulsuz** yazıyordu.
  Ağ kullanmayan bir oyunun mağaza sayfası yine de ağ erişimi gösteriyor, Play
  "Veri güvenliği" formu izni açıklamayı istiyordu (tulpar-engine oyunu,
  2026-10-16). Şimdi `tulpar.toml [android] internet = false` (tırnaklı
  `"false"` da olur) ya da `TULPAR_ANDROID_INTERNET=0` izni manifestten
  çıkarır; env toml'u ezer (`=1` geri açar). `VIBRATE` etkilenmez.
- **Varsayılan değişmedi** (izin VAR): `http_get` / çevrimiçi skor kullanan
  eski bir oyun sessizce kırılmasın.
- Yazım hatası sessiz değil: `internet = "evet"` satır numarasıyla hata
  (toml'daki diğer biçim hataları gibi `[android]` ayarları uygulanmaz ve
  bu söylenir), `TULPAR_ANDROID_INTERNET=hayir` derlemeyi durdurur.
- Kapı: `tests/android_internet_izni.sh [tulpar] [eski_tulpar]` (`build.sh
  suites`, Android dumanının içinde): staging manifesti (varsayılan / false /
  tırnaklı / env iki yönde) + imzalı APK'nın `aapt2 dump permissions` çıktısı.
  Pozitif kontroller: varsayılan APK'da izin görülüyor; iki yazım hatası
  yakalanıyor; seçenekten önceki yerel ikiliye (b72260d8-dirty) karşı 6 madde kırmızı. Ölçüldü 2026-10-16
  (bu makine, build-tools 37): 10/10, 1,7 s.

### Güvenlik — imza parolası artık süreç argv'sinde görünmüyor (Android)

- `android/package_aab.sh` ve `package_apk.sh` yükleme anahtarının parolasını
  `-storepass "$TULPAR_ANDROID_KS_PASS"` / `--ks-pass pass:...` ile veriyordu:
  imza sürdükçe parola `/proc/<pid>/cmdline`'da (`ps`, süreç izleyicileri) aynı
  makinedeki herkese açıktı. Şimdi `jarsigner -storepass:env` / `-keypass:env` ve
  `apksigner --ks-pass env:` — araca değişkenin **adı** gider, değeri değil.
  WSL'de Windows `.exe`'ye geçsin diye adlar `WSLENV`'e eklenir. Arayüz aynı
  (`TULPAR_ANDROID_KEYSTORE` / `_KS_PASS` / `_KEY_ALIAS` / `_KEY_PASS`).
- Kapı: `tests/android_aab.sh` (3) — atılık anahtarla `--aab`, imzacı sertifikası
  anahtarınkiyle aynı SHA-256, derleme boyunca `/proc/*/cmdline` taraması parolayı
  hiç görmüyor, çıktıda da yok. Pozitif kontroller: parolayı bilerek argv'ye koyan
  süreci tarayıcı görüyor; eski betikler (`TULPAR_ANDROID_TOOLS` ile) kapıyı
  KIRMIZI yapıyor (jarsigner satırı yakalandı, 2026-10-18).

### Değişti — CI: etiket PR'da test edilen ikiliyi yayınlıyor, Linux arşivleri paralel, Windows birleşmede yeniden derlemiyor

- **Etikette yeniden derleme yok (çoğu zaman).** PR CI artık birleşince çıkacak
  sürümü tahmin edip ikiliye gömüyor (`tools/ci_surum.sh`; hesap
  `tools/sonraki_surum.sh`'te, `otomatik-surum.yml` ile **ortak**). Etiket işi
  PR koşumunun artefaktlarını, yalnız ağaç / gömülü sürüm / PR durumu / koşum
  sonucu tutuyor ve indirilen ikili çalıştırılınca etiketi söylüyorsa yayınlıyor
  (`tools/ci_yeniden_kullan.sh`); biri tutmazsa eskisi gibi sıfırdan derleyip
  bütün testleri koşuyor. Yayınlanan bayt = PR'da test edilen bayt.
- **Windows** main birleşmesinde PR artefaktını yeniden kullanıyor (Linux/macOS
  gibi); önce her birleşmede 6–9 dk sıfırdan derliyordu.
- **macOS küçük OpenSSL önbelleği** artık main kapsamında da kaydediliyor: PR
  önbelleği yalnız o PR'a görünür, main hiç kaydetmediği için her PR OpenSSL'i
  sıfırdan derliyordu (~100 s).
- **Linux:** web + Android dist arşivleri ayrı `dist-arsivleri` işinde, derleme ve
  testlerle paralel üretiliyor; `build-linux` (zorunlu check adı aynı) onları
  bekleyip indiriyor, iş düşerse kırmızı. Kapı gevşemedi: suites yine
  `TULPAR_DIST_ZORUNLU=1` ile gerçek arşivlerle koşuyor.
- Mekanizmaların pozitif kontrolleri: `tests/ci_surum.sh`, `tests/ci_yeniden_kullan.sh`,
  `tests/ci_dist_bekle.sh` (sahte `gh` + geçici depolar), CI'da Linux işinde.

### Değişti — Android: `targetSdk` 36, sürüm kimliği env'den, `--aab` uçtan uca ölçülüyor (tulpar-engine Play hazırlığı)

- **`targetSdk` varsayılanı 34 → 36.** Google Play 31 Ağustos 2026'dan beri yeni
  uygulama ve güncellemede API 36 (Android 16) istiyor; 34 hedefli paket Play
  Console'da reddedilir. Değer artık manifestteki `<uses-sdk>`'dan **tek
  kaynaktan** gelir: `package_apk.sh`/`package_aab.sh` içindeki sabit
  `--target-sdk-version 34` bayrağı kalktı. `tulpar.toml [android] target_sdk`
  ya da `TULPAR_ANDROID_TARGET_SDK` ezer; 36'dan küçükse derleme uyarı basar.
  `minSdk` 26 kalır.
- `<application android:appCategory="game">`: Android 16 büyük ekranda
  (sw600dp+) `screenOrientation`'ı yok sayıyor, oyunlar muaf.
- **`TULPAR_ANDROID_VERSION_CODE` / `TULPAR_ANDROID_VERSION_NAME`** toml'u ezer
  (yayın betiği her yüklemede versionCode'u artırabilsin). Geçersiz değer
  (tamsayı değil, 1..2100000000 dışı; targetSdk 26..99 dışı; boş versionName)
  artık **derlemeyi durdurur** — sessizce varsayılana düşmek Play'de "sürüm
  kodu kullanıldı" diye dönerdi.
- `package_aab.sh`: çalıştırılabilir; bundletool'u sırayla
  `TULPAR_BUNDLETOOL_ALL`/`TULPAR_BUNDLETOOL`, betiğin yanındaki
  `bundletool-all*.jar`, PATH'teki `bundletool`, gradle önbelleği olarak arar
  (jar'ın tek başına çalışıp çalışmadığına Main-Class'tan bakar). Her `.so`
  ve varsa `classes.dex` (`base/dex/`) modüle girer; `symbols/` girmez. Çıktı
  imzadan önce `bundletool validate`'ten geçer. Debug anahtarıyla
  imzalanınca "Play reddeder" uyarısı basılır (yükleme anahtarı:
  `TULPAR_ANDROID_KEYSTORE` + `_KS_PASS` + `_KEY_ALIAS`).
- Kapı: `tests/android_aab.sh` (`build.sh suites`, Android dumanının içinde):
  modül düzeni, `jarsigner -verify`, `bundletool validate`, `build-apks
  --mode=universal` APK'sının badging'i (env versionCode 42, targetSdk 36, iki
  ABI, assets). Pozitif kontroller: `versionCode=abc` derlemeyi durduruyor,
  `BundleConfig.pb`'siz kopyayı validate reddediyor, env'siz manifest toml'daki
  değeri taşıyor; 760e9439 ikilisine karşı 4 madde kırmızı. Araç yoksa görünür
  `ATLANDI`. Ölçüldü 2026-10-13 (bu makine, bundletool 1.18.3, build-tools 37):
  18/18, 9,7 s.
- `armeabi-v7a` desteklenmiyor (değişmedi): `VMValue` {i64,i64} ABI'si ve
  motor arşivleri yalnız 64 bit; Play 64 bit'i zorunlu tutuyor, 32 bit isteğe bağlı.

### Düzeltildi — `int` hedefe ondalık değer ham bit deseniyle gidiyordu (AOT)

- `: int` döndüren ve bütün parametreleri `int` olan fonksiyon (native i64 ABI)
  `return` / `int x = ...` / atama / döngü içi atamada kutulu değerin HAM YÜKÜNÜ
  alıyordu. `min`/`max` int argümanda da float döndürdüğü için `return v % max(1, n)`
  4611686018427387904 (2.0'ın bitleri), `return max(1, n)` 4619567317775286272
  verdi; kutusuz yerel float (`int q = sqrt(4.0)`) sessizce 0 yazıyordu. Kutulu
  ABI'de (`func f(float x): int { return x * 2.0; }`) 3.5 çağırana float gidiyordu.
- Kural `toInt` ile aynı: sıfıra doğru kırpma (`int k = 2.7`, struct alanı ve dizin
  yolu, #28). Yalnız FLOAT etiketi çevrilir. `min`/`max`'ın float dönüşü
  DEĞİŞMEDİ (`min(3, 5) / 2` hâlâ 1.5).
- Kapı `tests/int_hedef_ondalik.test.tpr`: düzeltmeden önceki ikili (e0e4200f)
  5 testin 4'ünde KIRMIZI; karşılaştırma / `%=` / `+=` / global testi kontrol (iki
  ikilide de geçer). Bulan: tulpar-engine ağ 1v1 (N2b), 2026-10-23.

### Düzeltildi — `A[min(i, j)]` / `A[max(i, j)]` sessizce 0 okuyordu (ondalık dizin)

- `min`/`max` int argümanda bile **float** döndürüyor; dizin olarak kullanılınca
  satır içi hızlı yol (yalnız INT etiketi) çalışma zamanına düşüyor,
  `vm_get_element` de dizide int olmayan anahtarı "yok" sayıp **hata vermeden 0**
  döndürüyordu. `G[0] = min(3, 0); A[G[0]]` de aynı yoldan 0'dı (int[] öğesi
  float tutuyor). Yazma (`A[min(..)] = v`) ise "geçersiz indeks" hatası
  veriyordu. tulpar-engine'in ilk oyununda iki tablo okuması sessizce 0'dı
  (OYUN_GERI_BILDIRIM #28, 2026-10-09 / 2026-10-16).
- Şimdi dizi ve dizgi hedefinde ondalık dizin **sıfıra doğru kesilir** —
  `int k = 2.7` bildirimi ve struct dizisi yolu (fptosi) ile aynı kural; okuma
  ve yazma (`=`, `+=`, `++`) tutarlı. NaN/sonsuz dizin yakalanabilir çalışma
  zamanı hatası verir. json nesnesi anahtarı değişmedi. `min`/`max`'ın dönüş
  tipi **değişmedi** (float; `min(3, 5) / 2` hâlâ 1.5).
- Kapı: `tests/dizin_ondalik.test.tpr` (10 test). Pozitif kontrol: düzeltmeden
  önceki yerel ikili (v3.41.0-4-g8394d669) paketi kırmızı koşar — 11 assert
  "expected 7 got 0", yazma testinde yakalanmamış hata (ölçüldü 2026-10-18,
  Linux x86_64; eski ikili depo dışından koşulmalı, derleyici runtime'ı önce
  CWD'deki `build-linux/`'tan alıyor). `build.sh suites`: 124/124.

### Düzeltildi — `tulpar.toml`'da tanınmayan anahtar artık dosyanın tamamını düşürmüyor (tulpar-engine geri bildirimi #21)

- Tanınmayan bir bölüm (`[gelecek]`) ya da anahtar (`[android] cutout`, onu
  tanımayan bir sürümde) eskiden parse'ı düşürüyordu ve sürücü **dosyanın
  tamamını** tek satırlık bir `(ignoring)` ile yok sayıyordu: `[ext] paths`
  gidiyor, `import "engine"` "şu an hiçbir eklenti yüklü değil" diye
  yanıltıcı patlıyordu; Android derlemesinde paket/ad/ikon/assets
  varsayılana düşerdi. Şimdi `[manifest] tulpar.toml:<satır>: warning:
  [android] key 'x' is not recognised (...) — ignored` basılır, o satır
  (bölümse altındaki satırlar) atlanır, **gerisi geçerli**.
- Biçimi bozuk satır (tanınan anahtarın yanlış tipli değeri, kapanmamış
  tırnak) hâlâ hata; mesaj artık `(ignoring the whole file)` diyor, Android
  yolu da `[android] ayarları UYGULANMADI` diye sonucu söylüyor.
- `tulpar pkg add/remove` tanınmayan anahtar varken dosyayı **yeniden
  yazmıyor** (geri yazım onları silerdi; eski davranış da reddetmekti).
- Kapı: `tests/toml_taninmayan_anahtar.sh` (`build.sh suites`): `[ext] paths`
  ile gerçek eklenti importu, `[build]` varsayılanları, uyarı satırları,
  `pkg add` reddi, bozuk değer kontrolü. Pozitif kontrol: e1bf5a44 ikilisine
  karşı 5/5 kırmızı.

### Eklendi — Android: ekran çentiği alanı ve hata ayıklanabilir APK seçenekleri (tulpar-engine geri bildirimi #17/#19)

- `tulpar.toml [android] cutout = "short_edges" | "default" | "never"` (ya da
  `TULPAR_ANDROID_CUTOUT`): API 28+ `windowLayoutInDisplayCutoutMode`
  `res/values-v28/styles.xml`'e yazılır (eski sürümler özniteliği tanımıyor,
  ana `values/` onu taşımıyor). Neden: Huawei P20 Pro'da (2026-10-08)
  pencere 2240 yerine 2159 piksel açılıyordu, solda çentik şeridi siyah
  kalıyordu. **Varsayılan değişmedi** (`default`): `short_edges` çentiği
  pencerenin içine alır, güvenli alanı bilmeyen eski bir oyunun arayüzü
  çentiğin altında kalırdı (tulpar-engine `eng_safe_inset_*` bu bilgiyi verir).
- `TULPAR_ANDROID_DEBUGGABLE=1`: `<application android:debuggable="true">` —
  `run-as` ve motorların yalnız-debug tanıları (tulpar-engine: kayıt dosyası
  adb'nin okuyabildiği dış dizinde, `setprop debug.tulpar.kayit dis`). Yalnız
  açıkça istenince; Play hata ayıklanabilir APK'yı reddeder.
- Kapı: `build.sh suites`'in Android derleme denetimi iki seçeneği de ölçüyor
  (seçenekli derlemede manifest + values-v28; KONTROL varsayılan derlemede
  ikisi de yok).
### Düzeltildi — çoklu bildirim modüller arasında; tek tipli çoklu bildirimin tanısı bildirim satırında (oyun geri bildirimi #7)

- `float sx, sy = ekrana(...)`: `ekrana` ana dosyanın içe aktardığı BAŞKA bir
  modülde (ya da ana dosyanın kendisinde) ise bu dosya onu kendisi import
  etmedikçe "coklu bildirimin sag tarafi `: (T, T)` bildiren bir fonksiyonun
  dogrudan cagrisi olmali" — normal çağrı `ekrana(...)` aynı fonksiyonu
  buluyordu. Kök neden: çoklu bildirim ayrıştırıcı şekeri, callee'nin tuple
  tipini ayrıştırma anında bilmeli ve modülün ayrıştırıcısı yalnız KENDİ
  import'larının imzalarını görüyordu. Artık kök (ana dosya) ayrıştırması
  programın bütün `: (T, T)` imzalarını yakalıyor (kendi + bütün import
  ağacı), modül ayrıştırmaları onu en düşük öncelikle miras alıyor; yerel ve
  kendi import'larının imzası kazanır. Görünürlük kararı kodgende (#5
  kuralı): sonra içe aktarılan kardeşin fonksiyonu ayrıştırmada kabul, kodgende
  normal çağrıdaki ipuçlu "bulunamadı". `tulpar typecheck` da modülü artık
  ayrıştırabiliyor.
- `bool bas, px, py = isaretci()` (`: (bool, float, float)`) üçünü de bool
  yapıyor — kural DEĞİŞMEDİ (tipi yazılmayan ad ilk adın tipini alır, C gibi;
  değiştirmek `float a, b = f()`yi `(float, int)` için sessizce int yapardı).
  Ama tanı bildirimde değil sonraki ATAMA satırlarında çıkıyordu, çünkü
  typeinfer tuple alanının tipini bilmiyordu. Artık bildirim satırında:
  `Type mismatch in declaration of 'px': expected bool, got float at line 2 —
  value 2 of the tuple is float; a name without its own type takes the FIRST
  name's type: write its type (..., float px = ...) or use var`. Yalnız
  sentezlenmiş `__tup_*` alanları tipleniyor (genel struct alanı tiplemesi
  yeni uyarılar doğururdu); tipli / `var` / genişleyen (int → float) yazımlar
  tanısız.
- Kapı: yeni `tests/coklu_bildirim_modul.sh` (8 denetim; eski derleyicide
  5'i kırmızı; miras tabloyu kapatan sabotajda 4'ü).
- Ek düzeltme (#5 ile #6'nın kesişimi): bir modül ana dosyayı geri içe
  aktarınca ana dosya modül tablosunda da görünüyordu ve fonksiyonları
  "modülün tanımladığı" sayılıp öne alınmıyordu — döngüdeki modül ana
  dosyanın fonksiyonunu göremiyordu (`tests/import_yolu.sh` döngü denetimi).

### Değişti — `import` yolu önce içe aktaran dosyanın dizinine göre, bulunamazsa çalışma dizinine göre (oyun geri bildirimi #6)

- `import "..."` çalışma dizinine göre çözülüyordu: `a/b/m1.tpr` içindeki
  `import "d/c.tpr"` (dosya `a/b/d/c.tpr`) `a/` dizininden `tulpar b/m1.tpr`
  ile koşunca "Import dosyasi acilamadi". Motor örnekleri bu yüzden
  `import "examples/davranis/x.tpr"` yazıyor ve yalnız `tulpar/`'dan
  çalışıyordu; oyun yalnız kendi dizininden. Yeni sıra (gömülü stdlib ve
  eklenti modülünden sonra): `<içe aktaranın dizini>/<ad>.tpr`,
  `<içe aktaranın dizini>/<ad>`, sonra ESKİ kural `<ad>`, `<ad>.tpr`
  (çalışma dizini), sonra `tulpar_modules/`. Ana dosya için "içe aktaranın
  dizini" ana dosyanın dizini (`tulpar oyun.tpr` için boş — eskisiyle aynı).
- Geriye uyumlu: çalışma dizinine göre yazılmış her import aynı dosyayı
  bulur — içe aktaranın dizininde AYNI ADLI başka bir dosya yoksa. Varsa
  içe aktaranın dizini kazanır ve uyarı basılır (`import "m.tpr" resolves in
  two places: ...`). Depo, motor örnekleri ve oyunda böyle bir durum yok
  (tarandı).
- Kural tek yerde: `src/common/import_resolve.{hpp,cpp}`. Kodgen, derleme
  önbelleğinin anahtar tarayıcısı, typeinfer ve ayrıştırıcının ön taraması
  aynı fonksiyonu çağırıyor (önceden dört elle yazılmış kopyaydı; typeinfer
  iç içe import'u içe aktaranın dizininden hiç aramıyordu). Önbellek
  anahtarı yeni sırayı görüyor — gölgelenen adayın varlığı da anahtarda
  (Tuzaklar 7n).
- Tekilleştirme DOSYA KİMLİĞİYLE (mutlak yol): eskiden import dizgisiyle
  (sınır denetimsiz 128'lik dizi) yapılıyordu — aynı dosyanın iki yazımı
  iki kez yükleniyor, aynı yazımın FARKLI iki dosyası (`"util"` = ./util.tpr
  ve alt/util.tpr) ikincisini SESSİZCE atlıyordu. Bir modülün ana dosyayı
  geri içe aktarması artık no-op (eskiden ana dosyanın üst düzey kodu iki kez
  koşuyordu). Aynı adlı DİZİN artık modülü gölgelemiyor (`import "davranis"`
  + `davranis/` dizini: Linux'ta fopen dizini açıyordu).
- Kapılar: yeni `tests/import_yolu.sh` (19 denetim; eski derleyicide 13'ü
  kırmızı) ve `tests/onbellek.sh`'e "içe aktaranın dizini" senaryosu (anahtar
  tarayıcısına eski kural verilince — sabotaj — ana dosyanın yanındaki modül
  geri gelince ISABET ve bayat çıktı: 98, doğrusu 3).

### Düzeltildi — modül, kendisini içe aktaran dosyanın fonksiyonunu da görüyor (oyun geri bildirimi #5)

- Bir modül ana dosyanın GLOBAL'ini okuyabiliyordu ama FONKSİYONUNU
  çağıramıyordu ("'ana_yardimci' adında bir fonksiyon bulunamadı"). Kök
  neden kodgen sırası: ana dosyanın globalleri import'lardan önce (Pass 0.1),
  fonksiyon imzaları sonra (Pass 1a) bildiriliyordu; modülün gövdeleri
  arada üretiliyordu. İç içe modüllerde ebeveynin imzaları zaten önce
  bildiriliyordu (Pass 0.15) — ana dosya tek istisnaydı. Artık bir modülün
  ANDIĞI (ve hiçbir modülün tanımlamadığı, hiçbir modülde değişken adı
  olmayan) ana dosya fonksiyonlarının imzaları import'lardan önce
  bildiriliyor. Yalnız onlar: eskiden derlenen hiçbir programda böyle bir ad
  yok, yani onların IR'i — fonksiyon sırası dahil — aynı (depodaki 226
  örnek/test ölçüldü). İlk sürüm BÜTÜN imzaları öne alıyordu; sıra değişti
  ve bölümlü nesne üretiminin ikili kimlik kapısı LLVM 18'de kırmızıya döndü
  (`tests/array_shape_cache.test.tpr`: tek nesne ile bölümlü ikilinin
  `.rodata`'sı 16 bayt kaydı).
- Kural (tek ve belgeli): bir modül kendi import'larını ve kendisini
  (doğrudan ya da dolaylı) içe aktaran her dosyanın üst düzey adlarını —
  global VE fonksiyon — metin sırasından bağımsız görür. Daha SONRA içe
  aktarılan kardeş modülü görmez (globalini de): hata artık kardeşin adını
  ve çözümü söylüyor (`bu dosyada import "b.tpr"; yazın`). Kırıcı değil:
  yalnız eskiden derleme hatası olan programlar derleniyor; aynı adlı
  fonksiyonda yerel tanım kazanır (K043) değişmedi.
- Kapı: yeni `tests/modul_ice_aktaran.sh` (8 denetim; eski derleyicide 4'ü
  kırmızı, öne almayı kapatan sabotajda 3'ü).

### Düzeltildi — içe aktarılan modüldeki hata modülün kendi dosyası ve satırıyla raporlanıyor (oyun geri bildirimi #4)

- İlk gerçek çok dosyalı oyun (motor deposu, "Küpler ile Kürelerin Savaşı")
  `savas.tpr` içindeki tanımsız bir çağrıyı `oyun.tpr:311` diye ve
  **oyun.tpr'nin** 311. satırının metniyle gösterdi: satır numarası modülün,
  dosya adı ve alıntı içe aktaranın. Kök neden: kodgen tanısı
  (`report_codegen_error`) hep kök dosyanın kaynak metnini/adını
  kullanıyordu; K056 (2026-09-27) yalnız ayrıştırma hatalarını düzeltmişti.
  Artık `ImportedModule` modülün kaynağını tutuyor ve `AST_IMPORT` kodgeni
  modülün globallerini/gövdelerini/üst düzey deyimlerini üretirken tanı
  bağlamını modüle çeviriyor (iç içe import kendi bağlamını kurup geri
  koyuyor; dönüşte kök dosyanın hatası yine kök dosyanın adıyla).
- Sözcükleyici hataları dosya adı taşıyor (`  --> mlex.tpr:3:12`; ilk satır
  aynı) ve tek kopya: typeinfer'in sessiz ön geçişi ile ayrıştırıcının
  import ön taraması aynı hatayı adsız ikinci kez basıyordu.
- LSP: modülün tanısı eskiden kök belgenin AYNI numaralı (masum) satırına
  konuyordu. Artık clangd'nin "In included file" kalıbıyla kök belgede ona
  götüren `import` satırında, mesaj `modul.tpr:6:` önekli, `relatedInformation`
  modülün kendi konumunu veriyor (`Diagnostic.file` / `anchor_line`).
- Kapılar: yeni `tests/modul_tani_konumu.sh` (kodgen hatası modülde, iç içe
  modül, dönüşte kök bağlam, sözcükleyici hatası modülde/ana dosyada/typecheck;
  eski derleyicide 7'nin 5'i kırmızı, bağlamı geri koymayan sabotajda
  "dönüşte kök bağlam" kırmızı) ve `tests/lsp_audit.py`ye modül tanısı (eski
  derleyicide tanı 5. satırda — masum satır).

### Hızlandı — Linux'ta link `ld.lld` ile (varsa): hello 42 → 15 ms, motor oyunu 68 → 22 ms

- Her programın ödediği sabit link bedeli ld.bfd'de ~42 ms (hello world'ün
  derlemesinin çoğu). `ld.lld` PATH'teyse sürücü `-fuse-ld=lld -Wl,-z,
  keep-text-section-prefix` ekliyor (Ryzen 7 9800X3D, en iyi 5: hello
  42 → 15 ms, eklentili motor oyunu `engine_dalga` 68 → 22 ms).
  `TULPAR_LD=bfd` eski yol, `=lld` / `=mold` zorlar; `TULPAR_CC` verilmişse
  dokunulmaz. macOS (ld64 84 / lld 78 ms — kazanç yok) ve Windows (MinGW
  ld 155 / lld 79 ms; çalışma hızı A/B'si ve lld'li suit koşumu yok, lld
  kullanıcı kurulumunda varsayılan değil — ayrı iş) değişmedi.
- Üretilen kod aynı: bfd ve lld ikililerinde kullanıcı fonksiyonları komut
  komut aynı (adres yüklemesinin gevşetme biçimi ve dolgu dışında).
  2026-10-05'in "lld callfn'i %19–22 yavaşlatıyor" bulgusu yerleşim
  gürültüsüydü: 8 farklı yerleşimde iki bağlayıcı aynı düzeyleri geziyor
  ({64–66, 75–81, 87–105, 120} ms); bugünkü kodda lld callfn'de 81 → 66.
- Kapılar: yeni `tests/bagliyici_secimi.sh` (varsayılan lld — `.comment`;
  `TULPAR_LD=bfd` ile bfd; `call()`; iki ikilinin kullanıcı kodu aynı; eski
  derleyicide kırmızı; CI'da ld.lld yoksa kırmızı — Linux CI `lld`
  kuruyor). `tests/bolumlu_emit.sh` kimlik ölçümünü bfd ile yapıyor (lld
  `.eh_frame`'i yeniden yazmıyor; bölümlü wings'te `.text` 64 B kayıyor) ve
  lld ayağında adres hariç komut akışını karşılaştırıyor (ters sıra pozitif
  kontrolüyle). Önbellek anahtarı seçilen bağlayıcının kimliğini içeriyor.
- Ölçüm tuzağı (Tuzaklar 7s): yorum satırı öneki ikiliyi değiştirmiyor —
  #475'in "0–3 önek satırı" ölçümü KOD önekiyle yeniden yapıldı, sonuç aynı.

### Düzeltildi — `a[4294967297]` sessizce `a[1]`e erişiyordu (Tuzaklar 7r)

- Satır içi dizi erişimi indeksi 64 bitte sınıyor ve tutmazsa runtime'a
  düşüyordu; runtime ise indeksi `(int)` ile kesiyordu: 2^32 + 1 → 1. Sonuç
  sınır dışı hatası yerine başka bir elemana erişim — okuma `a[1]`i
  döndürüyor, yazma `a[1]`i DEĞİŞTİRİYORDU. Aynı kesme `s[i]` dizgi
  indeksinde, `ord`, `substring` ve `arena_restore` / `arena_drop`ta vardı.
  Artık 64-bit indeks int'e DOYURULARAK iniyor (uzunluklar ≤ INT32_MAX:
  doyurulmuş değer her sınır sınavında gerçek değerle aynı sonucu verir);
  küçük indekslerde davranış aynı.
- Test `tests/dizi_indeksi_64.test.tpr` (kutulu dizi, tipli `int[]`, dizgi /
  `ord` / `substring`; 2^32 ± k): eski derleyicide kırmızı ("expected 8 got
  99" — sessiz yazma). Web/Android ön derlenmiş runtime arşivleri yeniden
  üretilene kadar o hedeflerde eski davranış sürer (imza değişmedi).

### Düzeltildi — hata ayıklayıcı struct dizisini ve kutulu struct'ı `print` gibi gösteriyor

- gdb/DAP yazıcısı (`tools/gdb/tulpar_printers.py`, `tulpar debug`'a gömülü)
  tipli struct dizisini `<struct_array @0x57a930>`, kutulu struct'ı ad
  etiketsiz `{"x": 1, ...}` gösteriyordu. Şimdi program çıktısıyla aynı:
  `[P { x: 1, y: 2.5, ok: true }]`, `S { ad: "z", n: 3 }`; f32/i32/C bool
  alanlı (C yerleşimli) dizi de (`[T { a: 0.5, b: 7, c: false }]`).
  Kutulu struct'ın adı runtime'ın `g_struct_tag_names` tablosundan
  (#460, `Obj::struct_tag`) sembol adresiyle okunuyor.
- Kapı `tests/dap_audit.py`: dört yeni yerel (DAP + `--gdb-script` ile düz
  gdb); eski yazıcıyla dördü de kırmızı.

### Derleme hızı — okuma yavaş yolundan sonra şekil tazelemesi yok: nbody 345 → 268 ms

- Döngünün dizi şekil önbelleği (idata/count) her erişim YAVAŞ yolundan sonra
  önbellekteki bütün diziler için tazeleniyordu ve LLVM tazeleme fonksiyonunu
  her yerde satır içi açıyordu: nbody'nin `t_advance.f`inde 132 çağrı,
  optimizasyon sonrası komutların %32'si. Okuma (`vm_get_element` /
  `vm_array_get`) artık depoyu değiştirmiyor (eskiden kutusuz diziyi
  kutulayıp `idata`yı serbest bırakıyordu — tazeleme o yüzden vardı); okuma
  sonrası tazeleme kalktı, yazma sonrası duruyor. Değişmez iki yerde yazılı.
- Ölçüm (`tulpar build`, 7 koşu en iyi): nbody **345 → 268 ms** (optimize
  160 → 111, emit 126 → 99), matmul 91 → 85, loop_versioning.test 667 → 646;
  wings değişmedi. Çalışma hızı (`benchmarks/fair` resmî `BENCH_N`) gürültü
  içinde; 7 çekirdek + `recursion/` ikili bayt bayt aynı.
- `TULPAR_OKUMA_TAZELE=1` eski davranış. Kapı `tests/okuma_tazeleme.sh`
  (IR'da tazeleme 46 → 8 iki yönlü, okuma yavaş yolu sonrası doğru sonuç,
  pozitif kontrol: yazma tazelemesi atlanınca aynı biçim bozuluyor).
- Denenip atılan (Performance.md): kutulu işlemin yavaş yolunu noinline
  yardımcıya taşımak wings'i 479 → 446 ms yapıyordu ama tipsiz dizgi/karışık
  işlemlerde komut +%8,5 — çalışma hızından ödemek, gönderilmedi.

### Performans — struct dizisi döngü sürümü `while` biçiminde: 59,5 → 18,9 ms

- #453 yalnız `for (i = E; i < UB; i = i + K)` biçimini sürümlüyordu; aynı
  gövde `int i = 0; while (i < n) { ...ps[i]...; i += 1; }` ile her erişimde
  sınır sınavı ödüyordu (particles adımı fonksiyonda: `for` 15,0 ms, `while`
  59,5 ms). Artık `while` da tanınıyor: artım gövdenin son deyimi, öncesinde
  `i` bağlanmıyor; döngü başında aynı tek sınav, hızlı kopyada `ps[i]` tek
  GEP ve kutulu `int i` native gölgede (çıkışta geri yazılıyor). `continue`
  artımı atlar — `i` değişmez, kanıt geçerli; sınır dışı hâlâ hata.
- Ölçüm (`taskset -c 2,3`, en iyi 7): **59,5 → 18,9 ms** (1 536 → 516 M
  komut — `for` biçimiyle aynı komut sayısı). `benchmarks/fair` ve
  `recursion/`: ikili bayt bayt aynı. Derleme yalnız bu kalıpta (gövde iki
  kopya, `for` sürümüyle aynı bedel): 85 → 91 ms.
- `TULPAR_NO_SVER_WHILE=1` kapatır. Kapılar: `tests/struct_dizi_while.test.tpr`
  (8 test) ve `tests/struct_dizi_surum.sh` "while" bölümü (karar, sınır dışı,
  IR, kapatma iki yönlü, `TULPAR_SVER_WHILE_SINAMA=golge` sabotajı kırmızı).

### Hızlandı — `split` sonucu kutusuz dizgi deposunda: `parse` 223,4 → 185,1 MB

- `split` parça tablosu artık `ObjString *` (`ARR_ELEM_STR`): eleman başına
  16 B `VMValue` yerine 8 B (wasm32'de 4). benchmarks/fair `parse` (5M
  parça): tepe bellek **223,4 → 185,1 MB (−17 %)**, süre **71,6 → 69,2 ms**
  (Ryzen 7 9800X3D, `taskset -c 6,7`, repo dışında A/B, en iyi 7; kaynağa
  0–3 KOD satırı önekiyle — dört farklı yerleşim — aynı fark). Öteki 12 çekirdek gürültü içinde. Bir
  depolama ayrıntısı: dizgi olmayan bir değer yazılınca dizi kutulu depoya
  döner, eleman türleri korunur. `TULPAR_NO_STRARR=1` kapatır (A/B).
- Kutusuz depodan okuma tek yerde (`arr_unboxed_get` / `arr_get`, vm.hpp).
  Yalnız okuyan yollar (`print`/`toString`, json, `join`, `contains`,
  `indexOf`, `at`, `pop`, `remove_at`, kalıcı kopya) diziyi artık kutuya
  çevirmiyor — tamsayı/float dizileri için de.
- "Tamsayı depo mu" sınavı `elem_bits != ARR_ELEM_F64` yerine
  `elem_bits > 0` (codegen şekil/sürüm sondaları, bekçili yazma, `push`):
  eski sınav dizgi deposunu tamsayı sanırdı (Tuzaklar 7q).
- Kapılar: `tests/split_toplu.sh` (parça başına 32 B < 37; `depo dizgi` tanı
  satırı; aynı koşumda `TULPAR_NO_STRARR=1` ile 40 B — pozitif kontrol; eski
  derleyicide kırmızı), yeni `tests/dizgi_dizisi_deposu.test.tpr` (anlam:
  okuma, push/pop/remove_at, elle insert + sıralama, karışık türe dönüşme,
  global/json/kalıcı kopya, checkpoint, 4 thread — beş sabotajın beşi
  kırmızı), `tests/dap_audit.py` (gdb yazıcısı dizgi deposunu okuyor).

### Düzeltildi — `match` deseninin sonucu struct'ın temsiline bağlıydı

#460'ın notu ("match öznesinin heap struct'ı (OBJ_STRUCT) konumsal yazılır ama
dışarı sızmıyor") ölçülerek sınandı; sızıyordu ve desenler de etkileniyordu
(taban derleyici, 2026-10-06):

- Kolda `__match_0` yazmak gizli özneyi (OBJ_STRUCT: alan adı/tipi yok)
  dışarı veriyordu: `R { 4612811918334230528, 0, 3 }` (2.5'in bit deseni,
  bool 0/1), `toJson` → `null`; aynı adlı bir yereli de gölgeliyordu. Gizli
  yerel artık tanımlayıcı olamayan bir adla (`match.N`).
- Tipli desen (`Q{x}`) yalnız çıplak tipli yerelde eşleşiyordu:
  `match mk() { Q{x} => .. }`, `match qs[0] { .. }`, `match arr[0] { .. }`
  (kutulu struct), tipsiz parametre → hep `_`. Şimdi struct değeri veren
  her ifade (çağrı, struct dizisi elemanı, `pop(d)`) özne kutusuna iniyor;
  `aot_struct_type_is_ptr` ad etiketli json nesnesini (Obj::struct_tag) de
  aynı tipin değeri sayıyor; struct dizisinin tipsiz okunan / `pop`lanan
  elemanı artık ad etiketi taşıyor (`print` `Q { x: 1 }`).
- Anonim desen (`{ok}`) `str` alanlı struct'ta eşleşip tümü skaler struct'ta
  eşleşmiyordu; struct öznesinde anahtar alan adına derleme zamanında
  çözülüyor (olmayan alan, json'daki eksik anahtar gibi `0`).
- Kapılar: `tests/match_struct_ozne.test.tpr` (taban derleyicide 3/3
  kırmızı), `tests/match_gizli_ozne.sh` (kolda `__match_0` derlenmemeli;
  pozitif kontrol: geçerli adla `R { f: 2.5, ok: false, n: 3 }`; tabanda
  kırmızı). OBJ_STRUCT'ın konumsal metni (`repr_value`) artık hiçbir
  Tulpar ifadesinden ulaşılamıyor — DAP da gizli yereli göstermiyor
  (DWARF'ta yok, ölçüldü).

### Düzeltildi — Windows CI "Ornekler" adımı bir kez `exit code 3840` ile kesildi

- 3840 = 0x0F00. MSYS2 süreci sinyalle ölünce Cygwin-dışı ebeveynine (Actions
  runner'ı) bildirdiği kodun baytlarını çeviriyor (msys2-runtime
  `pinfo::exit`): 0x0F = sinyal 15. Yani adımın **dış kabuğu SIGTERM ile
  öldü** (PR #470, iş 111891244750; yetim kalan süreçlerden biri tam o anda
  smoke'ta olan `wings_features_api`). Çözüm her koşumda ölçülüyor:
  `tools/win_sinyal_kodu.ps1` (`exit 3` → 3, `kill -TERM $$` → 3840).
- Adımda SIGTERM gönderen tek yer `build.sh`'in sunucu smoke'unu durduran
  `kill -TERM`. MSYS2 o sinyali yerel `.exe`'ye `exit_process_tree()` ile
  iletiyor; ağaç Windows'un `th32ParentProcessID` alanından kuruluyor ve alan
  ebeveyn ölünce bayatlıyor (PID yeniden kullanılabilir, yaratılma zamanı
  karşılaştırılmıyor). Ebeveyni ölmüş HERHANGİ bir süreç, o PID'i yeniden
  almış smoke ikilisinin "çocuğu" sayılıyor ve yürüyüş onun altına iniyor:
  yoldaki MSYS2 grup lideri SIGTERM, yerel süreç `TerminateProcess` yiyor.
  Ölçüldü (bu PR'ın Windows koşumu): dış kabuğun ata zinciri `cmd.exe ←
  Runner.Worker ← Runner.Listener ← … ← wininit.exe ← 724 ÖLÜ, PID başka
  bir süreçte`; `timeout` süreçleri grup lideri ve ebeveynleri ölü. Yani
  PID 724'ü alan bir smoke ikilisine `kill` dış kabuğu (3840) — ve yolda
  Runner.Worker'ı — vurabiliyor. (Runner kaybı #467 ile ilişkisi
  kanıtlanmadı; aynı yol onu da açıklayabilir.) `build.sh`
  smoke'u Windows'ta artık Windows PID'iyle doğrudan `taskkill /F` (ağaç
  yürüyüşü yok) ile durduruyor (`smoke_durdur`); görüntü adı ikiliyle
  eşleşmezse eski yola dönüp `[tani]` satırı basıyor.
- Tanı: Ornekler/Suitler adımlarının dış kabuğu SIGTERM'i yakalayıp uyarı
  basıyor ve ölmüyor (testlerin gerçek sonucu sayılır);
  `tools/win_ebeveyn_izi.sh` dış kabuğun Windows ata zincirini ve ilk ölü
  (bayat) ebeveyni basıyor. Tuzaklar 7p.

### Performans — int dizi döngüsünde i32 sığma sınavı döngü başına: int matmul 120,8 → 53,7 ms

- `int[]` iç içe döngüsünün en içteki `for`u (#438) her turda yazılan değerin
  i32'ye sığdığını sınayıp sığmazsa genel gövdeye atlıyordu; bu erken çıkış
  döngüyü vektörleştirilemez yapıyordu (int matmul N=640, fonksiyon içinde:
  120,8 ms, sınavın üç komutu örneklerin %79'u; C int64 67,6). Artık döngü
  başında bir kez değerin bit boyu sınırı hesaplanıyor — okunan aralıkların
  OR(x ^ (x >> 31)) taraması, değişmez adlar, `+ - *` kuralı; sınır ≤ 30 ise
  yazma her zaman sığar ve sınavsız gövde koşuyor (LLVM i32'ye daraltıp
  vektörleştiriyor), değilse bugünkü gövde. Yazılan dizi yalnız aynı indekste
  okunuyorsa ve öteki diziler aynı depoyu paylaşmıyorsa (çalışma zamanında
  sınanır).
- Ölçüm (`taskset -c 2,3`, dönüşümlü): int matmul **120,8 → 53,7 ms** (C
  int64 `gcc -O2` 67,6). `benchmarks/fair` ve `recursion/`: ikili bayt bayt
  aynı. Derleme: bu kalıbı içeren programda +~11 ms (üçüncü gövde), öteki
  programlarda aynı.
- `TULPAR_NO_IAVB=1` kapatır. Kapılar: `tests/int_aralik.test.tpr` (10 test,
  sürümsüz ikize karşı eleman eleman) ve `tests/int_golge.sh` (karar, IR,
  kapatma iki yönlü, `TULPAR_IAVB_SINAMA=sinir` sabotajı kırmızı).

### Düzeltildi — `import "router"` ve `import "tulpar_api"` depo dışında derlenmiyordu

- Gömülü `router` kendi içinde `import "lib/http_utils.tpr"`, gömülü
  `tulpar_api` de `import "lib/router.tpr"` yazıyordu. Bu yollar çalışma
  dizinine göre DİSKTEN çözüldüğü için kurulu `tulpar` ile başka bir dizinde
  `import "router"` eden program "değişken tanımlanmamış / fonksiyon
  bulunamadı" ile düşüyordu (ölçüldü 2026-10-05, v3.39.6). Depo kökünden
  koşan bütün testler `lib/` orada olduğu için bunu göremiyordu. İkisi de
  artık gömülü adla import ediyor (`"http_utils"`, `"router"`).
- Yeni kapı `tests/gomulu_import_disarida.sh` (`build.sh suites`): gömülü
  kitaplıkların hiçbiri disk yolu import etmemeli (statik; yapay ihlalli
  pozitif kontrol her koşumda) ve `lib/` olmayan geçici bir dizinde her gömülü
  modül derlenip (grafik olmayanlar) koşmalı. Eski derleyicide `router` ve
  `tulpar_api` ayakları kırmızı.
- `tests/onbellek.sh`: "gömülü modülün disk importu" senaryosu artık var
  olmadığı için aynı anahtar yolu iki kademeli yerel modülle sınanıyor; Linux'ta
  depo kökünde kalmış bir `tulpar.exe` sürücü kopyasını yanlış dosyaya
  yönlendirmiyor (`.exe` yalnız MSYS2'de).

### Performans — tipli fonksiyonun `int` parametreleri ham i64: qsort 70,5 → 65,3 ms

- `func qs(int[] a, int lo, int hi)` gibi tipli ama native ABI'ye sığmayan
  (dizi parametresi, dönüşsüz, gövdesi native alt kümenin dışında) fonksiyon
  kutulu `t_qs.f`de derleniyordu: her çağrıda `int` parametrelerin zorlaması,
  `lo + hi` / `lo < j` etiket dağıtımı, 1272 baytlık çerçeve. Ölçüldü
  (Ryzen 7 9800X3D, `perf_event_open` örneklemesi): prolog + epilog
  örneklerin %14'ü.
- Artık ikinci bir giriş `t_<ad>.n`: `int` parametreler ham i64, gövde aynı
  kod yolundan. Doğrudan çağrı argüman statik INT/bool/float ise oraya
  gidiyor, kutulu argümanda satır içi etiket sınavı; `t_<ad>.f` de
  (zorlamadan sonra) `int` parametreler INT ise `.n`ye geçiyor — `call()`,
  fonksiyon değeri ve motor kancaları (`aot_func_lookup`) da hızlı gövdeye
  iniyor. **Anlam değişmiyor:** `int` parametreye gelen dizgi eskisi gibi
  dizgi kalıyor (`.f`nin kutulu gövdesi; soğuk, döngü sürümsüz). Kapsam:
  parametre yeniden bağlanmıyor, gövdede lambda/match yok, kapanış
  yakalamıyor, async/main/struct değil, `--debug` değil, gövde ≤ 100 AST
  düğümü (büyük gövdede çağrı başına kazanç yok, kopya derleme süresi).
- Ölçüm (`taskset -c 2,3`, dönüşümlü, en iyi 7): qsort **70,5 → 65,3 ms**
  (646,6 → 586,1 M komut; C 57,1); küçük tipli fonksiyon döngüde (20 M
  çağrı) 58,8 → 44,0 ms. `benchmarks/fair`in öteki 12 çekirdeği ve
  `recursion/` 6 programı: ikili bayt bayt aynı. Derleme süresi: wings
  örnekleri gürültü içinde (479 → 483, 512 → 506 ms), qsort 127 → 142 ms
  (`qs` gövdesi iki kez üretiliyor).
- `TULPAR_NO_YEREL_GIRIS=1` kapatır. Kapılar: `tests/yerel_giris.test.tpr`
  (12 test; qsort referans sıralamaya karşı eleman eleman) ve
  `tests/yerel_giris.sh` (IR yapısı, kapatma anahtarı iki yönlü, açık ==
  kapalı, sabotajla kırmızı); `tests/int_golge.sh`in matmul kararı yerel
  giriş kapalıyken ölçülüyor (açıkken `n` zaten native).

### Eklendi — derleme önbelleği: `tulpar dosya.tpr` aynı girdiyle ikinci kez derlemiyor

- `tulpar dosya.tpr` her koşuda baştan derliyordu. Artık ikili içerik adresli
  bir anahtarın adıyla önbellekte duruyor (`~/.cache/tulpar/run/`; macOS
  `~/Library/Caches/tulpar`, Windows `%LOCALAPPDATA%\tulpar\cache`,
  `TULPAR_CACHE_DIR` ezer) ve isabette DOĞRUDAN oradan çalışıyor — kopya yok.
  Ölçüldü (2026-10-05, Ryzen 7 9800X3D, medyan): 28 satırlık wings örneği
  576 → 6,9 ms, `benchmarks/fair/nbody` 448 → 43,9 ms (programın kendisi
  39,2), boş program 48,2 → 4,4 ms; `tulpar build` isabeti 8,0 → 3,9–6,8 ms.
  Iska yolunun ek maliyeti turla eşlenmiş ölçümde gürültünün içinde;
  `benchmarks/fair`'in 13 çekirdeğinde IR ve ikili bayt bayt aynı.
- Yazma asla üzerine yazmaz: geçici ad → POSIX `link()` / Windows bayraksız
  `MoveFileEx`; aynı programı N süreç aynı anda derlerse kazananınki
  kullanılır (koşan `.exe`nin üstüne yazılmaz). Tavan 512 MB
  (`TULPAR_CACHE_MAX_MB`), LRU. Derlemenin stderr'i (kodgen uyarıları)
  saklanıp isabette aynen basılıyor; `[typecheck]` ön geçişi her koşuda canlı.
- `tulpar cache [info|clean|dir]`; `TULPAR_AOT_NOCACHE=1` kapatır;
  `TULPAR_CACHE_RAPOR=1` her kararı basar (`=2` anahtarın düz metni).
  Önbellek dışı: web/Android hedefleri, `--debug`, `--sanitize` ve derlemeyi
  GÖZLEMLEYEN değişkenler (`TULPAR_AOT_EMIT_LL`, `TULPAR_AOT_TIME`,
  `TULPAR_DBG_VER` …: isabet, gözlemlenmek istenen derlemeyi atlardı).
- Kapılar (`build.sh suites`): `tests/onbellek.sh` (52 denetim: isabet hızı;
  kaynak / yerel ve paket-yerel import / mtime'ı geri alınmış içerik /
  `TULPAR_NO_FVER` / eklenti ve runtime arşivi / `tulpar.toml` / gömülü
  modülün disk importu değişince ıska ve doğru çıktı; uyarı yeniden basımı;
  8 paralel süreç; tavan; öz denetimin pozitif kontrolü) ve
  `tests/onbellek_anahtari_kapisi.py` (anahtar dışı bırakılan bir ortam
  değişkeni derleyici tarafında okunursa kırmızı; yapay ihlal ağacıyla pozitif
  kontrol). Bulgu: gömülü `router` `import "lib/http_utils.tpr"` yazıyor ve
  bu çalışma dizinine göre DİSKTEN çözülüyor — depo kökü dışında
  `import "router"` derlenmiyor (bu PR'da düzeltilmedi; anahtar o dosyayı
  görüyor).

### Düzeltildi — `tulpar build` önbelleği girdilerin yarısını görmüyordu (bayat "Cache hit")

- Önbellek mtime'a bakıyordu (çıktı kaynaktan, yerel import'lardan, eklenti
  dosyalarından ve sürücüden yeni mi). Kod üretimini değiştiren ortam
  değişkenlerini, runtime arşivini, paket-yerel kardeş import'ları
  (`tulpar_modules/<p>/<ic>.tpr`), gömülü modülün diskten import ettiği
  dosyayı ve mtime'ı geri alınmış içeriği görmüyordu. Ölçüldü (v3.39.6):
  `TULPAR_NO_FVER=1` ile ikinci `build` "Cache hit" deyip float sürümlü ESKİ
  ikiliyi bıraktı (taze derleme farklı ikili, IR'de `fv.el` 4 → 0); kardeş
  import değişince eski çıktı (100, doğrusu 200). Bir sabotaj ölçümü bu
  yüzden yanlışlıkla yeşil çıkmıştı; A/B yapan ~20 kapı
  `TULPAR_AOT_NOCACHE=1`i hatırlamak zorundaydı.
- Anahtar artık çıktıyı belirleyen her girdinin SHA-256'sı: sürücü (sürüm +
  ikili kimliği + yüklü `libLLVM`), kaynak ve geçişli import'ların İÇERİĞİ
  (çözüm sırası kodgenle aynı), `tulpar.toml`, eklenti bildirim/modül
  içeriği + arşiv kimlikleri, runtime/tame/OpenSSL arşivleri, bağlama
  sürücüsü + `ld`, hedef + CPU, kip/çıktı adı, dil ve
  `src/aot/aot_cache_env.inc`'in dışlamadığı HER `TULPAR_*` (güvenli yön:
  fazlası gereksiz ıska, eksiği bayat ikili). "Kimlik" = boyut + mtime(ns) +
  ctime(ns) + inode (Windows: NTFS ChangeTime + dosya kimliği) — ctime geri
  alınamaz. Kayıt `~/.cache/tulpar/build/` altında; ikiliye hiçbir şey
  eklenmiyor/yazılmıyor (macOS imzası, Tuzaklar 7l). Kodgenin okuduğu bir
  dosya anahtarda yoksa (çözüm kuralı ayrıştıysa) sonuç önbelleğe yazılmıyor.
  Eski `binary_has_debug_info` / `binary_is_asan` taramaları (her isabette
  ikiliyi iki kez okuyordu) kalktı: ikilinin kimliği tutmazsa ıska.

### Hızlandı — `import` edilen gömülü kitaplığın KULLANILMAYAN fonksiyonları artık derlenmiyor

- `import "wings"` 28 satırlık bir programa ~160 kitaplık fonksiyonu
  getiriyordu ve hepsi her derlemede -O3 + nesne üretiminden geçiyordu.
  Sebep yalnız dış görünürlük değildi: `main`'in girişindeki
  `aot_register_func` kayıtları (call() önbelleği) her fonksiyona bir IR
  kullanımı veriyordu, GlobalDCE hiçbirini atamıyordu. Artık optimizasyondan
  ÖNCE: gömülü stdlib modüllerinin, programın hiçbir yerinde ADI geçmeyen
  (dizgi literali, tanımlayıcı, nesne anahtarı; birleştirmeye giren 3+
  harfli dizginin önü/sonu) fonksiyonlarının kaydı çıkarılıyor, sembolleri
  `internal` oluyor, GlobalDCE koşuyor; doğrudan çağrıyla canlı kalanlar
  aynı yerde yeniden kaydediliyor. Ana programın ve diskten/eklentiden gelen
  modüllerin fonksiyonlarına hiç dokunulmuyor (motor kancaları adla buluyor).
  Kaçış: `TULPAR_AOT_KEEP_ALL=1`; teşhis: `TULPAR_AOT_STRIP_DEBUG=1|2`.
- Ölçüldü (2026-10-05, Ryzen 7 9800X3D, `tulpar build`, 7 tekrarın
  medyanı, ms): wings_groups_test 876 → 665, api_wings_crud 857 → 685,
  wings_todo_api 878 → 695; test paketleri accessors 111 → 75, json
  119 → 95, strings 151 → 121; wings programında tanımlı fonksiyon
  332 → 122. `benchmarks/fair`'in 13 çekirdeği gömülü kitaplık import
  etmiyor: üretilen IR bayt bayt AYNI (çalışma hızı değişmedi).
- Kapı `tests/gomulu_ayiklama.sh` (`build.sh suites`): ayıklama etkin mi,
  `call("created")` ve kurulan ad (`"crea" + son`) çalışıyor mu; pozitif
  kontrol `TULPAR_AOT_STRIP_SINAMA=kok-yok` ile aynı program düşüyor.
  Bulgu: kapı olmadan bütün paketler ve örnekler sabotajda da YEŞİLDİ.

### Hızlandı — `build.sh suites` paralel; sunucu örnekleri sabit `sleep 2` yerine hazır olma yoklaması

- `build.sh suites` her şeyi SERİ koşuyordu (CI'ın en uzun adımı; main
  37315976494: Linux 240 s, macOS 330 s, Windows 201 s). Yerelde ölçüldü
  (Ryzen 7 9800X3D): toplam 106 s — 117 paket 36 s, `.sh` kapıları 25 s,
  `.py` kapıları 25 s. Artık paketler ve 49 bağımsız kapı `xargs -P` ile
  paralel; ZAMAN / RSS / PORT / AOT önbelleği ölçen 15 kapı (`kapi_seri`)
  ve satır içi ölçümler (perf_pair, android dumanı) yerinde ve SERİ, paralel
  kuyruk onların yanında hiç koşmuyor (kuyruk en sonda boşaltılıyor). Her
  işin çıktısı ayrı dosyada, sırayla basılıyor; sonda en yavaş 10 iş.
  Yerelde 107 s → 49 s (`TULPAR_TEST_JOBS=1` eski seri davranış). CI
  suites adımı için tablo PR #469'da. Windows'ta işçi sayısı ölçülerek
  seçildi (main seri 201 s): 1 işçi 304 s, 2 işçi 218 s, 4 işçi 154 s; tek
  işçinin yavaşlığı iş başına `bash -c` kabuğundan (MSYS2'de ~0,3 s), bu
  yüzden xargs işçi başına birden çok iş veriyor.
- Kapıların hiçbiri gevşemedi: düşen paket ve düşen paralel kapı kırmızı
  (sabotajla ölçüldü: kasıtlı düşen paket → "Some suites failed!", kasıtlı
  düşen kapı → "Dusen paralel kapilar" + çıkış 1); işçisi hiç koşmayan iş
  de düşme sayılıyor.
- `build.sh test`: probe'u olan sunucu örnekleri 2 s beklemek yerine portu
  0,1 s aralıkla yokluyor (üst sınır aynı 2 s; süreç ölürse hemen çökme
  dalı). Port bilinmeyen örneklerde 2 s'lik çökme penceresi aynen duruyor.
  Her örneğin süresi (ve GNU time varsa tepe RSS'i) basılıyor.
- Windows'ta `tulpar dosya.tpr` sabit `tulpar_run_tmp.exe/.o` adını
  kullanıyordu (POSIX dalı 2026-09-01'den beri süreç kimlikli): iki `tulpar`
  aynı dizinde aynı anda koşunca birbirinin ikilisini eziyordu. Paralel
  suites ilk Windows koşumunda (PR #469) 117 paketin HEPSİ "AOT compile/link
  failed" ile düştü; ad artık `tulpar_run_tmp.<pid>`.
- Windows: `tools/win_kaynak_izle.sh` örnekler/suitler adımı sırasında 5 s'de
  bir boş belleği ve en büyük süreçleri yazıyor; `if: always()` adımı basıyor
  (#467'deki runner kayıplarının kök nedeni ölçülmüyordu). İlk ölçüm
  (sağlıklı koşum): boş bellek tüm adım boyunca ~13 GB, örnek başına tepe RSS
  171–191 MB, en yavaş örnek 6,6 s (wings) — bellek tükenmesi YOK; asılma
  yeniden olursa iz bu adımda kalır.

### Düzeltildi — `pipefail` altında `echo "$out" | grep -q` eşleşme varken kırmızı dönebiliyordu

- 19 test/araç betiği (39 satır) `set -o pipefail` altında çıktıyı `grep -q`'ya
  boruyla veriyordu. `grep -q` eşleşmeyi bulunca çıkıyor, `echo` hâlâ
  yazıyorsa SIGPIPE (141) alıyor ve pipefail borunun durumunu 141 yapıyor:
  eşleşme VARKEN sahte kırmızı, `! echo | grep -q` biçiminde sahte yeşil.
  Belirlenimsiz — çıktı boyutuna ve pipe tamponuna bağlı. Ölçüldü
  (2026-10-05, Linux x86_64, bash 5.3, 200 tekrar): 24 KB'ta 0, 39 KB'ta 1,
  49 KB'ta 12, 64 KB'ta 190, 73 KB+ 200 sahte kırmızı; here-string ve `[[ ]]`
  biçimleri her boyutta 0. macOS'ta pipe tamponu 16 KB'tan başladığı için
  eşik orada daha düşük. Hepsi `grep -q … <<<"$out"` biçimine çevrildi (mantık
  aynen; `-F`/`-E`/`-i`/`-x` bayrakları ve `!` korunuyor).
- Yeni kapı `tests/pipefail_grep_kapisi.sh` (`./build.sh suites`'in başında):
  pipefail'li betiklerde ve iş akışı YAML'lerinde `| grep … -q|-m|--quiet`
  kalıbını kırmızı yapar; kendi pozitif kontrolünü (kasıtlı kalıplı örnek
  dosya kırmızı, düzeltilmiş/yorum/pipefail'siz örnek yeşil) her koşumda
  koşar. Düzeltme öncesi ağaçta 19 dosya / 39 satır kırmızı.
  Ayrıntı: docs/mindmap/Tuzaklar.md §2 "altıncı yalan biçimi".

### Değişti — macOS'ta TLS kullanan `tulpar build` çıktısı 5,6 → 3,2 MB, sade program 390 → 51 KB

- Link satırı `-rdynamic -Wl,-dead_strip -Wl,-hidden-ltulpar_runtime`. `-rdynamic`
  ld64'te `-export_dynamic` ve her global'i dead-strip kökü yapıyordu; #463'te
  ölçülen "`-dead_strip` kazanç yok"un sebebi buydu. Runtime arşivi gizli
  bağlanınca (Linux'taki `--exclude-libs,ALL` karşılığı) onun ve içindeki
  OpenSSL'in kullanılmayan kısmı atılıyor; kullanıcı sembolleri açık kalıyor
  (`call()`).
- Yayın CI'ı OpenSSL'i kaynaktan, yalnız TLS'nin kullandığı parçalarla derliyor
  (`tools/openssl_kucuk_derle.sh`, `no-legacy no-engine no-deprecated no-quic …`).
  Sürüm her koşumda Homebrew openssl@3'ten okunur (yama gecikmez), tarball
  `.sha256` ile doğrulanır, `--openssldir` aynı (sertifika yolu değişmez).
  `http_fetch.cpp` `OPENSSL_init_ssl`e geçti (`no-deprecated`).
- Ölçüldü (2026-10-05, macOS CI arm64, OpenSSL 3.6.4): TLS programı
  5 585 296 → 3 190 480 bayt (-%43; dead_strip+gizleme tek başına -%20, küçük
  OpenSSL tek başına -%25); sade `print` 390 168 → 50 616. Bedel: küçük
  OpenSSL soğuk 57 s, önbellekte ~0. Tablo: docs/mindmap/Build System.md.
  Linux ve Windows değişmedi.

### Belge — eski macOS varlık adlarının kaldırılma koşulu

- `*-macos-universal` geçiş kopyaları **şimdi kaldırılmıyor**; koşul
  RELEASING.md "Old macOS asset names — when they go"da ve
  `tools/eski_macos_adlari.py` onu ölçüyor (çıkış 0 = kaldırılabilir): en erken
  2026-12-04 (v3.39.0 + 60 gün), son 30 günde iki adı birden taşıyan
  sürümlerde eski ada 0 indirme, sitedeki install.sh ve motor CI'ı yeni adda.
  Eski adı indiren son `tulpar update` v3.38.5; v3.39.0 ilk yeni adlı.
  Ölçüldü (2026-10-05, `gh api …/releases`): v3.39.0'da eski adlar 9 + 9,
  yeni adlar 16 + 16 indirme; install.sh hâlâ eski adda, motor yeni adda.

### Düzeltildi — macOS'ta `tulpar build` çıktısı Homebrew openssl@3'e bağlanıyordu

- #462 sürücüyü Homebrew'suz açılır yaptı ama **kullanıcı programları** değil:
  link satırı `-L/opt/homebrew/opt/openssl@3/lib -lssl -lcrypto` taşıyordu ve
  ld64 aynı dizinde `.dylib`i `.a`ya tercih ediyor — üretilen her ikili
  `libssl.3.dylib`/`libcrypto.3.dylib`e bağlıydı; openssl@3 olmayan Mac'te ise
  link `ld: library 'ssl' not found` ile düşüyordu (ölçüldü 2026-10-05, macOS
  CI, kapı düzeltmesiz kırmızı). Artık macOS'ta OpenSSL'in statik arşivleri
  `libtulpar_runtime.a`nın **içine** katılıyor (`libtool -static`, CMake
  `TULPAR_TLS_IN_RUNTIME`) ve sürücü `-lssl`/`-lcrypto` ile OpenSSL `-L`lerini
  hiç yazmıyor. Tek arşiv, kullanıcıya görünen bir şey yok. Ölçüldü (macOS CI, PR #463, 2026-10-05): runtime arşivi 2,7 MB / 19 üye →
  12 MB / 1139 üye (938'i OpenSSL); TLS programı 450 432 → 5 585 296 bayt.
  Bedel yalnız TLS'ye dokunan programda: ld64 arşivden yalnız başvurulan
  üyeleri çeker, sade bir `print` programı 390 168 bayt (`-dead_strip` ile
  390 120 — kazanç yok, bayrak eklenmedi). Linux'ta değişmedi (libssl
  paylaşımlı, TLS programı 1 323 336 bayt). Seçilmeyenler: `libssl.a`/`libcrypto.a`yı pakete ayrı
  koymak (Homebrew'lu makinede `-L` sırası yine dylib'i seçebilir),
  Security.framework (TLS kodunun yeniden yazımı).
- İkinci Homebrew bağı aynı ölçümde çıktı: `brew link llvm@18` olan makinede
  PATH'teki `clang++` Homebrew'unki ve ürettiği ikili
  `/opt/homebrew/opt/llvm@18/lib/libunwind.1.dylib`e de bağlanıyordu.
  macOS'ta varsayılan link sürücüsü artık `/usr/bin/clang++` (Apple, Xcode
  CLT); Homebrew clang'ı isteyen `TULPAR_CC` ile seçer. Düzeltmesiz ölçüm
  (macOS CI, PR #463 ilk koşum): TLS programı 450 432 bayt, `otool -L`'de üç
  Homebrew satırı (libunwind, libssl, libcrypto); runtime arşivi 2,7 MB,
  19 üye, OpenSSL üyesi 0; Homebrew gizliyken her `tulpar build`
  `ld: library 'ssl' not found`.
- Kapı `tests/kullanici_ikili_bag.sh` (Linux + macOS CI): `tulpar build` ile
  `tls_init(sertifika, anahtar)` çağıran program (ağ yok) linklenir, koşar
  (TLS gerçekten içinde: `tls:var`), çıktısı `dinamik_bag_denetle.sh`ten
  geçer. Pozitif kontrol: `TULPAR_AOT_LINK_FLAGS` ile geçici dizindeki
  kitaplığa bağlanan ikili kırmızı. macOS'ta iki kez: Homebrew görünürken
  (dylib tercihi tuzağı) ve LLVM **+** openssl@3 Cellar'ları gizliyken; arşivde
  `_SSL_CTX_new` tanımlı mı diye de bakılır. Linux'ta NEEDED zaten sistem
  kümesindeydi — kilitlendi.

### Düzeltildi — macOS CI'da belirlenimsiz `Killed: 9`

- "Package TameEngine" adımı `./tulpar build`i 3 ms'de `Killed: 9` ile
  düşürdü, aynı ağaç sonraki koşumda yeşildi (2026-10-02). Adım
  `cp build/tulpar tulpar` ile bir önceki adımın yüzlerce kez koşturduğu
  ikilinin **aynı inode'unun** üzerine yazıyordu; macOS çekirdeği
  çalıştırılmış Mach-O'nun imza durumunu vnode'da önbellekler, içerik değişince
  sonraki exec SIGKILL alır (Go #42684 sınıfı; belirlenimsizliği vnode'un
  önbellekte kalmasına bağlı). `build.yml` ve `build.sh`teki her kopya artık
  önce hedefi siliyor (yeni inode). macOS işine "Yerinde kopya olcumu" adımı
  eklendi: `stat -f %i` ile yerinde `cp`nin inode'u koruduğu, `mv`nin
  değiştirdiği kanıtlanır, yerinde kopyanın koşum sonucu özete yazılır (iddia
  edilmez). Tuzaklar 7l.

### Değişti — macOS varlıkları dürüst adla: `tulpar-macos-arm64`

- `tulpar-macos-universal` hiç universal değildi (yalnız arm64; `macos-latest`
  Apple Silicon). Varlıklar artık `tulpar-macos-arm64`,
  `libtulpar_runtime-macos-arm64.a`, `TameEngine-macos-arm64.tar.gz`;
  `tulpar update` yeni adı indiriyor. **Geçiş:** v3.38.5 ve öncesinin
  güncelleyicisi, sitedeki `install.sh` ve motor CI'ı eski adı indirdiği için
  `tulpar-macos-universal` ve `libtulpar_runtime-macos-universal.a` aynı
  dosyanın kopyası olarak yayınlanmaya devam ediyor (SHA256SUMS'ta da).
- Gerçek universal (x86_64 dilimi) alınmadı: x86_64 dilimini koşturacak Intel
  koşucu yok (ölçülmemiş ikili yayınlanmaz), çapraz derleme Rosetta altında
  ikinci bir Homebrew LLVM + OpenSSL ağacı ister, macOS derlemesi ~iki katına
  çıkar.

### Değişti — Linux CI LLVM 18'e kilitli; belge düzeltmeleri

- apt `llvm-18-dev` kuruyordu ama `find_package(LLVM)` koşucudaki llvm-17'yi
  seçiyordu — yayınlanan Linux ikilisinin RUNPATH'i `/usr/lib/llvm-17/lib`
  (ölçüldü 2026-10-02). `-DLLVM_DIR=$(llvm-config-18 --cmakedir)` ile 18'e
  kilitlendi; CLAUDE.md'nin "CI 18 ile derler" cümlesi artık doğru.
- RELEASING.md'deki bayat "No Windows assets" notu güncel Windows varlıklarıyla
  değiştirildi; `plans/09_eksik_envanteri.md` K228/K242 motor #78 (link.windows,
  Windows CI GPU'suz köprü) ve K303'e göre güncellendi.

### Düzeltildi — macOS yayın ikilisi Homebrew'suz açılmıyordu

- Yayınlanmış v3.38.0 `tulpar-macos-universal` dört Homebrew dylib'ine dinamik
  bağlıydı (ölçüldü 2026-10-02, `otool -L`): `llvm@18/lib/libunwind.1.dylib`,
  `zstd/lib/libzstd.1.dylib`, `openssl@3/lib/libssl.3.dylib` +
  `libcrypto.3.dylib`. Biri eksik makinede dyld açılışta abort ediyordu
  (motor CI'ı `brew install llvm@18` ile örtmüştü). Artık macOS'ta OpenSSL
  statik bağlanıyor, LLVM bileşenlerinin link zincirindeki sistem dışı
  dylib'ler (zstd) statik ikizine çevriliyor — `cmake/MacOSTasinabilir.cmake`;
  kapatma `-DTULPAR_MACOS_TASINABILIR=OFF`. libunwind'in kaynağı ayrıydı:
  genel `-L<llvm>/lib` AppleClang'in örtük `-lc++`'sini Homebrew libc++'ya
  yönlendiriyordu, o da libunwind'i yeniden dışa aktarıyor (ld uyarısı CI'da
  görüldü); macOS'ta o `-L` kaldırıldı.
- Kapı: `tools/dinamik_bag_denetle.sh` (Linux + macOS CI). macOS'ta `otool -L`
  yalnız `/usr/lib` + `/System`, `DYLD_PRINT_LIBRARIES` ile gerçekten
  yüklenenlerde Homebrew yok, Homebrew LLVM gizliyken `--version` + AOT dumanı.
  Linux'ta `NEEDED` listesi v3.38.0'da ölçülen sistem kümesine kilitli. Pozitif
  kontrol: geçici dizindeki kitaplığa bağlı program kırmızı; v3.38.0 macOS
  ikilisi kapıda kırmızı (dört satır).
- Kalan (yukarıda çözüldü, 2026-10-05): macOS'ta derlenen **kullanıcı
  programları** runtime'ın TLS kodu için hâlâ Homebrew openssl@3'e
  linkleniyordu.

### Düzeltildi — `--ext` / `tulpar.toml` ile verilen eklenti dizini çalışan programa görünmüyordu

- `tulpar --ext <dizin> oyun.tpr` derleme için eklentiyi buluyor ama çalışan
  program `TULPAR_EXT_PATH`'te o dizini görmüyordu; kaynaklarını oradan arayan
  eklenti (motor köprüsünün HUD fontu) bulamıyordu (v3.38.0'da ölçüldü). Yalnız
  ortamla verilen yol görünüyordu. Artık `tulpar <dosya>` ve `tulpar debug`
  programı başlatmadan çözülmüş yolları çocuk sürecin `TULPAR_EXT_PATH`'ine
  yazıyor: `--ext` girdileri, mevcut değer (aynen), `tulpar.toml [ext]`
  girdileri; mutlak, tekrarsız, platform ayırıcısıyla. `tulpar build` ikilisi
  yalnız kullanıcının ortamını görür (belgelendi: docs/mindmap/Eklentiler.md).
- Kapı `tests/yerel_eklenti.sh`: örnek eklentiye `ornek_ext_yolu()` (C
  `getenv`) eklendi; üç kanal, sıra/koruma ve build ikilisi sınanıyor.
  Pozitif kontrol: eski sürücüyle `--ext`, toml ve sıra ayakları kırmızı.

### Düzeltildi — `for` başlığında bileşik artım (`i += 3`, `j -= 4`, `k <<= 1`) ayrıştırma hatasıydı

- Deyim olarak geçerli olan `i += 3;` `for (...; ...; i += 3)` başlığında
  "for ifadelerinden sonra ')' bekleniyordu" ile reddediliyordu: artım
  `parse_expression()`'a gidiyor, `+=` orada bir işleç değil. Artık ad
  hedefinde `i op= e` → `i = i op e` şeker açılıyor (deyim yolundaki bit
  biçimleriyle aynı; hedef bir ad, çift değerlendirme yok) ve `a[k] += e`
  eleman hedefi deyim yolundaki gibi `CompoundAssign` (kap/indis bir kez).
- Şeker açma bilinçli: döngü planları (struct dizisi sürümü #453, float
  #432 / int #438 dizi sürümleri, sınır sınavı) artımı `i = i + K` olarak
  tanıyor. `CompoundAssign` bırakılsaydı `i += 1` yazan döngü float/int
  sürümünden sessizce düşerdi — sabotajla ölçüldü (`tests/for_bilesik_artim.sh`
  `[fver]`/`[iaver]` kırmızı). Kapı `i = i + 1` (pozitif), `i += 1` ve
  `i += -1` (negatif: sürüm kurulmamalı) biçimlerini karşılaştırır; anlam
  `tests/for_bilesik_artim.test.tpr`'de.

### Düzeltildi — struct'ın dizgi olmayan değerle aritmetiği (`p + 5`, `p + v`, `p * 2`) artık `[typecheck]` tanısı

- Dilde struct için işleç yok, ama codegen'in iki yolu iki farklı **sessiz**
  sonuç veriyordu (ölçüldü 2026-10-02): `p + 5`, `p * 2`, `p - n` → `0`;
  `p + v` (`var`/`json`) ve `p + q` → `"P { x: 1, y: 2 }5"` dizgisi (#451'den
  beri; önce o da 0). Typecheck tek kelime etmiyordu.
- Kural: bilinen bir struct, `+`'nın öbür tarafı dizgi değilse ya da
  `- * / %` operandıysa tanı (`--strict`'te hata). Dizgi birleştirmesi
  (`"p=" + p`, `p + "!"`, `"a" + p + v`) serbest. Öbür taraf tipi dinamikse
  (json/bilinmeyen) ayrı cümle: `toString(p) + v` ya da alan (`p.x + v`).
- Fikstürler `tests/typeinfer/fail/32_struct_arithmetic.tpr` (eski
  derleyicide tanısız koşup `0` / `"P {...}3"` basıyor) ve
  `pass/25_struct_concat_ok.tpr` (dizgi istisnası sabote edilince kırmızı).
  Derlem taraması (examples/, examples/en/, lib/, tests/, benchmarks/fair/):
  yeni tanı hiçbir dosyada çıkmıyor.

### Değişti — kutulu struct da adıyla yazılıyor: `print([p])` → `[P { x: 1 }]` (eskiden `[{"x": 1}]`)

- Dinamik diziye/json'a giren struct ve `str` alanlı struct bir json
  nesnesine kutulanıyor, tip adı orada kayboluyordu: `print(p)` `P { x: 1 }`
  derken `print([p])` `[{"x": 1}]`, `print(s)` (`str` alanlı) `{"ad": "z"}`
  basıyordu (#451'in bilinçli bıraktığı fark). Artık `[P { x: 1 }]`,
  `S { ad: "z", n: 3 }`, `"s=" + s` de aynı. `toJson` değişmedi (ad yok).
- Ad **0 bayt** maliyetle taşınıyor: `Obj` başlığının kullanılmayan dolgu
  baytı (`Obj::struct_tag`, 1..255 → runtime tablosu). Ölçülen alternatif —
  ObjObject'e `const char *type_name` — 2M kutulu struct'ta RSS 707 → 739 MB
  (+%4,4) ve +%3,8 süre; seçilen yol RSS'i değiştirmiyor, kutulama +%1,4
  (2M push 188 → 191 ms; Ryzen 7 9800X3D, `taskset -c 10,11`, en iyi 5).
  benchmarks/fair 13 çekirdekte IR ve `.o` bayt bayt aynı; süre farkları
  link yerleşimi (callfn −%13, iki koşumda tekrarlandı; Tuzaklar 7i).
- Etiket yalnız taze nesneye: kutulama (`push(d, p)`, `[p]`), `S s = {...}`,
  `S s;`, kutulu struct döndüren fonksiyonun `return {...}`'ı. `S t = j;`
  paylaşılan json'u yeniden adlandırmaz. 255'ten fazla struct tipi
  kutulanırsa fazlası eski biçimde (json gibi) yazılır.
- Kapılar: `tests/deger_metni.sh` 7 yeni `kutulu_struct_*` satırı (taban
  derleyicide 6'sı kırmızı; `toJson` satırı iki derleyicide yeşil — JSON
  sözleşmesinin bekçisi), `tests/kutulu_struct_adi.test.tpr` (arena artığı
  pozitif kontrolü: sıfırlama silinince kırmızı).
- `match` öznesinin heap struct'ı (OBJ_STRUCT) hâlâ konumsal (`Q { 1, 1 }`)
  yazılır; ama hiçbir Tulpar ifadesi onu değer olarak dışarı vermiyor
  (`var w = match q { _ => q }` kutulu json nesnesi döndürüyor; yıkımlı
  kollarda bool alan `true` bağlanıyor — ölçüldü), yani kullanıcıya görünmez.

### Eklendi — yerel eklentiler (`--ext`): C kitaplığını derleyiciyi yeniden derlemeden bağlama

- **`tulpar --ext <dizin> oyun.tpr`** (K303): eklenti dizinindeki
  `tulpar-ext.json` bildirimi fonksiyon adını, C sembolünü, parametre/dönüş
  tiplerini (`i32 i64 f32 f64 bool str void`), Tulpar modüllerini
  (`import "<ad>"` onları eklenti dizininden çözer) ve platforma göre link
  kitaplıklarını (linux/macos/windows/android/web) verir. Kurulu/yayınlanmış
  `tulpar` ek derleme olmadan kullanır; derleyicide hiçbir eklentiye özgü ad
  yok. Bulunma: `--ext` (tekrarlanabilir) → `TULPAR_EXT_PATH` →
  `tulpar.toml` `[ext] paths = [...]`; aynı adlı eklentide önce gelen kazanır.
- **Çağrı doğrudan C:** derleyici her çağrıyı bildirilen C tipleriyle
  sembole indirir — VMValue sarmalayıcısı yok, tipli argüman ham geçer,
  sonuç ham tipli döner. Tulpar Engine (ilk tüketici) ölçüldü (2026-10-02,
  Ryzen 7 9800X3D): `eng_frame()` 2.32 → 0.8–1.0 ns, 6 float argümanlı
  `eng_camera` 3.5–3.8 → 1.35 ns, dizgi argümanlı `eng_key_down` 2.9–3.1 →
  1.9 ns (eski yol: ters yamalı derleyicinin `aot_eng_*_ptr` sarmalayıcısı).
  Gerileyen tek kalıp: çağrıyı aşan float birikimci (`f = f + c()`) 2.30 →
  4.02 ns. Kök neden (yeniden üretildi 2026-10-02, motorsuz minik eklentiyle):
  LLVM'in greedy yazmaç ayırıcısı çağrıyı aşan `f` için her turda İKİ yığın
  gidiş-dönüşü üretiyor; elle yazılmış asm'de tek gidiş-dönüş 2,30 ns, çift
  4,09 ns. Eşdeğer C'de clang 23 aynısını üretiyor (gcc üretmiyor); eski
  köprüde `f` kutulu VMValue'nun `i64` yükü olarak çağrıdan korunan GPR'de
  kalıyordu. Kodgen'den düzeltilemedi (bkz. mindmap Eklentiler).
- **Typeinfer ve LSP** eklenti imzalarını görür (tip denetimi, hover,
  tamamlama, imza yardımı; LSP eklentiyi belgenin dizininden yukarı
  `tulpar.toml`'dan bulur). Yerleşik adını taşıyan eklenti fonksiyonu
  reddedilir; kullanıcının aynı adlı fonksiyonu eklentiyi gölgeler.
- **Eklentinin Tulpar'ı geri çağırması** için düz C yüzü (VMValue görmeden):
  `tulpar_ext_func_lookup`, `tulpar_ext_call_f64`, `tulpar_ext_eval_f64`.
  Motorun olay kancası bununla 5.5–6.0 ns (eski üretilmiş bağlama 5.6–6.2 ns).
- Hatalar adıyla: eklenti bulunamadı / bildirim bozuk (dosya + satır) /
  bilinmeyen tip / kullanılan eklentinin bu hedef için link bölümü yok /
  bildirimdeki sembol arşivde yok (çalıştır yolunda da linker çıktısı
  basılır) / fazla argüman. Eklentisiz `import "<ad>"` `--ext` ipucunu verir.
- Nöbetçi: `tests/yerel_eklenti.sh` (`build.sh suites`, üç CI ayağı) — örnek
  C eklentisi (`tests/yerel_eklenti/`) her tip ailesini üç bulunma yoluyla
  uçtan uca, çıktı bayt bayt; pozitif kontroller (eklentisiz import, bozuk
  sembol, bozuk imza tipi, eklentinin ABI kilidi, bozuk JSON, …), LSP sondası.
- Eklenti kullanmayan programın IR'ı ve link satırı değişmedi.

### Hızlandı — dizi erişiminin soğuk yolu LSR'den gizlendi: fonksiyon içi elek 10,0 → 8,0 ms; üst düzey diziler main yereli

- **Kök neden:** şekil önbellekli dizi erişiminin genel (soğuk) yolundaki
  adresler (`items + 16*k`, `idata + 8*k`) döngü sayacının afin fonksiyonu;
  LLVM'in LSR'i her biri için sıcak döngüye ayrı sayaç koyuyor, adımı
  değişken sayaçlar (`k = k + i`) yığına taşıyordu. Elek bir fonksiyonun
  içinde bu yüzden 10 ms'ydi; üst düzeyde global `n`/`i` SCEV'i tesadüfen
  durdurduğu için 7,6. #431'in "`int` ve dizi global kalır" kuralı bundandı.
- **Düzeltme:** soğuk yolun 8/16 bayt adımlı adresleri indeksi volatile bir
  yığın yuvasından geçiriyor (yalnız soğuk yolda bir saklama + bir yükleme);
  önbellekli dalın iki koluna ağırlık. `TULPAR_NO_COLD_IX=1` kapatır.
- **Terfi kuralı değişti:** yalnız main'de görülen üst düzey DİZİ
  bildirimleri (`int[]`, `float[]`, `array`, ...) artık main'in yereli (struct
  dışı diziler 2026-10-01'den beri global kalıyordu). Üst düzey dizi +
  döngüde kullanıcı çağrısı kalıbı 43,5 → 37,7 ms. `int` global KALIYOR:
  terfisi eleği 7,7 → 8,2–8,8 geriletiyor (dış döngüde `i * i` için karesel
  LSR sayaçları; clang -O2 C de aynı, 8,4). `TULPAR_NO_ML_ARR=1` dizileri
  yine global tutar.
- Ölçüm (Ryzen 7 9800X3D, `taskset -c 10,11`): 13 çekirdekte gerileme yok
  (qsort'un resmî kaynakta görünen +1,3 ms'i yerleşim: dört hizalamada
  ortalama 71,3 → 70,4); `scene3d_editor` derlemesi aynı. Ayrıntı:
  `docs/mindmap/Performance.md` "Soğuk yol indeksi".
- Kapı: `tests/soguk_indeks.sh` (IR kararı iki anahtarla iki yönde, terfi
  kararı, dört derlemede aynı sonuç, sınır dışı) + `tests/soguk_indeks.test.tpr`
  (soğuk yolu koşturan genişleme / kutulama geçişleri; indeksi bozan
  sabotajda kırmızı).

### Hızlandı — struct dizisi döngüsü sınavsız, `push` ve `toFloat` satır içi: `particles` 53,4 → 37,3 ms (Rust 36,9)

- **Struct dizisi döngü sürümü.** `for (i = E; i < UB; i = i + 1)` (ya da
  `<=`, `i++`, adım > 1 sabit) gövdesindeki `ps[i]` erişimleri artık döngü
  başında TEK sınavla kanıtlanıyor: `i` INT ve `>= 0`, `UB' <= count(ps)`.
  Hızlı gövdede `ps[i].x` tek GEP + tipli yükleme/saklama — sınır sınavı da
  runtime yavaş yolu da yok; koşul döngü başındaki `UB` ile (üst düzey `n`
  her turda bellekten okunmuyor). Sınav tutmazsa bugünkü bekçili gövde
  koşuyor, yani sınır dışı erişim hâlâ hata. Kapsam dışı (bekçili kalır):
  `i` gövdede atanıyor / artırılıyor, sınır döngüde değişiyor, gövdede
  `push`/kullanıcı fonksiyonu, `ps[i + 1]` gibi kaydırılmış indeks.
  `TULPAR_NO_SVER=1` kapatır.
- **`push(d, e)` (struct dizisi) satır içi:** yer varsa eleman doğrudan
  kopyalanıyor; büyüme ve hata yolu eski çağrı. `TULPAR_NO_SPUSH_INLINE=1`.
- **`toFloat` satır içi:** INT ve FLOAT argüman çağrısız (runtime ile aynı
  kural); `mandelbrot` 158,7 → 154,4 ms (piksel başına iki `toFloat`).
- Ölçüm (Ryzen 7 9800X3D, `taskset -c 10,11`, 9 tur en iyi, taban
  `6d0dc633`): 13 çekirdekten IR'ı değişen yalnız `particles`, `mandelbrot`,
  `matmul` (37,2 → 36,8); kalan onunun IR'ı bayt bayt aynı. `scene3d_editor`
  derlemesi 9,16 → 9,22 s. Ayrıntı ve pay: `docs/mindmap/Performance.md`
  "particles: struct dizisi döngü sürümü".
- Kapı: `tests/struct_dizi_surum.sh` (karar iki yönde, hızlı sürümlü
  döngüde sınır dışı yakalanıyor, IR pozitif kontrolü iki anahtarla;
  `UB' <= count` sınavını kaldıran sabotajda kırmızı) +
  `tests/struct_dizi_surum.test.tpr` (bekçili ikizle alan alan).

### Performans — `json` hash indeksi büyük tabloda iki kat büyüyor, büyümede anahtarları yeniden hash'lemiyor: hashmap 104 → 89 ms, 88,6 → 72,6 MB

- **Ölçüm (perf yok; `ITIMER_PROF` örnekleyicisi, Ryzen 7 9800X3D):**
  `benchmarks/fair/hashmap`'in 1M araması sürenin ~%57'si (ekleme 45 ms,
  arama ~59 ms). Aramanın %65'i `obj_find`, onun da büyük kısmı TEK komut:
  indeks yuvasının yüklemesi (önbellek ıskası; indeks 32 MB). %21'i
  `strcmp`'in ilk yüklemesi (anahtar dizgisinin ıskası). Hash (FNV) ~%7.
- **Kök neden:** indeks her büyümede kapasiteyi anahtar sayısının DÖRT
  katına çıkarıyordu (1M anahtarda 4M yuva = 32 MB, doluluk 0,24) ve bütün
  anahtarları baştan hash'liyordu (anahtar başına `keys[p]` → `ObjString` →
  `chars` işaretçi kovalaması).
- **Düzeltme:** kapasite anahtarın en az 2 katı (C kıyasındaki tabloyla
  aynı doluluk ≤ 0,5); 1M yuvanın (8 MB) altında eskisi gibi 4 kat — x2
  büyüme orada 300k anahtarlı eklemeyi %26 yavaşlattı (iki kat yeniden kurma
  + taze sayfa). Büyümede eski yuvalar hash'leriyle taşınıyor (anahtar
  dizgisine dokunulmuyor). Eklemede `obj_find`'ın hesapladığı hash indekse
  yerleştirmede yeniden kullanılıyor. Boş yuva = 0 (`calloc`). Okuma yolu
  yine yalnız OKUYOR (FINDINGS T7): hash çağıranın yığınında.
- **Denenip geri alınan:** FNV yerine 8 baytlık sözcüklerle karıştıran hash
  (fmix64) hashmap'i 94,8 → 106,6 ms YAVAŞLATTI: FNV-1a'nın zayıf
  karıştırması ortak önekli anahtarları (`k12340`..`k12349`) yakın yuvalara
  koyuyor, sıralı erişimde önbellek/TLB yerelliği veriyor. FNV kaldı.
- **Sonuç** (`taskset -c 6,7`, izole dizin, dönüşümlü, 9 tur): 1M en iyi
  103,8 → **88,9 ms**, tepe bellek 88,6 → **72,6 MB** (C 66,6 ms / 64,5 MB;
  satır içi dizgi karakteriyle (#454) birlikte **81,0 → 65,1 MB**, 15 tur
  dönüşümlü en iyi 101,1 → 94,9 ms — makine o saatte paylaşımlıydı);
  3M 613 → 510 ms, 309 → 245 MB; 300k 25,3 / 25,5 ms ve 100k 8,7 / 9,0 ms
  (aynı indeks boyu — fark gürültü/yerleşim). 13 çekirdekte gerileme yok
  (tablo: `docs/mindmap/Performance.md` "hashmap ... 2026-10-02").
- Kapı: `tests/sozluk_indeksi.sh` — `TULPAR_OBJ_TANI=1` tanısı (1M anahtarda
  indeks 2 097 152 yuva, büyümede yeniden hash < 64, 300k'de 1 048 576) +
  tepe RSS (anahtar başına < 73 B, Linux'ta iddia; ölçülen 64) + kendi
  pozitif kontrolü (`TULPAR_OBJ_INDEKS_X4=1` eski x4 kuralı: 4 194 304 yuva,
  82 B → kırmızı olmalı). Taban derleyicide kırmızı (tanı satırı yok, 90 B);
  `kObjIndexBig` 1<<30'a sabote edilince kırmızı. Anlambilim:
  `tests/json_hash_indeksi.test.tpr`'ye 600k anahtar (x2 rejimi, üstüne
  yazma, olmayan anahtar), 4 thread eşzamanlı okuma, ayrıştırılan (arena)
  nesnede indeks büyümesi + yinelenen anahtar, checkpoint içinde büyüyen
  indeks + geri sarma + çöpleme eklendi.

### Performans — `ObjString` karakterleri nesnenin içinde: dizgi başına −8 B, parse 261,7 → 223,4 MB, 76,0 → 72,5 ms

- **Eskiden:** `ObjString { Obj; int length; uint32 hash; char *chars }` (24 B).
  Her ayırma yolu zaten `[başlık][karakterler][NUL]`'u tek blokta kuruyordu;
  `chars` yalnız bloğun kendi içini gösteren 8 baytlık işaretçiydi ve her
  okumada bir bağımlı yükleme ekliyordu.
- **Şimdi:** `char chars[]` esnek dizi, başlık **16 B, her hedefte** (wasm32
  dahil; eskiden 24 / 20). `s->chars` okuyan kod değişmedi; atayan kod artık
  derlenmez (dış tampona işaret eden dizgi yok). Değişen yerler: 8 ayırma
  yolundaki atama, ölü VM'in (`vm.cpp`) üç dizgi kurucusu (karakterler aynı
  blokta), `arc_free_string` (eskiden `free(str->chars)` da çağırıyordu —
  malloc'lu her dizgide `p + 1` gibi bir İÇ işaretçiyi serbest bırakmaktı;
  kod okumasıyla bulundu, tetikleyen program ölçülmedi), LLVM `struct.ObjString`
  gövdesi, gdb/DAP pretty-printer'ı.
- **`call()` havuz kaydı (`AOTFnRef`):** esnek dizili struct başka bir
  struct'ın ortasında duramaz; kayıt başlığı alan alan taşıyor, ardından adın
  baytları (88, NUL dahil), sonra giriş noktaları: `fp`@104, `arity`@112,
  `nfp`@120, 128 B (`src/vm/fnref_layout.h` tek kaynak, static_assert'ler
  başlık ofsetlerini ObjString'le kilitliyor). 88+ karakterlik ad havuza
  girmez: referans düz interned dizgi, `call()` adla çözer (doğru, yavaş).
- **Sonuç** (Ryzen 7 9800X3D, `taskset -c 6,7`, izole dizin, dönüşümlü A/B,
  7 tur, en iyi): `parse` 76,0 → **72,5 ms**, 261,7 → **223,4 MB** (kaynağa
  0–2 önek satırıyla da −3,4…−3,9 ms: yerleşim değil); `hashmap` bellek
  88,4 → 80,7 MB. Öteki 11 çekirdek aynı; `callfn` 80,4 → 66,8 YERLEŞİM:
  0–7 önek satırıyla iki derleyici de aynı {65, 76, 82, 119} kümesinde
  geziyor (Tuzaklar 7i).
- **Kapılar:** `tests/split_toplu.sh` parça boyunu `sizeof(ObjString) = 16`
  ile hesaplıyor ve 5 baytlık parça başına < 45 B iddia ediyor (ölçülen 40;
  taban derleyicide 48 B ve tanı boyları tutmuyor → kırmızı; parça boyuna 8 B
  ekleyen sabotajda kırmızı). `tests/dap_audit.py` "okunur değerler" eski
  printer'la kırmızı (`ad`, `j` okunamıyor), yenisiyle yeşil.
  `tests/call_fnref.test.tpr`'ye havuza sığan (87) ve sığmayan (100
  karakter) ad testi. wasm32 düzeni `clang++ --target=wasm32-unknown-unknown
  -ffreestanding -fsyntax-only` + static_assert (16 / @16; eski 20 iddiası
  kırmızı).
- ⚠ **Motor (tulpar-engine) yeniden kurulmalı:** köprü `vm.hpp`'yi derleme
  zamanında okuyor (`AS_STRING(v)->chars`); eski düzenle derlenmiş arşiv
  karakter baytlarını işaretçi diye okur.
- **Yapılmayan:** dizgi dizisi için 8 baytlık işaretçi deposu (eleman başına
  −8 B, parse'ta bir −40 MB daha). `idata`'ya dördüncü bir eleman türü
  demek: `idata`'ya dokunan 76 runtime + 57 codegen sitesinin her biri
  `elem_bits`'e bakmalı (F64'te "idata = tamsayı" varsayımı bir kez kırıldı),
  `arr_items` her genel okumada diziyi kutuya çeviriyor (16 B'ye geri döner,
  geçişte ikisi birden canlı) ve kalıcılaştırma/ARC/bölge yolları eleman
  başına dizgi kopyası istiyor. Ayrı, geniş bir iş.

### Değişti — değerin metni tek kurala bağlandı: struct alanı, tuple, NaN/sonsuz, `"..." + struct`

- **Kural:** bir değer, nerede görünürse görünsün, `print(<o değer>)`in
  metniyle yazılır. Esas alınan tekil `print(<float>)`: en kısa geri dönen
  gösterim (`aot_format_float`; kullanıcının en çok gördüğü, 2026-09-05'ten
  beri). Bool `true/false`, int ondalık. Bu artık struct ALANI, tuple
  elemanı ve kap elemanı için de geçerli (Tuzaklar 7j, ikinci tur).

  | ifade | önce | sonra |
  |---|---|---|
  | `P p = {x: 1, y: 0.1 + 0.2, b: true}; print(p)` | `P { x: 1, y: 0.3, b: 1 }` | `P { x: 1, y: 0.30000000000000004, b: true }` |
  | `print(p.y)` (değişmedi) | `0.30000000000000004` | `0.30000000000000004` |
  | `print(uc())` → `(int, bool, float)` | `(7, 1, 0.25)` | `(7, true, 0.25)` |
  | `Tepe { f32 x }`, `x: 0.1` | `Tepe { x: 0.1 }` | `Tepe { x: 0.10000000149011612 }` |
  | `"p=" + p`, `t"{p}"`, `sb_append(sb, p)` | `p={"x": 1, "y": 0.3…, "b": true}` | `p=P { x: 1, y: 0.3…, b: true }` |
  | `print(z / z)` (çalışma anında NaN) | Linux x86_64 `-nan`, macOS arm64 `nan` | her yerde `nan` |
  | `print(-(z / z))` | Linux `nan`, macOS `-nan` | `nan` |
  | `toJson([z / z, 1.0 / z])` | `[-nan,inf]` (geçersiz JSON) | `[null,null]` |
  | `print(1e400)` / `print(5e-324)` | `0` / `0` | `inf` / `5e-324` |

- **f32 alan okunduğu double ile** yazılır (`0.10000000149011612`, `0.1`
  değil). Bilerek: Tulpar'da f32 skaler tip yok, `q.a` okununca bu double ve
  `q.a == 0.1` false — struct metni "0.1" deseydi program gördüğünden başka
  bir şey gösterirdi. 0.5, 1.5 gibi tam temsil edilen değerler değişmez.
- **Üç struct metin yolu bire indi:** `print(p)` codegen'de alan başına
  `printf` üretiyordu (float `%g`, bool `0/1`); artık runtime'ın
  `aot_struct_print`ini çağırıyor — `toString(p)`in `aot_struct_format`ı ile
  aynı `repr_struct_slots`, stdout'a, heap'e dokunmadan. `"..." + p`,
  `t"{p}"`, `sb_append(sb, p)` struct'ı kutulayıp json nesnesi gibi
  yazıyordu; artık `toString(p)` metnini birleştiriyor. Struct'ın
  aritmetiği olmadığı için `+` bir struct operandla zaten yalnız birleştirme
  yapıyordu (`p + p` iki json metnini ekliyordu); öteki taraf statik
  sayı/bool ise (`p + 1`, eskiden sessizce `0`) eski yol kalıyor.
- **NaN / sonsuz platformdan bağımsız:** `nan` (işaretsiz — Python ve Go da
  yazmaz), `inf`, `-inf`; `-0.0` `-0` kalır. Eskiden `printf`e kalıyordu:
  x86_64'te çalışma anında `0/0` işaret bitli NaN üretir (glibc `-nan`),
  AArch64'te işaretsiz; MSVCRT `-nan(ind)` / `1.#INF` yazar.
- **JSON ayrı sözleşme:** `toJson` NaN/sonsuzu `null` yazar (RFC 8259'da
  yoklar; JS `JSON.stringify` ile aynı). Bool `true/false` ve float'ın en kısa
  gösterimi zaten aynıydı.
- **Bilinçli fark:** kutulu struct (dinamik dizideki `[p]`, `str` alanlı
  struct) json nesnesi gibi `{"x": 1}` yazılır — kutulanınca tip adı
  taşınmıyor.
- **Hata ayıklayıcı:** `tools/gdb/tulpar_printers.py` (DAP + `--gdb-script`)
  aynı kuralı Python'da tekrarlıyor (`fmt_float`, `aot_format_float`'ın
  birebir kopyası; 3019 rastgele değerde çıktıyla aynı). Eskiden `f = 1.0`
  (program `1`), `null` için `void` ve kutusuz `float[]` için double'ın bit
  desenini int diye gösteriyordu.
- `runtime/tulpar_native.cpp`'deki `tulpar_print_float` /
  `tulpar_float_to_string` (bildiriliyor, codegen çağırmıyor) `%g` idi; ortak
  biçimleyiciye bağlandı.
- **Yan düzeltme — float literali:** parser `std::stod` kullanıyordu; stod
  ERANGE'de atıyor ve yakalayıcı `0.0` yazıyordu: `1e400` (taşma) ve
  `5e-324` (geçerli alt normal) SIFIR'dı. Artık `strtod` (`inf` / en yakın
  alt normal — C, Python, JS ile aynı).
- **Değiştirilen eski testler** (hepsi bool alanın `0/1` metnini
  kilitliyordu; yeni kuralda `true/false`): `f32_alan.test.tpr`
  (`Karma { … e: 0 }`), `repr_c.test.tpr` (`Bayrak { a: 0, … b: 1 … }`),
  `struct_native.test.tpr` (`Olcu { … b: 1 }`), `deger_metni.test.tpr`
  (struct dizisi `b: 0/1`, tuple `(7, 1, 0.25)`), `deger_metni.sh` (üç
  struct satırı).
- **Kapılar:** `tests/deger_metni.sh` 37 madde (6d0dc633 derleyicisinde 17'si
  kırmızı — Linux x86_64'te `-nan` dahil; üç CI platformunda `build.sh
  suites` ile koşuyor, NaN çalışma anında üretiliyor), `tests/deger_metni.test.tpr`
  14 test (eski derleyicide 6'sı kırmızı), `tests/dap_audit.py` değerler
  senaryosu `g = 1`, `fa = [0.25, 0.25]`, `yok = null` (eski printer'la
  kırmızı). Sabotaj: `aot_format_float`'ın NaN dalı kapatılıp struct bool'u
  `0/1`e çevrilince `.sh` 11, `.test.tpr` 5 maddede kırmızı. Web: deger_metni
  programı node altında masaüstüyle bayt bayt aynı (71 satır); Android iki
  ABI'de (arm64-v8a, x86_64) derlendi.
- **Performans:** 13 kıyas çekirdeğinin hepsinde LLVM IR taban ile bayt bayt
  aynı; fark yalnız runtime arşivinde (`aot_format_float`'a bir dal, yeni
  soğuk fonksiyonlar). A/B (Ryzen 7 9800X3D, `taskset -c 2,3`, izole dizin,
  dönüşümlü, en iyi ms, taban/yeni, 2026-10-02): `intloop` 135,6/135,4 ·
  `fib` 1,0/1,0 · `sieve` 8,1/8,1 · `strcat` 10,3/10,5 · `arrayiter` 1,9/1,9
  · `mandelbrot` 159,2/159,1 · `matmul` 3,4/3,4 · `nbody` 39,2/39,2 ·
  `hashmap` 199,5/206,2 · `qsort` 70,1/69,9 · `particles` 11,8/11,8 ·
  `callfn` 81,7/81,5 · `parse` 15,9/15,9. `hashmap` üç turda +11,4 / −8,3 /
  +3,4 % — gürültü (makine yüklüyken tur içi 136–180 ms): `main` ve sıcak
  runtime fonksiyonları (`aot_string_concat_fast`, `vm_object_set/get`,
  `aot_*_element_tmpkey`, `aot_intern_string`) iki ikilide komut komut aynı,
  yalnız adresler kaydı (Tuzaklar 7i).
- **Silindi — ölü web playground'u:** `wasm/runtime_bindings_wasm.c`,
  `wasm/tulpar_wasm_api.c/h`, `wasm/CMakeLists.txt`, `wasm/build_wasm.sh`.
  Var olmayan `src/vm/vm.h`, `lexer.c`, `compiler.c`'yi ve artık olmayan
  `arr->items` alanını kullanıyordu (`cc -fsyntax-only` ilk satırda
  düşüyor); ana CMake, `wasm/build_tame_web.sh`, Android betikleri ve CI
  hiçbirini derlemiyordu. Web runtime'ı masaüstüyle aynı
  `src/vm/runtime_bindings.cpp`.

### Düzeltildi — NaN: `n != n` ve `n != 1.0` `false` dönüyordu (float `!=` IEEE 754'e aykırıydı)

- **Kök neden:** codegen float `!=`'yi `fcmp one` ("sıralı VE eşit değil")
  ile üretiyordu. NaN sırasız olduğu için `one` NaN'lı her karşılaştırmada
  false — IEEE'de `!=`, `==`'in tam tersi ve NaN için **true**. Tipli float,
  `var`, `json`, dizi elemanı, tipsiz parametre: hepsi aynı satır içi float
  kolundan (`emit_boxed_binary_op`) geçtiği için hepsi yanlıştı. Runtime'ın
  kutulu yolu (`vm_binary_op`, karışık int/float) `!(a == b)` ile zaten
  doğruydu — yani aynı ifade operand tipine göre farklı sonuç veriyordu
  (`n != 1.0` false, `n != 1` true).
- **Düzeltme:** `fcmp une`. `==` (`oeq`) ve `<`, `>`, `<=`, `>=`
  (`olt/ogt/ole/oge`) NaN'da false — zaten doğruydu, testle kilitlendi.
  NaN olmayan değerlerde `une` ile `one` aynı sonucu verir; 13 kıyas
  çekirdeğinin hiçbiri float `!=` kullanmıyor (IR bayt bayt aynı).
- Kapı: `tests/nan_karsilastirma.test.tpr` — 9dddaf38 derleyicisinde 5
  testin 3'ü kırmızı (karışık int/float ve NaN'sız `!=` testleri eskide de
  yeşil: o yollar doğruydu); `une` → `one` sabotajında aynı 3'ü kırmızı.

### Değişti — `print` / `toString` dizi, json nesnesi, struct dizisi ve tuple'ı içeriğiyle yazıyor

- **Eskiden:** `print(dizi)` `<array>`, `print(json nesnesi)` `<object>`,
  `print(struct dizisi)` `<obj>`, `print(tuple)` iç adı
  (`__tup_int_float { _0: 3, _1: 1.5 }`) basıyordu; `toString(<herhangi bir
  dizi ya da nesne>)` ise her zaman `<object>` döndürüyordu, `"x" + dizi` de
  `x<object>`. **Sessiz sonuç:** `lib/test.tpr`'deki `assert_eq_str` iki
  tarafı `toString` ile karşılaştırdığı için iki diziyi içerikten bağımsız
  HER ZAMAN eşit sayıyordu — dizi karşılaştıran testler hiçbir şey
  ölçmüyordu (Tuzaklar 7j).
- **Şimdi** `print`, `toString`, `"..." + x` birleştirmesi ve `sb_append`
  TEK bir biçimleyiciden geçiyor (`runtime_bindings.cpp`, `aot_value_repr`),
  yani biri diğerinden ayrışamıyor:

  | değer | metin |
  |---|---|
  | `int[] a = [1, 2, 3]` | `[1, 2, 3]` |
  | `float[] f = [1.5, 2.0]` | `[1.5, 2]` (eleman `print(<float>)` gibi) |
  | `[1, "a", [2, 3], true, null]` | `[1, "a", [2, 3], true, null]` |
  | `{"k": [1, 2], "s": "v"}` | `{"k": [1, 2], "s": "v"}` |
  | `P[]` (struct dizisi) | `[P { x: 1, y: 2.5, b: 0 }]` (`print(<struct>)` biçimi) |
  | `iki()` → `(int, float)` | `(3, 1.5)` |
  | kendini içeren dizi | `[1, [...]]` |
  | `toString(null)` | `null` (eskiden `nullptr`; `print` zaten `null` basıyordu) |

  Üst düzeydeki dizgi yine çıplak (`print("a")` → `a`); KAP İÇİNDEKİ dizgi
  tırnaklı ve kaçışlı — `["a, b"]` ile `["a", "b"]` ayrışsın diye.
  Python / Rust / JS'nin ortak kalıbı. Kutusuz dizi (`int[]` i32/i64,
  `float[]` double depo) okunurken kutuya çevrilmiyor.
- **Kırıcı mı:** `<object>` / `<array>` metnine dayanan kod olası değil;
  yine de çıktı değişti. Depoda iki test eski metni kilitliyordu
  (`gecici_dizgi`, `struct_kacis`), yeni metne çevrildi.
- **Kırmızıya dönen eski test yok:** `assert_eq_str`e kap giren çağrılar
  bütün paketlerde geçici bir sayaçla sayıldı; yeni testler dışında hepsi
  `toJson` dizgisiydi (kör karşılaştırmalar daha önce eleman eleman
  karşılaştırmaya çevrilmişti).
- ~~**Bilinçli olarak değişmeyen:** struct ALANI `print(<struct>)`in eski
  biçiminde kalıyor (float `%g`, bool `0/1`).~~ Aynı gün ikinci turda
  değişti — yukarıdaki "değerin metni tek kurala bağlandı" maddesi (tablodaki
  `b: 0` artık `b: false`).
- `print(dizi)` heap'e dokunmuyor: metin yığındaki 256 baytlık tampondan
  doğrudan stdout'a (motorun kare içi ayırma sayacı bir `print(dizi)`
  yüzünden kızarmasın). `toString` zaten yeni dizgi ayırıyor.
- Web (wasm) ve Android runtime aynı kaynaktan: web'de node altında aynı
  57 satırlık çıktı masaüstüyle bayt bayt aynı (2026-10-02); Android iki
  ABI'de derlendi ve `--no-undefined` ile bağlandı.
- **Performans:** sıcak yollar `toString(int)`, `"k" + i` birleştirmesi ve
  `sb_append` — nesne kolu ayrı `noinline, cold` fonksiyonlarda (ilk
  denemede biçimleyici satır içi açılınca `sb_append`'in int yolunun
  çerçevesi 0x98 → 0x2c8 bayta çıkmıştı; objdump ile görüldü, geri alındı).
  13 çekirdeğin hepsinde taban ile LLVM IR bayt bayt aynı (fark yalnız
  runtime arşivinde). A/B (Ryzen 7 9800X3D, `taskset -c 6,7`, izole dizin,
  12 dönüşümlü tur, en iyi ms, taban/yeni): `intloop` 136,4/136,4 · `fib`
  0,6/0,6 · `sieve` 7,7/7,9 · `strcat` 13,7/13,7 · `arrayiter` 1,3/1,4 ·
  `mandelbrot` 160,4/160,5 · `matmul` 37,4/37,3 · `nbody` 116,7/116,8 ·
  `hashmap` 120,4/115,7 · `qsort` 71,0/71,1 · `particles` 54,3/55,2 ·
  `callfn` 76,2/75,7 · `parse` 125,3/124,9. `sieve`/`arrayiter`'deki %2–3
  ve `particles`'taki ~%1 yerleşim (Tuzaklar 7i): `main` ve sıcak yolda
  çağrılan her runtime fonksiyonu (`aot_sarr_elem_ptr`, `aot_sarr_push_ptr`,
  `aot_to_float_ptr`) iki ikilide komut komut aynı, yalnız adresler kaydı
  (`main` mod 64'te 0x10 → 0x30); kaynağa zararsız 1–2 satır önek eklenince
  fark işaret değiştiriyor (30 tur: `sieve` +3,0 → +0,1 → −2,4 %,
  `arrayiter` +1,0 → −1,3 → −1,6 %, `particles` ortanca +1,1 → +0,5 →
  −0,5 %).
- Kapılar: `tests/deger_metni.test.tpr` (toString; 9dddaf38 derleyicisinde
  10/10 kırmızı) ve `tests/deger_metni.sh` (print süreç dışından, print ==
  toString, 300 elemanlı dizi dahil; eski derleyicide 17 maddenin 15'i
  kırmızı). Sabotaj: kap içi dizgi tırnağı kapatılınca ikisi de kırmızı
  (3 + 4 madde).

### Düzeltildi — `tulpar --version` "3.13.1-dev" diyordu (yayınlanan v3.37.x) — sürüm artık git etiketinden

- **Kök neden:** dal ve yerel derlemelerin sürümü `CMakeLists.txt`'teki elle
  yazılmış `project(TulparLang VERSION 3.13.1)`ten geliyordu; otomatik sürüm
  her birleşmede etiket kesiyor ama o satırı yükseltmiyor (yükseltemez: CI'dan
  main'e commit her sürümde bir derleme daha tetikler). Üstelik değer bir CMake
  önbellek değişkeniydi — yükseltilse bile aynı build dizininde eski kalıyordu.
- **Düzeltme:** sayı kaldırıldı. `cmake/TulparVersion.cmake` her
  `cmake --build`'de `git describe --tags --match 'v[0-9]*' --dirty` üretiyor
  (`v3.37.16`, `v3.37.16-4-gabc1234[-dirty]`); etiket derlemesi
  `-DTULPAR_VERSION=<etiket>` ile etiketi aynen gömüyor (yayın yolu değişmedi);
  git/etiket yoksa `0.0.0-dev[+g<sha>]`, sayı uydurulmuyor. Dizgi değişmezse
  başlığa dokunulmuyor (yeniden derleme yok); eski build dizinlerindeki
  `x.y.z-dev` önbellek değeri yok sayılıyor.
- **CI:** üç işin checkout'u tam geçmişle (`fetch-depth: 0`, blobsuz);
  `tools/surum_denetle.sh` derlemenin hemen ardından ikiliyi etiket /
  `git describe` ile karşılaştırıyor ve betiğin override, git'siz dizin ve depo
  yollarını öz-denetliyor. MSYS2'ye `git` eklendi.

### Düzeltildi — CI: her iş ve adımın zaman aşımı var (Windows "Ornekler" 46 dk asılı kaldı)

- Windows "Ornekler" adımı 2026-09-29'da iki kez 46–47 dk asılı kaldı. Adımın
  30 dk sınırı işlemedi: runner "lost communication with the server" ile düştü
  (kaynak açlığı), adım `in_progress` kaldı ve işi sunucu kalp atışı zaman
  aşımında bitirdi.
- Üç iş akışındaki 7 işe iş düzeyi, sınırsız 46 adıma adım düzeyi
  `timeout-minutes` eklendi (önceki varsayılan 360 dk). Windows Ornekler 30 → 10,
  Suitler 25 → 12 dk (son 40 başarılı koşumda en çok 65 / 200 sn).

### Düzeltildi — `typeof(x)` her çağrıda yeni dizgi ayırıyordu

- **Kök neden:** `aot_typeof` tip adını her çağrıda `aot_allocate_string` ile
  string arenasına kopyalıyordu; checkpoint'siz arena hiç geri sarılmadığı
  için `if (typeof(x) == "int")` gibi bir sınama döngüde belleği sınırsız
  büyütüyordu.
- **Düzeltme:** yedi tip adı (`int` `float` `bool` `string` `array` `object`
  `null`) ilk kullanımda bir kez `aot_intern_string` ile — dizgi sabitleriyle
  aynı ölümsüzlükte (malloc, `arena_allocated = 0`) — oluşturulup paylaşılıyor.
  Yazma bariyeri kopyalamıyor, `arena_restore`/`arena_drop` dokunmuyor.
- Ölçüldü (Ryzen 7 9800X3D, `taskset -c 10,11`, 2026-10-02, izole dizin):
  20M çağrılık `typeof(i) == "int"` döngüsü 335 ms / 1,07 GB tepe RSS →
  77 ms / 2,9 MB.
- Kapılar: `tests/typeof_sabit.sh` (C++ sondası: aynı işaretçi, kalıcı, adlar
  doğru, `arena_drop` + yeni ayırma sonrası sağlam; pozitif kontrol arenadan
  ayrılan dizginin aynı düzenekte ezildiğini görmek zorunda — eski runtime'da
  kapı 3 hatayla kırmızı) ve `tests/typeof_sabit.test.tpr` (global, json,
  persist, checkpoint içi/dışı + çöpleme sonrası okuma).

### Düzeltildi — yakalanan kapanışı çağıran lambda çöküyordu ("Hatalı parametre sayısı <çöp>")

- **Belirti:** fonksiyon içinde `var f = yap(10); var g = (y) => f(y) * 2;
  g(1)` SIGSEGV ya da `Hatali parametre sayisi. Beklenen: <çöp>` veriyordu.
  Üst düzeyde (`f` global) sorun yoktu.
- **Kök neden:** yakalama analizi (`collect_free_variables`) serbest adları
  yalnız tanımlayıcılardan topluyordu; `f(y)` adı çağrı düğümünde taşıyor.
  `f` yakalanmadı, çağrı kodgeni ise lambdanın dış fonksiyona uzanan kapsam
  zincirinde dış fonksiyonun alloca'sını buldu — koşarken çöp (Tuzaklar 7k).
- **Düzeltme:** alıcısız, dolaysız çağrının adı da serbest ad sayılıyor;
  yalnız dış fonksiyonda bildirilmiş bir yerelse yakalanıyor (üst düzey
  fonksiyon ve yerleşik adları etkilenmiyor). 13 adil kıyas çekirdeğinin
  IR'ı eski derleyicininkiyle birebir aynı.
- Kapı: `tests/kapanis_cagri_yakalama.test.tpr` (6 senaryo: yerel, iki
  yakalanan, parametre, iç içe + paylaşımlı yakalama, kapanışı çağıran
  kapanış döndürülüyor, compose; eski derleyicide süreç çöküyor).

### Düzeltildi — web hedefinde try/catch linkte düşüyordu (`undefined symbol: setjmp`)

- **Belirti:** `tulpar build --target=web` try/catch içeren — ve
  `import "test"` eden — her programda `wasm-ld: undefined symbol: setjmp`
  ile düşüyordu.
- **Kök neden:** try modülde doğrudan `setjmp`e iner; wasm'da gerçek bir
  `setjmp` yok. emcc bunu kendi clang'ında LLVM'in SjLj alçaltma geçişiyle
  (`-mllvm -enable-emscripten-sjlj`) çözer; wasm objesini kendi LLVM'imizle
  ürettiğimiz için geçiş hiç koşmuyordu.
- **Düzeltme:** sürücü web hedefinde geçişi kendisi açıyor (runtime arşiviyle
  aynı mod: `SUPPORT_LONGJMP=emscripten`). LLVM ≤ 18 ile derlenmiş sürücü eski
  ABI'yi (`saveSetjmp`/`testSetjmp`) üretiyor, Emscripten 5.0 yalnız yenisini
  taşıyor — eski adlar `runtime/web_sjlj_uyum.c`de (yalnız web arşivi).
- Kapı: `tests/web_try_catch.sh` (`build.sh suites`): try/catch'li programı
  web'e linkleyip node'da koşturuyor (fonksiyondan fırlatma, döngüde yakalama,
  try içinde değişen yerel, iç içe try); pozitif kontrol `TULPAR_WEB_SJLJ=0`
  ile link `undefined symbol: setjmp` ile düşmek zorunda. em++ yoksa görünür
  atlar; CI Linux'ta (emsdk kurulu) atlama kırmızı. Ayrıca `try_catch`,
  `try_yerel`, `errors`, `frame_istisna`, `main_yerel`, `break`, `methods`,
  `modulo` paketleri web'e derlenip node'da koşuldu: hepsi yeşil (eskiden
  hepsi linkte düşüyordu).

### Düzeltildi — `@no_alloc` içinde yöntem çağrısı "yerleşik ayırabilir" diye reddediliyordu

- **Kök neden:** `@no_alloc` denetimi çağrı hedefini yalnız takma adlı modül
  (`m__f`) için çözüyordu. `r.area()` yöntemi (K003, adı `Rect.area`) için
  hedef çıplak `area` kalıyor, kullanıcı fonksiyonu olarak bulunamıyor ve
  "built-in 'area' may allocate (not on the allowlist)" diye
  reddediliyordu — yöntem hiç ayırmasa da. Aynı sebeple `r.area() + 1.0`
  "`+` dizgi birleştirmesi olabilir" sayılıyordu (dönüş tipi okunamıyordu).
- **Düzeltme:** hedef kodgenle aynı sırayla çözülüyor: `Rect.area(r)` açık
  biçim → takma adlı modül → alıcının statik struct tipine göre `Tip.ad`
  (yerel, parametre, `self`, global) → serbest fonksiyon. Yöntem gerçekten
  ayırıyorsa hata yöntemin adını ve ayırdığı satırı söylüyor; alıcının tipi
  statik bilinmiyorsa ve bu adda bir yöntem varsa "hangi gövdenin koşacağı
  denetlenemiyor" deniyor (yerleşik sanılmıyor).
- Kapılar: `tests/typeinfer/pass/24_no_alloc_yontem_ok.tpr`,
  `tests/typeinfer/fail/31_no_alloc_yontem.tpr` (eski derleyicide ikisi de
  kırmızı; struct tipine göre çözüm satırı silinince ikisi de kırmızı).

### Performans — `parse` 121 → 75 ms, 374 → 261 MB: `Obj` başlığı 32 → 8 bayt, tek geçişli `split`, iki haneli `itoa`

- **`Obj` başlığı 8 bayt, her hedefte** (64-bit'te 32, wasm32'de 20 idi):
  yalnız `nullptr` yazılan `next` alanı (çağrılmayan VM'in nesne listesi)
  kaldırıldı, tür tek bayt (`ObjType : uint8_t`), küçük alanlar yan yana.
  `ObjString` 48 → 24 B (wasm32 32 → 20), `ObjArray` 64 → 40,
  `ObjStructArray` 80 → 56. 5 haneli `split` parçası 72 → 48 B (eleman
  dahil). İç ABI (derleyici ve runtime birlikte gelir; eski wasm/android
  arşivleri yeniden üretilmeli). Düzen `src/vm/obj_layout.h`'de tek kaynak:
  codegen dolguyu ve tür yüklemesinin genişliğini oradan okuyor, runtime
  `static_assert`'leri struct'ı kilitliyor (yanlış sayı derlemeyi kırıyor —
  sabotajla denendi). `AOTFnRef` kaydı 72 → 48 B. gdb/DAP pretty-printer'ı
  yeni düzene geçti.
- **`split` tek baytlık ayırıcıda parça başına tek arama:** 1. geçiş yalnız
  sayıyor, ayırma üst sınırla yapılıp artan kuyruk arenaya iade ediliyor;
  arama ilk 32 bayt için kelime kelime (SWAR), sonrası `memchr`. split
  55 → 25 ms.
- **`aot_itoa` iki hane birden, sondan başa** (önce hane sayısı, `% 100` +
  "00".."99" tablosu): 5M `sb_append(sb, int)` 30 → 17 ms; `toString(int)` ve
  `"x" + i` aynı yoldan. `sb_append(sb, "<literal>")` doğrudan bayt ekliyor.
- Ölçüldü (Ryzen 7 9800X3D, 2026-10-02, `taskset -c 2,3`, izole A/B, en iyi
  5): `parse` 121,4 → **75,2 ms** (C 57,0), tepe **374,1 → 260,6 MB**;
  `strcat` 13,5 → 9,9 ms; `hashmap` 111 → 88 MB; öteki çekirdeklerde
  gerileme yok (`sieve`/`qsort`'taki %2'lik fark önekle kayboluyor —
  yerleşim, Tuzaklar 7i).
- Kapılar: `tests/split_toplu.sh` (parça boyu formülü 24 B'den, kuyruk iadesi,
  YENİ bellek ayağı: split'in parça başına maliyeti < 60 B — yeni 49 B, eski
  derleyicide 71 B kırmızı —
  ve kendi pozitif kontrolü), YENİ `tests/obj_baslik.sh` (IR'deki bütün tür
  yüklemeleri `i8`; eski derleyicide kırmızı), YENİ
  `tests/itoa_esdeger.test.tpr`, `tests/split_toplu.test.tpr`'ye uzun
  parça / kuyruk / 4 thread okuma senaryoları.

### Performans — nbody C ile aynı: iç döngü sınavı dış döngü başına (187,5 → 115,3 ms, C 114,8)

- `advance`'te i döngüsü içindeki 0–4 turluk j döngüsü, en iç float döngü
  sürümünün sınavını (yedi dizinin double deposu + ~20 erişimin aralığı) HER
  girişte yapıyordu ve genel kopya dış döngünün içinde kaldığı için LLVM
  başlık okumalarını dışarı taşıyamıyordu.
- **İç içe sürüm:** dış döngünün gövdesi yalnız sürümlenebilir en iç
  döngülerden (ve dizisiz deyimlerden) oluşuyorsa sınav dış döngü başında
  bir kez, i aralığının uç noktalarıyla yapılıyor; hızlı dış gövdede iç
  döngüler sınavsız. Tutmazsa eski yol — sınır dışı erişim hâlâ hata.
  `TULPAR_NO_FVNEST=1` kapatır.
- **Int şekil önbelleği** float sürümlü döngüde artık yalnız genel gövdede
  kuruluyor (hızlı gövde onu hiç okumuyordu; her girişte dört başlık
  okuması boşa gidiyordu).
- Ölçüldü (Ryzen 7 9800X3D, 2026-10-01, `taskset -c 10,11`): nbody 187,5 →
  115,3 ms (aynı düzenekte gcc -O2 C 114,8); yalnız önbellek düzeltmesi
  172,4. On üç kıyastan yalnız matmul/nbody ikilisi değişti, matmul 37,2 →
  37,1. Kapılar: `tests/float_ic_ice.sh`, `tests/float_ic_ice.test.tpr`.
### Performans — `ObjString` 56 → 48 bayt: yazılıp hiç okunmayan `capacity` alanı kaldırıldı (parse 412 → 374 MB)

- **Kök neden:** `parse` çekirdeğinin 5M canlı `split` parçası parça başına
  64 B tutuyor (56 B başlık + ~6 karakter). `ObjString::capacity` yalnız
  yazılıyordu: dizgiler değişmez, alan silinmiş VM'in yerinde ekleme
  yolundan kalma; alan kaldırılıp derlenince çıkan hataların hepsi atamaydı.
- **Değişiklik:** alan kaldırıldı, `hash` dolgu boşluğuna kaydı: 64-bit 56 →
  48 B, wasm32 36 → 32 B. İç ABI (derleyici ve runtime birlikte gelir);
  boyun gömülü olduğu tek yer `AOTFnRef` (`call()` satır içi yolu: `fp`@48,
  `arity`@56, `nfp`@64, kayıt 72 B; önce 56/64/72, 80 B) — iki genişlikte static_assert ile kilitli.
  Web/Android arşivleri yeniden derlenmeli (CI zaten her koşumda kuruyor).
- **Kör nokta kapandı — ofsetler tek kaynakta (`src/vm/fnref_layout.h`):**
  sayılar codegen'de ve runtime'da ayrı ayrı yazılıydı; runtime kilidi yalnız
  kendi tarafını görüyordu. #435 üstüne yeniden temellendirirken codegen'in
  `nfp` ofseti eski 72'de kaldı ve HİÇBİR kapı kırmızı olmadı: 72 bir sonraki
  kaydın başına (tip alanı 0) düşüyor, `nfp` null okunuyor, yerel int yolu
  sessizce hiç tutmuyor (doğru ama yavaş; `call_yerel_int.sh` yalnız havuzda
  `nfp` dolu kayıt sayıyor). Artık iki taraf da aynı başlığı okuyor; başlıkta
  bir sayı yanlışsa runtime'ın static_assert'i derlemeyi kırıyor (denendi).
- **Ölçüm** (Ryzen 7 9800X3D, `taskset -c 6,7`, taban `e3c601f1` ile
  dönüşümlü A/B, izole dizin, 2026-10-01, en iyi 5): `parse` **412,3 → 374,1
  MB**, 124,7 → 122,5 ms; `hashmap` 118,3 → 111,1 MB. Gerileme yok (taban/yeni
  ms): `intloop` 136,3/136,3 · `fib` 0,6/0,6 · `sieve` 7,9/7,7 · `strcat`
  14,0/13,9 · `arrayiter` 1,4/1,4 · `mandelbrot` 160,2/160,2 · `matmul`
  37,5/37,5 · `nbody` 190,0/190,1 · `qsort` 123,7/123,9 · `particles`
  54,1/53,9 · `callfn` 15 tur ×2 ortanca 81,7·81,6 / 81,4·81,9.
- Testler: `tests/split_toplu.sh` beklenen parça boyunu 48'den hesaplıyor
  (eski düzende kırmızı). Pozitif kontrol: codegen'in `fp` ofseti eski 56'da
  bırakılınca `call_fnref.test.tpr` özete varmadan çöküyor. wasm32 düzeni
  emsdk ile `-fsyntax-only` derlenip doğrulandı (36 iddiası kırmızı, 32
  yeşil).

### Performans — `call(f, ...)` tümü-int hedefte sarmalayıcısız: `callfn` 174 → 65,5 ms (gcc C 91)

- Tümü-int `func f(int x): int` yerel (i64) ABI'li; `call()` onu kutulu
  sarmalayıcı `tb_f` üzerinden çağırıyordu: argüman belleğe yazılıp geri
  okunuyor, INT/FLOAT çevirisi (`fptosi` + `select`) iki kez bağımlılık
  zincirinde, ikinci bir çağrı ve sonuç yuvasından geçiş.
- Fonksiyon referansı havuz kaydı artık çıplak giriş noktasını da taşıyor
  (`aot_register_func_native`); satır içi `call()` yolu argümanların hepsi
  INT ise onu doğrudan çağırıyor. INT olmayan argüman eskisi gibi
  sarmalayıcıdan (float kırpılır, bool 0/1) — anlam aynı.
- Ölçüldü (Ryzen 7 9800X3D, 2026-10-01, `taskset -c 10,11`): `callfn`
  174 → **65,5 ms** (aynı düzenekte gcc -O2 C 91,4, clang -O2 C 58,2),
  doğrudan `call(f, acc)` 20M 145,5 → 58,2 ms. On iki kıyasta fark yok
  (hashmap'in ±%5'lik gürültüsü bayt bayt aynı iki ikilide de görülüyor).
- Kapılar: `tests/call_yerel_int.sh` (IR + `TULPAR_CALL_TANI` `yerel=N`;
  `TULPAR_NO_CALL_NATIVE=1` pozitif kontrol), `tests/call_yerel_int.test.tpr`.
  `call-tani` satırına `yerel=N` eklendi.
### Düzeltildi — `try` gövdesinde değişip fırlatılan yerel `catch`'ten sonra eski değerine dönüyordu

- `func f(): int { int k = 0; try { k = 5; throw "x"; } catch (e) {} return k; }`
  **0** döndürüyordu (5 olmalı); döngü sayacı, `finally`, iç içe `try`,
  float/str/bool/struct/dizi yerelleri ve lambda gövdeleri de aynıydı. Eski
  derleyicide de vardı. Sebep: `try` setjmp, `throw` longjmp; LLVM yereli
  yazmaca alıyor, `throw`dan önceki saklamayı (yolu `unreachable`a çıkıyor)
  ölü sayıp siliyordu — C'nin "setjmp/longjmp arasında değişen volatile
  olmayan yerel belirsizdir" kuralı, harfiyen.
- Düzeltme: try gövdesinde yazılıp gövdenin DIŞINDA da kullanılan yerellerin
  erişimleri `volatile` (yalnız onlar; gövdede doğup ölen yerel, örneğin try
  içindeki döngü sayacı, yazmaçta kalıyor). Try kullanan kodda gerileme yok
  (dört mikro ölçüm, `docs/mindmap/Performance.md`); on üç adil kıyasın ikilisi
  bayt bayt aynı. `TULPAR_NO_TRY_VOLATILE=1` kapatır (pozitif kontrol).
- Bunun sayesinde #431'in "üst düzey `try` gövdesindeki adlar global kalır"
  kısıtı kalktı: oyun döngüsünü üst düzey `try`a saran program artık hızlı
  yoldan çıkmıyor (particles adım döngüsü `try` içinde: 35,7 → 10,9 ms).
- Kapılar: `tests/try_yerel.test.tpr` (13 test; eski derleyiciyle 0/13),
  `tests/try_yerel.sh` (IR kararı + pozitif kontrol), `tests/main_yerel.sh`
  (üst düzey yol). Bkz. `docs/mindmap/Tuzaklar.md` 7i.

### Performans — geçici dizgiler: sözlük anahtarı ve `toString` birleştirmesi bellek biriktirmiyor (hashmap 439 → 118 MB)

- **Kök neden (ölçüldü):** `benchmarks/fair` hashmap (1M ekleme + 1M arama,
  anahtar `"k" + toString(i)`) 439 MB tepe bellek (C 65 MB). Dört kaynak:
  (1) `toString(i)` arenaya bir dizgi kurup birleştirme onu hemen kopyalıyordu
  — ifade başına iki 64 B'lık ayırma; (2) arama anahtarı erişimden sonra hiç
  geri alınmıyordu (1M arama = 2 × 64 MB); (3) `vm_object_set` anahtarı önce
  arenaya, kalıcı kapta bir de malloc'a kopyalıyordu ve bunu anahtar ZATEN
  VARKEN de yapıyordu (arama kopyadan sonra); (4) yazma bariyeri arenadaki
  her dizgiyi geçici sayıyordu — açık checkpoint yokken bile — ve kalıcı kaba
  yazılan dizgiyi kopyalıyordu (parse'ta üst düzey `str s = sb_tostring(sb)`
  29 MB'lık metni ikinci kez).
- **`S + toString(x)` tek ayırma:** birleştirme dizgi olmayan tarafı zaten
  toString kuralıyla zorluyordu; zorlama artık ara dizgi ayırmıyor
  (`aot_value_text`, `aot_to_string` ile aynı fonksiyon) ve codegen
  `toString(x)` operandını doğrudan birleştirmeye veriyor. Kullanıcı
  `toString` tanımlamışsa ya da argüman kutusuz struct ise (biçim farklı)
  devreye girmiyor. `TULPAR_NO_TOSTR_FUSE=1` (derleme anı) kapatır.
- **Geçici anahtar geri alınıyor:** `m[<saf dizgi ifadesi>]` — literal,
  değişken, `+ - * / %`, `toString`; kullanıcı çağrısı, dizi erişimi, atama
  yok — anahtardan önce arena işareti alınıyor, erişimden sonra geri
  bırakılıyor; yazmada yalnız erişim anahtarı TUTMADIYSA (mevcut anahtar,
  ya da kalıcı kabın malloc kopyası). `TULPAR_NO_TMPKEY=1` kapatır.
- **Anahtar kopyası:** önce arama; mevcut anahtarda hiçbir şey ayrılmıyor.
  Yeni anahtar tek kopya, kabın ömrüne göre yerinde; dizgi nesnesi
  verildiyse (`m[k] = v`) ve ARC'nin hiç serbest bırakmayacağı bir dizgiyse
  (arena dizgisi ya da interned literal) kopya hiç yok.
- **Yerleşmiş arena dizgisi:** arena yalnız checkpoint geri sarmasıyla geri
  alınıyor (`aot_arena_reset`/`destroy`'un çağıranı yok). Bu thread'de açık
  checkpoint YOKKEN arenanın canlı kısmında duran dizgi bir daha geri
  alınamaz; yazma bariyeri onu artık kopyalamıyor. Yalnız dizgi (değişmez,
  çocuksuz); `arena_drop` ile bırakılmış ölü dizgi ucun üstünde kaldığı için
  eskisi gibi kopyalanıp "kurtarılıyor".
- **Ölçüm** (Ryzen 7 9800X3D, `taskset -c 6,7`, taban `d6ad680f` ile
  dönüşümlü A/B, depo DIŞINDA izole dizinde, 2026-10-01; makine başka
  derlemelerle paylaşımlı): `hashmap` en iyi **196,8 → 122,2 ms**, 15 tur
  ortanca 230 → 162 ms, tepe bellek **439 → 118,8 MB**; `parse` 125,6 →
  124,7 ms, **440 → 412 MB**; `strcat` 24,7 → 17,4 MB. Gerileme denetimi
  (en iyi 5, taban/yeni ms): `intloop` 136,3/136,7 · `fib` 0,6/0,6 · `sieve`
  7,9/7,7 · `strcat` 13,3/13,5 · `arrayiter` 1,3/1,3 · `mandelbrot`
  160,4/160,3 · `matmul` 37,5/37,4 · `nbody` 189,8/189,4 · `qsort`
  123,7/124,1 · `particles` 53,7/53,0. `callfn` 174 → 213 ms görünüyor ama
  IR'si BAYT BAYT aynı: runtime'ın `.cold` kodu büyüdüğü için kullanıcı
  kodu 32 bayt kaydı (main %64: 48 → 16). Kaynağa tek bir yardımcı
  fonksiyon eklenince taban 195,5, yeni 173,8 ms — hizalama gürültüsü
  (Tuzaklar 7i ailesi), gerileme değil. `strcat`'in sıcak döngüsü de aynı;
  20M'de 134,0/134,4 ms.
- Testler: `tests/gecici_dizgi.test.tpr` (13 senaryo: zorlama metni, iki
  taraf toString, tek değerlendirme, yinelenen anahtar, checkpoint
  sonrası/içi anahtar kalıcılığı, geçici json, iç içe okuma/yazma, kalıcı
  dizide yerleşmiş dizgi, ölü dizginin kurtarılması, thread'in yazdığı
  anahtar) ve `tests/gecici_dizgi.sh` kapısı (`build.sh suites`): 2,9M ek
  arama < 16 MB (taban 354 MB), anahtar başına < 192 B (taban 602, yeni
  122), 30 MB metin farkı < 72 MB (taban 83, yeni 56), IR'de yardımcılar var
  ve `aot_to_string_ptr` yok, kullanıcı `toString`'i gölgeleniyor; kendi
  pozitif kontrolü: iki mekanizma kapalı derlenince arama farkı 354 MB.
  Sabotajla: uç denetimi kaldırılınca "ölü dizgi" testi, checkpoint denetimi
  kaldırılınca checkpoint içi anahtar testi (paket çöküyor) ve
  `arena_kalicilik`, tutulan anahtarda da geri bırakılınca ekle/oku testi ve
  `shared_json_read` kırmızı.

### Performans — fonksiyon içi `int` yereller döngüde native gölge + `int[]` iç içe döngü sürümü (qsort 2,1× → 1,2× C)

- **Kök neden (ölçüldü, IR + zamanlama):** fonksiyon içindeki `int i = lo;`
  kutulu bir VMValue yuvası. `int` bildirimi değeri zorlamıyor (`int k =
  d["x"]` bir dizgi tutabilir — bugünkü anlam, değişmedi), o yüzden her
  `i + 1`, `a[i] < p`, `i <= j` iki etiket okuması + tür dallanması +
  `vm_binary_op` geri düşüş çağrısı üretiyordu. Aynı bölme döngüsü üst
  düzeyde (main yerelleri native) 85 ms, fonksiyon içinde 125 ms.
- **Int yerel gölge sürümü:** en dış uygun `while`/`for` döngüsünde, adın
  döngüdeki her bağlanmasının kesin INT olduğu (int sabiti, kanıtlı ad,
  native int, `+ - *`, tekli eksi, kanıtlı `int[]` okuması) kanıtlanınca
  döngü başında adların etiketi INT ve okunan `int[]` dizilerin deposu
  kutusuz int diye BİR KEZ sınanıyor; tutarsa adlar döngü boyunca native i64
  gölgede (çıkışta kutulu yuvaya geri yazılır), tutmazsa bugünkü kod. `int[]`
  okuması ancak döngü şekil-kararlıysa ve HER eleman yazması kesin INT ise
  kanıtlı (takma ad). Kapanış/try/match/await/for-in içeren, kesin-INT dizi
  okuması olmayan ya da 1500 düğümden büyük döngü kopyalanmaz.
  `TULPAR_NO_IVER=1` kapatır.
- **Int dizi döngü sürümü:** float dizi sürümünün `int[]` ikizi — iç içe
  döngünün en içteki `for`u `X[B + j]` erişimleri ve kesin INT tek eleman
  yazmasıyla, döngü başında sınır + 32-bit int depo + değişmez adların INT
  etiketi sınanarak sürümleniyor; hızlı gövdede erişim tek GEP + i32
  load/store. i32'ye sığmayan yazma YAPILMADAN genel sürümün koşuluna
  geçilir (tur orada baştan, dizi genişler). **Sınır dışı erişim hâlâ hata
  verir; int taşma/genişlik davranışı aynı.** En dış seviyedeki tek döngüler
  `for` sürümlemesinde (K201/K215) kalıyor. `TULPAR_NO_IAVER=1` kapatır.
- **Ölçüm** (Ryzen 7 9800X3D, `taskset -c 2,3`, taban `d6ad680f` ile
  dönüşümlü A/B, ikisi de repo dışında kendi runtime arşiviyle, en iyi,
  2026-10-01): `qsort` (1M, 21 tur) **122,7 → 70,0 ms** (C 57,4: 2,14× →
  1,22×; dokuz dil arasında 8. → 5.), `int[]` matmul fonksiyonda (N=640)
  **585,6 → 120,5 ms**. Gerileme denetimi (13 çekirdek, 7 tur): 11'inin
  ikilisi tabanla **bayt bayt aynı** (`intloop`, `fib`, `sieve`, `strcat`,
  `mandelbrot`, `matmul`, `nbody`, `hashmap`, `particles`, `callfn`,
  `parse`); değişen `arrayiter` 1,37 → 1,33 (50M'de 16,29 → 15,55).
- Testler: `tests/int_golge.test.tpr` (14 senaryo: qsort ve int matmul
  ikizle eleman eleman, i32 taşmasında deopt + genişleme, `int` yerel /
  parametre dizgi tutuyor, `int[]` ama double depo, break/continue/return
  geri yazma, takma ad, i64 sarması, kesin olmayan atama, ardışık döngüler,
  ters çevirme, döngüde global değiştiren çağrı, ofsetli tam sınır) ve
  `tests/int_golge.sh` kapısı (`build.sh suites`, 19 denetim): karar (iki
  yön), gölge kopyasında ve int dizi sürümünde sınır dışı hâlâ yakalanıyor,
  yumuşak kipte çıktı sürümsüz derlemeyle aynı, IR'de `iver_fast` / `iav.el`
  var ve `TULPAR_NO_IVER=1` / `TULPAR_NO_IAVER=1` iken yok, üç kip aynı
  çıktı. Pozitif kontroller (sabotaj): gölge sınavındaki etiket denetimi
  kaldırılınca dizgi tutan `int` iki senaryoda kırmızı (dizgi işaretçisi
  sayı diye okunuyor); deopt kaldırılınca taşma senaryosu ve kapının üç kip
  karşılaştırması kırmızı.
- **Bulgu (Tuzaklar 7j):** `assert_eq_str(dizi, dizi)` hiçbir şey ölçmüyor —
  `toString(<dizi>)` her dizi için `<object>`. Bu paketin ilk hali deopt'u
  sabote edilmiş derleyiciyle yeşil kaldı; diziler artık eleman eleman
  karşılaştırılıyor. `tests/float_dizi.test.tpr`'deki dizi karşılaştırmaları
  aynı sebeple bir şey ölçmüyor (bu PR'da dokunulmadı).

### Performans — float dizisi: kutusuz double depo + iç içe döngüde kanıtlı erişim (matmul 26× → 1,2× C)

- **Kök neden (ölçüldü, IR + zamanlama):** `float[]` her elemanı 16 baytlık
  `VMValue` olarak tutuyordu ve dizi şekil önbelleği / kanıtlı erişim yalnız
  TAMSAYI dizide ve yalnız EN DIŞ döngüde vardı. matmul'ün sıcak döngüsü
  üçüncü seviyede; her `c[i*n+j]` / `b[k*n+j]` erişimi etiket + nesne türü +
  sınır + kutu denetimi ve 16 baytlık yükleme ödüyordu, sonuç dinamik etiketli
  olduğu için her `+`/`*` bir tür dallanması üretiyordu. nbody'de buna her
  turda bir `sqrt` runtime çağrısı ekleniyordu.
- **Depo:** `array_fill(n, <float>)` artık ham double tutuyor
  (`ObjArray::elem_bits == ARR_ELEM_F64`, eleman başına 8 bayt). Bu yalnız bir
  depolama ayrıntısı: float OLMAYAN bir değer yazılınca dizi kutuya çevrilir
  ve eleman kendi türünü korur (`a[1] = 5` sonrası `a[1]` yine int 5).
  `TULPAR_NO_F64=1` kapatır (A/B ve pozitif kontrol).
- **Float dizi döngü sürümü:** EN İÇTEKİ `for` döngüsü — hangi derinlikte
  olursa olsun — `X[B + j]` biçimli erişimler (B döngü-değişmezi int ifadesi)
  ve her eleman yazmasının KESİN float olduğu kanıtlanınca sürümleniyor:
  sınır, double depo ve değişmez adların etiketi döngü başında BİR KEZ
  sınanıyor; hızlı gövdede erişim tek GEP + double load/store, döngü koşulu
  döngü başındaki üst sınırla (LLVM döngüyü vektörleştirebiliyor). Sınav
  tutmazsa bugünkü bekçili genel gövde koşar — **sınır dışı erişim hâlâ
  hata verir**. Tamsayı dizilerine dokunulmadı (sürüm yalnız `float[]`
  bildirilmiş adlarda denenir). `TULPAR_NO_FVER=1` kapatır.
- `sqrt` satır içi (`llvm.sqrt`, kural runtime'ın `aot_math_sqrt`'u ile
  aynı); tipli yolda iki float operandlı `+ - * /` doğrudan double işlemi.
- **Ölçüm** (Ryzen 7 9800X3D, `taskset -c 2,3`, taban `27ba2221` ile
  dönüşümlü A/B, en iyi, 2026-10-01): `matmul` (N=640) **819,8 → 37,1 ms**
  (C 31,3: 26× → 1,19×; tepe bellek 22,1 → 12,3 MB, C 11,8), `nbody` (3M
  adım) **1301,1 → 187,3 ms** (C 115,4: 11,3× → 1,62×). Gerileme denetimi,
  taban/yeni: `intloop` 134,73/134,76 · `fib` 0,58/0,57 · `strcat`
  13,24/13,16 · `arrayiter` 1,33/1,33 (80 tur) · `mandelbrot`
  158,45/158,42 · `particles` 329,07/328,77 · `qsort` 121,37/121,62 ·
  `callfn` 298,03/298,64 · `parse` 196,98/196,02 · `hashmap` 171,16/171,38
  (25 tur). `intloop`/`fib`/`strcat`/`mandelbrot`/`particles`'ın IR'si
  birebir aynı. `sieve` 7,57 → 7,72: sıcak döngü iki ikilide bayt bayt aynı,
  fark iç döngünün 64 baytlık çizgideki hizalaması — kaynağa bir satır önek
  eklenince yeni derleyici 7,57 (taban 7,60); bkz. Tuzaklar 7i.
- Testler: `tests/float_dizi.test.tpr` (12 senaryo, her biri kutulu ikiziyle
  karşılaştırmalı: matmul, int yazma, push/remove_at, -0.0, nbody biçimi,
  değişmez adın INT çıkması, takma ad, tam sınır, boş dizi, sqrt) ve
  `tests/float_dizi.sh` kapısı (`build.sh suites`): 10 karar senaryosu (iki
  yön), hızlı sürümü OLAN döngüde 5+1 sınır dışı senaryo (iç içe üçüncü
  seviye dahil) hata ile yakalanıyor, IR'de hızlı yükleme var ve
  `TULPAR_NO_FVER=1` iken yok. Pozitif kontroller: üst sınır sınavı
  kaldırılınca kapı 3 senaryoda kırmızı (sessiz çöp okuma); double depo
  sınavı kaldırılınca `float[]`-ama-int-depo testi kırmızı.

### Performans — `call(f, ...)` ayırmasız ve ad aramasız: `callfn` 299 → 210 ms; `call()` kapanış da alıyor

- Fonksiyon adı DEĞER olarak kullanılınca (`call(f, x)`, `var t = [f, g]`,
  `thread_create(f, ..)`) codegen her değerlendirmede yeni bir arena dizgisi
  kuruyordu ve hiç geri alınmıyordu: döngüde `acc = call(f, acc)` 20M kez →
  **1,26 GB** tepe bellek, 401 ms. Artık site başına bir kez çözülen kalıcı
  bir dizgi (dizgi sabitleriyle aynı kalıp): aynı döngü **2,7 MB, 145 ms**.
- Referans runtime'ın fonksiyon referansı havuzunda; yanında kutulu giriş
  noktası ve aritesi duruyor. `call()` ilk argümanın havuzda olduğunu iki
  karşılaştırmayla görüyor: arite argüman sayısına eşitse giriş noktası
  **satır içinde, doğrudan işaretçiyle** çağrılıyor (runtime çerçevesi, ad
  hash'i, önbellek yoklaması yok); eşit değilse runtime'da yine ad aramasız
  (VOID doldurma / fazlayı düşürme eskisi gibi). Değer hâlâ bir dizgi
  (`print(f)` → `f`, `typeof` → `string`, `f == "f"`); havuz dışına kopyalanan
  referans düz dizgidir ve eskisi gibi adla çözülür. Web (wasm32) satır içi
  yolu kullanmıyor, runtime havuz yolunu kullanıyor.
- **Eklendi:** `call()` artık kapanış (lambda, yakalayan iç fonksiyon) da
  kabul ediyor — `cl(a)` ile aynı sözleşme, parametre sayısı tutmazsa hata.
  Eskiden "call() string bekler" ile düşüyordu.
- Ölçüm (Ryzen 7 9800X3D, 2026-10-01, `taskset -c 10,11`, en iyi 5):
  `benchmarks/fair/callfn` **298,6 → 209,6 ms** (15 → 10,5 ns/çağrı; C 91).
  Yalnız runtime havuz yolu 231 ms ölçtü, satır içi yol kalan 21 ms'yi verdi.
- Test: `tests/call_fnref.test.tpr` (doğrudan/tablodan/json'dan/parametreden
  referans, global'e derin kopya, arite farkı, değerin dizgi kalması,
  lambda/kapanış ve yanlış argüman sayısı hatası, 4 thread'in aynı tabloyu
  eşzamanlı çağırması). Pozitif kontrol: `tests/call_fnref.sh` — 2,9M ek
  turda tepe RSS farkı < 16 MB (eski derleyici 177 MB), IR'de satır içi havuz
  çağrısı, `TULPAR_CALL_TANI=1` ile runtime havuz yolu sayacı (düz dizgi ad
  sayılmıyor); eski derleyicide üç ayak da kırmızı.

### Performans — `split` tek ayırmada, `toInt` düz ondalıkta atoll'suz: `parse` 200 → 126 ms

- `split()` parça başına `strstr` + geçici `malloc`/`strncpy`/`free` + ayrı
  arena ayırması + ikiye katlanarak büyüyen diziye `push` yapıyordu. Artık iki
  geçiş: parçalar sayılıyor, eleman deposu TAM boyda bir kez, bütün parça
  nesneleri TEK bir arena ayırmasında bitişik kuruluyor. Büyük bir split o
  ayırma için kendi sürekli bloğunu alıyor; Linux'ta THP onu 2 MB sayfalarla
  dolduruyor — `parse`'ta küçük sayfa hatası 85 251 → 4 618, çekirdek zamanı
  59 → 22 ms. Split tek başına 112 → 57 ms.
- `toInt(dizgi)`: tamamı `[+-]?[0-9]{1,18}` olan dizgi `atoll`a gitmeden
  çözülüyor (aynı sonuç); boşluk, kuyruk, 19+ hane gibi her başka biçim
  eskisi gibi `atoll`. `parse` döngüsü 37 → 22 ms.
- Ölçüm (Ryzen 7 9800X3D, 2026-10-01, `taskset -c 10,11`, en iyi 5):
  `benchmarks/fair/parse` **200,5 → 126,2 ms** (C 56,7). Tepe bellek
  DEĞİŞMEDİ (442 → 440 MB): "parçalar döngü boyunca geri alınmıyor"
  hipotezi ölçümle çürüdü — parçalar `parts` dizisinde CANLI; bellek
  5M × 64 bayt (56 baytlık `ObjString` başlığı + ~6 bayt karakter) + 80 MB
  eleman deposu. Tabanı düşürmek nesne temsili değişikliği istiyor (bkz.
  `docs/mindmap/Performance.md`).
- Bayt uzunluğu anlambilimi: arama artık `strstr` değil uzunlukla yapılıyor.
  NUL içermeyen dizgilerde sonuç bayt bayt aynı; eski yol gömülü NUL'da
  kırpıyordu, NUL ile başlayan ayırıcıda tamponun dışına yürüyordu.
- Test: `tests/split_toplu.test.tpr` (kenar durumlar, hizalama sınırındaki
  parça uzunlukları, global'e / json'a / checkpoint içinden saklanan
  parçaların çöplemeden sonra yaşaması, toInt'in iki yolu) — eski
  derleyicide de yeşil. Pozitif kontrol: `tests/split_toplu.sh`
  (`TULPAR_SPLIT_TANI=1` tek ayırmanın bayt boyunu basar, kapı kendisi
  hesaplayıp karşılaştırır); eski (parça başına) yolda kırmızı.

### Değişti — üst düzey oyun döngüsü 6× hızlı: üst düzey değişken main'in yereli, struct dizisi başlığı döngü başına bir kez

- **Üst düzey değişken artık (çoğunlukla) global değil.** Adı hiçbir
  fonksiyonda, lambdada ve import edilen modülde geçmeyen üst düzey bildirim
  main'in yereli olur. Eskiden her üst düzey `float dt` kutulu bir LLVM
  global'iydi: sıcak döngüde her erişim bellekten iki etiket okuyor, etiket
  makinesi + `vm_binary_op` geri düşüşü üretiyor, araya giren her saklama
  global'i yeniden okutuyordu. Fonksiyondan / lambdadan / modülden görülen ad,
  üst düzey `try` gövdesinde geçen ad (setjmp — bkz. aşağıdaki hata;
  düzeltildi ve bu kısıt kalktı, yukarıdaki "Düzeltildi" girdisi),
  `atomic_*` argümanı, `@thread_local` ve hata ayıklama derlemesi eskisi gibi
  global. `int` ve struct olmayan dizi bildirimleri de bilerek global kalıyor:
  ölçüldü, terfi edilince LLVM'in LSR'ı elek'in iç döngüsüne soğuk yolun adres
  sayaçlarını taşıyor (7,6 → 9,4 ms; aynı elek fonksiyon içinde eski
  derleyicide de 9,7). Depolama bariyeri (checkpoint/arena) terfi edilmiş
  yuvada aynen uygulanıyor. `TULPAR_NO_MAIN_LOCALS=1` kapatır,
  `TULPAR_MAIN_LOCALS_ALL=1` int/dizileri de terfi ettirir (ölçüm için).
- **Struct dizisi alan erişimi:** `ps[i].x` alan yükleme/saklamaları TBAA
  "elem" etiketi alıyor (eleman deposu hiçbir başlıkla örtüşmez), yavaş yolun
  16 baytlık spill'i yalnız yavaş yolda; ve sekli değişmeyen döngüde (çağrı /
  push yok, ad yeniden bağlanmıyor — ObjArray önbelleğiyle aynı kanıt) dizinin
  başlığı (tür, count, data) döngü başında BİR KEZ okunuyor, her erişim tek bir
  `i <u count` sınavı. Sınır dışı erişim hâlâ çalışma zamanı hatası (yumuşak
  kipte tanı + devam). `TULPAR_NO_SARR_CACHE=1` önbelleği kapatır.
- Ölçüm (`benchmarks/fair/particles`, 1M parçacık × 50 adım, Ryzen 7 9800X3D,
  `taskset -c 6,7`, 7 koşu en iyi, 2026-10-01): üst düzey **336 → 55 ms**,
  aynı döngü fonksiyon içinde **193 → 55 ms**; C (gcc -O2) 42,7 → C'nin
  7,9×'inden 1,3×'ine, dokuz dil arasında 8.'den 4.'ye (Rust 36, C++ 42 önde;
  Go 60, C# 60 geride). Pay: yalnız TBAA + spill 295, + terfi 120, + önbellek
  (terfisiz) 178, hepsi 55. Kalan 12 çekirdekte gerileme yok (aynı turda
  eski/yeni, en iyi oranı 0,98–1,03; `hashmap` gürültülü, 21 koşuda eşit).
- Kapılar: `tests/main_yerel.test.tpr` (anlam: döngüde çağrılan fonksiyonun
  değiştirdiği global güncel görülüyor, lambda/try/gölgeleme, struct
  dizisinde push eden çağrı / yeniden bağlama / takma ad / iç içe döngü /
  sınır dışı hata) ve `tests/main_yerel.sh` (kararlar ön-optimizasyon IR'dan:
  global yok/var, `sarrc.` blokları, `!tbaa`; iki pozitif kontrol; eski
  derleyiciyle 12/17). Enjeksiyon: tarama lambdayı atlayınca güvenlik ağı
  derlemeyi "iç hata" ile durdurdu (geçersiz IR yerine); önbellekten yeniden
  bağlama denetimi kaldırılınca anlam testi kırmızı (19 yerine 3).
- `build.sh suites`'in kutulu `%` / persist bekçisi kapısı programını
  güncelledi: değişkenleri bir fonksiyon okuyor, yoksa terfi edilip tipli yola
  iniyorlardı ve kapı ölçtüğü şeyi görmüyordu.
- **Bulunan hata (sonra düzeltildi, yukarıda):** `try` gövdesinde değişip fırlatılan
  fonksiyon YERELİ `catch`'ten sonra eski değerini görüyor (setjmp/longjmp,
  eski derleyicide de). Bkz. `docs/mindmap/Tuzaklar.md` 7i.

### Değişti — `json` nesnesi artık hash indeksli: 1M anahtar >60 s → 0,17 s

- `json` nesnesi her eklemede ve aramada anahtarları baştan sona `strcmp` ile
  tarıyordu; N anahtarlı sözlük kurmak O(N²) idi. Hız karnesi bunu yakaladı
  (`benchmarks/fair/hashmap`, 2026-09-29): 12 500 anahtar 0,25 s, 50 000
  anahtar 3,8 s, 1 milyon anahtar 60 s sınırında bitmedi.
- 16 ve üstü anahtarlı nesnede YAZMA yollarında (atama, `fromJson`, nesne
  kopyası) açık adreslemeli bir hash indeksi kuruluyor; okuma onu yalnız
  okuyor, yani paylaşılan `json`'un thread'lerden eşzamanlı okunması güvenli
  kalıyor (FINDINGS T7). Küçük nesneler eskisi gibi doğrusal tarıyor, ek
  bellek yok. Yinelenen anahtarda ilki kazanır (doğrusal taramayla aynı).
- Ölçüm (Ryzen 7 9800X3D, 2026-10-01): `hashmap` 1M ekleme + 1M arama
  >60 s → **170 ms** (C 73, Go 175, Java 179, C++ 237, Python 414) — dokuz
  dil arasında 9.'den 2.'ye. 24 anahtarlı nesneyi okumak 184 → 60 ms; 5
  anahtarlı nesne kurup okumak 612 → 544 ms (gerileme yok).
- Bilinen sınır: `hashmap`'te tepe bellek 450 MB (C 66, Python 118):
  her anahtar ayrı bir dizgi nesnesi ve arama için kurulan geçici anahtarlar
  üst düzeyde geri alınmıyor.
- Test: `tests/json_hash_indeksi.test.tpr` (eşik 15/16/17, 5000 anahtar +
  üstüne yazma, ekleme sırası, `fromJson`'da yinelenen anahtar, global'e
  kalıcılaştırma kopyası, iç içe). Pozitif kontrol: indeks yinelenen anahtarda
  SONUNCUYU tutacak şekilde bozulunca yinelenen anahtar testi kırmızı.

### Eklendi — `tulpar debug`: async coroutine'ler ayrı thread, askıdakinin await zinciri

- Hata ayıklayıcıda (DAP) her canlı coroutine artık ayrı bir thread:
  `async seviye_yukle — bekliyor: veri_oku`, `async hesapla — kosuyor
  (thread 1)`. Askıdaki coroutine'in yığını gdb'nin görebildiği yığın değil;
  stackTrace'i await zinciri (`seviye_yukle` → `veri_oku`), kaynak satırsız.
  Koşan coroutine'in gerçek yığını thread 1'de ve `tulpar_ctx_entry`'de
  temiz bitiyor (CFI; eskiden `?? 0x0` çerçevesi).
- Mekanizma: bağdaştırıcı duraklamada runtime'ın
  `tulpar_async_debug_tasks()`'ini çağırıyor; görevler zamanlayıcı
  durumundan yürünerek bulunuyor. **Sıcak yola maliyet yok:** ilk sürüm canlı
  görev listesi tutuyordu, spawn+await 120,8 → 122,8 ns ölçüldü (ortam
  bayrağıyla kapalıyken bile +1 ns); yürüme yöntemiyle 122,66 → 122,43 ns
  (aynı ikilinin kopyası 122,14 — gürültü; Ryzen 7 9800X3D, 25 tur).
- `tests/dap_audit.py` +1 senaryo: main + 5 coroutine, bekleyenin zinciri,
  sentetik çerçevenin boş scopes'u; async'siz programda yalnız main (kontrol).
  Pozitif kontrol: runtime listesi boşaltılınca senaryo kırmızı.
- Görünmeyen tek sınıf: yalnız async HTTP promise'ini bekleyen görev zinciri.

### Performans — `var q = mk(..)` kaçmıyorsa kutusuz: struct `var`ı için kaçış analizi

- Kutusuz struct döndüren çağrı `var`a bağlanınca (`var q = mk(i)`) değer
  **her bildirimde** string anahtarlı bir nesneye kutulanıyordu (nesne
  ayırması + alan başına anahtarlı yazma; her `q.x` bir ad araması). Aynı
  döngü `P q = mk(i)` yazılınca yığındaki yerele iniyordu. Ölçüldü (Ryzen 7
  9800X3D, 2026-09-29): 5M tur `var q = mk(i); s += q.x + q.y` **463 ms →
  ~0 ms** (tipli yazımla aynı IR; döngü katlanıyor).
- K064: fonksiyon gövdesinde `q`nun **her geçişi `q.<alan>` okumasıysa**
  `q` tipli yerel olur. Kutulu nesne referans, tipli yerel değer
  anlambilimli — yalnız okumada ayırt edilemezler. Aşağıdakilerden biri
  varsa `q` **kutulu kalır** (davranış birebir eskisi gibi): çıplak
  kullanım (argüman, atama sağ tarafı, `return`, `print`/`toString`,
  `match`, metot alıcısı, literal içinde), alan yazması (`q.x = ..`,
  `+=`, `++` — kutulu nesnenin alanı dinamik), yeniden atama, aynı adla
  ikinci bildirim/parametre/for-in/catch, kapanış içinde herhangi bir
  geçiş. Üst düzey (global) `var` ve `async` dönüşü kapsam dışı.
  `TULPAR_NO_STRUCT_ESCAPE=1` analizi kapatır.
- Nöbetçi: `tests/struct_kacis.test.tpr` (9 test: kaçmayan okuma, lambda gövdesindeki var + kaçan
  her biçimin kutulu anlambilimi — takma ad, dinamik alan yazması, tipsiz
  parametrenin değiştirmesi, `toString` "<object>", kapanış, yeniden
  atama/gölgeleme, `return`), `tests/struct_kacis.sh` 4/4 (`build.sh
  suites`e bağlı; ön-optimizasyon IR'ında kaçmayan fonksiyonda
  `vm_allocate_object` yok, kaçanda var; analiz kapalıyken kaçmayanda da
  var — pozitif kontrol; eski derleyiciyle 3/4).
- `benchmarks/fair` + struct kıyaslarının 14/14 optimizasyon sonrası IR'ı
  birebir aynı (hiçbiri `var` struct'ı kullanmıyor).

### Eklendi — `@repr(C)`: struct'a C yerleşimi sözü

- **`@repr(C) type Bayrak { bool a; f32 x; bool b; i32 n; }`** (K036):
  alanlar bildirim sırasında, hedefin hizalama/dolgu kuralıyla; `bool` C'deki
  gibi **1 bayt** (`_Bool` — varsayılan yerleşimde 8 baytlık yuva), f32/i32
  4 bayt, int/float 8 bayt. Struct dizisinin (`Bayrak[] d`) deposu aynı
  alanları taşıyan C struct'ının dizisiyle bayt bayt aynı; motor tamponu
  C'ye/GPU'ya kopyasız verebilir. Değerin dildeki anlamı varsayılan
  struct'la aynı (yazmada bool 0/1'e normalleşir).
- Yalnız skaler alan (int/float/bool/f32/i32): str/dizi/json/iç içe struct
  C'de temsil edilemez → ayrıştırma hatası. Yalnız `C`: `@repr(std140)` /
  `std430` GLSL'e özgü (vec3 hizalaması) ve dilde vektör tipi yok —
  sessizce C'ye düşmesin diye hata. Fonksiyona/değişkene `@repr` hata.
  Modülde `@repr(C)`, ana dosyada nitelsiz aynı adlı struct: yerleşim
  çatışması derleme hatası.
- Nöbetçi: `tests/repr_c.test.tpr` (3 test), `tests/repr_c.sh` 7/7
  (`build.sh suites`e bağlı): 5 tanı/pozitif denetim + C++ sondası
  (`sizeof(Bayrak)=16`, `offsetof(Bayrak,b)=8`, `sizeof(Kay)=24` —
  sondaki 1 baytlık bool'dan sonra kuyruk dolgusu; iki yön) + bool'u 8
  bayt sanan sondanın kırmızı olduğu pozitif kontrol. Eski derleyiciyle 0/6.
- `@repr(C)` kullanmayan kodun IR'ı değişmedi (14/14 kıyas birebir aynı).

### Eklendi — `f32` / `i32` struct alanları: 4 baytlık depolama, C yerleşimi

- **`type Tepe { f32 x; f32 y; f32 z; i32 renk; }`** (K037, K035): alan 4
  bayt depolanır. Değerin dildeki tipi yine `float` / `int` — okumada
  genişler (f32 → double kayıpsız, i32 işaretli), yazmada daralır (f32 en
  yakına yuvarlanır, i32 alt 32 bit, C'deki `(int32_t)` gibi sarar).
  `float`/`int`/`bool` alanlarla karışık kullanılabilir.
- **Yerleşim C'ninki**: bildirim sırası, hedefin hizalama/dolgu kuralı
  (LLVM'in hedef veri yerleşimi; Android'in iki ABI'si ayrı katlanır).
  Struct dizisi (`Tepe[] d`) elemanları C dizisi gibi ardışık, adım
  `sizeof(Tepe)` — motor bir tepe/parçacık tamponunu kopyalamadan GPU'ya ya
  da C'ye verebilir. `tests/f32_yerlesim.sh` bunu bir C++ sondasıyla
  ölçüyor: sonda `ObjStructArray::data`yı `struct Tepe *` / `struct Karma *`
  diye okuyor (sizeof, dolgu, her alan) ve C tarafından yazıyor, Tulpar
  yazılanı okuyor; eski 8 bayt/alan yerleşimini varsayan sonda kırmızı
  (pozitif kontrol).
- `f32`/`i32` **bağlamsal** tip adı, anahtar sözcük değil: `float f32 =
  1.0;` gibi bir değişken adı geçerli kalır; aynı adlı kullanıcı tipi
  (`type f32 {..}`) kazanır. Yalnız struct alanında; yerel `f32 x` artık
  açık bir typecheck tanısı (`'f32' yalniz struct alani tipi ... 'float'
  kullanin`) — eskiden "Unknown type" idi, import varken hiç söylenmiyordu.
  f32/i32 alanlı struct yalnız skaler alan taşıyabilir (str/dizi/iç içe
  struct alanlı struct kutulu nesne olarak yaşıyor; orada `f32` sessizce 8
  baytlık float olurdu) — ayrıştırma hatası. Modülde `f32 x`, ana dosyada
  `float x` aynı adlı struct: yerleşim çatışması derleme hatası.
- Kapsam dışı (sonraki adım): `f32` yerel/parametre tipi ve `f32[]` düz
  dizi; std140/std430. (`@repr(C)` yukarıdaki girdide.)
- Nöbetçi: `tests/f32_alan.test.tpr` (6 test: yuvarlama, sarma, biçim,
  struct dizisi, çağrı/`call()`/json/`match`, global — `f32` depolaması
  kapatılınca 5'i kırmızı), `tests/f32_yerlesim.sh` 9/9 (`build.sh
  suites`e bağlı; eski derleyiciyle 2/7), typeinfer `fail/30_f32_local`,
  `pass/23_f32_fields_ok`.
- Ölçüm (bu makine, Ryzen 7 9800X3D, 2026-09-29): 2M parçacık × 6 alan,
  20 kare konum güncellemesi — tepe RSS **96,2 → 49,6 MB**, süre değişmedi
  (203 → 204 ms, 7 koşum medyanı). `benchmarks/fair` + struct kıyaslarının
  14'ünün optimizasyon sonrası IR'ı birebir aynı (f32 kullanmayan kod
  değişmiyor).

### Düzeltildi — `call()` struct alan/döndüren fonksiyonda çöp, `null` ya da segfault

- Kutusuz struct döndüren ya da struct parametre alan fonksiyonun kutulu
  giriş noktası (`t_<ad>`) `call()` sözleşmesine uymuyordu: struct
  parametreyi yerel struct işaretçisi diye okuyor, dönüşü sonuç yuvasına
  yerel yerleşimle yazıyor. `call("mk", 3)` (`P{3,6}`) **`null`**,
  float ilk alanlı dönüş **`1e-323`**, ilk alanı 4 olan dönüş OBJ sanılıp
  **segfault**; 3+ alanlı struct 16 baytlık yuvanın **dışına** yazıyordu;
  `call("g", p)` VMValue baytlarını struct diye okuyup çöp döndürüyordu
  (ölçüldü 2026-09-28). Tanı yoktu. Derleyici artık böyle her fonksiyon
  için `tc_<ad>` sarmalayıcısını (iç bağlantılı) `call()` önbelleğine
  kaydediyor: kutulu struct argümanını tipli geçiciye açıyor, struct
  dönüşünü doğrudan çağrının genel bağlamdaki biçimiyle kutuluyor
  (`var q = mk(3)` ile aynı değer). Motorun `aot_func_lookup` kancaları da
  aynı önbellekten çözülüyor. Doğrudan çağrı sarmalayıcıyı görmez.
- Nöbetçi: `tests/call_nargs.test.tpr` (+1 test: dönüş, tipli bağlama, 4
  alan, float/bool alan, struct parametre, N argüman, adı çalışma anında
  gelen); eski derleyiciyle süreç segfault (139).
- Performans: 14 kıyastan 13'ünün optimizasyon sonrası IR'ı birebir aynı;
  `sarr_push` yalnız soğuk `tc_make_v3` eklendiği için farklı, 134,8 →
  133,0 ms (9 koşum medyanı, gürültü; 2026-09-28 Ryzen 7 9800X3D).

### Düzeltildi — olmayan çıktı dizini çıplak hatayla düşüyordu

- `tulpar build x.tpr yok/alt/out` (yerel, web, android — hepsi) ayrıştırma ve
  kod üretiminden SONRA obje yazımında "Error emitting object file: No such
  file or directory" ile düşüyordu; hangi yolun eksik olduğunu söylemiyordu.
  Artık üst dizin derlemeye başlamadan oluşturuluyor; üst yol bir dosyaysa
  ya da oluşturulamıyorsa yolu adıyla söylüyor. `tests/aot_smoke.sh` iki
  vakayı da sınıyor (eski ikiliyle ikisi de kırmızı).

### ⚠ KIRICI DEĞİŞİKLİKLER

Bu turda beş kırıcı değişiklik indi. Projenin SemVer politikası gereği
(*MAJOR for breaking language/stdlib/ABI changes*) bir sonraki sürüm
**MAJOR** olmalıdır.

> **Gerçekte olan (2026-09-28 notu):** bu beş değişiklik `v3.13.2`
> (2026-09-21) ile otomatik **yama** sürümü olarak yayınlandı; politika ile
> sürüm arasındaki sapma burada kayıtlı. `v3.13.2`'den beri `main`'e giren
> her PR bir sürüm çıkarıyor (`otomatik-surum.yml`) ve bu dosyaya sürüm
> başlığı yazılmıyor: `[Unreleased]` v3.13.1'den bu yana birikenin tamamını
> tutuyor. Hangi değişikliğin hangi etikette çıktığı GitHub Releases'ta.

- **Çalışma zamanı hataları artık GÖRÜNÜR (strict varsayılan).** Eskiden
  sınır dışı erişim, sıfıra bölme vb. stdout'a yazıp süreç **0 ile
  çıkıyordu**; artık tanı stderr'e gidiyor ve yakalanmazsa çıkış kodu ≠ 0.
  `try/catch` bunları yakalar. Bir sürüm döngüsü için kaçış kapısı:
  `TULPAR_SOFT_RUNTIME=1`.
- **Thread sözleşmesi: *kopyayla girer, join'le çıkar*.** `thread_create`'in
  argümanı artık derin kopyalanıyor; sonuç `thread_join` ile alınır. Handle
  sözleşmesi: join handle'ı tüketir, ikinci join hatadır, detach edilmiş
  handle join edilemez.
- **`thread_create` TAM TİPLİ fonksiyonla çalışıyor.** Eskiden ham sembole
  düşüp işçiye işaretçiyi tamsayı diye veriyordu (ölçüldü: 42 yerine
  140166943450080). Artık tek ABI'den geçiyor.
- **Sembol çözümü bildirim sırasından bağımsız.** Bir global'i bildirim
  satırından önce kullanan fonksiyon gövdeleri artık **denetleniyor**;
  önceden sessizce atlanıyorlardı. Daha önce geçen kod tip hatası verebilir.
- **`if`/`while`/`for` koşul kuralı S1 tablosundan türetiliyor.** `float`
  koşulu artık uyarı almıyor (yanlış pozitifti); `str`/`array` koşulu
  *"her zaman doğru"* uyarısı alıyor (eski "boolean ya da integer olmalı"
  cümlesi yanlıştı — o şekiller izinli ve tanımlı).

### Düzeltildi — typeinfer async sonucunu değer sanıyordu (Future)

- `async func f(): int` çağrısı hemen bir promise döndürür; typeinfer onu
  doğrudan `int` sayıyordu: `int r = f(); print(r + 1);` tanısız geçip promise
  işaretçisini (`49342881`) basıyordu. Artık async çağrının sonucu bir
  FUTURE: somut tipli yuvaya (bildirim, atama, parametre, async olmayan
  fonksiyonun dönüşü) ya da aritmetiğe `await`'siz girmesi tanı; `await f()`
  / `var p = f(); await p` bildirilen `T`yi veriyor; `var`/`json` yuvası ve
  tipsiz/json parametre (ör. `gather`) serbest.
- `await <future-olmayan>` **değişmedi**: dilde kimlik işlemi olarak tanımlı
  ve testli (`tests/async.test.tpr` `await 7`) — envanterin "yalnız Future
  üstünde" isteği mevcut geçerli programları kırardı.
- Korpus tanı tabanı değişmedi (9).
- Nöbetçi: `tests/typeinfer/fail/25_async_future_misuse.tpr` (5 EXPECT;
  eski derleyici "ok"), `pass/19_async_future_ok.tpr`.

### Eklendi — import edilen modülün `enum`ları görünür

- Modülde `enum Yon {...}` bildirip içe aktaran dosyada `Yon.DOGU` yazmak
  "'Yon' değişkeni tanımlanmamış" veriyordu (enum ayrıştırıcı şekeri; ön
  tarama yalnız kendi dosyasının token'larına bakıyordu). Artık ayrıştırıcı
  `import "..."` edilen modüllerin enum'larını da — geçişli, `as` takma adlı
  içe aktarmada da — tarar; üye değeri, tip adı (`Yon y`), `match` kolu
  hepsi çalışır. Çözüm sırası AOT'ninkiyle aynı (gömülü stdlib → dosya →
  `tulpar_modules/`, paket-yerel kardeş dahil). Yerel bildirim her zaman
  kazanır.
- Nöbetçi: `tests/enum_import.test.tpr` (4 test; eski derleyiciyle
  derlenmiyor). Derleme süresi değişmedi (`arcade_2048` 1849 → 1846 ms,
  `scene3d_arena` 8907 → 8928 ms, medyan/5 ve 3 koşum, 2026-09-27 Ryzen 7
  9800X3D); 12 kıyasın IR'ı birebir aynı.

### Düzeltildi — `call()` tümü-int fonksiyonda sessizce `null`; `call("ad")` derleme zamanında denetleniyor

- **`call("f", 7)` / `call(f, 7)` tümü-int `func f(int x): int` için
  `null` döndürüyordu** (Tuzaklar 7g). Böyle bir fonksiyon yerel (i64)
  ABI'li: kutulu `t_f` yoktu, `call()` çıplak `f` sembolüne düşüp onu
  `void(VMValue*, VMValue*)` diye çağırıyordu — sonuç yuvası hiç yazılmıyor,
  tanı yok, çıkış 0. Derleyici artık böyle her fonksiyona kutulu bir
  sarmalayıcı (`tb_<ad>`, iç bağlantılı, gövde satır içine alınmaz) üretip
  `call()` önbelleğine kaydediyor; `call()` ve `aot_func_lookup` ad
  aramasında önce önbelleğe baktığı için çıplak ada hiç inmiyor. Doğrudan
  çağrı (`f(7)`) sarmalayıcıyı görmez, yerel yol aynı. `aot_func_lookup`
  tümü-int fonksiyon için artık `nullptr` değil sarmalayıcıyı döndürüyor
  (motor kancası `func k(int x): int` biçiminde de çözülür).
- **`call("yokboyle")` artık derleme zamanında yakalanıyor**: dizgi sabiti
  bir kullanıcı fonksiyonu adı değilse `[typecheck]` tanısı (`tulpar
  typecheck` / `--strict` hata), fazla argüman doğrudan çağrıdaki kuralla
  aynı. Eskiden `typecheck` "ok" diyor, program ancak çalışırken "Fonksiyon
  bulunamadı 't_yokboyle'" ile düşüyordu. Kodgen hatası DEĞİL, uyarı:
  `TULPAR_AOT_LINK_FLAGS` ile bağlanan dış `t_<ad>` sembolü (gömen /
  `tests/fonksiyon_arama.sh` sondası) meşru bir `call()` hedefi.
- Nöbetçi: `tests/call_nargs.test.tpr` (+1 test, 7 iddia; eski derleyiciyle
  kırmızı), `tests/typeinfer/{fail/20,pass/15}`, `tests/fonksiyon_arama.sh`
  (+1 denetim; tümü-int araması artık sarmalayıcıyı döndürmeli ve
  `yerel(7.0) == 21` olmalı).
- Performans: sarmalayıcı yalnız `call()` yolunda; `intloop` 135,0 →
  134,9 ms, `fib`/`tak`/`ackermann` değişmedi (7 koşum medyanı, 2026-09-27
  Ryzen 7 9800X3D); diğer 10 kıyasın IR'ı birebir aynı.

### Eklendi / Düzeltildi — struct dizisinde `pop`, yeni `remove_at`; struct dönüşünde çöp

- **`pop(d)` struct dizisinde SESSİZCE hiçbir şey yapmıyordu.** Genel
  `aot_array_pop` yalnız `OBJ_ARRAY`'e bakıyor, `OBJ_STRUCT_ARRAY`'i görmeden
  `0` döndürüyordu — uzunluk değişmiyor, tanı yok (ölçüldü 2026-09-27,
  `D[] ds` 3 push + `pop(ds)` → `len` 3). Artık elemanı döndürüyor:
  `Dusman e = pop(d)` kutulamadan doğrudan kopyalar (ayırma yok), `pop(d);`
  deyimi yalnız çıkarır, genel bağlam (`var`, `print`) `d[i]`nin tipsiz
  okumasıyla aynı biçimde kutular. Boş diziden `pop` çalışma zamanı hatası
  (`try/catch` yakalar); farklı struct'a bağlamak (`W w = pop(ds)`) derleme
  hatası — kutulu geri açma alan adına göre sessizce sıfır doldururdu.
- **Yeni yerleşik `remove_at(dizi, i)`**: i. elemanı çıkarır ve döndürür,
  arkadakiler sola kayar (sıra korunur). Hem struct dizisinde (tipli yol,
  ayırmasız) hem düz dizide (kutusuz 32/64 bit depolama yerinde kaydırılır,
  dizi kutuluya çevrilmez). Negatif / sınır dışı indeks hata — `-1` sessizce
  "son" olmaz.
- **`func f(): D { return d[i]; }` çağırana çöp okutuyordu.** Struct
  döndüren fonksiyonun `return`'ü yalnız yerel / literal / struct döndüren
  çağrıyı tanıyordu; geri kalan her şey (struct dizisi elemanı, kutulu dizi
  elemanı, `var`) 16 baytlık VMValue olarak struct sonuç yuvasına yazılıyordu:
  alan `id` yerine etiket `4`, `x` yerine işaretçinin bitleri (ölçüldü, rc=0);
  tek alanlı struct'ta yuva taşıyordu. Artık eleman işaretçisinden kopya ya da
  alan adına göre geri açma; değersiz `return;` sıfır struct.
- Nöbetçi: `tests/struct_dizisi.test.tpr` (+4 test; eskisiyle `remove_at`
  derlenmiyor, `pop` testi kırmızı), `tests/struct_dizisi_hatalari.sh` (6/6).
- Kapsam dışı: dilim (`d[a:b]`) — dilde hiçbir dizi için dilim sözdizimi yok;
  yalnız struct dizisine eklemek dili kendiyle çelişik yapardı. Ayrı karar.
### Düzeltildi — Windows: catch içinden yeniden fırlatılan throw `call()` sınırında süreci çökertiyordu

- Üretilen kod try'da `_setjmpex(buf, <çerçeve>)` çağırıyordu. NULL olmayan
  çerçeve Windows'ta longjmp'i SEH geri sarmasına çeviriyor. Bir catch
  bloğundan atılan throw bir `call()` çerçevesini geçince bu geri sarma
  süreci çökertiyordu (`errors.test.tpr` "re-throw wraps message": özete
  varmadan exit 1). Paket bu yüzden Windows CI'da atlanıyordu.
- Çerçeve artık NULL: CRT düz yazmaç geri yüklemesi yapıyor, POSIX longjmp
  ile aynı anlambilim. Atlama listesi boş; `errors.test.tpr` Windows CI'da
  3/3 (önce yalnız atlamayı kaldıran commit'le aynı yerde düştüğü ölçüldü).


### Değişti — natif Windows geri geldi (CI + testler + GUI kurulumcu)

- 3.13.0'da bırakılan natif Windows 2026-09-21/22'de geri geldi: CI'da
  `build-windows` işi MSYS2 MINGW64 ile derliyor (#340), örnekleri ve
  `build.sh suites`i koşuyor ve Inno Setup kurulumcusunu yeniden üretiyor
  (#341); kurulumcunun dosya sürümü yapıdan türetiliyor (#342). İlk içeren
  etiketler: `v3.14.0` (#340, #341), `v3.15.1` (#342). `build-windows` dal
  korumasında zorunlu check. `build.bat`/`build.ps1` geri gelmedi; Windows'ta
  derleme MSYS2 kabuğunda `build.sh` ile. Bu girdi o PR'larda yazılmamıştı
  (K362).

### Belgeler — bayat iddialar, 2. parti (K362, K368, K379)

- STATUS/TODO/DOGRULAMA/FINDINGS/HANDOFF: Windows "desteklenmiyor, zorunlu
  check elle kaldırılmalı" (tehlikeli) tavsiyesi kaldırıldı; silinmiş sahne
  paketleri ve denklik kapısı, `examples/en`'in 30/30 atlandığı, `input`
  arity düzeltmesi, strict flip sonrası sıfıra bölme / sınır dışı, float'ın
  64-bit olduğu, çıkış kodunun 1'e düzlendiği (#401 düzeltiyor), Vercel'deki canlı site, son
  etiket, macOS CI'ın suites koşması, korpus sayıları, F5 formülü — hepsi
  2026-09-28'de sonda / grep / `git tag` ile yeniden doğrulanarak.
- README: "statically-typed" daraltıldı (tipli kod derlemede denetlenir,
  tipsiz parametre ve `json` çalışma zamanında dinamik); `fib` oranı sabit
  değil, n ile büyüyen eğri; kayan nokta artık ölçülü (`mandelbrot` ≈1,00×
  C, `nbody` 11,6×, `matmul` 26,6×); HTTP tablosu 2026-05 tarihli diye
  işaretlendi, 2026-09-28 yeniden ölçümü yanına yazıldı.
- `benchmarks/RESULTS.md` otomatik bloğu boşaltıldı (fair/RESULTS.md'ye
  yönlendiriyor), `benchmarks/CI.md` bayat akış diye işaretlendi,
  `Performance.md`'de "Henüz yapılmadı" diyen iki bölüm yapılan bölümlere
  bağlandı.

### Belgeler — struct yerleşimi 8 bayt değil; S11'in dayanağı yeniden ölçüldü

- "Kutusuz struct alanı / struct dizisi elemanı 8 baytlık yuva" diyen
  belgeler (AOT Backend, STATUS P0.3 kaydı, plans/08 P1.1) #414 (`f32`/`i32`
  alan 4 bayt) ve #418 (`@repr(C)` bool 1 bayt) sonrası bayattı; notlandı.
  Memory Model'de `ObjArray` 56 → 64 bayt (`sizeof` ile ölçüldü) ve `idata`
  8 bayt/eleman değil, i32 başlayıp genişliyor.
- FINDINGS S11: K201 (#405) izole oku-yaz şeklini 2,84× → 0,85× C'ye indirdi
  (`benchmarks/fair/shapes.py`, 2026-09-29), ama int `matmul` yeniden
  ölçüldü ve hâlâ **6,14×** (C 68,5 / Tulpar 420,4 ms, N=640, çıktı aynı).
  Karar ("matmul kapısı geçilemez") duruyor; "kök eleman yazma yolu"
  açıklaması yanlıştı — açık iç içe döngüde hesaplı indeks.

### Belgeler — AGENTS.md artık CLAUDE.md'ye yönlendiren kısa bir sayfa

- AGENTS.md, CLAUDE.md'nin elle tutulan ve ondan ayrışmış eski bir kopyasıydı
  (başlığı bile "# CLAUDE.md"). Windows desteklenmiyor / Windows CI yok, smoke
  harness'leri elle koşulur, VM geri düşüşü + `--vm` + `--repl`, registry
  bağımlılıkları TODO, `obj.method()` yok diyordu — beşi de yanlış. Düzeltip
  ikinci kopyayı yaşatmak aynı ayrışmayı yeniden üretirdi; tek kaynak
  CLAUDE.md.

### Eklendi — `tulpar analyze`: ayırma raporu + hızlı yol ipuçları (K157)

- `tulpar analyze <dosya.tpr>` derlemeden, linklemeden iki rapor veriyor:
  - **ayırma**: dosyanın her üst düzey fonksiyonu için `@no_alloc` kuralıyla
    (K041'in geçişli, beyaz listeli denetimi) "ayırmasız" ya da "AYIRIYOR —
    neden (satır)". Geçişli nedenler çağrılanı adıyla söylüyor. Eskiden bu
    soruyu sormanın tek yolu fonksiyona tek tek `@no_alloc` koyup derlemekti.
  - **hızlı yol**: `TULPAR_PERF_HINTS` ipuçları (K167) raporun içinde; kanıtlı
    dizi erişimi kurulamayan döngü, neden ve çözüm.
- Kural kopyası yok: rapor typeinfer'ın denetimini ve backend'in ipucu kodunu
  çağırıyor. Çıkış: 0 temiz, 1 tip sorunu (`@no_alloc` ihlali dahil), 2
  kullanım/ayrıştırma hatası.
- Kapsam: "ayırmasız" kurala göre kanıtlı, "AYIRIYOR" temkinli olabilir
  (tanınmayan yerleşik ayırabilir sayılır); çalışma zamanında ölçülmedi.
  Bilinen yanlış pozitif kuralın kendisinden: metot çağrısı `p.f()`
  "beyaz listede olmayan yerleşik" sayılıyor (K003 + K041; ölçüldü: temiz
  `P.toplam`ı çağıran fonksiyon AYIRIYOR). Kural düzelince rapor da düzelir.
- `tests/analyze_smoke.sh` (`build.sh suites`, üç CI işi): rapordaki her
  fonksiyona `@no_alloc` konup `tulpar typecheck` koşuluyor — "ayırmasız"
  dediklerinde temiz, "AYIRIYOR" dediklerinde reddediyor. Ayrıca geçişli
  neden, hızlı yol ipucu ve `len(a)` ile ipucunun kaybolması (kontrol), çıkış
  kodları. Pozitif kontrol: rapor her şeye "ayırmasız" dedirtilince kapı
  kırmızı (3 fonksiyon typecheck'ten reddedildi).

### Düzeltildi — `cmake --build` gömülü stdlib değişikliğini görmüyordu

- `lib/*.tpr` yapılandırma anında gömülüyordu ve derleme sistemi bu
  dosyaları izlemiyordu: `cmake --build` "başarılı" bitiyor, ikili ESKİ
  stdlib'i taşıyordu (ölçüldü 2026-09-27: `lib/test.tpr`'ye eklenen işaret
  ne `src/embedded_libs.h`'de ne ikilide). Her gömülü dosya artık
  `CMAKE_CONFIGURE_DEPENDS`'te; `--build` cmake'i kendiliğinden yeniden
  koşturup üç TU'yu yeniden derliyor.
- Kapı `tests/gomulu_stdlib_tazelik.py`, `build.sh suites`'in ilk adımı:
  derleme sistemi (Makefile/Ninja) her gömülü dosyayı bağımlılık olarak
  listeliyor mu + `./tulpar` her lib dosyasını aynen taşıyor mu. Pozitif
  kontrol her koşumda (işaretli içerik bulunmamalı); elle: satır sökülünce
  mekanizma ayağı, lib dosyası değişip ikili yenilenmeyince etki ayağı
  kırmızı.
### Düzeltildi — örnek smoke'larında port çakışması: probe atılmadan PASS, Windows'ta rastgele FAIL

- `build.sh test` örnekleri `xargs -P` ile paralel koşuyor, ama `api_wings` ile
  `api_wings_crud` ikisi de 3000'i, `11_router_app` / `api_router_crud` /
  `09_socket_server` / `14_api_server` 8080'i dinliyordu. Linux'ta bind'i düşen
  sunucu "Port kullanımda" deyip exit 0 ile çıkıyor ve "2 sn içinde temiz çıktı →
  PASS" dalı onu probe hiç atılmadan geçiriyordu (ölçüldü: 3001'i başka süreç
  tutarken `api_wings_crud` → `PASS (compile-only +smoke)`). Windows'ta
  SO_REUSEADDR aynı portu iki sürece birden verdiği için probe ölen sürece düşüp
  `probe_failed_no_response` veriyordu (#358'in Windows işi iki kez).
- Portlar ayrıldı: `api_wings_crud` 3001, `11_router_app` 8081, `api_router_crud`
  8082. İki kilit: `smoke_probe_for` tablosunda aynı port koşum başlamadan HATA;
  probe'u olan örnek probe'dan önce çıkarsa (exit 0 olsa da) `FAIL (smoke
  server_exited_before_probe)`. Pozitif kontroller: port dolu iken FAIL, tabloya
  tekrar eklenince HATA; tam koşumda `api_router_crud` 8080 çakışmasını ikinci
  kilit yakaladı.
- `demo_users_api.tpr` başlığı `8080` diyordu; `serve()` varsayılanı 8484.

### Düzeltildi — DAP: yüklü makinede breakpoint "gdb timeout" ile doğrulanmıyordu

- `launch` gdb'yi başlatıp HEMEN cevap veriyordu; ilk `-break-insert` gdb'nin
  bütün soğuk açılışını (sembol okuma dahil) 2 saniyelik tavanın içinde
  karşılamak zorundaydı. Yüklü CI koşucusunda tavan doldu:
  `setBreakpoints` → `verified:false, "gdb timeout"` (build-linux,
  2026-09-28) — gdb breakpoint'i yine de kuruyordu. `launch` artık gdb'nin
  hazır olduğunu (belirteçli `-list-features` gidiş-dönüşü, en çok 60 sn)
  bekleyip öyle cevap veriyor; breakpoint tavanı 10 sn.
- Yeniden üretildi: açılmadan önce 3 sn uyuyan bir `gdb` sarmalayıcısıyla
  `tests/dap_audit.py`'nin her senaryosu düşüyordu; düzeltmeyle hepsi
  geçiyor.

### Düzeltildi — `tulpar debug` hiç `stopped`/`terminated` olayı göndermiyordu

- gdb `*stopped,reason="breakpoint-hit"` ve `exited-normally` kayıtlarını
  gönderiyordu, ama DAP okuyucusu kaydı `'*'` önekiyle iletiyor ve
  `"stopped"` karşılaştırması hiç tutmuyordu (depo geçmişinin başından
  beri). VS Code'da breakpoint'te duraklama görünmüyor, oturum program
  bitince kapanmıyor, logpoint'ler sessiz bir duraklamaya dönüşüyordu.
  Önek artık atılıyor; program bitişi `stopped(exit)` yerine DAP'in
  beklediği `exited(exitCode)` + `terminated`.
- gdb PATH'te yoksa `launch` artık platforma özgü kurulum ipucuyla düşüyor
  (Windows: `pacman -S mingw-w64-x86_64-gdb`); eskiden POSIX'te "ok" dönüp
  ilk breakpoint'te zaman aşımıyla ölüyordu.
- Kapı `tests/dap_audit.py` (`build.sh suites`, penceresiz): breakpoint +
  stackTrace + yerel değerler (a=2 b=3 c=5), koşullu breakpoint (koşulsuz
  beş durma pozitif kontrolü), logpoint (5 çıktı, 0 durma), exited+terminated,
  gdb'siz ipucu. Eski ikiliyle üç senaryo da kırmızı. Linux CI'a gdb
  kuruldu; orada atlama yasak (`TULPAR_DAP_ZORUNLU=1`).

### Düzeltildi — Windows'ta dolu porta ikinci sunucu bind edebiliyordu

- `socket_server` her platformda SO_REUSEADDR kuruyordu. Windows'ta bu,
  portu DİNLEYEN bir soket varken de bind'e izin veriyor (POSIX'te yalnız
  TIME_WAIT'ten yeniden başlamayı açar). Wings'in "açık port doluysa söyle"
  ve "8484 doluysa bir sonrakine geç" davranışları Windows'ta hiç
  çalışmıyordu. Ölçüldü (Windows CI): ikinci dinleyici `fd 268` aldı.
  Windows'ta artık seçenek kurulmuyor (varsayılan ikinci dinleyiciyi
  reddediyor). SO_EXCLUSIVEADDRUSE, TIME_WAIT'ten yeniden bind'i
  engelleyebildiği için seçilmedi.
- `tests/port_mesgul.test.tpr`: ikinci dinleyici reddedilir; TIME_WAIT
  varken aynı port yeniden bind edilir. Pozitif kontroller: düzeltmesiz
  Windows'ta birincisi, SO_REUSEADDR'sız Linux'ta ikincisi düşüyor.

### Düzeltildi — dinamik çağrı 8 argümanda sessizce kırpıyordu; tavan tek yerde, 32

- `call(ad, a1, …, a10)` 10 parametreli fonksiyonu çağırınca 9. ve 10.
  işaretçi çöpten okunuyordu (envanter sondası: boş satır + `0`, çıkış 0;
  bu turun ilk ölçümünde SIGSEGV). `call(ad, x)` 3 parametreli fonksiyona
  tek işaretçi veriyordu — o da SIGSEGV. Kapanış 8'de, `async` 16'da ayrı
  tavan tutuyordu; 17 parametreli async fonksiyon stderr'e not basıp `0`
  veriyordu, süreç 0 ile çıkıyordu.
- Üç yol artık tek switch'ten geçiyor (`src/vm/boxed_call.hpp`,
  `TULPAR_CALL_MAX_ARGS` = 32). Eksik argüman `null` (VOID), fazlası düşer
  (eski sözleşme); 32'nin üstü **fırlatır** (`try/catch` yakalar, yakalanmazsa
  çıkış 1). Async'te hata çağrı yerinde, coroutine kurulmadan.
- Gömen için `aot_func_lookup`'ın çağrı eşi:
  `extern "C" VMValue aot_func_invoke(void *fn, int arity, VMValue *args, int argc)`
  — motor kendi 8'de kesen switch'ini taşımak zorunda kalmasın.
- Performans (Ryzen 7 9800X3D, Linux 7.2.8, GCC 15, 2026-09-27; 20M çağrı,
  iki ikili turla eşlenmiş 9 tur, medyan ns/çağrı, önce → sonra):
  `call(ad)` 3.69 → 3.52, `call(ad, x)` 8.44 → **5.37**, `call(ad, a, b, c)`
  6.71 → 5.36, 8 argüman 8.05 → 6.18, 3 parametreli kapanış 4.79 → 2.49.
  `call(ad, x)`'in yavaşlığı bir store-forwarding kaçağıydı (değerle alınan
  argüman iki 8 baytlık yazma + bir 16 baytlık `movdqa` okumayla
  kopyalanıyordu); yeterince argüman verilen çağrıda artık kopya da yok.
- Testler: `tests/call_nargs.test.tpr` +8 (10/32/33 argüman, eksik argüman,
  kapanış), `tests/async.test.tpr` +3 (16/20/33 parametre),
  `tests/fonksiyon_arama.sh` +3 (`aot_func_invoke` 10 argümanla). Pozitif
  kontrol: eski runtime'la `call_nargs` 7. testte çöküyor, `async` 2 FAIL.

### Düzeltildi — DAP: veri breakpoint'i `reason` yanlış, komut breakpoint'ine adres yoktu

- Veri breakpoint'i (`setDataBreakpoints`) duruyordu ama `stopped.reason`
  ham gdb dizgisi `watchpoint-trigger` gidiyordu; DAP değeri
  `"data breakpoint"`. Eşlendi (okuma / okuma-yazma tetikleri dahil).
- Komut breakpoint'i (`setInstructionBreakpoints`) bildiriliyordu ama
  istemcinin eline hiçbir adres geçmiyordu: stackTrace çerçevelerinde
  `instructionPointerReference` yoktu, ayrıştırma isteği de yok. Çerçevenin
  program sayacı artık bu alanda.
- `tests/dap_audit.py`'ye iki senaryo (K151): global `t`'ye yazma izleyicisi
  tam dört durma, `t` = 10, 30, 60, 100 (i=0 turu değeri değiştirmediği için
  durmamalı); komut breakpoint'i ilk durmanın adresiyle kalan dört çağrıda,
  `i` = 1..4. Pozitif kontrol: eski bağdaştırıcıyla ikisi de DÜŞÜYOR
  (`reason {'watchpoint-trigger'}`, `ip=None`).

### Eklendi — `aot_func_lookup`: fonksiyonu adıyla, çağırmadan ve ayırmadan çöz

- Gömen (embedder) için C yüzü:
  `extern "C" void *aot_func_lookup(const char *name, int *arity)`. Dönen
  işaretçi `t_<ad>` kutulu giriş noktası; `*arity` kayıtlı kullanıcı
  parametre sayısı. Sıra `call()` ile aynı: önce çağrı önbelleği (kayıtlı
  arite), sonra `dlsym("t_<ad>")` (arite `-1`); bilinmeyen ad `nullptr`.
  Çıplak ada düşülmez: tümü-int `func f(int x): int` yerel ABI'li ve çıplak
  `f` sembolünü dışa açıyor — `call()`'ın ikinci `dlsym`'i onu bulup kutulu
  imzayla çağırırdı.
- Neden: tulpar-engine her betik kancasını `call()` yoluyla çağırıyordu;
  o yol her çağrıda adı yeni bir ObjString'e kopyalıyor ve dizgi hiç
  sıfırlanmayan AOT arenasında kalıyor. Ölçüldü (2026-09-25, RTX 5080 +
  Ryzen 7 9800X3D masaüstü, motorda 200 boş kanca, 2000 pencersiz kare):
  kare başına +14.4 KB kalıcı büyüme (çağrı başına 72 bayt), kanca başına
  ~56–66 ns. Motor kancayı artık yüklemede bir kez çözüyor: ~5.2–5.8 ns, kancaya
  düşen büyüme 0.
- `tests/fonksiyon_arama.sh` (`build.sh suites`): 13 denetim, üretilen
  ikilinin içinden; ayırma ölçüsü glibc `mallinfo2` (aynı sayaç eski yolun
  büyümesini görmek zorunda — ölçeğin pozitif kontrolü) ve bozulmuş bir
  sonda koşumu kırmızı dönmek zorunda (kapının pozitif kontrolü).

### Düzeltildi — `tulpar dosya.tpr` programın çıkış kodunu 1'e düzlüyordu

- Doğrudan çalıştırmada sürücü sıfır olmayan her kodu 1 ile döndürüyordu:
  `exit(3)` → 1 (ölçüldü 2026-09-28). Bir betik `exit(2)` ile yakalanmamış
  istisnayı ayırt edemiyordu. Kod artık aynen geçiyor. Sinyalle ölüm kabuk
  kuralıyla 128 + sinyal (SIGSEGV → 139). Ctrl+C (SIGINT) eskisi gibi 0.
  `tulpar build` ile üretilen ikili zaten kendi kodunu veriyordu.
- `tests/aot_smoke.sh`: `exit(3)` → 3, yakalanmamış istisna → 1, başarı → 0
  (üç platformda koşuyor).

### Düzeltildi — `mod()` sıfır bölende `%`'den ayrışıyordu; `mod(INT64_MIN, -1)` SIGFPE

- `tests/modulo.test.tpr` "`%` ile `mod()` AYNI şeyi yapıyor" diyordu; kenar
  durumlarda yapmıyordu (ölçüldü 2026-09-27): `7 % 0` fırlatıyor, `mod(7, 0)`
  sessizce `0` dönüyordu (çıkış 0); `mod(INT64_MIN, -1)` SIGFPE ile tanısız
  ölüyordu (çıkış 136), `%` aynı durumda taşma hatası fırlatıyor; ondalıkta
  `x % 0.0` NaN, `mod(x, 0.0)` 0.0. Artık üç kolda da aynı; sayı olmayan
  argüman (eskiden çöp okuma) fırlatır. LSP imzası (`mod(a: int, b: int):
  int`) gerçeğe uyduruldu: `int|float`.
- STATUS'taki 07-21 kenar taraması strict sözleşmeye göre yeniden ölçüldü
  (sıfıra bölme ve sınır dışı erişim artık fırlatıyor; kayıt bayattı).

### Eklendi — `tulpar build --sanitize=address`

- `TULPAR_AOT_LINK_FLAGS=-fsanitize=address` yalnız ASan runtime'ını
  bağlıyordu; üretilen IR enstrümante edilmediği için Tulpar kodunun kendi
  bellek erişimleri denetlenmiyordu (Tuzaklar 6o). Yeni bayrak (`--asan`
  kısaltması) optimizasyondan sonra her fonksiyona `sanitize_address`
  ekleyip LLVM `asan` geçişini koşturuyor, `-fsanitize=address` ile
  linkliyor. Sızıntı denetimi varsayılan kapalı (`__asan_default_options` =
  `detect_leaks=0`; arena + ölümsüz kalıcılar LSan'a sızıntı görünüyor ve
  boş program bile çıkış 1 veriyordu), `ASAN_OPTIONS` ezer. Yalnız yerel
  hedef ve yalnız `build`; UBSan/TSan kaynak düzeyinde ön uç işi olduğu
  için yok (`--sanitize=thread` rc 2).
- Önbellek kipi ayırıyor: ASan'lı ikiliden sonra düz derleme (ve tersi)
  isabet etmiyor.
- `tests/sanitize_smoke.sh` (`build.sh suites`, Linux/macOS): IR'da
  enstrümantasyon var / düzde yok, ikili doğru çıktı + çıkış 0, ASan
  runtime'ı yüklü (`ASAN_OPTIONS=help=1`), önbellek (aynı kipte isabet —
  pozitif kontrol), hata yolları.

### Düzeltildi — kare içinde global'e konan kapanış geri sarmadan sonra yakaladığını kaybediyordu

- `aot_persist` kapanışı (`OBJ_CLOSURE`) olduğu gibi döndürüyordu: başlık
  kalıcı, ama yakalanan değişkenlerin ortamı (`env` dizisi) checkpoint
  içinde kurulduysa bölgedeydi ve `arena_drop` onu serbest bırakıyordu.
  Ölçüldü (2026-09-27): kare içinde `kanca = () => etiket` → geri sarma +
  çöp → `kanca()` "Dizi indeksi sınır dışında" fırlatıyordu; kalıcı diziye
  `push` edilen kapanış `"0#0"`, iç içe lambda `"nullptr/<object>"`
  veriyordu. Motorun oyun kodu kancayı tam böyle (kare içinde, global'e)
  kuruyor.
- Ortam **kopyalanmıyor, yerinde kalıcılaştırılıyor**: bölge kümesinden
  çıkıyor (geri sarma onu atlıyor), geçici yuva değerleri kalıcılaşıyor, üst
  ortam zinciri yürünüyor. Aynı çerçevenin kapanışları ortamı paylaşmaya
  devam ediyor; kendini yakalayan kapanışın döngüsü ziyaret kümesi olmadan
  kırılıyor. Kalıcı kaba yazma bariyeri kapanışı ortamına göre geçici sayıyor.
- Performans: kap denetimi (her push/set'in sıcak yolu) değişmedi. İlk
  denemede kapanış kolu onun içindeydi ve GCC satır içi açmayı bıraktı —
  geçici diziye push 5.2 → 7.5 ns; değer denetimi ayrı fonksiyona alındı.
  Ölçü (Ryzen 7 9800X3D, 2026-09-27, turla eşlenmiş 11 tur, medyan): kare
  (checkpoint + 32 push + json + 2 global yazma + geri sarma) 178.6 → 178.4
  ns, push 5.58 → 5.57 ns.
- `tests/arena_kalicilik.test.tpr` +6 HATA (global'e atama, paylaşım, döngü,
  iç içe lambda, kalıcı diziye push, kalıcılaştıktan sonra yakalanan
  değişkene yazma); eski runtime'la altısı da kırmızı.

### Düzeltildi — Wings DI skaler bağımlılıkta 500; ORM `first(m)` sessizce `{}`

- **Wings `depends`/`dep`:** dizgi/int/bool döndüren bir bağımlılık (ör. ham
  token) `_dres["_status"]` okumasında fırlatıyor, her istek 500 dönüyordu
  (ölçüldü 2026-09-27). Artık yalnız sözlük yanıt kısa devre yapabiliyor,
  skaler değer `dep("ad")` ile okunuyor. DI'ın CI'da davranış testi yoktu
  (`examples/wings_di_test.tpr` yalnız derleniyor): `tests/wings_dx.test.tpr`
  +2, istek gerçek dağıtıcıdan (`_wings_dispatch_cached`) geçiyor — 401 kısa
  devre ve sözlük + dizgi + int enjeksiyonu.
- **ORM `first(m)`:** koşul her zaman SQL'e gömülüyordu; koşulsuz çağrı
  "`... WHERE  LIMIT 1`" kuruyor, SQL hatası yutuluyor ve satırlar varken
  bile **sessizce `{}`** dönüyordu. Artık tablonun ilk satırı (boş koşul da
  aynı). `tests/orm.test.tpr` +2 denetim.
- Pozitif kontrol: eski gömülü kitaplıkla iki yeni test de kırmızı.

### Düzeltildi — checkpoint içinde global'e yazılan değer geri sarmadan sonra ölüyordu

Kare başına `arena_save()` / `arena_drop()` (motorun oyun döngüsü, `lib/tame.tpr`
`run()`) içinde global'e yazılan değerin **kalıcılaştırılması** gerekiyor; yalnız
düz atama (`g = v`) bunu yapıyordu. Aynı global'e yazan diğer yollar
bariyeri hiç görmüyordu ve geri sarmadan sonra global serbest belleğe
bakıyordu (Tuzaklar 7f):

- `g += "COP"` (global'e bileşik atama): `"COPCOPCOP"` yerine `"0"` / çöp;
  ikinci karede çökme. `g = g + "COP"` doğruydu.
- `aot_persist` tipli struct dizisini (`P[]`) **kopyalamıyordu**, oysa dizi
  geri sarılan bölgede kuruluyor: kare içinde `push(kalici, yerel_dizi)` ya
  da tipli global'e `g = []` → use-after-free ("indeksleme hedefi bir struct
  dizisi degil", ASan: `heap-use-after-free`, serbest bırakan
  `aot_arena_rewind_to`). `persist(p_dizisi)` de kopya değil aynı tutamacı
  dönüyordu; `thread_create` argümanı olarak da artık derin kopyalanıyor
  (sözleşme "kopyayla girer").
- `D[] g` global'ine düz atama hiç bariyer görmüyordu (`is_global_var` onu
  yerel sayıyordu); checkpoint içindeki üst düzey bildirim
  (`str g = "a" + b;`) de öyle.

Artık bir global'e yazan her codegen yolu tek yardımcıdan
(`emit_global_store_barrier`) geçiyor. Ek olarak:

- Kalıcı bir dizgiyi global'e atamak (`durum = "menu"`) **artık kopyalamıyor**
  (dizgi değişmez, fark gözlemlenemez): atama başına 80 B sızıntı → 0.
- Kare içinde kurulan yerel struct dizisinin eleman deposu geri sarmada
  serbest bırakılıyor: kare başına 144 B sızıntı → 0.
- Değişmeyen/kalan: hesaplanan bir değeri global'e her kare yeniden atamak
  hâlâ atama başına bir kalıcı kopya sızdırıyor (kısa dizgi 80 B, küçük json
  384 B, yeniden kurulan 2 elemanlı struct dizisi 240 B) — eski değer,
  takma adları izlenmediği için güvenle serbest bırakılamıyor (Tuzaklar 7f).

Paket: `tests/arena_kalicilik.test.tpr` (yaz → geri sar → **çöple doldur** →
oku; düzeltmeden önceki derleyiciyle 11 "HATA" testinin 11'i kırmızı).

### Düzeltildi — `read_file` /proc ve borularda boş dönüyordu; ikili (NUL) yol artık kilitli

- `read_file` boyutu `fseek(SEEK_END)/ftell` ile alıp o kadar okuyordu:
  `/proc` ve `/sys` dosyaları boyutu 0 bildiriyor, yani
  `read_file("/proc/self/status")` **boş** dönüyordu (ölçüldü 2026-09-27;
  tulpar-engine RSS ölçüsünü bu yüzden dışarıdan yapıyordu). Borularda
  `ftell` -1; kısa okumada da uzunluk boyuttan alınıyor, tamponun ilklenmemiş
  kuyruğu dizgiye giriyordu. Artık EOF'a kadar okunuyor (boyut yalnız ilk
  tamponun ipucu; düzenli dosyada yine tek `fread`). Dizin ve okuma hatası
  `null` (açılamamakla aynı sözleşme).
- İkili güvenlik (NUL içeren blob, ör. `.sahneb`) fiilen çalışıyordu ama
  hiçbir test kilitlemiyordu. `tests/file_io.test.tpr` +2: NUL'lu 8 baytlık
  blob gidiş-dönüşü (pozitif kontrol: `write_file` `strlen`'e çevrilince
  `expected 8 got 1`) ve `/proc/self/status` (eski runtime'la `uzunluk 0`;
  Linux dışında görünür biçimde atlanır). LSP açıklamaları "ikili güvenli"
  diyor.

### Eklendi — async hata izi: yakalanmayan hatada await zinciri, yutulan hatada uyarı

- Async görevde doğan yakalanmayan hata artık nereden geldiğini söylüyor:
  ```
  Uncaught Exception: dosya bulunamadi: seviye3
    async iz (await zinciri, en distaki once):
      at oyun_baslat  (await ile iletti)
         seviye_yukle  (await ile iletti)
         veri_oku  <- hata burada firlatildi
  ```
  Eskiden yalnız ilk satır basılıyordu.
- Hiç await edilmeyen görevin hatası SESSİZCE yutuluyordu (çıkış 0). Artık
  program sonunda stderr uyarısı: `Uyari: hic await edilmeyen async gorevin
  hatasi yutuldu — unutulan: ...`. Çıkış kodu değişmedi; iptal edilen görevler
  uyarı vermez.
- Maliyet yalnız red yolunda: spawn+await 118,9 → 119,6 ns (gürültü içi).
- Kapı `tests/async_iz.sh` (`build.sh suites`), 5 denetim; pozitif kontrol:
  kanca ve program sonu raporu sökülünce 2 denetim kırmızı.
- K156'nın DAP kısmı (coroutine'leri hata ayıklayıcıda ayrı thread olarak
  göstermek) açık.

### Değişti — async artık Android'de ve web'de var; masaüstünde 3 kat hızlı

- `runtime/tulpar_async.cpp` x86_64 ve AArch64'te (Linux, macOS, Android)
  `ucontext` yerine el yazımı bir bağlam geçişi kullanıyor: yalnız callee-saved
  yazmaçlar + yığın işaretçisi (tulpar-engine'in `fiber_switch_*.S` kalıbı).
  Windows fiber'da, diğer mimariler `ucontext`'te kalıyor.
- **Android'de async artık var:** bionic `makecontext`/`swapcontext`'i
  kaldırmıştı; `tulpar_async.cpp` Android arşivine giriyor, async'i abort eden
  `android/android_stubs.cpp` kaldırıldı. Doğrulanan: iki ABI'de async
  programın `.so` linki (`-Wl,--no-undefined`) temiz, arşivde AArch64 geçişi
  beklenen kod; cihazda koşum henüz ölçülmedi.
- **Web'de async artık var:** wasm'da `emscripten_fiber_*` (her coroutine'e
  C yığını + ASYNCIFY tamponu); ASYNCIFY web linkinde zaten açıktı (raylib).
  `tulpar_async.cpp` web arşivine giriyor, `wasm/web_stubs.cpp` kaldırıldı.
  Doğrulanan: `--target=web` ile derlenen async program (zincir, `gather`,
  `cancel`, `with_timeout`, 20 eşzamanlı coroutine'de 500+ derinlik
  özyineleme) node'da doğru çıktı. Bilinen sınır (önceden de vardı):
  `try/catch` kullanan program web'de linklenmiyor (`setjmp` tanımsız).
- **Async kullanmayan ikili büyümedi:** `main()`'in koşulsuz çağırdığı
  `aot_event_loop_run` artık `runtime_bindings.cpp`'de ve zamanlayıcı ilk
  kullanımda kendini kaydediyor; yani `tulpar_async.o` yalnız async kullanan
  programa giriyor. Olmasaydı web oyunu `arcade_zipla` .wasm +38 KB, .js
  +15,6 KB büyüyordu; bu hâliyle +88 B / +101 B.
- **Hız:** glibc `swapcontext` her geçişte sinyal maskesi için sistem çağrısı
  yapıyordu. Ölçü (Ryzen 7 9800X3D, Linux 7.2.8, 2026-09-28, turla eşlenmiş
  11 tur, medyan): spawn+await 356 → **118 ns**, 4'lü `gather` 4578 →
  **1230 ns**.
- ASan: el yazımı geçiş ASan'a `__sanitizer_start/finish_switch_fiber` ile
  bildiriliyor; `tests/async.test.tpr` ASan altında 21/21 temiz.

### Eklendi — async zaman aşımı ve iptal: `with_timeout(p, ms)`, `cancel(p)`

- `await with_timeout(getir(), 500)`: `p` süresinde yerine gelmezse
  `"zaman asimi / timeout"` ile reddedilir (`try/catch` yakalar) ve `p`'nin işi
  **iptal edilir** — zaman aşımına uğrayan iş arkada koşmaya devam etmez.
  Zamanında biten işte zamanlayıcı kaldırılıyor; `with_timeout(x, 60000)`
  programı 60 sn bekletmez.
- `cancel(p) -> bool`: kooperatif ve tek atış. Görev bir sonraki `await`'inde
  `"iptal edildi / cancelled"` fırlatır (yakalayıp temizlik yapabilir); park
  etmiş görev hemen uyandırılır; hiç başlamamış görevin gövdesi hiç koşmaz;
  `gather` iptali çocuklarını da iptal eder; görevsiz promise (sleep, async
  HTTP) doğrudan reddedilir. Bitmiş görevde `false`. Hata metinleri yerelden
  bağımsız, iki dilli.
- Yığın havuzu: biten coroutine'in 256 KB yığını thread başına havuza döner.
  Ölçü (Ryzen 7 9800X3D, 2026-09-28, turla eşlenmiş 11 tur, medyan): 4'lü
  `gather` 4560 → 3463 ns (−%24); spawn+await 358,7 → 360,1 ns (gürültü içi).
- Windows sağlamlaştırması: zamanlayıcı kapları (`thread_local` vector'lar)
  thread başına yığında, `thread_local` işaretçinin arkasında. Yıkıcılı bir
  `thread_local`'ın ilk erişimi coroutine (fiber) içinde olunca Windows CI'da
  async paketi 3 koşumda 3 kez çöktü (bu dizinin sonraki bir dalında ölçüldü);
  işaretçiyle temiz. Hız farkı yok.
- Wings handler zaman aşımı async handler dağıtımına (K265) bağlı; açık.
- `tests/async.test.tpr` +5. Pozitif kontrol: zamanlayıcının iptali ve
  `cancelled` bayrağı sökülünce 4 test kırmızı.

### Düzeltildi — iki thread aynı anda async kod koşturunca süreç çöküyordu

- Async zamanlayıcının durumu (hazır kuyruğu, zamanlayıcılar, G/Ç kaynakları,
  zamanlayıcı bağlamı) süreç-global'di: `thread_create` içinde `await`/`gather`
  ya da `listen_pool` işçisinde async handler iki thread'de aynı anda
  koşunca biri ötekinin bağlamına dönüyordu. Ölçüldü (2026-09-27): 4 thread ×
  50 tur `gather` → "stack smashing detected" / SIGSEGV, üç koşumda üç kez.
  Artık thread başına bir zamanlayıcı (`thread_local`); bir thread'de oluşan
  promise başka thread'de beklenemez (zaten desteklenmiyordu).
- Maliyet yok: spawn+await 355,3 → 355,1 ns, 4'lü `gather` 4569 → 4524 ns
  (Ryzen 7 9800X3D, turla eşlenmiş 9 tur).
- `tests/async.test.tpr` +1 (4 thread, beklenen toplam 7200); eski runtime'la
  paket çöküyor (özet satırı yok). Wings async handler interleave'i (K265 (1))
  ayrıca açık.

### Değişti — SQLite ayrı derleme biriminde: SQLite kullanmayan ikili %52 küçük

- `db_*` yerleşikleri `src/vm/runtime_bindings.cpp`'den `src/vm/runtime_db.cpp`'ye
  taşındı (runtime_net.cpp / OpenSSL ile aynı kalıp). `runtime_bindings.o` her
  AOT ikilisine giriyor; `sqlite3_*` orada durdukça bağlayıcı `sqlite3.o`'yu da
  her ikiliye alıyordu.
- Ölçü (x86_64, GCC 15, 2026-09-27): `print(1)` ikilisi 3 005 736 → 1 437 680
  bayt (293 → 0 `sqlite3_*` sembolü). Açılış 0,251 → 0,243 ms; fib/matmul/
  strcat değişmedi. DB kullanan programlar aynı.
- Geri dönüş kapısı: `tests/source_gates.py` "sqlite ayri birimde"
  (`runtime_bindings.cpp`'de `sqlite3_*` / `sqlite3 *` / `sqlite3.h` kırmızı;
  eski kaynakta 79 isabet). Web/Android arşiv betikleri de yeni birimi
  derliyor.

### Düzeltildi — Wings handler'ı skaler döndürünce her istek 500 dönüyordu

- `func h(req) { return "merhaba"; }` (ya da `return 42;`, `return true;`)
  her istekte 500 veriyordu: dağıtıcı sonucu sözlük sanıp `result["_stream"]`
  okuyordu, skalerde "get islemi icin gecersiz hedef" fırlıyordu (ölçüldü
  2026-09-28). Artık FastAPI gibi JSON: 200, gövde `"merhaba"` / `42`
  (`application/json`); düz metin için `text(...)`. Sözlük ve dizi yolu
  değişmedi.
- Denetim ayırmayan `isObject` ile (sözlükte tek çağrı; `typeof` her istekte
  bir dizgi ayırırdı). DI bağımlılık denetimi de `isObject`'e geçti.
- `tests/wings_dx.test.tpr` +1 (dizgi, int, dizi dönüşü gerçek dağıtıcıdan).

### Düzeltildi — struct alanına bileşik atama sessizce hiçbir şey yapmıyordu

- `d[i].can -= 30` (tipli struct dizisi, P1.1) **sessiz hiç-işlemdi**: değer
  100'de kalıyordu (beklenen 70). `+= -= *= /= %= &=` ve `d[i].can++` / `--`
  hepsi aynı. Sebep: bu hedefler kutulu eleman yoluna düşüyor, `d[i]` kutulu
  bir KOPYA olarak okunuyor, alan kopyada değişiyor, dizi aynı kalıyordu.
- `v.x += 1.0` (tipli yerel ya da global struct) çalışma zamanında
  "get işlemi için geçersiz hedef veya indeks" ile düşüyordu.
- Düz atama (`d[i].can = d[i].can - 30`) çalışıyordu; motor deposundaki
  oyun kodu bu yüzden her yerde uzun biçimi yazıyordu. İki hedef artık
  `AST_ASSIGNMENT`'in kutusuz alan yolundan geçiyor; indeks bir kez
  değerlendiriliyor, sağ taraf diziye push edip veriyi taşısa da yazma doğru
  elemana gidiyor. Paket: `tests/struct_alan_bilesik.test.tpr` (düzeltmeden
  önce 9 testin ilk ikisi yanlış değer, üçüncüsü çökme).

### Test — `arr_debox` eşzamanlılık yarışı artık ölçülüyor (FINDINGS T4)

- `tests/debox_yaris.sh` (`build.sh suites`): 8 thread aynı kutusuz `int[]`'i
  aynı anda ilk kez kutulayan okuma yoluna (`arr_items` → `arr_debox`)
  giriyor; dizi tek kez çevrilmeli. Kapının pozitif kontrolü her koşumda:
  kilitsiz kopya 60/60 dizide çift çeviriyor. Kilit geçici olarak sökülünce
  gerçek `arr_debox` da 60/60 kırmızı (ölçüldü 2026-09-27). Windows'ta ve tek
  çekirdekte görünür biçimde atlanır.

### Düzeltildi — typecheck korpus tabanı 9 → 0 (`call` argümanı, arcade/scene3d)

- Kalan 9 korpus tanısının hepsi `Argument 1 of 'call': expected str, got
  int` idi. Kök: kanca global'leri (`_start_fn`, `_frame_fn`, `_draw_fn`,
  `_setup3_fn`, `_update3_fn`, `_hud3_fn`, `_s3_restart_fn`) `var x = 0;` ile
  int nöbetçiyle başlatılıyordu — fonksiyon referansı çalışma zamanında
  fonksiyonun ADI (dizgi). Nöbetçi `""`; scene3d çarpışma kancasındaki
  `int fn = _hitF[h]` → `str`. Yanlış pozitifti (ölçüldü: `0` ve `""` aynı
  davranış). arcade/scene3d CI dışı: örnekler derlendi, arcade kancaları
  pencersiz `step()` ile doğrulandı.

### Düzeltildi — `tulpar update` Linux'ta hiç çalışmıyordu (`EXDEV`)

Komut, indirmeyi ve SHA-256 doğrulamasını **başarıyla bitirdikten sonra** son
adımda `Dosya yerleştirilemedi` ile düşüyordu. Sebep izin ya da disk değil,
dosya sistemi sınırıydı: hazırlık dizini `$TMPDIR` (varsayılan `/tmp`), hedef
ise kurulum dizini (`~/.local/bin`). systemd tabanlı dağıtımlarda `/tmp` bir
tmpfs, yani `/home`dan ayrı bir aygıt ve `rename(2)` `EXDEV` dönüyor. Bu,
güncellemeyi çoğu Linux kullanıcısında tamamen çalışmaz kılıyordu.

- Sınır aşılırsa dosya artık hedefin **yanına** kopyalanıp aynı dizin içinde
  yeniden adlandırılıyor: atomik ve çalışan ikili üzerinde güvenli. İçerik
  `fsync` ile diske indiriliyor, yoksa güç kesintisi kullanıcıyı doğru adla
  duran sıfır baytlık bir `tulpar` ile bırakabilirdi.
- Hata mesajları artık `errno` taşıyor. Eski mesaj sebebi söylemediği için
  izin sorunu gibi görünüyordu.
- **Yeni kapı:** `tests/update_yerlestirme.sh`. Gerçek bir güncelleme ağ
  istediği için bu yol hiç ölçülmüyordu — `tulpar update --test-install=<dizin>`
  yalnız yerleştirmeyi koşturuyor. Kapının iki kolu var (aynı ve farklı dosya
  sistemi) ve deneme sınırı geçmediyse bunu söyleyip yeşil saymıyor.

Geçici çözüm (düzeltme yayınlanana kadar, eski ikiliyle): hazırlık dizinini
hedefle aynı dosya sistemine alın — `TMPDIR=~/.cache tulpar update`.

### Düzeltildi — döngüde yakalanan yerele yazma ve `chr()` yığını tüketiyordu

- `int k = ...; var g = () => k + 1;` gibi, döngü gövdesinde kapanışın
  yakaladığı bir yerele yazan her yineleme yığında 16 bayt harcıyordu
  (`llvm_emit_array_set` ham `alloca`'yı o anki bloğa koyuyordu); 8 MB
  yığında ~500 000 yinelemede SIGSEGV. `chr()` aynı hatayı taşıyordu
  (2 000 000 çağrıda SIGSEGV). İkisi de artık giriş bloğunda (ölçüldü
  2026-09-27).
- `tests/stack_growth_smoke.py`'ye altı şekil: lambda oluştur+çağır, closure
  yakalama, match ifadesi, match deyimi, `chr()+ord()` (makro dışı builtin),
  async gövdede `await`. Pozitif kontrol: lambda/match/await codegen'ine
  geçici ham `alloca` enjekte edilince ilgili şekiller kırmızı.
- typeinfer fail fikstürlerinin 8'inde (01-05, 11-13) `// EXPECT:` yoktu —
  yanlış sebeple reddedilseler de yeşil kalıyorlardı. Artık 19/19 ve
  `tests/typeinfer/run.sh` EXPECT'siz fail fikstürünü kendisi kırmızı sayıyor;
  CRLF'li fikstürlerde beklenen metnin sonundaki CR atılıyor (yoksa hiç
  eşleşmiyordu).

### Kaldırıldı — sahne/arayüz hattı CI kapsamından çıktı

Oyun/arayüz tarafı artık **tulpar-engine** deposunda ölçülüyor; TulparLang CI'ı
onu bir daha derlemiyor ve koşturmuyor. Kaldırılanlar:

- **67 örnek** (133'ün yarısı) artık ne derleniyor ne koşuyor — `tame`,
  `arcade` veya `scene3d` içe aktaran her örnek. Liste elle tutulmuyor,
  örneğin kendi `import` satırlarından türetiliyor.
- **Beş regresyon paketi silindi**: `tests/scene3d_engine.test.tpr` (654
  pencere açmayan test) ve dört `tests/arcade_*.test.tpr`.
- **Kod üretimi denklik kapısı** (`examples/scene3d_export.tpr` ile sahne
  JSON'unu karşılaştıran denetim) ve onun `tests/kod_uretimi_tam.scene.json`
  düzeneği.

Duran şeyler: `lib/tame.tpr`, `lib/arcade.tpr`, `lib/scene3d.tpr`, bütün
örnek dosyaları ve `tulpar` ikilisinin içindeki raylib derlemesi. **Artık
ölçülmeyen şey**, üretilen bir programın `libtulpar_tame.a` zincirini
(vendored raylib + `aot_tm_*`) linkleyip koşabilmesi — bu üç kütüphaneye
dokunan bir değişiklik burada kapısız kalıyor.

Gerekçe: bu kapılar platform başına ayrı arıza üretiyordu (Windows'ta pencere
açılamadığı için 23 örnek `exit 139`, Linux'ta her `scene3d` örneği ~16k
satırlık `lib/scene3d.tpr`'yi sıfırdan derliyordu) ve ölçtükleri şeyin sahibi
artık başka bir depo.

### Eklendi — alanda saklanan kapanış nokta ile çağrılır: `o.h(x)`

- `o["h"] = (int x) => x + 1; o.h(4)` eskiden "'h' adında bir fonksiyon
  bulunamadı" (derleme hatası) veriyordu; tek yol `o["h"](4)` idi. Artık
  `<alıcı>.<ad>(...)` için `<ad>` diye bir fonksiyon yoksa ve alıcı kapanış
  tutabilecek bir değerse (json / `var` / çağrı sonucu / dizi elemanı),
  alandaki kapanış çağrılır. Aynı adlı fonksiyon varsa O kazanır (metot yolu
  değişmedi). Alan kapanış değilse yakalanabilir çalışma zamanı hatası —
  eskiden `o["h"](x)` bir sayıyı işaretçi diye okuyabilirdi.
- Yazım hatası koruması korunuyor: alıcı kutusuz struct, struct dizisi
  elemanı, int/float/bool/str/dizi yereli ya da `import ... as` takma adı
  ise "fonksiyon bulunamadı" derleme hatası aynen (`r.aera()` → "bunu mu
  demek istediniz: 'area'?").
- Nöbetçi: `tests/method_calls.test.tpr` (+2 test; eskisiyle derlenmiyor),
  `tests/struct_dizisi_hatalari.sh` (+2 yazım hatası yolu; genişletme
  sabotajıyla ikisi de kırmızı). 16 kıyasın IR'ı birebir aynı.

### Test — WebSocket çok çerçeve; MinGW "ardışık recv" bildirimi ölçümle kapandı

- `tests/ws_masked_client_smoke.py` tek çerçeve gönderiyordu; aylarca "Windows
  kutusu gerekir" diye açık kalan "MinGW'de ardışık `wings_ws_recv_frame`
  fd kaydırıyor" bildirimi bu yüzden hiçbir yerde ölçülemiyordu. Artık aynı
  bağlantıda beş maskeli çerçeve (kısa, 16-bit uzunluk, tek `send`'de bitişik
  iki çerçeve, son kısa); Windows CI'da ayrı bir adımda koşuyor (orada
  python yalnız o adımda kuruluyor). Sonuç: MinGW64, Linux ve macOS'ta PASS —
  belirti güncel ağaçta yok. Pozitif kontrol: sunucu bir çerçeve eksik
  yankılayınca sonda 4/5 ile kırmızı.

### Added — tipli struct dizisi `Dusman[]` (P1.1)

```tpr
struct Dusman { int id; int can; float x; float z; bool kovala; }
Dusman[] d = [];
push(d, dusman_yap(1, 0.0, 0.0));
d[0].can = d[0].can - 34;      // eleman işaretçisi + GEP + tipli yük
Dusman k = d[0];               // kopya
```

Oyun betikleri N varlığı tutmak için **paralel diziler** yazmak zorundaydı
(motorun düşman kaydı: 11 dizi), çünkü kutulu bir `array` içindeki struct
string anahtarlı nesneye dönüşüyor ve her `d[i].x` bir arama oluyordu. Yeni
`ObjStructArray`: elemanlar ardışık ve kutusuz, eleman = `field_count` adet
8 baytlık yuva (kutusuz struct'ın LLVM yerleşimiyle aynı bit deseni).

Ölçüm (`benchmarks/dusman_dizisi`, 2000 düşman × 500 kare, 6 erişim/tur,
en iyi/5, hepsi aynı koşumda):

| yazım | süre |
|---|---|
| `Dusman[]` (satır içi erişim) | **7,2 ms** |
| 11 paralel dizi | 10,8 ms |
| `Dusman[]` (ilk yazım, her erişimde runtime çağrısı) | 13,7 ms |

Üçüncü satır neden duruyor: ilk uygulama eleman işaretçisini runtime'dan
alıyordu ve **yerinden ettiği yazımdan yavaştı**. Erişim artık satır içi
(etiket + nesne türü + sınır denetimi doğrudan yüklerle, sonra
`data + i*field_count`); yavaş yol yalnız hatalı durumda runtime'a gider.
Yerleşim `static_assert`'lerle kilitli (ObjArray ile aynı iki-düzen kalıbı).

Destekleniyor: `push` / `len` / `d[i].alan` oku-yaz / `Dusman k = d[i]`
(kopya) / `d[i] = k` / `d = []` / parametre ve global (tutamaç referans) /
`for (e in d)` (eleman kopyası) / `print` / `toJson`. Sınır dışı indeks
çalışma zamanı hatası. Eleman struct'ının tüm alanları int/bool/float olmalı;
`str` veya iç içe alan derleme hatası (`tests/struct_dizisi_hatalari.sh`).
`tests/struct_dizisi.test.tpr` 10/10, `examples/45_struct_dizisi.tpr`.

### Düzeltildi / Eklendi — `toString(<struct>)` çöp veriyordu; struct dönen çağrı genel bağlamda `0`; `assert_struct_eq`

- **`toString(p)` (kutusuz struct) print ile aynı biçimi veriyor**:
  `Point { x: 1, y: 2 }`. Eskiden tipli yerel `"<object>"`, struct döndüren
  çağrı `"0"` (Eylül 22 ikilisinde `"1e-323"`) — tanı yok, rc=0. Struct
  dizisi elemanı ve `pop(d)` da aynı yoldan; `print(d[i])` artık `"<object>"`
  değil struct biçimini basıyor.
- **Struct döndüren çağrı GENEL bağlamda sıfırdı**: `var q = mk(); q.x`
  çalışma zamanı hatası, `toJson(mk())` `0`, `o["p"] = mk()` sıfır. Kod bunu
  "iyi tipli kod bunu görmez" diye bilerek sıfır yer tutucu döndürüyordu.
  Artık tipli yerelin genel okumasıyla aynı biçimde kutulanıyor. Tipli bağlam
  (`Point p = mk()`, struct argümanı, `return mk()`) ve **deyim** (`mk();`)
  kutulamıyor — ayırma yok.
- **`lib/test.tpr`: `assert_struct_eq(actual, expected)`** (plans/04 PR6'da
  istenip hiç yazılmamıştı): alan alan eşitlik, mesaj iki tarafı gösterir.
  Negatif kontrollü test: farklı alan gerçekten düşürüyor.
- `tests/struct_import_hatalari.sh`'in kutusuz dönüş dedektörü
  `typeof(v_yap(..)) == "int"` idi — tam olarak yukarıdaki sıfır yer
  tutucuya dayanıyordu; `toString(v_yap(..)) == "V { x: 1, y: 1 }"` ile
  değiştirildi (kutulu dönüşte `"<object>"` verir, yani hâlâ ayırt ediyor).
- Nöbetçi: `tests/struct_native.test.tpr` (+4 test). Kapsam dışı: struct'ta
  `bool` alan print'te hâlâ `1`/`0` (print ile tutarlılık korundu).
- 14 kıyasın IR'ı birebir aynı; CI'dan çıkarılmış `scene3d_engine` paketi
  (sonda kopyası) yeni ve eski derleyiciyle aynı 210 PASS.

### CI — web/android dist arşivleri artık CI'da üretiliyor ve ölçülüyor

- `wasm/dist` ve `android/dist` gitignore'lu ve CI'da hiç üretilmiyordu, yani
  `dist_archive_audit.py` ile Android derleme dumanı CI'da hep "arşiv yok —
  atlandı" diyordu. Ölçüldü (2026-09-27): yerel arşivlerde codegen'in
  çağırdığı 6 çekirdek sembol yoktu — her `--target=web/android` derlemesi
  link'te ölüyordu, CI yeşildi. Linux işi artık iki arşivi kaynaktan üretiyor
  (Emscripten 5.0.0 + runner'daki NDK) ve denetimi `TULPAR_DIST_ZORUNLU=1`
  ile koşuyor: android'de eksik sembol de HATA, arşivin hiç denetlenememesi de
  HATA. Pozitif kontrol: bayat bir x86_64 runtime arşiviyle zorunlu kip
  rc=1 (9 sembol eksik), varsayılan kip yalnız UYARI.
- Zorunlu kip ilk CI koşumunda ikinci bir kör noktayı yakaladı: denetim
  sembolleri `llvm-nm` ya da `nm` ile okuyordu; Ubuntu'da yalnız `llvm-nm-18`
  var, GNU `nm` wasm okuyamıyor — web arşivleri "okunamadı — atlandı" deyip
  denetim dışında kalıyordu. Artık sürüm ekli `llvm-nm-N` ve `emnm` de
  aranıyor (yalnız GNU `nm` ile zorunlu kip "4/6 arşiv" diye kırmızı).

### Added — çoklu dönüş / tuple (P0.1)

```tpr
func yon(fx, fz, tx, tz): (float, float) { ...; return hx / uz, hz / uz; }
float dx, dz = yon(px, pz, 3.0, 4.0);   // bildirim (`float dx, int n = g();` de olur)
dx, dz = yon(px, pz, tx, tz);           // var olan değişkenlere
var q, r = bol(17, 5);                  // tipler fonksiyondan
```

Motorun oyun betiği iki sonucu `g_yon_x` / `g_yon_z` globallerine yazıyordu
("Tulpar'da çoklu dönüş yok"). Tamamen **ayrıştırıcı şekeri**: `(float,
float)` için `struct __tup_float_float { float _0; float _1; }` sentezlenir
(ad yalnız tiplerden, programın başına bir kez), fonksiyon o struct'ı döner,
bildirim/atama alanları açar. P0.3 sayesinde float/int tuple'ları native
res-ptr ile döner: IR'de `__tup_float_float = type { double, double }`,
sıcak fonksiyonda **sıfır** tahsis çağrısı. `str` içeren tuple kutulu yoldan
yine çalışır. Bildirim sırası önemsiz (token ön taraması). Blok kapsamı
korunur: `float a, b = f();` üç deyime açılır ama bir bloğa sarılmaz
(`pending_after_`); süslü parantezsiz `if (x) float a, b = f();` açık hata.

Sınır (v1): sağ taraf **aynı dosyada** `: (T, T)` bildiren bir fonksiyonun
doğrudan çağrısı olmalı (closure/değişken çağrısı ve import edilen modülün
fonksiyonu hata); tuple tek değişkene bağlanamaz (`var t = f()` hata).
Sekiz hata yolu `tests/tuple_hatalari.sh` ile kilitli (suites içinde);
`tests/tuple_return.test.tpr` 11/11; `examples/44_coklu_donus.tpr`. LSP
tamamlama `__` önekli derleyici geçicilerini (`__t0`, `__r0`) göstermez.

### Düzeltildi — struct'ta yinelenen alan adı ve aynı dosyada iki yerleşim sessizdi

- `struct C { int x; float x; }` sessizce kabul ediliyordu; `c.x = 3.5;
  print(c.x)` `3` basıyordu (yazma bir yuvaya, okuma ilkine). Artık
  ayrıştırma hatası: "'C' struct'ında 'x' alanı yinelendi" (enum'daki
  yinelenen üye hatasıyla aynı sınıf).
- Aynı dosyada aynı adlı iki struct, **farklı** yerleşimle: typeinfer
  yalnız uyarıyordu (`--strict` olmadan program koşuyor), kodgen ilkini tutup
  ikincisini yok sayıyordu. Artık derleme hatası — modüller arası aynı
  durum zaten hataydı (`struct_import_hatalari.sh`). Aynı yerleşimli
  yineleme davranışı değişmedi (uyarı).
- Nöbetçi: `tests/struct_dizisi_hatalari.sh` (+2), yeni
  `tests/typeinfer/fail/21_duplicate_struct.tpr` (tanı vardı, fikstürü
  yoktu). Korpus taraması (bu depo + tulpar-engine/tulpar): 0 isabet.

### Eklendi — `[registry] mirrors`: okuma yedeği registry'ler

- `tulpar.toml` `[registry]` bölümü artık `mirrors = ["https://a", "https://b"]`
  kabul ediyor. `install`/`search`/`info` birincil `url` ulaşılamaz ya da 2xx dışı
  dönerse aynaları sırayla deniyor, ilk 2xx kazanıyor; lock hangi aynadan
  çözüldüğünü kaydediyor; aynı ad@sürümün sha256'sı aynalar arasında da
  tutmalı (farklı bayt veren ayna reddedilir). `publish` yalnız `url`'e gider.
  `pkg add`/`remove` manifesti yeniden yazarken listeyi koruyor; dizi olmayan
  `mirrors` sessizce yutulmuyor, hata veriyor.
- `tests/pkg_registry_audit.py`'ye dört denetim: ölü `url` + aynasız düşüyor
  (pozitif kontrol), ölü `url` + canlı ayna kuruyor ve lock aynayı kaydediyor,
  `pkg add` sonrası `mirrors` duruyor, bozuk `mirrors` hata.
- Örnek proje `examples/pkg_demo/` (K171): `tulpar.toml` + `tulpar.lock` +
  vendor edilmiş `tulpar_modules/demo` (registry'deki `demo@1.0.1`'in
  baytları). `pkg install` ağa çıkmadan kuruyor; denetim hem bunu hem
  programın çıktısını ölçüyor.

### Düzeltildi / Eklendi — `pkg install`: lock sürümü sabitliyor, `.tpkg` önbelleği, `--update`

- Aralık (`^1.0.0`) her install'da registry'ye karşı yeniden çözülüyordu:
  yeni sürüm yayınlanınca sessizce yükseliyor ve lock yeniden yazılıyordu,
  registry kapalıyken kilitli ve diskte duran bağımlılık bile düşüyordu.
  Artık kilitli sürüm aralığı karşıladıkça kullanılıyor; `pkg install
  --update` yeniden çözüyor (yeni bayrak).
- `.tpkg` (çok dosyalı) paketler önbelleğe hiç isabet etmiyordu — lock
  arşivin özetini, önbellek denetimi açılmış `<ad>.tpr`'yi özetliyordu; her
  install yeniden indiriyordu. Arşiv artık `tulpar_modules/<ad>/.<ad>.tpkg`
  olarak saklanıyor; isabet için arşiv özeti ve açılmış her dosyanın aynen
  durması gerekiyor (elle bozulan dosya yeniden indiriliyor).
- `tests/pkg_registry_audit.py` (`build.sh suites`): yerel sahte registry ile
  13 denetim, her adımda istek günlüğü sayılıyor. Eski ikiliyle 3'ü kırmızı
  (ikinci install yeniden indiriyor, yeni sürüme sessizce geçiyor, registry
  kapalıyken düşüyor). `pkg` yardım metni ve CLAUDE.md/AGENTS.md'deki
  "registry deps are still TODO" düzeltildi.

### Added — float alanlı struct artık KUTUSUZ (P0.3)

`struct Vec3 { float x; float y; float z; }` LLVM'de `{ double, double,
double }` — yerel, parametre (değer), dönüş (res-ptr), literal init ve
`match` yapısökümü native. Eskiden tek bir `float` alan struct'ın tamamını
string anahtarlı VM_OBJECT'e düşürüyordu (her `p.x` bir `strcmp` araması);
motorun oyun betiği bu yüzden düşman verisini 11 paralel dizide tutuyordu.

Ölçüm (`benchmarks/vec3_sum`, 10M iterasyon, en iyi/5): **1671,8 → 49,5 ms**
(C `-O2` 6,5). Int `struct_sum` gerilemedi (8,1 → 0,6 ms). Kutulu diziye giren
struct (push) hâlâ VM_OBJECT olur; geri açarken (`Vec3 g = vs[0]`) yeni
`aot_struct_unpack_typed` alan tipine göre DÖNÜŞÜM yapar (int yazılmış
float alan 9 → 9.0, bit kopyası değil). `print(struct)` float alanı `%g`
ile basar. `str`/iç içe struct alanları hâlâ kutulu (P1).

Aynı turda üç eski (int struct'ta da var olan, ölçülen) sessiz hata kapandı:
- **Bütün-struct yeniden atama** `acc = topla(acc, adim)` / `acc = b` /
  `acc = { … }` / `acc = vs[i]`: sağ taraf 16 baytlık VMValue olarak struct
  alloca'sının üstüne yazılıyor, alanlar 0 okunuyordu — oyun döngüsünün
  temel kalıbı sessizce yanlıştı.
- **Bildirimde kopya** `Vec3 b = a;`: tipli alloca VMValue diye okunup
  unpack'e veriliyordu → SIGSEGV.
- **Struct global** `Vec3 g = …;` üst düzeyde, `g.x` fonksiyonda: "get
  işlemi için geçersiz hedef" ile düşüyordu. Artık yerleşim tipinde LLVM
  global'i + küresel kapsam kaydı; fonksiyonlar GEP ile doğrudan okur/yazar.

Alan erişimi yazan her yeni codegen noktası `struct_field_load_boxed` /
`struct_field_store_from_boxed` yardımcılarını kullanmalı (`int_type`
varsayma). `tests/struct_float.test.tpr` 10/10; mevcut struct paketleri
değişmeden yeşil.

### Eklendi — çoklu dönüş v2: import edilen modülden, `var t = f(); t._0`

- `int q, r = bol(17, 5);` sağ taraf **import edilen modülün** fonksiyonu
  olabiliyor (`import "m" as g` ile `g.bol(...)` de). v1'de "sağ taraf bu
  dosyada `: (T, T)` bildiren bir fonksiyonun doğrudan çağrısı olmalı"
  hatasıydı. Modül imzaları, modül enum'larının (K028) aynı ön taramasıyla
  okunuyor; yerel imza kazanır.
- **Tuple bütün olarak tek değişkene**: `var t = bol(17, 5); t._0 + t._1`.
  `t` sentezlenmiş `__tup_int_int` struct'ı (kutusuz, ayırma yok). Yalnız
  `var`: tipi yazılmış tek değişken (`int t = f()`) hâlâ hata.
- Tuple bildirim/atama hatalarının konumu artık bildirimin satırı (eskiden
  `;` tüketildikten sonra basıldığı için bir sonraki satırı gösteriyordu).
- Kapsam dışı: closure/değişken üzerinden çağrı sağ tarafı — lambda tuple
  döndüremiyor ve `var g = f; g(..)` dilde zaten çalışmıyor (ayrı iş).
- Nöbetçi: `tests/tuple_return.test.tpr` (+3 test; eskisiyle derlenmiyor),
  `tests/tuple_hatalari.sh` (10/10; satır denetimi eskisiyle `:3` görüyor).

### Düzeltildi — `tulpar update` ve `install.ps1` Windows'ta sürümde olmayan dosyaları indiriyordu

- `tulpar update` Windows'ta `tulpar-windows-x64.exe` ve MinGW DLL'lerini ayrı
  sürüm varlıkları olarak indiriyor, sitedeki `install.ps1` de aynı adları
  bekliyordu; sürümler yalnız `tulpar-windows-x64.zip` yayınlıyordu — ikisi
  de indirme adımında düşüyordu. Güncelleyicinin DLL listesi ayrıca OpenSSL
  DLL'lerini (`libssl-3-x64.dll`, `libcrypto-3-x64.dll`) içermiyordu.
  Zip'in içeriği artık ayrıca, tek tek yayınlanıyor ve SHA256SUMS'ta;
  güncelleyici beş DLL'in hepsini indiriyor (ilk kez bir SONRAKİ sürümde
  etkili — varlıklar o sürümle gelir).
- Kapı `tests/surum_varliklari.py` (`build.sh suites`): güncelleyicinin
  indirdiği her varlık yayın listesinde ve SHA256SUMS'ta mı, Windows DLL
  listesi CI DLL kapısınınkiyle aynı mı. Eski kaynakla 9 hata.
- README: var olmayan `build.ps1`/`build.bat` yerine MSYS2 + `build.sh`;
  Windows paketinin program derlemek için `clang++` istediği notu.

### Added — `enum`: adlandırılmış tamsayı sabitleri (P0.2)

Durum makineleri `int EKRAN_MENU = 0; int EKRAN_OYUN = 1;` diye sihirli
sayılarla yazılıyordu (motorun oyun betiğinde 39 karşılaştırma). Artık:

```tpr
enum Ekran { MENU, OYUN, DURAKLAT = 5, AYAR }   // 0, 1, 5, 6
Ekran e = Ekran.MENU;                           // Ekran = int
match e { Ekran.MENU => ..., _ => ... }
```

`Ekran.MENU` **ayrıştırmada** sayıya katlanır — çalışma zamanı bedeli sıfır,
codegen/typeinfer anahtar kelimeyi görmez. Bildirim sırası önemsiz (token
ön taraması), `};` ve sondaki virgül serbest, Türkçe `sayım`/`sayim`.
Hata yolları açık: bilinmeyen üye, yeniden tanım, fonksiyon içinde bildirim,
tamsayı olmayan değer, yinelenen üye — beşi de ayrıştırma hatası
(`tests/enum_hatalari.sh`, `build.sh suites` içinde). LSP tamamlama `enum`
anahtar kelimesini ve üyeleri (değerleriyle) görüyor. Sınır (v1): yalnız üst
düzey, aynı dosya; nominal değil. Bkz. `plans/08_oyun_dili_p0.md`.

### Eklendi — `TULPAR_CC`: yerel link sürücüsü seçilebilir

- AOT link komutu üç yerde sabit `clang++` yazıyordu; clang'ı yalnız başka
  adla (`clang++-18`) bulunan ya da hiç olmayan (MSYS2'de clang paketi
  kurulmamış) bir makinede tek program derlenemiyordu. `TULPAR_CC` artık
  sürücüyü değiştiriyor (`g++`, `clang++-18`, `ccache clang++` …); web
  (`em++`) ve Android (NDK) kendi sürücülerinde kalıyor.
- `tests/aot_smoke.sh`: olmayan bir sürücü adıyla link DÜŞMELİ (değişken
  gerçekten okunuyor — eski ikiliyle bu denetim kırmızı), `TULPAR_CC=clang++`
  ile geçmeli. Üç platformda koşuyor.

### Düzeltildi — typeinfer struct tipini "bilinmeyen" sayıyordu

- `TYPE_CUSTOM` her `is_unknown` denetiminde muaftı ("struct alan tipleri
  izlenmiyor" — artık izleniyor). `int a = p;` (p struct), `f(p)` (f `int`
  alır), `abs(p)`, `Nokta q = 5;`, `Nokta w = renk;` hepsi typecheck'ten
  "ok" ile geçiyordu; `--strict` koşumu `int a = p` için işaretçi değerini
  basıyordu. Artık: struct ↔ skaler/dizgi/dizi uyuşmazlık, iki farklı
  struct (adları biliniyorsa) uyuşmazlık; struct ↔ json/bilinmeyen serbest
  (nesne literali ve kutulu eleman struct'a açılır). Tanı struct adını
  söylüyor ("expected int, got Nokta").
- Yalnız **kayıtlı** struct somut sayılıyor: kayıtsız özel tip adı
  (`string s = ...`, korpusta var) bilinmeyen kalıyor.
- Korpus tanı tabanı (`typecheck_corpus_scan.py --check`): 9 tanı,
  **değişmedi**; tulpar-engine/tulpar korpusu (19 dosya): 1 → 1.
- Nöbetçi: `tests/typeinfer/fail/22_struct_scalar_mismatch.tpr` (7 EXPECT;
  eski derleyici "ok"), `pass/16_struct_flows_ok.tpr`.

### Doğruluk — üç sessiz hata sınıfı kapandı

- **Yığın sızıntısı (R11).** `AST_ARRAY_LITERAL` ve dört kutulu-ABI builtin
  makrosu (`MATH1`/`MATH2`/`STR1`/`STR2` — 50 builtin) döngü gövdesine
  `alloca` koyuyordu; yeterince uzun dönen her program **SIGSEGV** veriyordu
  (`[1,2,3]` 175 000 yinelemede). Nöbetçi: `tests/stack_growth_smoke.py`.
- **`&&` / `||` kısa devre yapmıyordu** — her iki taraf da değerlendiriliyordu.
- **Akış sözleşmesi (SSE/WS).** Akış ortasında throw, yanıt gövdesine ham
  `HTTP/1.1 500` enjekte ediyordu. Üç fazlı sözleşme yazıldı ve
  `tests/stream_contract_smoke.py` ile kilitlendi.

### Düzeltildi — `var` global'in tipi bildirim sırasına bağlıydı (P23-v2)

- `func oku(): int { return length(sayac); }  var sayac = 5;` typecheck'ten
  geçiyordu (aynısı `int sayac` ile yakalanıyordu): P23 ön geçidi yalnız açık
  tipli global'leri kaydediyordu. Artık `var` global'lerin başlatıcısı ön
  geçitte **sessizce** çıkarılıyor (tanı basılmaz/sayılmaz, sembol tablosu yan
  etkileri geri alınır), başka bir `var`a dayanan için sabit noktaya kadar
  (≤4 tur).
- Yolda: `var x = e;` başlatıcısı iki kez geziliyordu, içindeki her tanı İKİ
  KEZ basılıyordu (`var ikiz = sayac * 2;` üstünde "NOT YET INITIALISED" iki
  satır). Artık bir kez.
- Korpus tanı tabanı değişmedi (9); tulpar-engine/tulpar 1 → 1.
- Nöbetçi: `tests/typeinfer/fail/23_var_global_use_before_decl.tpr` (eski
  derleyici "ok"), `pass/17_var_global_use_before_decl.tpr`.

### Düzeltildi — kontrol noktası dışındaki yerele içeride atanan yığın değeri sessizce ölüyordu (tanı)

- Tuzaklar 7f "bilinen sınır": global'e yazılan değer #347'den beri yazma
  bariyeriyle kalıcı, **yerel** değil. Fonksiyonda `arena_save`'den ÖNCE
  bildirilmiş bir yerele, nokta açıkken yığın değeri atanınca değer
  `arena_drop`/`arena_restore`'da serbest kalıyordu; sonraki okuma çöp.
  Ölçüldü (bu makine, 2026-09-28): `son = "deger-" + toString(i) + ...`
  döngüde, ardından birkaç ayırma → `print(son)` **`<obj>`** basıyor.
- Yerel bariyer bilerek yok (her yerel atamaya kalıcı kopya = her turda
  sızıntı). Onun yerine şekil **derleme zamanında** yakalanıyor: typeinfer
  tanısı (typecheck/`--strict` kırmızı) — değişkeni, `arena_save` satırını,
  atama satırını ve çareyi (`x = persist(...)` ya da değişkeni içeride
  bildir) söylüyor. Dar, bilerek: yalnız AÇIKÇA yığın üreten sağ taraflar
  (dizgi birleştirme / `+=`, dizgi/dizi/json döndüren çağrı, dizi/nesne
  literali); ad, sabit ve sayı atamaları sessiz; global'ler ve üst düzey kod
  dışarıda (bariyerleri var).
- Korpus tanı tabanı 0 (değişmedi); `lib/wings.tpr`, `tame`, `arcade`,
  `wings_tls` (gerçek `arena_save` kullanıcıları) ve tulpar-engine korpusu
  tanısız.
- Nöbetçi: `tests/typeinfer/fail/29_checkpoint_outer_local.tpr` (3 EXPECT:
  atama, dizi literali, `+=`; eski derleyici "ok"),
  `pass/22_checkpoint_local_ok.tpr` (`persist`, içeride bildirim, sayı,
  nokta kapandıktan sonra, global).

### Eklendi — adil kıyasın dondurulmuş CSV'si (checksum kolonuyla)

- `benchmarks/fair/run.py` artık `results.json`'un yanına `results.csv`
  yazıyor: kıyas × dil başına bir satır, `output` (dokuz dilin ortak
  bastığı sonuç — checksum) ve `agree` kolonlarıyla. `run.py --csv`
  yeniden ölçmeden JSON'dan üretir. Depoya 2026-09-11 turunun (#313) 72
  satırı girdi (8 kıyas × 9 dil).

### Yeni — paylaşılan global lint'i

`thread_create` işçisinde yazılıp ana akışta senkronizasyonsuz okunan bir
global artık `[typecheck]` uyarısı alıyor. Dilin bellek modeli olmadığı için
o yazma okuyana hiç görünmeyebilir; bekleme döngüleri sessizce sonsuza kadar
döner.

### Performans — `for (x in a)` sayaçlı döngü kadar hızlı (int[]'de ~8×)

- for-in açılımı koşulda `length(it)` kullanıyordu; sayaçlı döngünün kanıtlı
  hızlı yolu (şekil önbelleği + sürümleme + vektörleştirme) koşuldaki `len`i
  önbellekteki uzunluktan okuyor, `length`in o yolu yoktu: her turda
  `aot_len` çağrısı, vektörleştirme yok. Açılım artık `len` kullanıyor
  (kullanıcı `len` tanımladıysa `length`e döner — yoksa kullanıcının
  fonksiyonunu çağırırdı).
- Ölçüm (2026-09-27, Ryzen 7 9800X3D, LLVM 22, 3 koşum, tek geçiş): 20M
  `int[]` toplamı for-in **19–20 → 2–3 ms** (aynı işi yapan sayaçlı döngü
  2 ms); 2M kutulu dizi 3–4 → 1–2 ms; `float[]` (5M) ve struct dizisi (2M)
  değişmedi (10–11 / 2 ms). `benchmarks/fair/` ve diğer 6 kıyasın IR'ı
  birebir aynı (hiçbiri for-in kullanmıyor).
- Nöbetçi: yeni yapısal kapı `tests/forin_sekil.sh` (`build.sh suites`):
  aynı işi yapan for-in ve sayaçlı programın optimizasyon ÖNCESİ IR'ı `aot_len`
  çağrısı ve `length` yolu sayısında aynı olmalı (LLVM sürümünden bağımsız;
  eski derleyiciyle 5/3 ve 4/0 → kırmızı). Doğruluk:
  `tests/array_shape_cache.test.tpr` +6 for-in testi (break/continue, iç içe,
  gövdede büyüme, gövdede kutuya dönüş, float/str/json/dizgi),
  `tests/forin_len_golge.test.tpr` (gölgelenmiş `len`; sabote edilince
  kırmızı).

### Eklendi — hata ayıklayıcıda okunur değerler (gdb pretty-printer)

- Her Tulpar yereli DWARF'ta 128 bitlik opak `VMValue`; gdb ve `tulpar debug`
  `str ad = "Hamza"` için `130514698818214998946349060` basıyordu.
  `tools/gdb/tulpar_printers.py` etiketi ve yükü çözüyor: int, float, bool,
  dizgi, dizi (kutulu + 32/64-bit kutusuz), nesne (json). `tulpar debug` betiği
  ikiliye gömülü taşıyor ve gdb'yi başlatınca yüklüyor (`-enable-pretty-printing`
  dahil); `tulpar debug --gdb-script` düz gdb için basıyor.
- `tests/dap_audit.py`'ye "okunur değerler" senaryosu: DAP `variables` ve
  `--gdb-script` ile düz gdb'de `"Hamza"`, `2.5`, `[1, 2, 3]`,
  `{"k": 7, "s": "x"}`, `true`. Pozitif kontrol: yükleme sökülünce ham 128-bit
  sayılar ve kırmızı.

### Performans — tipsiz fonksiyonun int-özel klonu: tipsiz `fib(32)` 7,5 → 0,21 ms

- AOT tip çıkarımı kullanmıyor: `func fib(n)` her zaman kutulu (VMValue)
  derleniyordu — her `n < 2`, `n - 1`, `+` bir etiket dağıtımı
  (Performance.md: "kapatacak şey tip özelleştirmesi"). Artık gövde
  "parametreler int ise bütün dönüşler int" diye **kanıtlanabiliyorsa**
  fonksiyonun `<ad>$i` native (i64) klonu üretiliyor — tipli fonksiyonlarla
  aynı kod yolu, öz-özyineleme zinciri dahil. Kutulu girişin ilk işi
  argümanların etiketine bakmak: hepsi INT ise klon, değilse (float, dizgi,
  bool, ...) eski kutulu gövde — **anlam değişmiyor**, yalnız int yolu
  hızlanıyor. `call("fib", ...)` ve dolaylı çağrılar da girişten geçtiği için
  aynı hızlı yolu alıyor.
- Kanıt dar, bilerek: dönüş ifadeleri yalnız parametre, int sabiti, int
  yerel, aritmetik/bit işlemi ve kendine / native-int fonksiyona çağrı;
  karşılaştırma döndüren (`return x > 0` — kutulu yolda bool), dizgi yolu
  olan, yan etkili çağrı, throw ya da sona düşen gövde **klonlanmıyor**.
- Ölçüm (bu makine, 2026-09-28): tipsiz `fib(32)` **7,5 → 0,21 ms** (tipli
  sürümle aynı); `benchmarks/fair` 8 + 6 kıyasın optimizasyon sonrası IR'ı
  birebir aynı (hepsi tipli). `TULPAR_NO_INTSPEC=1` kapatır (A/B ve kutulu
  yolun kendi testleri için).
- Nöbetçi: `tests/tipsiz_int.sh` 5/5 (`build.sh suites`e bağlı): klon var
  (`fib_u$i`, `mod3$i`, `ack$i`) / yok (`pos`, `karisik`); karışık tipli
  çağrılardan oluşan program klonlu ve klonsuz derlemede **birebir aynı**
  çıktı (sıfıra bölme hatası dahil); `tests/boxed_value_abi.test.tpr`
  klonlar kapalıyken de geçiyor (int argümanlı testleri artık klondan
  geçtiği için); hız. Eski derleyiciyle yapı kontrolü kırmızı.

### Performance — ölçümler daraltıldı ve kayan noktaya genişletildi

⚠ Aşağıdaki tablo **2026-09-02 durumudur**. Sonraki atribüsyon koşuları iki
kazanımı geri çekti ve `fib`in gerekçesini değiştirdi — düzeltmeler tablonun
hemen altında.

### Düzeltildi / Performans — kanıtlı dizi yazması i32'ye kırpıyordu; `a[i] = k` artık kanıtlı

- **İki sessiz bozulma** (hızlı sürüm 32-bit depoya göre dalsız üretiliyor):
  kanıtlı yazma değeri **i32'ye kırpıyordu** — `array_fill(3, 0)` üzerinde
  `d[i] = i + 2147483647` → `2147483647 -2147483648 -2147483647`; ve döngüde
  dizi **genişleyince** (i32'ye sığmayan bekçili yazma: `a[i] += 2000000000`
  ya da takma ad `b[0] = i + 3000000000`) aynı sürümdeki kanıtlı okuma 32-bit
  adresle çöp okuyordu (toplam 12e9 yerine `1410065408`). Artık her eleman
  yazmasının **değer aralığı** hesaplanıyor ve i32'ye sığmalı; sığdığı
  kanıtlanamayan yazma (`+=`, `-=`, `*=`, `<<=`, `++`, `--`, büyük sabit)
  hızlı sürümü açmıyor — genel sürüm her durumu doğru işliyor.
- `a[i] = i * 2` gibi ifadeler döngü başında `count <= sınır` sınavıyla
  kanıtlı kalıyor (sınır 1024'ten küçükse sürüm açılmıyor).
- **K215:** `a[i] = k` (döngü-değişmezi ad) artık kanıtlı: döngü başında
  `tag(k) == INT && k i32'ye sığar` sınavı sürüm koşuluna ekleniyor
  (float/büyük `k` genel sürüme gider). Ölçüm (bu makine, 2026-09-28, 20M
  int, 10 tur): `a[i] = k` **79 → 10–12 ms**; `a[i] = i * 2` 21 → 20 ms
  (değişmedi, kanıtlı kaldı); `a[i] += 1` 1735 → 1740 ms (değişmedi — o
  şekil eskiden de genel yoldaydı). `benchmarks/fair` 8 + 6 kıyasın
  optimizasyon sonrası IR'ı birebir aynı; `shapes.py` sıralaması korunuyor.
- Nöbetçi: `tests/kanitli_yazma.test.tpr` (4 test; eski derleyiciyle 2'si
  kırmızı), `tests/kanitli_yazma.sh` 11/11 — kanıt kararını `TULPAR_DBG_VER`
  çıkışından iki yönde ölçüyor (kurulmalı / kurulmamalı; eski derleyiciyle
  5'i kırmızı). Perf ipucu (`TULPAR_PERF_HINTS`) yeni nedeni söylüyor.

### Performance — dokuz dilin ÜÇÜNDE BİRİNCİ, ikisinde C ile başa baş

`benchmarks/fair/` düzeneğinde (her dil `BENCH_N`i ortamdan okuyor, aynı
algoritma, çıktılar karşılaştırılıyor) en iyi duvar saati, ms:

| Dil | fib(32) | sieve 5M | strcat 2M | arrayiter 5M | intloop 50M |
|---|---:|---:|---:|---:|---:|
| **Tulpar AOT** | **0,6** | **7,7** | **13,2** | **1,2** | **134,5** |
| C (gcc -O2) | 1,6 | 7,6 | 37,6 | 2,2 | 134,4 |
| C++ (g++ -O2) | 1,9 | 8,0 | 14,7 | 2,7 | 134,9 |
| Rust (-O3) | 3,8 | 8,1 | 18,7 | 1,5 | 144,0 |
| Go | 6,7 | 8,5 | 24,3 | 4,3 | 134,5 |

`fib`, `strcat` ve `arrayiter`de dokuz dilin en hızlısı; `sieve` ve
`intloop`ta C ile arasında 0,1 ms var. İlk adil ölçüme (2026-09-02) göre
`strcat` 17,7× · `fib` 9,7× · `sieve` 7,8× · `arrayiter` 5,5× hızlandı.

Bu turda inen başlıca değişiklikler:

**Özyineleme zinciri.** LLVM kendini çağıran bir fonksiyonu satır içine
almaz; gcc alır ve `fib`de bütün LLVM dillerini 2,4 kat geçmesinin tek
sebebi buydu (gcc'nin `fib`i 266 komut, clang'ınki 22). Arka uç artık
fonksiyonun dört kopyasını üretip halka kuruyor — her kenar iki *farklı*
fonksiyon arası çağrı olduğu için sıradan satır içi alıcı onları açıyor.
`fib` 25,2 → 2,3 ms; yığın derinliği de gerilemedi, arttı (250 968 →
641 544). Derinlik beş ayrı özyineleme şekliyle seçildi: yalnız `fib`e
bakıp K=6 seçilseydi derin özyineleme kullanan her program 60 kat
yavaşlardı.

**Elekten çağrı kalktı.** Dış döngüde `f[i] == 0` karşılaştırmasının geri
düşüş dalında bir `vm_binary_op` çağrısı duruyordu; çalışma zamanında hiç
yürütülmüyordu ama IR'de olduğu için LLVM döngü değişmezlerini yazmaçta
tutamıyordu. Üç parça gerekti: kutulu ikili işlem artık tipli yolu önce
soruyor, `codegen_typed_expr` kanıtlı dizi erişimini tanıyor, ve `while`
kanıtı sabit adımı kabul ediyor. Dış döngü 11 komut / 3 bellek
erişiminden 6 komuta indi.

**32-bit dizi elemanı.** C/Rust/Go elekte 4 baytlık eleman kullanıyor.
`int[]` artık 32-bit başlıyor ve i32'ye sığmayan bir değer yazılınca
**genişletiliyor** (kutulanmıyor) — dilin `int`i 64-bit kalıyor. Genişlik
dalı erişimde değil **döngü sürümü seçiminde**, yani iki genişlik de sıcak
yolda dalsız. `sieve` 8,1 → 7,7 · `arrayiter` 1,5 → 1,2.

**⚠ SONRAKİ KOŞULARIN DÜZELTTİĞİ İKİ SATIR.** `strcat` kazanımı bir
derleyici farkı değil **stdlib asimetrisiydi**: C'ye aynı elle yazılmış
tamsayı→dizgi yordamı verilince C 1,25× önde bitiriyor. `arrayiter`i de
C `-march=native` ile geri alıyor. Yani "üçünde birinci" cümlesi **yalnız
`fib`** için ayakta. Ayrıca `fib` kazanımının gerekçesi ölçüldü: mikro-mimari
değil **algoritmik** — zincir + CSE büyüme tabanını 1,618'den 1,488'e
indiriyor, yani oran `n` ile büyüyor (n=34'te 12,3× · n=40'ta 17,3×).
Zincir derinliği de 4 değil **1**: daha derin zincir daha AZ paylaşım veriyor
(ölçüldü).

**KAYAN NOKTA (yeni, 2026-09-11).** Üç çekirdek, dokuz dil: `mandelbrot`
(dizi yok) Tulpar **158,4 ms** / C 158,6 — ayırt edilemiyor. Ama `matmul`
(kayan nokta dizisi) 824,5 / 31,0 = **26,6×**. Sebep ölçüldü: kutulanmamış
dizi depolaması yalnız tam sayılar için var (float 16,1 bayt/eleman, C 8,1).
**Aritmetik C sınıfında; dizi depolaması ölçülmüş açık.**

**Tipsiz yolda iki gereksiz çağrı.** `%` operatörünün kutulu satır içi
hızlı yolu yoktu (13 ikili operatörden eksik olan tek biri) ve
`aot_persist` her kutulu global atamasında koşulsuz çağrılıyordu, oysa
skalerde hiçbir şey yapmıyor. `strcat` 18,7 → 13,1 ms.

**Kutulu fonksiyonlar değer ABI'sine geçti.** Gövde `t_<ad>.f`'e taşındı
(VMValue değer olarak, SysV'de iki yazmaç); `t_<ad>` ince sarmalayıcı
kaldı, böylece `call()` kayıt defteri, async motoru ve wasm sret yolu
değişmedi. Tipsiz `fib` 11,9 → 7,7 ms.

**Açılış maliyeti.** Her ikili OpenSSL yüklüyordu (ağ/TLS kodu ayrı bir
TU'ya alındı) ve libstdc++ dinamik bağlanıyordu. Boş program 1,15 →
0,23 ms — C'nin 0,17'siyle aynı bantta.

### Düzeltildi — `tulpar build --strict` / `--debug` sessizce yok sayılıyordu

- `build`'den SONRA yazılan `--strict`, `--no-typecheck`, `--debug`/`-g`
  düşüyordu: bayrak döngüsü `build`'de duruyor, konumsal döngü `-` ile
  başlayanı atlıyordu. Ölçüldü (2026-09-27): `tulpar build --strict x.tpr`
  uyarıya rağmen çıkış 0 ile ikili üretti; `tulpar build --debug x.tpr`
  SIFIR `.debug_*` bölümlü ikili bıraktı — plan 03 ve 07'nin kendi
  yazımları. Artık iki konum da tanınıyor; tanınmayan bayrak uyarı basıyor.
- `tulpar build` önbelleği yalnız mtime'a bakıyordu: debugsız ikiliden sonra
  `--debug` "Cache hit" alıp DWARF'sız ikiliyi, debug ikilisinden sonra düz
  derleme OPTİMİZASYONSUZ ikiliyi bırakıyordu. `--debug` önbelleği
  kullanmıyor; düz derleme hata ayıklama bilgisi taşıyan ikiliye isabet
  etmiyor.
- Kapı `tests/build_bayraklari.sh` (`build.sh suites`, üç platform): 14
  denetim, iki pozitif kontrol (strict'siz derleniyor; aynı kipte ikinci
  derleme isabet ediyor). Eski ikiliyle 8'i kırmızı.

### Düzeltildi — import edilen modülün ayrıştırma hatası yanlış yerde, iki kez, ve `typecheck` "ok" diyordu

- Modülde `int don = 3;` (ayrılmış sözcük) gibi bir ayrıştırma hatası: konum
  `(stdin):2` basılıyordu; çalıştır yolunda ikinci kopya **ana** dosyanın adı
  ve o satırın metniyle geliyordu (`--> ana.tpr:2` + `print(f());`), ardından
  yanıltıcı "'f' adında bir fonksiyon bulunamadı". Artık tek kopya, modülün
  kendi adı ve satır alıntısıyla (`--> modul.tpr:2` + `int don = 3;`); import
  satırında "'modul' modülü ayrıştırılamadı", "bulunamadı" gürültüsü yok.
- `tulpar typecheck ana.tpr` modül hatalarını basıp "ok" deyip **0**
  dönüyordu; artık sayıyor ve ≠0 dönüyor. Ana dosyada da `(stdin)` yerine
  dosya adı.
- Nöbetçi: yeni `tests/modul_ayristirma_hatalari.sh` (`build.sh suites`,
  4/4; eski derleyiciyle 3'ü kırmızı).

### Fixed — `int` hedefe float yazmak SESSİZCE bozuk sonuç veriyordu

```
float f = 2.5;  int b = f;        ->  4612811918334230528
int a = 3.7;                      ->  0
int e = clock_ms() - start;       ->  4574812796478291968
```

Üçüncüsü `examples/15_feature_test.tpr`'de aylarca basılı duruyordu; örnek
testi yalnız çıkış kodunu karşılaştırdığı için görülmedi. Kök neden tek bir
kalıptı, beş yerde kopyalanmıştı: kutulu dalda double'ın **bit deseni**
tamsayı diye saklanıyor, diğer dalda sessizce `0` yazılıyordu. Yanındaki
yorum "typeinfer bunu zaten uyarıyor" diyordu — uyarmıyordu.

Artık `toInt` ile aynı: sıfıra doğru kırpma. Aritmetik geniş tipte yapılır,
kırpma yazarken olur (C ile aynı). Ayrıca `int` bildirilen **yerel**
değişkenlerde bildirilen tip hiç uygulanmıyordu (`int y = 10; y -= 2.5;`
yerelde 7,5 küresel de 7 veriyordu); iki yol artık uyuşuyor.

### Düzeltildi — modül ad çakışması: yerel tanım AOT'de kaybediyordu, iki modül çakışması sessizdi

- Ana dosya import edilen modülle **aynı adlı** bir fonksiyon tanımlayınca
  typeinfer "yerel tanım kazanır" deyip yerel imzayı denetliyor, AOT ise
  **modülün** gövdesini çalıştırıyordu: `func yardim(): int { return 9; }`
  yazan program modülün `7`sini basıyordu (sessiz; iki katman ayrışıyordu).
  Artık AOT de yerel tanımı kullanıyor — modülün kendi çağrıları dahil
  (yerleşik gölgelemeyle aynı kural) — ve bir `[typecheck]` uyarısı iki
  tanımın yerini söylüyor.
- Takma adsız iki modül aynı üst düzey adı tanımlayınca ilki sessizce
  kazanıyordu; davranış aynı, artık uyarı: iki tanımın yeri + `import "..." as
  ad` önerisi. Uyarı sayılmıyor (`--strict`/`typecheck`'i kırmızı yapmaz):
  çakışma kullanıcının düzeltemeyeceği iki stdlib modülü arasında olabiliyor.
- **Uyarının ilk bulduğu:** `lib/tame.tpr` ve `lib/arcade.tpr` ikisi de
  `dokunuldu()` tanımlıyor, farklı anlamla (tame: "parmak var mı", arcade:
  "bu kare yeni dokunuldu mu"); arcade oyunlarında tame'inki kazanıyor —
  `arcade_ucus` / `arcade_launcher` dokunmayı basılı tutunca her kare
  çırpıyor, İngilizce ikizi (`tapped()`) doğru. Kütüphane düzeltmesi ayrı iş.
- Nöbetçi: `tests/modul_ad_cakismasi.test.tpr` (eski derleyiciyle `yardim()`
  7 → kırmızı), `tests/modul_ad_cakismasi.sh` (`build.sh suites`, 5/5;
  eskisiyle 3'ü kırmızı). Korpus: yalnız tame/arcade çakışması (27 dosya,
  uyarı); tanı tabanı değişmedi.

### Fixed — yan etkiler İKİ KEZ çalışıyordu

`codegen_typed_expr`in ikili işlem dalı iki operandı üretiyor, tipli yol
tutmazsa `codegen_expression(node)` çağırıp **aynı operandları bir daha**
üretiyordu:

```
func yan() { sayac = sayac + 1; return 5; }
int y = yan() + 0;                    // sayac 2 oluyordu, 1 değil
int v = (yan() + 1) * (yan() + 1);    // 2 yerine 6 — iç içe katlanıyor
```

Sonuç *değeri* hep doğruydu, o yüzden hiçbir test göremedi. Tipli
fonksiyonda görünmüyordu; yalnız kutulu operandlı karışık ifadelerde.

### Eklendi — enum v2: nominal tip denetimi + `match` tamlık uyarısı

- Enum ayrıştırıcı şekeri olarak kalıyor (kodgen için int), ama typeinfer
  adları izliyor: `Renk r = Sekil.DAIRE;`, `Renk q = 42;`, enum parametreye
  başka enum ya da düz int, `func f(): Renk { return 3; }` artık tanı
  (`expected enum Renk, got enum Sekil` / `got int`). Önceden hepsi `--strict`
  dahil kabul ediliyordu. Serbest kalanlar (C gibi): enum → int
  (`int n = r + 5`), `e + 1` / `e - 1` aynı enum'un değeri
  (`tests/enum.test.tpr`'deki `sonraki` bu biçimde).
- `match` konusu bir enum ise ve `_` kolu yoksa karşılanmayan üyeler
  `[typecheck]` **uyarısı** (sayılmaz): eşleşmeyen değerde hiçbir kol
  çalışmıyordu ve bu sessizdi.
- Ayrıştırıcı enum adını AST'de taşıyor (`IntLiteral::enum_name`, bildirim /
  parametre / dönüş `enum_type`); kodgen bunları görmüyor (enum programlarının
  IR'ı birebir aynı). Modül enum'ları (K028) da tamlık denetimine giriyor.
- Korpus tanı tabanı değişmedi (9); tulpar-engine `engine_aksiyon.tpr`
  (4 enum) tanısız.
- Nöbetçi: `tests/typeinfer/fail/24_enum_nominal.tpr` (6 EXPECT; eski
  derleyici "ok"), `pass/18_enum_nominal_ok.tpr`, `tests/enum_hatalari.sh`
  (6 → 8: eksik kol uyarısı + tam match'te uyarı yok).

### Fixed/Performance — VMValue'nun dolgusu artık bayt bayt kopyalanmıyor

`VMValue` LLVM'de `{i32, [4 x i8], i64}` modellenmişti ve dolgu bir bayt
dizisi olduğu için üretilen kodda **her VMValue kopyası dört ayrı `movzbl` +
dört bayt store'a** açılıyordu — dizilerde değil, dilin her yerinde. Düz `i32`
yerleşimi değiştirmiyor; ölçüldü (A/B, 9 tekrar × 2 tur): `sieve` 24,6/27,5 →
**21,9/22,0 ms**.

Bunun yanında **sessiz bir hata** kapandı: sabit VMValue kurucuları dolguyu üç
ayrı yerde elle `[4 x i8]` diye kuruyordu ve `LLVMConstNamedStruct` tip
uyuşmayan sabiti **hata vermeden `undef`e çeviriyor**. Global'lere
`{ i32 1, i32 undef, i64 ... }` yazılıyordu. Sabit artık tipini struct'ın
kendisinden alıyor, yani alan değişse de uyuyor.

### Eklendi — modül nitelikli tip adı `g.Point`; takma adlı modülden struct dönüşü sıfırdı

- `import "geo" as g;` sonrası `g.Point p;` "ifadeden sonra ';'
  bekleniyordu" ile ayrıştırılamıyordu. Artık takma ad + nokta + ad bir tip
  adı: bildirim (literal başlatıcı dahil), parametre, dönüş, `g.Point[]`,
  `g.Enum`. Struct/enum adları (fonksiyonların aksine) takma adla yeniden
  adlandırılmıyor — nitelikli yazım aynı tipi adlar; aynı adlı iki farklı
  yerleşim zaten derleme hatası.
- **Yolda bulunan sessiz hata:** `Point q = g.mk(5, 6);` (takma adlı modülden
  struct döndüren çağrı) `q`yu **sıfır** bırakıyordu: VarDecl, `push` ve
  struct argümanı yolları alıcıyı çözmeden `mk` adını arıyordu (`g__mk`).
- Nöbetçi: yeni `tests/nitelikli_tip.test.tpr` (+ `tests/moduller/
  nitelikli_geo.tpr`); eski derleyiciyle derlenmiyor.

### Ölçüm — Wings ↔ Node.js HTTP yeniden ölçüldü; "Node'un 1.7-2.1 katı" üretilemedi

- `benchmarks/http_vs_node.sh`: aynı iş, aynı `loadtest.c`, tur eşli, gövde
  ön denetimli. 2026-09-28, Ryzen 7 9800X3D, node v26.10.0, keep-alive 50:
  `listen_evented` ↔ node tek süreç 1,29–1,32×; `listen_pool` ↔ node cluster
  0,81–0,83× (Node önde). STATUS'taki eski iddia ve olgunluk kriteri 2'nin
  HTTP ayağı buna göre düzeltildi.
- İlk koşum Node'u yanlış ölçtü (SIGTTIN ile durmuş süreç + chunked cevap —
  her istek `err`); betik artık hatalı sayacı sayı yerine `HATALI` basıyor.

### Performance — dizgi kurma 5,2× hızlandı (`strcat` 163,6 → 31,2 ms)

Üç ayrı darboğaz, üçü de ölçülerek bulundu:

**1. `toString(int)` printf kullanıyordu.** `snprintf("%lld")` + `strlen` +
ayırma — basamaklar üzerinden üç geçiş ve her çağrıda biçim dizesi
çözümlemesi. Elle yazılmış `aot_itoa` basamakları yazıp **uzunluğu döndürüyor**;
`LLONG_MIN` güvenli (işaretsize `-(v+1)+1` ile geçiyor).

**2. Parça dizisi kurmak yanlış yoldu.** `push` + `join` her taze parçayı
kalıcı diziye **derin kopyalatıyordu** (diziler kalıcı ayrılıyor). Rakiplerin
hepsi tek bir büyüyen tampona bayt ekliyor — ve Tulpar'da `StringBuilder`
zaten vardı, kıyaslama onu kullanmıyordu. Kıyaslama düzeltildi: 141,5 → 62,6 ms.

**3. `sb_append(int)` her turda VMValue kutuluyordu.** Ölçüldü: **sabit** bir
int 5,8 ns, **hesaplanmış** bir int 16,6 ns — fark modulodan değil (0,55 ns),
sabitte LLVM yığına yazmayı döngü dışına taşıyor. Etiket INT ise artık
kutulamasız `aot_stringbuilder_append_int(ptr, i64)` çağrılıyor; öteki her şey
eski genel yola düşüyor.

Ayrıca `count(s, "x")` tek karakterde `memchr` kullanıyor (eskiden `strstr`
döngüsü; 7,78 MB'lık metinde ~1,3 GB/s).

| | Önce | Sonra |
|---|---|---|
| `strcat` 2M | 163,6 ms | **31,2 ms** |

Sıralama: Rust 18,5 · Go 24,6 · **Tulpar 31,2** · Java 32,9 · C 37,5 ·
Node 100,4 · Python 199,1 — **3. sıra**, Java ve C'nin önünde.

### Eklendi — yöntem: `func Tip.ad(...)`, alıcı tipine göre dağıtım; yinelenen fonksiyon tanımı artık hata

- `func Rect.area(): int { return self.w * self.h; }` — gövdede örtük
  `Rect self`. Fonksiyonun adı `Rect.area`: noktalı ad kullanıcı
  fonksiyonlarıyla çarpışamaz, iki tipin aynı adlı yöntemleri (`Rect.area`,
  `Circle.area`) yan yana yaşar. `r.area()` alıcının **statik** struct
  tipine göre (tipli yerel/parametre, struct dizisi elemanı, struct döndüren
  çağrı) `Rect.area(r)`ya çözülür — aynı adlı serbest fonksiyondan önce;
  `Rect.area(r)` açık biçimi de geçerli. Struct döndüren yöntem, zincir
  (`a.scaled(3).area()`), takma adlı modülün yöntemi çalışıyor. `self` değer
  kopyası (struct parametresiyle aynı anlam): değiştirmek için yeni değer
  döndür. Kutulu (json) alıcı yöntem çözümüne girmez — eski yol.
- **Sessiz hata kapandı:** aynı dosyada aynı adlı ikinci fonksiyon sessizce
  yutuluyordu (ilk tanım kazanıyor): `func area(Rect)` + `func area(Circle)`
  ikisi de kabul, `c.area()` Rect gövdesini Circle verisiyle koşup `0`
  basıyordu (beklenen 12). Artık ayrıştırma hatası ("iki kez tanımlandı
  (ilki satır N)", ipucu: `func Tip.ad`). Korpusta (338 `.tpr`, bu depo +
  tulpar-engine) yinelenen tanım 0 — kırılan program yok.
- **Yolda bulunan sessiz hata:** tipli ifadede alıcılı çağrı alıcısız
  çağrılıyordu — `int r = k.dbl() + 1;` (native `dbl`) çöp basıyordu
  (ölçüldü: `4238593`, beklenen 11; IR geçersizdi, O3 muhafazakâr yola
  düşüyordu). Alıcı artık önce çözülüyor.
- Hatalar: struct olmayan tipe yöntem, enum'a yöntem, `self`i yeniden
  bildirmek — hepsi açık tanı. typeinfer yöntemin imzasıyla denetliyor
  (`Rect.scaled(a, 2, 3)` → fazla argüman); alıcı tipi bilinmiyorsa ve bu
  adda bir yöntem varsa serbest fonksiyonun imzası uygulanmıyor (yanlış
  pozitif olurdu).
- Nöbetçi: `tests/yontem.test.tpr` (5 test) + `tests/moduller/yontem_modul.tpr`,
  `tests/yontem_hatalari.sh` (7/7; eski derleyiciyle 7'si de kırmızı),
  typeinfer `fail/26_method_static_call.tpr`, `pass/20_methods_ok.tpr`.
  14 kıyasın optimizasyon sonrası IR'ı birebir aynı; korpus tanı tabanı 9
  (değişmedi), tulpar-engine korpusu 1 → 1.

### Ölçüm — Tulpar ↔ runtime LTO: kazanç yok, yapılmadı

- `benchmarks/lto_olcum.py`: aynı O3 sonrası IR, clang runtime ile LTO'suz ve
  tam LTO ile linklenip tur eşli ölçülüyor. 2026-09-28 (Ryzen 7 9800X3D, LLVM
  22): sekiz adil kıyas çekirdeğinde C/B 0,96–1,06 (arrayiter 2 ms'de 0,83,
  gürültü). Karar: runtime'ı bitcode dağıtmak şimdi yapılmaz. İlk ölçümdeki
  "matmul 1,77x" `-march` farkıydı; betik iki kolu aynı bayrakla derliyor.

### Performance — dizi erişimi artık SATIR İÇİ (`sieve` 42,1 → 23,6 ms)

Her `a[i]` bir `vm_get_element_ptr` **çağrısıydı**: iki alloca, iki store, bir
çağrı — eleman başına ~3 ns. C'nin ham yüklemesi ~0,5 ns ve runtime ayrı bir
arşiv olduğu için LLVM o çağrıyı satır içine de alamıyordu. Yazma tarafı ayrıca
her seferinde yazma bariyerine uğruyordu.

Artık sıcak yol satır içi: etiket denetimi + `OBJ_ARRAY` + sınır denetimi,
sonra doğrudan GEP+load/store. **Uymayan her şey eski çağrıya düşüyor** —
dizgi indeksleme, json anahtarı, taşan/negatif indeks, ve yazmada *nesne*
değerleri (onlarda bariyer gerekiyor). Hızlı yol bir kısayol, ayrı bir
semantik değil.

| | Önce | Sonra |
|---|---|---|
| `sieve` 5M | 42,1 ms | **23,6 ms** — Node.js'i (28,9) geçti |

Yalnız okumayı satır içine almak %6 kazandırmıştı; ağırlık yazmadaydı
(~11,9M işaretleme). İkisi birlikte %44.

Ofsetler codegen'e sabit gömülü olduğu için `runtime_bindings.cpp`'ye
**düzen kilidi** kondu: `VMValue`, `Obj` ve `ObjArray` alan ofsetleri ile
enum sıraları `static_assert` ile sabitlendi. Düzen değişirse derleme kırılır —
alternatifi üretilen kodun sessizce yanlış adrese yazmasıydı.

### Eklendi — `to_struct(json, "Ad")`: json'dan struct'a açık ve denetimli dönüşüm

- `Nokta p = to_struct(j, "Nokta");` — plans/04'ün "açık coerce için
  `to_struct(json, "Point")` ileride" dediği builtin yoktu; tek yol örtük
  `Nokta p = j;` idi ve o eksik ya da yanlış tipli alanı **sessizce 0**
  yapıyor (kutulu elemanı açmanın tasarımı; değişmedi, testle kilitli).
- `to_struct` ise eksik alan, yanlış tip (`int` alana `"iki"` ya da
  `1.5`) ve nesne olmayan kaynakta **yakalanabilir hata** fırlatıyor
  (`to_struct: 'Nokta.y' int bekliyordu, str geldi`). `float` alana `int`
  kabul (JSON'da 1 ile 1.0 ayrımı kaybolur); fazla alanlar yok sayılır.
  Sonuç yeni bir değer — kaynak json'la paylaşılmıyor. str/dizi alanlı
  (kutulu) struct'lar da çalışıyor.
- Hedef tip derleme zamanında bilinmeli: ikinci argüman dizgi **sabiti** ve
  kayıtlı bir struct adı olmalı — değilse derleme hatası (codegen) ve
  typecheck tanısı. typeinfer + LSP kaydı; `builtin_audit` temiz.
- Nöbetçi: `tests/to_struct.test.tpr` (5 test, 5 hata yolu `assert_throws`
  ile), `tests/to_struct_hatalari.sh` (3 derleme hatası + pozitif kontrol;
  eski derleyiciyle hepsi kırmızı).

### Eklendi — fonksiyon nitelikleri: `@frame` (kare arenası) ve `@no_alloc` (statik ayırma denetimi)

- **`@frame func f(...)`** (K038): gövde bir arena kontrol noktasında koşar;
  girişte `arena_save`, **her** çıkışta (`return`, `throw`, sona düşme)
  `arena_drop`. Motor bunu elle yapıyordu (`cp = arena_save(); ...;
  arena_drop(cp)`) ve elle yazım erken `return`/`throw`da deliniyordu: drop
  atlanır, 32'lik kontrol noktası yığını sızar, sonra `arena_save` -1 döner
  ve geri sarma durur. Ayrıştırıcıda şeker açılıyor (try/catch + `persist`):
  dönüş değeri ve istisna kalıcı belleğe kopyalanıyor (yoksa sarkan değer
  dönerdi); global'e yazılan değer zaten yazma bariyeriyle kalıcı. Yığın
  doluysa (iç içe/özyinelemeli `@frame`) yakalanabilir hata — sessiz değil.
  `async` ve tuple dönüşlü fonksiyonda açık hata.
  Ölçüm (bu makine, 2026-09-28): çağrı başına ~36 KB geçici dizgi üreten
  fonksiyon, 20 000 çağrı — tepe RSS **733 064 kB → 2 960 kB**. Maliyet:
  çağrı başına ~50 ns (2M çağrı 100 ms; setjmp + kayıt/geri sarma) — kare
  fonksiyonu için, iç döngü yardımcısı için değil.
- **`@no_alloc func f(...)`** (K041): gövdenin — ve çağırdığı kullanıcı
  fonksiyonlarının, geçişli — Tulpar yığınına ayırmadığı derleme zamanında
  denetleniyor (typeinfer tanısı; `typecheck`/`--strict` kırmızı). Kural
  **beyaz liste**: dizi/nesne literali (skaler struct'a bildirim/dönüş
  hariç), kapanış, `+` işlenenleri sayı olarak kanıtlanamıyorsa dizgi
  birleştirme, dizgi/tipi bilinmeyen indeksleme, try/throw, await, dizi
  olmayan for-in ve beyaz listede olmayan yerleşik "ayırabilir" sayılır;
  sayı aritmetiği, tipli dizi / struct alanı, dizgi sabiti, matematik
  yerleşikleri ve motorun skaler `tm_*` çağrıları (yükleme/oluşturma hariç)
  temiz. Tanı nedeni ve çağrı zincirini söylüyor (`call to 'kirli' allocates
  [...]`).
- Sözdizimi: `@` yeni token (enum'un **sonuna** eklendi — önceden derlenmiş
  arşivlerin numaralaması değişmez); bilinmeyen nitelik, fonksiyonsuz nitelik
  ve `@frame @no_alloc` birlikte açık hata. Korpusta `@` kullanımı yoktu
  (lexer reddediyordu) — kırılan program yok.
- Windows (MinGW): `@frame`in catch'i istisnayı yeniden fırlatıyor; #404'ten
  önce bu süreci çökertiyordu (`errors.test.tpr`'yi atlatan aynı hata, CI'da
  çıkış 127). #404 birleştikten sonra istisna yolları Windows'ta da koşuyor.
- Nöbetçi: `tests/frame.test.tpr` (3 test: dönüş kalıcı, struct dönüşü,
  1000 çıkışta sıfır sızıntı), `tests/frame_istisna.test.tpr` (3 test:
  istisna kalıcı, 500 throw'da sıfır sızıntı, yığın dolu hatası),
  `tests/frame_hatalari.sh` 8/8 (5 ayrıştırma hatası + tepe RSS kapısı,
  @frame'siz sürümün büyümesi pozitif kontrol; /proc yoksa açıkça atlanır;
  eski derleyiciyle 7'si kırmızı), typeinfer `fail/28_no_alloc.tpr`
  (4 EXPECT), `pass/21_no_alloc_ok.tpr`. 14 kıyasın optimizasyon sonrası IR'ı
  birebir aynı; korpus tanı tabanı 0 (değişmedi).

### Eklendi — atomikler (`atomic_load/store/add/sub/xchg/cas`) ve `@thread_local` global

- Dilin bellek modeli yoktu: thread'ler arası paylaşılan sayaç ya kilitle
  korunuyor ya da **tanımsız** davranıyordu. Ölçüm (bu makine, 2026-09-28):
  4 thread × 500 000 `n = n + 1` → **1 541 006 – 1 557 144** (artışların
  ~%23'ü düşüyor); aynı döngü `atomic_add` ile tam **2 000 000**. Kullanıcıya
  açık atomik yoktu (`atomic_add` → "fonksiyon bulunamadı"); tek iz
  derleyicinin içindeki wings sayacı beyaz listesiydi.
- `atomic_load(g)`, `atomic_store(g, v)`, `atomic_add/sub/xchg(g, d)`
  (**eski** değeri döndürür), `atomic_cas(g, beklenen, yeni)` (yazıldı mı) —
  `g` üst düzey bir `int` global (native i64; LLVM `load/store atomic`,
  `atomicrmw`, `cmpxchg`). İsteğe bağlı son argüman bellek sırası:
  `"relaxed"`, `"acquire"`, `"release"`, `"acq_rel"`, `"seq_cst"`
  (varsayılan); geçersiz bileşim (acquire yazma, release okuma) derleme hatası.
- `@thread_local int x = 0;` — her thread'in kendi kopyası (TLS, InitialExec;
  wings'in `_request`'i için zaten kullanılan mekanizma). Şimdilik
  int/float/bool ve yalnız üst düzey; başlatıcı ana thread'de koşar, diğer
  thread'ler sıfırdan başlar.
- `thread_lint` ile ilişki: atomik okuma senkronize (uyarı yok), atomik yazma
  YAZMA sayılıyor (aynı global'i düz okumak hâlâ uyarı — `atomic_store(f, 1)`
  + `while (f == 0)` aynı tuzak), `@thread_local` global paylaşılmıyor (lint
  dışı). Atomikler `@no_alloc` beyaz listesinde. typeinfer + LSP kaydı,
  `builtin_audit` temiz.
- Nöbetçi: `tests/atomik.test.tpr` (3 test: tek thread işlemleri; 4 thread ×
  50 000 `atomic_add` → tam 200 000 ve `@thread_local` sayaçlar ayrı;
  release/acquire yayını), `tests/atomik_hatalari.sh` 12/12 (8 derleme
  hatası, 3 lint yönü, pozitif kontrol; eski derleyiciyle 10'u kırmızı).
  14 kıyasın optimizasyon sonrası IR'ı birebir aynı.

### Belgeler — bayat iddialar düzeltildi (envanter belge düzeltmeleri, 1. parti)

- `docs/PLATFORM_SUPPORT.md` baştan yazıldı: MSVC/VM/JIT/REPL satırları ve
  "Intel + Apple Silicon" iddiası yerine CI'da gerçekten ölçülen platformlar
  (`tulpar-macos-universal` aslında yalnız arm64).
- CLAUDE.md: Windows CI işi var; shim'lerin Windows dalları derleniyor ve
  koşuyor; `wings_tls_smoke.py` / `packages/*` testleri `suites`'te; `bool don`
  artık suçlu kelimeyi söylüyor; TameEngine link zinciri CI'da ölçülüyor.
- `docs/mindmap`: Build System/Testing (Windows, üç CI işi), Tuzaklar (§3g üç
  Windows kabuk tuzağı; gölgeleme hatası, `%` ve çoklu dönüş "yok" satırları
  bayattı), Roadmap (`obj.method()` çalışıyor).
- `plans/`: 01 (VM adımları geçersiz), 03 (`var` açık sorusu kapandı, korpus
  kapısı), 04 (PR 4/5), 05 (VM monomorfizasyonu geçersiz), 06 (async v1
  stackful coroutine ile yapıldı; açıklar K068/K112/K265/K233), 08 (P1.1
  birleşti, fikstür adları).
- Kod yorumları: `examples/04_math_logic.tpr`, `tests/vm_struct_by_value.test.tpr`,
  `tests/element_step.test.tpr`, `src/cli/line_edit.cpp`, `CMakeLists.txt`.

### Added — `array_fill(n, deger)`: diziyi tek çağrıda kur

n elemanlı bir dizi kurmanın tek yolu n kez `push` çağırmaktı. Ölçüldü: çağrı
başına ~4,5 ns, yani 5M elemanlık bir elek dizisi **22 ms'yi iş yapmadan önce**
çağrı ek maliyetine harcıyordu. Rakiplerin hepsinde tek çağrılık karşılığı var
(`vec![0; n]`, `make([]int32, n)`, `[0]*n`, `new Int32Array(n)`) — adil
kıyaslamada Tulpar döngüye mahkûmdu çünkü karşılığı yoktu.

`array_fill(n, deger)` / `dizi_dolu(n, deger)`: kapasite bir kez ayrılıyor,
doldurma sıkı bir C döngüsü, yazma bariyeri n kez değil **bir kez** çalışıyor
(doldurulan değer hep aynı). `sieve` 5M: **56,1 → 47,8 ms**.

Yan düzeltme — `push` artık kapasiteyi **kendini onararak** büyütüyor:
`capacity` ile `count` tutarsız kalırsa eski kod buffer'ı küçültüp
`items[count]`'a yazıyordu, yani sessiz bir yığın taşması. Ölçüldü:
`capacity`yi sıfırlayan bir bozma 500 elemanlı dizide bile **hiçbir testi
kırmıyor**, çünkü yazma malloc'un boş alanına düşüyor — testle güvenilir
biçimde yakalanamayan bir sınıf, o yüzden ihlal imkânsız kılındı.

İğneleme bir de **ölü kod** buldu: `array_fill`deki negatif kelepçe
gereksizdi (`n > 0` zaten eliyor), kaldırıldı.

### Eklendi — performans ipucu: `TULPAR_PERF_HINTS=1` kanıtlı erişimin neden kurulamadığını söylüyor

- Kanıtlı (sınır denetimsiz, dalsız, vektörleşebilen) dizi erişimi
  kurulamayınca erişim **sessizce** bekçili yola düşüyordu. Fark büyük:
  `for (int i = 0; i < n; i++) s = s + a[i];` ile `i < len(a)` — 20M int,
  5 tur toplama **256 ms → 11 ms** (bu makine, 2026-09-28) — ve hiçbir şey
  bunu söylemiyordu (Tuzaklar: "açık bir iş kalemi").
- `TULPAR_PERF_HINTS=1 tulpar build x.tpr`: en dış `for`/`while`
  döngüsünde gövde bir diziyi sayaçla indeksliyor ama kanıt kurulamıyorsa
  nedeni ve çaresi stderr'e: sınır bir ad (`i < n` → `i < len(a)` yaz),
  sınır başka dizinin uzunluğu, `<=`/`!=` koşulu, sabit olmayan başlangıç ya
  da adım, sayacın gövdede yeniden atanması, int olmayan eleman yazması
  (diziyi kutulayabilir), `while (i < len(a))` (sınır bir ad olmalı), adımın
  son deyim olmaması, sınırın döngüde değişmesi. Neden, kanıt
  fonksiyonlarının adımlarını aynı sırayla yürüyen tanı fonksiyonlarından
  (`tulpar_*_index_why`) geliyor; karar kanıtın kendisinde kalıyor.
- Varsayılan **kapalı**; hata değil (derleme sonucu değişmiyor).
- Nöbetçi: `tests/perf_ipucu.sh` 9/9 (`build.sh test`e bağlı): dört neden
  sınıfı doğru satırda, kanıtlı döngüye ipucu **yok** (pozitif kontrol),
  değişken yokken sessiz, program sonucu doğru. Eski derleyiciyle 5'i kırmızı.
  14 kıyasın optimizasyon sonrası IR'ı birebir aynı.

### Performans — dizi yazma yolu: oku-yaz `a[i] = a[i] + b[i]` 2,65× → 0,80× C; `for (i < n)` ve `i < len(b)` kanıtlı (K201)

- **Kök neden adlandırıldı (K201):** `a[i] = a[i] + b[i]` kanıtlı yola hiç
  girmiyordu, çünkü hızlı sürüm 32-bit depoya göre dalsız ve kanıt yazılan
  değerin i32'ye **sığdığını** statik olarak göstermek zorunda (#405); iki
  i32'nin toplamı sığmayabilir. Ayrıca `b[i]` okuması (sınır `len(a)`)
  kanıtlı değildi. Tüm döngü bekçili yolda kalıyordu (tag/sınır/genişlik
  dalları, vektörleşme yok).
- **Çözüm 1 — sınır döngü başında sınanır:** `for` kanıtı yalnız `i <
  len(a)`yı kabul ediyordu; artık `i < n` / `i <= n` (döngüde değişmeyen ad)
  ve `i < len(b)` de: sınır bir kez sınanıp sürüm koşuluna giriyor (`n <=
  count(a)`, `n < count(a)`; `b` kutusuz, boş değil ve `count(b) <=
  count(a)`) — `while` kanıtıyla aynı fikir.
- **Çözüm 2 — dizi okuması + genel sürüme geçiş:** hızlı sürümde kanıtlı
  dizinin `X[i]` okuması i32 aralığında sayılıyor (X de kanıtlı değilse kanıt
  geri alınıyor). Sığdığı kanıtlanamayan yazma gövdenin **ilk deyimiyse**
  hızlı sürümde tek bir sığma sınavı var; sığmazsa yazma **yapılmadan**
  genel sürüme geçiliyor ve tur orada baştan koşuyor — o deyimden önce
  hiçbir etki olmadığı için eşdeğer. İlk deyim değilse kanıt yok (eski yol).
  Geçişli yazmanın hedefi de kanıtlı olmalı (yoksa bekçili yoldan genişleyip
  takma adlı kanıtlı diziyi bozabilirdi). Sayım sınırıyla kanıtlanabilen yazma
  (`a[i] = i * 2`) geçişe değil sınıra gidiyor — döngüde sınav yok.
- **`a[i] += e` / `-=` / `*=`** aynı yoldan: ilk deyimse eleman 32-bit depodan
  okunup işlem i64'te yapılıyor, sığmazsa geçiş. Eskiden her tur
  `vm_get_element` + `vm_binary_op` + `vm_set_element` çağrısıydı: 20M int ×
  10 tur `a[i] += 1` **1740 → 42 ms**; `a[i] = k + (i & 7)` 468 → 72 ms.
- Ölçüm (bu makine, 2026-09-28, `shapes.py` 40M int): **oku-yaz 2,65× →
  0,80×** (53–64 → 16–17 ms; C 20 ms), **iki dizi 1,56× → 0,87×**; ayrıca 20M
  int, 5 tur toplama `i < n` **256 → 11 ms**. `benchmarks/fair` 8 + 6 kıyasın
  optimizasyon sonrası IR'ı birebir aynı (hepsi `len(a)` sınırlı ya da iç içe
  dizi). `shapes.py`'nin "en pahalı şekil oku-yaz" iddiası artık yanlış —
  **oran eşiğine** çevrildi: hiçbir şekil C'nin 1,5 katını aşmamalı.
  FINDINGS M-serisi / S11 kararı bu sıralamaya dayanıyordu: yeniden
  değerlendirilmeli.
- Nöbetçi: `tests/kanitli_yazma.sh` 32/32 — kanıt kuruluyor (`i < n`, `i <=
  n`, `i < len(b)`, oku-yaz, ilk-deyim taşan yazma) VE kurulmuyor (ilk deyim
  olmayan taşan yazma, indekslenmeyen `b`); sınav tutmayınca (`n > len`)
  genel yol sınır dışını yakalıyor. `tests/kanitli_yazma.test.tpr` +1: geçiş
  ortada / ilk turda / hiç. **Pozitif kontroller:** `<=` sınavı sabote
  edilince `a[len]` sessizce okunuyor (`1998601057`); sığma sınavı sabote
  edilince toplam kırpılıyor (`-2147482895`) — ikisinde de kapı kırmızı.
  `perf_ipucu.sh` yeni kurallara göre güncellendi.

### Performance — dizgi sabitleri bir kez ayrılıyor (interning)

Her `AST_STRING_LITERAL` **değerlendirmesi** yeni bir `ObjString` ayırıyordu —
arena'dan, yani GEÇİCİ işaretli. Kalıcı bir kaba konulduğunda yazma bariyeri
(`wb_persist_escape`) onu ayrıca **derin kopyalıyordu**. Bir derleme zamanı
sabiti için iki gereksiz iş; ölçüldü:

| İşlem | Önce | Sonra |
|---|---|---|
| `push(dizi, "sabit")` × 4M | 140,3 ms | **20,8 ms** |
| `push(dizi, int)` × 4M (referans) | 18,9 ms | 19,9 ms |

Sabit dizgi push'u artık tamsayı push'uyla aynı sınıfta. Codegen artık site
başına bir modül global'i tutuyor ve ilk kullanımda `aot_intern_string` ile
BİR KEZ dolduruyor; sıcak yol bir yükleme + tahmini kolay bir dal. Ayrılan
dizgi **kalıcı** (arena değil), böylece bariyer erken çıkıyor.

Güvenlik: dizgiler **değişmez** — kaynakta `ObjString::chars`'ı yerinde yazan
tek bir yer yok, dolayısıyla paylaşmak gözlemlenebilir bir fark yaratmıyor.
İnternlenen dizgiler bilerek ölümsüz (sayıları derleme zamanında sınırlı);
`ref_count` sentinel bir değerle başlıyor, çünkü AOT yolu bugün `arc_release`i
hiç çağırmasa da ileride biri çağırırsa serbest bırakılmamalılar.

Adil kıyaslama takımındaki etkisi (`benchmarks/fair/`):

| | Önce | Sonra |
|---|---|---|
| `strcat` 2M | 233,5 ms | **167,2 ms** — Python'un (199,3) önüne geçti |
| `fib(32)` | 5,8 ms | **4,3 ms** |
| `sieve` 5M | 60,4 ms | **56,1 ms** |
| `intloop` 50M | 135,2 ms | 135,1 ms (değişmedi, beklendiği gibi) |

## [v3.13.1] — 2026-09-02

**Yama sürümü: macOS'ta AOT derleme çalışmıyordu, ve TameEngine indirilemiyordu.**

v3.13.0 iki eksikle çıktı ve ikisi de aynı kör noktadan geldi — **macOS CI işi
test koşmuyor**, yalnız derleyip artefakt yüklüyor:

- macOS'ta `tulpar build` **hiçbir şeyi** derleyemiyordu (`ld: library 'ssl'
  not found`). Yayınlanan `tulpar-macos-universal` ile bir program üretmek
  mümkün değildi ve AOT link yolu o platformda bir kez bile denenmemişti.
- 3B sahne editörü **TameEngine** yayında yoktu: bir Tulpar programı olduğu
  için derleyiciyi indiren onu kendisi derlemek zorundaydı.

İkincisini düzeltirken birincisi ortaya çıktı — paketleme adımı macOS'ta ilk
kez bir `tulpar build` çağırdığı için.

### Fixed — macOS'ta `tulpar build` HİÇBİR ŞEYİ derleyemiyordu (`library 'ssl' not found`)

CMake OpenSSL'i bulunca AOT link satırına `-lssl -lcrypto` giriyor ama **`-L`
yolu girmiyordu**. Kütüphane sistemin varsayılan arama yolunda değilse her
`tulpar build` link aşamasında düşüyor — macOS'ta Homebrew OpenSSL'i keg-only
bir dizine koyduğu için (`/opt/homebrew/opt/openssl@3/lib`) durum tam olarak
buydu. Linux'ta görünmüyordu çünkü `libssl` `/usr/lib`de.

**Yani yayınlanan `tulpar-macos-universal` ile hiçbir program derlenemiyordu.**
Bunu hiçbir şey yakalamıyordu: **macOS CI işi test KOŞMUYOR** — yalnız derleyip
artefakt yüklüyor, yani AOT link yolu orada bir kez bile denenmemişti. Hata
ancak TameEngine paketleme adımı macOS'ta ilk kez `tulpar build` çağırınca
ortaya çıktı.

Sürücü artık `-L` olarak: (1) derleme zamanında CMake'in bulduğu dizini
(`TULPAR_OPENSSL_LIBDIR`), (2) macOS'ta standart Homebrew konumlarını, (3)
`TULPAR_OPENSSL_DIR` ortam değişkenini ekliyor — hepsi **yalnız gerçekten var
olan** dizinler için (olmayan bir `-L` linker'a uyarı bastırıyor). İkisi birden
gerekiyor: (1) aynı makinede derlenip kullanılan tulpar için kesin cevap,
(2) dağıtılan ikili başka bir makinede koşuyor olabileceği için.

### Added — TameEngine artık RELEASE'te indirilebilir

Editör bir Tulpar programı olduğu için pratikte **yayınlanmış değildi**:
derleyiciyi indiren biri onu kendisi derlemek zorundaydı. Artık her sürüme
`TameEngine-linux-x64.tar.gz` ve `TameEngine-macos-universal.tar.gz` olarak
giriyor — derleyici gerekmiyor, kurulum yok.

**Çıplak ikili neden yetmiyor:** editörün doku/ses/model gezginleri yolları
ÇALIŞMA DİZİNİNE göre globluyor (`examples/assets/dokular/*.png`,
`.../sesler/*.wav`, `varliklar/*.glb`) ve şablonlar aynı yolları kullanıyor.
Tek başına indirilen bir ikili açılır ama o listeler BOŞ çıkar ve şablonlar
dokusuz kurulur. Paket düzeni koruyor; OKUBENI kullanıcıya klasörün içinden
çalıştırmasını söylüyor. İçinde doku/ses/model paletleri ve üç örnek sahne var.

`tools/package_tameengine.sh` **kendi çıktısını denetliyor**: paletler dolu mu,
derleme artığı (`.o`/`.ll`) sızmış mı, ve Linux'ta ikili gerçekten penceresiz
açılıp zarifçe çıkıyor mu. Denetim düşerse paket ÜRETİLMİYOR — bozuk paket
kullanıcının eline geçmesin. (İlk denemede `TameEngine.o` sızmıştı; denetim
iğnelemeyle doğrulandı.) Paketleme **her koşumda** çalışıyor, yalnız
etiketlerde değil: yayın yolunun tek kez ve en kötü anda sınanması bu depoda
defalarca pahalıya patladı.

Yol boyunca `RELEASING.md`'nin varlık tablosu da düzeltildi — hâlâ 3.13.0'da
silinmiş Windows varlıklarını (`tulpar-windows-x64.exe`, Inno Setup
installer, MinGW DLL'leri) ve onların `objdump` denetimini listeliyordu.

## [v3.13.0] — 2026-09-01

**Tulpar bir oyun motoru ve görsel editör kazandı.** Bu sürüm iki büyük işi
birden taşıyor: `scene3d` 3B oyun motoru (Faz 6-13) ve onun içinde yaşayan
**TameEngine** sahne editörü — ikisi de **saf Tulpar**, yani dilin kendisiyle
yazılmış en büyük program artık dilin kendi deposunda. Yanına arcade'in üçüncü
mobil dalgası, Android/web hedefleri ve yayınlanan araçların ilk gerçek
denetimleri geliyor.

### Öne çıkanlar

**3B oyun motoru — `import "scene3d"`**
- Kamera (yörünge / birinci şahıs / takip), ışıklandırma, gölge haritalama,
  doku · gökyüzü · materyal.
- Oynanış, his ve dünya geometrisi: bölüm · düşman AI · mermi · can/hasar ·
  parçacık · rampa · dönük kutu (SAT) · kapsül sütun · kamera ışını.
- **Gerçek arazi**: yükseklik haritalı dünya, katman boyama (çim/toprak/kar,
  eğimde kaya), su yüzeyi ve kaldırma kuvveti, gündüz-gece döngüsü, prosedürel
  bulut ve yıldızlar.
- **Menü/UI katmanı**: başlangıç ekranı, duraklat, bölüm seçme, "Devam",
  ayarlar ekranı ve **ana ses seviyesi**.
- **A\* yol bulma** — kaçınmanın çözemediği şey; hem koddan hem sahneden
  erişilebiliyor. Izgara ihtiyaç anında kuruluyor, bölüm değişince geçersiz.
- **Konumsal ses**: mesafe sönümü + stereo yön (kameranın sağ ekseni hareket
  girdisiyle aynı ifadeden geliyor), bölge sesi, kural sesi.
- Tetikleyici bölgeler (kutu/küre, giriş/çıkış/içindeyken, tek atım),
  kalıcılık (rekor + bölüm ilerlemesi), gamepad, animasyon harmanlaması.
- **Ses tanısı**: motor çalarken uygulanan seviye/kaydırmayı ve çalma sayısını
  kaydediyor, `examples/scene3d_ses_testi.tpr` beş ses katmanını ayrı ayrı
  sürüyor — "ses gelmiyor" artık ayrıştırılabilir bir belirti.

**TameEngine — görsel sahne editörü**
- Unity/Unreal düzeni: yuvalara takılı, başlıktan sürüklenip taşınan paneller,
  yerleşim diske kalıcı; menü şeridi, konsol, ölçeklenebilir arayüz.
- **Tutamaklar**: taşı/ölçek eksen okları + döndürme halkası; bölgelerin de
  kendi tutamakları var ve varlıkla aynı jestlerden geçiyorlar.
- Seçim: tek tık · CTRL+tık · tümünü seç · **kutu (marquee) seçimi**; prefab,
  çoklu seçim, sağ tık bağlam menüsü.
- **Simetrik geri al ↔ yinele** — yapısal işler (bölüm ekle/sil) dahil.
- **Sahne denetimi**: "çalışıyor ama yanlış"ı söyleyen kurallar (ölü bölge,
  etiketsiz bölge, silinmiş kamera hedefi, bayat yol ızgarası...).
- Dosya: aç / farklı kaydet / geri yükle + **kurtarma dosyası**.
- Çok bölümlü sahne, oyun şablonları, kural düzenleyici — editörle artık
  "ekran" değil **oyun** yapılıyor.
- **Tarayıcıda çalışıyor** (`--target=web`).

**Sahne artık VERİ**
- JSON sahne biçimi + davranışlar + kurallar; `tulpar` sahneyi **okunabilir
  Tulpar koduna** çevirebiliyor (`sahne_kod3d`), ve üretilen kodun aynı sahneyi
  kurduğu her koşumda `diff` ile ölçülüyor.

**Mobil ve web**
- Android: paket kimliği oyun adından türüyor (iki oyun birbirini siliyordu),
  NDK araması Android Studio kurulumunu buluyor, derleme yolu artık her
  koşumda denetleniyor.
- Web: editör tarayıcıda çalışıyor; kaydın sessizce kaybolduğu hata kapandı.
- **Arcade üçüncü mobil dalga**: app kabuğu (Ayarlar/Duraklat/dil), juice,
  üç yeni oyun (launcher'da 13), full-stack Tulpar global skor tablosu,
  parçacık/sarsıntı efektleri, kalıcı rekorlar, ivmeölçer.

**Araçlar denetim altına alındı**
Yayınlanan araçların bütün testler yeşilken sessizce çürüdüğü ortaya çıktı ve
her biri için bir denetim yazıldı (`build.sh suites`):
- `tulpar fmt` **derlenmeyen kod üretiyordu** (üç ayrı bozulma: `i++` → `i + +`,
  `=>` → `= >`, blok yorumlarının içi).
- `tulpar doc` üç stdlib modülünü **hiç belgeleyemiyordu**.
- `tulpar typecheck` ayrıştırma hatasında **0 dönüyordu** (CI kapısı olarak kör).
- `wasm/dist` ve `android/dist` arşivleri bayatlayınca web/Android derlemeleri
  `undefined symbol` ile kırılıyordu — masaüstü yeşilken.
- Sahne **kod üretimi** bölge ve kural seslerini düşürüyordu; denetim
  göremiyordu çünkü denetim sahnesinde hiç bölge yoktu.
- `tulpar build` önbelleği **import edilen modül** değişikliklerini görmüyor,
  sessizce **bayat ikili** veriyordu.
- İki eşzamanlı `tulpar` sabit bir geçici yolu paylaşıyor, birbirinin ikilisini
  çalıştırabiliyordu.
- Ayrıca: LSP duman testi, paket yöneticisi denetimi, builtin tutarlılığı.

**Derleyici ve çalışma zamanı düzeltmeleri**
- Fonksiyon yereli aynı adlı **global'i eziyordu** (AOT codegen).
- Kapsam değişken tablosu **sessizce taşıyordu**; AOT fonksiyon tablosu 1024'te
  doluyordu.
- `typecheck` artık `import`'u takip ediyor — `lib/test.tpr`'deki `assert`'in
  **hiçbir zaman başarısız olmamasının** kök nedeni buydu.
- `%` operatörü, `chr()`, `float[] x = []` sözdizimi, `args()`.
- Çarpışmaya geniş faz: 200 varlıkta **15.4 ms → 1.12 ms**.

### ⚠️ Kırılma

- **Natif Windows desteği bırakıldı.** Windows'ta geliştirme artık **WSL**
  üzerinden, Linux yolunun aynısıyla — web ve Android hedefleri dahil her şey
  orada çalışıyor. `build.bat` / `build.ps1` / `run_tests.ps1` / Inno Setup
  installer ve `build-windows` CI işi kaldırıldı. Shim'lerdeki
  `PLATFORM_WINDOWS` dalları bilerek duruyor ama **bakımsız ve sınanmamış**.

  *Sürüm notu:* semver'e göre bir platformun düşürülmesi tartışmalı bir MINOR;
  dil/stdlib/ABI kırılması olmadığı için (Windows'ta derlenen kod aynı kod)
  MINOR olarak kesildi ve burada açıkça işaretlendi.

### Kapılar

59 test paketi · 52 örnek · 8 denetim — hepsi yeşil. `scene3d` motorunun
**653 testi pencere açmadan** koşuyor. Belgelerde geçen 197 API adının hepsi
motora karşı doğrulandı.

### Fixed — SAHNE DENETİMİ ses aygıtı olmayan makinede sahneyi haksız suçluyordu

Ses aygıtı yoksa (başsız CI, sessiz sunucu) **her** ses yüklemesi -1 döner.
Denetim bunu "ses dosyasi yuklenemedi" diye okuyordu — oysa dosyalar sağlam,
aygıt yoktu. Yani denetimin kendisi, bu sürümde belgelenen hatayı yapıyordu:
sessizliğin tek sebebi olduğunu varsaymak. Aynı kusur model denetiminde de
vardı (GL bağlamı yoksa her model -1 döner), tetiklenmemişti.

Sayım ikiye ayrıldı: **dosya diskte yok** = aygıttan bağımsız kesin kusur, her
zaman söyleniyor; **dosya var ama yüklenemedi** = ancak o türden en az bir şey
yüklenebiliyorsa (`_chk_kind_ok3`) söyleniyor. Karar saf bir fonksiyona alındı
(`_chk_asset_warn_n3`) ki küresel varlık kaydına dokunmadan sınanabilsin —
böylece regresyon testi **ses kartı olan makinede de** kırmızıya dönüyor.

Bilinçli kayıp: tek varlığı olan ve o varlığı bozuk olan sahne sessiz kalıyor
(o durumda iki sebep ayırt edilemiyor). Yanlış uyarı, uyarıyı görmezden gelmeyi
öğretir.

**Nasıl bulundu:** yerelde 654 testin hepsi yeşilken CI'da ikisi kırmızıydı ve
tek fark donanımdı. İki yan bulgu daha çıktı: (1) bir testin kayda yazdığı
sahte tutamak geri alınmıyor, sonraki testleri etkiliyordu — `scene3d_reset()`
varlık kaydını temizlemiyor, kaydı bozan test onu kendi geri almalı; (2) karar
fonksiyonunun `bool` parametresi TİPSİZDİ ve `== false` karşılaştırması farklı
tip etiketleri yüzünden sabit `false` oluyordu, yani fonksiyon her koşulda aynı
şeyi dönüyordu.

### Fixed — Android derleme denetimi ARŞİV yokluğunu kusur sanıyordu

Denetim NDK yokluğunu atlıyordu ama `android/dist` arşivlerinin yokluğunu
atlamıyordu. O arşivler gitignore'lu ve yerelde NDK ile üretiliyor — temiz bir
checkout'ta (yani CI'da) hiç yok. Sonuç: kodda hiçbir kusur yokken denetim
kırmızı dönüyordu. Artık ön koşul eksikliği atlanıyor, ama **sessiz değil**:
sebebiyle birlikte tek satır yazılıyor, yoksa "asla kırmızıya dönemeyen
denetim" tuzağına düşerdi.

### Fixed — CI'nın örnek koşumu bütçesi tükenmişti (çakışan zaman aşımı)

`./build.sh test` adımının 10 dakikalık bütçesi artık yetmiyordu ve bu bir
FLAKE'ti: **aynı ağacın iki ardışık koşumu sınırın iki yanına düştü** — biri
9dk46sn ile geçti (14 saniye pay), öteki zaman aşımına uğradı. Bütçeyi
koşucunun hız değişkenliği çevirebiliyorsa o bir koruma değil, kumar.

Ölçüldü: örnek sayısı 87 → **129** (2026-08-25'te `examples/en/` ikizleri ilk
kez koşuma girdi, küme kabaca ikiye katlandı) ve yeni `scene3d_*` / `tame3d_*`
örnekleri dosya başına çok daha ağır — her biri `lib/scene3d.tpr`'yi (~16 bin
satır) sıfırdan yeniden derliyor, çünkü önceden derlenmiş modül önbelleği yok.
Yerel referans: 16 çekirdek @5GHz'de 100 sn; 4 çekirdekli koşucu ~7× yavaş,
yani ~12 dk bekleniyor. Bütçe **25 dakikaya** çıkarıldı (~2× pay) — yavaş bir
koşucuyu soğuracak kadar geniş, gerçek bir takılmayı yakalayacak kadar dar.

Asıl çözüm önceden derlenmiş modül önbelleği: 30 scene3d örneği aynı
kütüphaneyi 30 kez derlemeyi bırakmalı. O gelene kadar bütçe dürüst tutuluyor.

### Fixed — başarısız pakette HANGİ testin düştüğü çıktıda görünmüyordu

`build.sh suites` başarısız pakette `grep -E 'FAIL|hata|error' | head -8`
basıyordu. Bir kütüphane stderr'e gürültü döktüğünde (ALSA'nın "ses aygıtı
yok" satırları) o gürültü `error` ile eşleşip **gerçek FAIL satırlarını dışarı
itiyordu** — CI kırmızı dönüyor ama hangi testin düştüğü hiç görünmüyordu.
`head`'in erken çıkması ayrıca grep'e SIGPIPE attırıp çıktıya "write error:
Broken pipe" satırları ekliyordu. Artık önce `FAIL` satırları basılıyor (awk
ile, SIGPIPE'sız); genel gürültü yalnız hiç FAIL satırı yoksa yedek olarak.

### Added — SES TANISI: "ses gelmiyor" artık ayrıştırılabilir bir belirti

"Oyundan ses gelmiyor" tek bir arıza değil, **en az beş** ayrı arızanın aynı
görünen belirtisi: ses aygıtı açılmadı · dosya bulunamadı · olay hiç olmadı ·
olay oldu ama ses çağrılmadı · ses çağrıldı ama seviye 0'dı. Bir tur boyunca
bütün penceresiz sondalar yeşildi — **ve hepsi doğruydu**; sondalar mekanizmayı
ölçüyordu, belirtinin sebebi mekanizmada değildi.

- Motor artık çalarken **UYGULANAN** değerleri kaydediyor: `ses_son_seviye3d()`,
  `ses_son_kaydirma3d()`, `ses_calma_sayisi3d()`. Üçü de "çalmadan ayrı"
  hesaplanıyor, yani ses aygıtı olmadan da sınanabiliyorlar.
- **`examples/scene3d_ses_testi.tpr`** (+ İngilizce ikizi): beş istasyon, beşi
  farklı ses, her katman ayrı — elle yükleme + konumsal · varlık kaydı +
  konumsal · bölgenin kendi sesi (kutu) · bölgenin kendi sesi (küre) ·
  konum**suz** düz çalma. `1..5` tuşları aynı sesleri bölgeye hiç girmeden
  çalıyor. 3 ve 4'te `calma=` sütunu bir kare gecikmeli ölçülüyor: motorun sesi
  gerçekten çağırıp çağırmadığı ayrı okunuyor. Hiçbir bölge tek atım değil ve
  her çalışta ekrana bildirim düşüyor.
- **Sonuç: beş katman da çalışıyordu.** Arena'da duyulmayan şey bozuk değildi —
  sesler kısa (`ates.wav` 0.14 sn, `altin.wav` 0.24 sn), zehir havuzu sesini
  yalnız giriş kenarında ve hasar parçacıklarının altında, bonus pedi ise tek
  atım olduğu için oturum başına bir kez çalıyor. Arıza değil, **ölçüm
  penceresi**. Ders: bir geri bildirimi doğrulatacaksan önce **tekrarlanabilir
  ve görülebilir** yap.
- Yeni testler: çalan sesin uygulanan seviyeyi/kaydırmayı kaydettiği, sayacın
  çalmadan artmadığı, ve **bölge sesinin gerçekten `sound3d`'yi çağırdığı**
  (kayda geçerli tutamak yazılarak penceresiz sınanabilir hâle geldi) —
  karşıtıyla birlikte: geçersiz tutamakta çalma atlanıyor ama konum yine
  hesaplanıyor.

### Fixed — KOD ÜRETİMİ bölge ve kural SESLERİNİ düşürüyordu

Aynı sahne üç biçimde yaşıyor — kaydet (JSON), yükle (JSON→sahne) ve **kod üret**
(JSON→`.tpr`) — ve üçünün alan listesi elle eşlenmiş. `scene_code3d()` bölgenin
**eylemini/miktarını ve sesini**, kuralın da **sesini** hiç yazmıyordu: JSON'da
var, üretilen kodda yok. Kaydet↔yükle gidiş-dönüşü yeşil olduğu için görünmedi;
kaybeden yalnız "koda dök" yolundan geçen kullanıcıydı.

Denklik denetimi vardı ama **göremiyordu**: denetim sahnesinde (`toplayici`)
hiç bölge yok, yani bölge kod üretiminin tamamı denetimsizdi.

- Emitter tamamlandı (`bolge_eylem3d` / `bolge_ses3d` / `kural_sesi3d`), bölge
  eylemleri için ayrı bir `_sc_zact_code3` çeviricisi eklendi — `ZACT_*` ile
  `ACT_*` ayrı sayı uzayları ve karıştırmak sessizce yanlış eylem yazardı.
- Denetim artık **iki sahne** koşuyor: demo + kapsamı kasten dolduran
  `tests/kod_uretimi_tam.scene.json` (kutu+küre bölge, eylem+miktar+ses, tek
  atım, kapalı bölge, sesli/sessiz kural). Üç bozmanın **ikisini yalnız yeni
  sahne** yakalıyor.

### Fixed — `tulpar build` BAYAT ikili veriyordu (import edilen modül değişince)

Önbellek yalnız **ana kaynağın** ve sürücü ikilisinin mtime'ına bakıyordu.
`import "lib/scene3d"` gibi **yerel** bir modülü düzeltip yeniden derlemek
`[AOT] Cache hit` alıyor ve **sessizce eski ikiliyi** bırakıyordu — belirti çok
yanıltıcı: *düzeltmen işe yaramamış görünüyor* ve yanlış yerde hata arıyorsun.
Bu, tam da bu turdaki kod üretimi iğnelemesini bozdu: üç bozmanın ikisi hiç
derlenmediği hâlde "yakalandı" göründü ve düzeltilmiş hâl bile kırmızı çıktı.

`newest_local_import_mtime()` (`src/main.cpp`) eklendi: kaynaktaki
`import "ad"` bildirimleri arka uçla **aynı sırayla** çözülüp (düz ad,
`ad.tpr`, `tulpar_modules/<ad>/<ad>.tpr`, `tulpar_modules/<ad>.tpr`)
özyinelemeli taranıyor. Gömülü stdlib adları diskte çözülmediği için sürücünün
mtime'ının kapsamında kalıyor. İki yönlü doğrulandı: modül değişince yeniden
derliyor, hiçbir şey değişmeyince hâlâ önbellekten dönüyor.

### Fixed — iki eşzamanlı `tulpar` birbirinin ikilisini çalıştırıyordu

`aot_compile_and_run_silent` derlediği programı **sabit** `/tmp/.tulpar_run`
yoluna yazıp çalıştırıp siliyordu. İki `tulpar` aynı anda koşunca biri
ötekinin ikilisini eziyor ve siliyor. Belirtinin iki yüzü var, ikincisi çok
daha kötü: (a) paket boş çıktıyla **FAIL** görünüyor (tek başına koşturunca
yeşil), (b) **sessizce yanlış program koşuyor** — enjeksiyonla ölçüldü: iki
farklı kaynak, iki süreç, **ikisi de aynı çıktıyı** bastı. Yani paket koşucusu
bir paketin yerine başka bir paketin sonucunu raporlayabilirdi. Yol artık
sürece özgü (`/tmp/.tulpar_run.<pid>`).

### Added — "testi var ama örneği yok" taraması: üç özellik daha gösteriliyor

Konumsal sesin başına gelen şey (yazılmış, testli, hiçbir örnekte yok) bir
kalıba işaret ediyordu; bütün manşet özellikler aynı gözle tarandı. **Beş
özelliğin hiç örneği yoktu**, üçü kapatıldı:

- **Bölge sesi** — `scene3d_arena`'nın zehir havuzu artık girişte ses
  çalıyor. Kanca YOK: ses bölgenin kendi alanı, sahne biçiminde taşınıyor ve
  editörden seçilebiliyor.
- **Kural sesi** — `examples/scenes/toplayici.scene.json` içindeki "topla" ve
  "kazan" kurallarına birer `"sound"` eklendi. **Tek satır veri, sıfır kod**:
  veri odaklı ses yolunun tam olarak gösterilmesi gereken hâli.
- **Yüzme / kaldırma kuvveti** — `scene3d_terrain`'de suyun üstünde yüzen bir
  sandık. Su zaten vardı ama üstünde duran hiçbir şey yoktu, yani kuvvet
  motorda yazılı olduğu hâlde görünmüyordu.

Kalan ikisi bilerek açık: **müzik** için depoda ses dosyası yok (binary varlık
eklemek ayrı bir karar) ve **nişan modu** arena'nın otomatik ateşiyle
çakışıyor.

Tarama bir YANLIŞ ALARM da üretti ve düzeltildi: animasyon harmanlaması
`scene3d_karakter`'de otomatik yoldan (`anim3d`) zaten gösteriliyor — tarama
yalnız elle klip seçme API'sini (`anim_set3d`) arıyordu. Genel bir "her API
bir örnekte geçsin" denetimi bilerek YAZILMADI: 286 özellik grubunun 197'si
"kapsanmamış" görünüyor (editör API'si, sorgular, JSON'dan sürülen
davranışlar) ve hep kırmızı bir denetim, kırmızıyı görmezden gelmeyi öğretir.

### Added — 3B örnekte SES: motorun ses yolu ilk kez gösteriliyor

Kullanıcı ses ayarını denemek isteyince "oyundan hiç ses gelmiyor" dedi.
Ölçüldü: `examples/scene3d_arena.tpr` içinde tek bir ses çağrısı **yok** —
ve daha kötüsü, **hiçbir** `scene3d_*` örneği ses çalmıyordu. Motorda kural
sesi, bölge sesi ve konumsal stereo ses yazılmış ve testliydi, `.wav`
varlıkları depoda duruyordu, ama hiçbiri bir örneğe bağlı değildi. Yani ses
ayarını deneyecek bir yer yoktu ve sessizlik bir gerileme gibi görünüyordu.

`scene3d_arena` (ve İngilizce ikizi) artık üç sesi **konumlu** çalıyor:
mermi isabeti (`vurus.wav`), bonus pedi (`altin.wav`) ve oyuncunun ölümü
(`kaybettin.wav`). `ses3d` mesafeye göre kısıyor ve kamera eksenine göre
sağa/sola yaslıyor — sağdaki düşmanı vurmak sağ kulakta duyuluyor. Ses aygıtı
yokken yükleme -1 dönüyor ve çalma sessizce atlanıyor, yani penceresiz test
koşumu AYNI yoldan geçiyor (ayrı bir dal yok).

**Ders: bir özelliğin testi varsa ama örneği yoksa, kullanıcı için var
değildir.** Konumsal ses 2026-08-25'te "geldi" diye kaydedilmişti.

### Added — `ses_yukle` / `ses_cal` / `ses_durdur` (TR ikizleri)

`load_sound`/`play_sound`/`stop_sound`'un Türkçe karşılığı yoktu: çift dilli
API sözünün ortasında, Türkçe yazılmış bir örnek ses yüklerken İngilizce ada
düşüyordu.

### Fixed — ilk açılışta iki "Failed to open text file" uyarısı

Ses seviyesi anahtarı yokken raylib her okuma denemesinde WARNING basıyor ve
`kayit_ac3d` açıkken bu okuma her açılışta İKİ kez oluyor (bir kez üst
düzeyde, bir kez pencereden sonra — Android'de dosya erişimi pencereye bağlı,
bu ayrım bilerek). Ses ayarına hiç dokunmamış kullanıcı her başlangıçta iki
uyarı görüyordu. Anahtar yoksa varsayılan artık bir kez yazılıyor: ilk
açılışta bir uyarı, sonraki açılışlarda sıfır.

### Added — paket yöneticisi denetimi (`tests/pkg_audit.sh`)

`tulpar pkg` kullanıcının PROJE DİZİNİNE yazıyor (`tulpar.toml`,
`tulpar_modules/`) ve denetimsiz yüzeylerin sonuncusuydu. **Ölçüm sonucu:
sağlam** — LSP'de olduğu gibi burada da düzeltilecek hata değil, korunacak
çalışan bir yüzey vardı: `init` → `add name@path:../dir` → `install` zinciri
paketi vendor'luyor, vendor edilen paket gerçekten `import` edilip
çalışıyor (`kare(7)` → 49), `list`/`remove` toml'u doğru düzenliyor, olmayan
yol sıfırdan farklı dönüyor ve ulaşılamayan registry asılmadan net konuşuyor
("connect failed" / "dns failed", çıkış 1).

Denetimin asıl iddiası "dosya kopyalandı" değil, **vendor edilenin import
edilebilmesi** — kopyalamak yetmez, çözümleme yolunda da görünmeli. Ayrıca
hata yollarının sıfırdan farklı döndüğü sınanıyor: hatayı basıp 0 dönmek bu
depoda görülmüş bir sınıf (`tulpar typecheck` aynısını yapıyordu) ve
`pkg install && build` zincirini sessizce bozardı. Bozma denendi (olmayan
yolda `return 1` → `continue`) ve denetim kızardı. ~0.1 sn.

Yol üstünde iki bayat belge düzeltildi: `path:` dışındaki bağımlılıklar
"TODO" diye yazılıydı, oysa `url:` ve registry yolu kodda var.

### Fixed — `tulpar doc` üç stdlib modülünü HİÇ belgeleyemiyordu

Belge üreteci kodgen hatasında her şeyi atıp hiçbir şey basmıyordu. Sonuç:
`lib/router.tpr`, `lib/middleware.tpr` ve `lib/http_utils.tpr` için çıktı
**boştu** — bu üç modül kardeş modüllerin sembollerine bakıyor
(`_router_port`, `_request`, `json_response`) ve tek başlarına derlenmiyor,
oysa birlikte import edildiklerinde tamamen geçerliler.

Belge çıkarmak **bildirimlere** bakar, derlemenin başarısına değil. Üstelik
indeks zaten kodgen'den bağımsız kuruluyordu (`aot_check_and_index` onu
koşulsuz inşa ediyor) — `doc` yalnız atıyordu. Ayrım artık net: **ayrıştırma**
hatası belgeyi engelliyor (indeks güvenilmez), **kodgen** hatası stderr'e bir
uyarı basıyor ve belge bildirimlerden üretiliyor. `lib/router.tpr` artık 19
fonksiyonu docstring'leriyle belgeliyor.

### Added — belge denetimi (`tests/doc_audit.sh`)

`build.sh suites` içinde ~5 sn: 112 dosyanın her biri için `doc` çıkış 0
veriyor ve çıktı boş değil; ayrıca **ayrışmayan** bir dosyanın hâlâ hata
verdiği sınanıyor — "her zaman 0 dön" biçiminde bir düzeltme denetimi işe
yaramaz hâle getirirdi. İki bozma da denendi (kodgen hatasında yine at;
ayrışma hatasında da 0 dön) ve ikisi de yakalandı.

### Added — LSP duman testi (`tests/lsp_audit.py`)

`tulpar --lsp` editör eklentisinin dayandığı yüzey ve hiçbir otomasyonda
yoktu: bozulsa derleyici de 59 süit de yeşil kalır, yalnız editörde tamamlama
ve hover **sessizce** ölürdü. Bugün denetimsiz kalan yüzeylerden ikisi (web
arşivleri, `tulpar fmt`) gerçekten kırık çıkmıştı; bu, üçüncüsü kırılmadan
önce yakalansın diye.

Ölçüm sonucu: **LSP sağlam.** hover doğru imzayı veriyor, definition bildirim
satırını gösteriyor, references bildirim+kullanımı buluyor, completion 384 öğe
dönüyor, signatureHelp parantez içinde çalışıp aktif parametreyi izliyor
(0 → 1), rename iki noktayı birden değiştiriyor, bozuk kodda 2 tanı
üretiyor ve `shutdown`/`exit` temiz kapanıyor. Yani düzeltilecek hata değil,
korunacak çalışan bir yüzey vardı.

Denetimin çekirdeği **"ilan et ↔ uygula"**: `initialize` hangi `*Provider`
yeteneğini bildiriyorsa o metot gerçekten çağrılıp anlamlı cevap verdiği
sınanıyor — ilan edip uygulamamak editörde "hiçbir şey olmuyor" demek ve tek
bir log satırı bile üretmiyor. ~0.03 sn, `build.sh suites` içinde. Bozma
denendi (hover işleyicisi kapatıldı) ve denetim kızardı.

Yan not: ilk yazımda imleç sütunlarını elle yazmıştım, sonra örnek metni
kısaltınca aynı sütun parantezin içine düştü ve denetim sunucuyu değil kendi
aritmetiğini kızarttı. Konumlar artık metinden hesaplanıyor.

### Fixed — `tulpar fmt` DERLENMEYEN kod üretiyordu (üç ayrı bozulma)

`tulpar fmt --write` kullanıcının kaynak dosyasının üstüne yazıyor, yani
buradaki bir hata doğrudan veri kaybı. Biçimlendiricinin hiçbir otomasyonu
yoktu ve üç bozulma birden hayatta kalmıştı — üçü de aynı kökten, karakter
düzeyinde çalışan bir yazıcının iki karakterli belirteçleri tanımaması:

- **`i++` → `i + +`.** Depoda 84 dosya `++`/`--` kullanıyor; hepsi
  biçimlendirildiğinde ayrışmaz hâle geliyordu.
- **`=>` → `= >`.** `match` ifadesi olan her dosya bozuluyordu.
- **`/*` → `/ *`.** Blok yorum diye bir kavram yoktu: sınırlar bölünüyor,
  yorumun İÇİNDEKİ düzyazı kod gibi dolgulanıyordu. Blok yorum satırları
  artık **olduğu gibi** kopyalanıyor — içeride hizalanmış tablo/ASCII şema
  olabilir ve onu "düzeltmek" biçimlendiricinin işi değil. Dizgi içindeki
  `/*` yorum açmıyor (bu da sınandı).

### Fixed — `tulpar typecheck` ayrıştırma hatasında 0 dönüyordu

Sözdizimi bozuk bir dosya tanıyı basıp **"ok"** alıyor ve çıkış kodu 0
oluyordu, yani `tulpar typecheck`i kapı olarak kullanan bir CI ayrıştırma
hatalarına kördü — biçimlendiricinin ürettiği bozuk kodu yakalayabilecek tek
denetim de buydu. Sebep: **parser hatadan kurtuluyor**, tanıyı basıp kısmi
bir AST döndürüyor ve istisna atmıyor; `try/catch` + `!ast` denetimi bunu
göremiyor. Sayaç zaten vardı (`parser_get_error_count`, tam bu iş için
belgelenmiş, typeinfer ön-geçişi de okuyordu) — eksik olan yalnız bu komuttu.

### Added — biçimlendirici denetimi (`tests/fmt_audit.sh`)

`build.sh suites` artık her `examples/`, `examples/en/` ve `lib/` dosyası için
üç şeyi ölçüyor (~2 sn, 141 dosya): fmt çalışıyor, **idempotent**
(fmt∘fmt = fmt — değilse kaydet-biçimlendir döngüsünde dosya sonsuza kadar
değişir), ve çıktı **hâlâ ayrışıyor**. Bozma denendi ve denetim kızardı.
Ayrıca altı örnekte formatlanmış hâlin ÇALIŞMA çıktısı da karşılaştırıldı:
beşi birebir aynı, altıncısında tek fark zaman ölçen satırlar.

### Fixed — ANDROID: paket kimliği artık oyun adından türüyor (iki oyun birbirini siliyordu)

`tulpar.toml` yazmayan her oyun `dev.tulparlang.game` paket kimliğini
alıyordu. Sonuç: cihazda ikinci Tulpar oyununu kurmak **birincisini siliyor**
— aynı kimlik, Android için aynı uygulama demek — ve bunu söyleyen hiçbir şey
yok. tulpar.toml ile kimlik zaten sabitlenebiliyordu, ama varsayılan yol
(hızlı bir `tulpar build --target=android oyun.tpr` çağrısı) sessizce
çakışıyordu.

Kimlik artık **çıktı adından** türüyor: `dev.tulparlang.<ad>`. Temizleme
kuralları aapt2'nin kabul ettiği paket parçasını üretiyor ve dördü de gerçek
derlemeyle sınandı: geçersiz karakterler `_` olur (`my-game v2` →
`my_game_v2`), rakamla başlayan ada `g` öneki gelir (`3boyut` → `g3boyut`),
Java anahtar sözcüğü `_` ile biter (`class` → `class_`), her şey elenirse
`game`'e düşer (`___`). `tulpar.toml`'daki `package` yine her şeyi eziyor —
ve **yayınlanmış bir oyunda orada sabitlenmeli**, çünkü çıktı adını
değiştirmek kimliği değiştirir: cihazdaki kurulum güncellenmez, yanına ikinci
kopya kurulur.

Android derleme denetimi bunu her koşumda ölçüyor (manifest'te
`package="dev.tulparlang.tulparsmoke"` aranıyor); sabit varsayılana dönen
bozma denendi ve denetim kızardı. Zincirin tamamı doğrulandı: iki farklı oyun
farklı kimlik alıyor, toml ezmesi çalışıyor, aapt2 alt çizgili paketi kabul
ediyor (18 MB imzalı APK üretildi).

### Added — ANDROID DERLEME DENETİMİ: hedefin çalıştığı artık her koşumda ölçülüyor

Bugünkü iki kırık (bayat arşivler, NDK aramasının Android Studio kurulumunu
görmemesi) ortak bir boşluğa işaret ediyordu: **Android derleme yolunu hiçbir
şey denetlemiyordu.** Hedef "Temmuz'da emülatörde doğrulandı" diye duruyordu;
arada masaüstü build'i, 59 süit ve 47 örnek boyunca her şey yeşil kaldı,
çünkü hiçbiri o hedefi derlemiyor.

`build.sh suites` artık NDK varsa bir scene3d oyununu Android'e derliyor ve
iki ABI'nin `.so`'su + manifest üretildiğini sınıyor (~36 sn). scene3d
seçildi çünkü tame'i de içeriyor — tek derleme iki arşivi birden kapsıyor.
NDK yoksa **atlanıyor** (dist denetimindeki aynı gerekçe: NDK'sı olmayan
geliştiriciyi kırmızıya boğmak yanlış). `TULPAR_NO_ANDROID_SMOKE=1` kapatır.

Denetimin kendi üç yolu da sınandı: NDK yokken atlıyor (sahte HOME ile),
arşivler yokken kızarıyor (android/dist geçici olarak kenara alındı — link
kopuyor, `.so` üretilmiyor), normalde yeşil. Ölçüm sırasında bir sınamamın
geçersiz olduğu da çıktı: `TULPAR_ANDROID_LIB_DIR` arama yolunu DEĞİŞTİRMİYOR,
EKLİYOR — boş bir dizin göstermek link'i bozmuyor.

### Fixed — WEB HEDEFİ KIRIKTI: önceden derlenmiş arşivler sessizce çürüyor

`wasm/dist` ve `android/dist` gitignored ve elle tazeleniyor. Yeni bir
`aot_tm_*` binding'i eklemek arşivi anında bayat yapıyor ve **o hedefin her
derlemesi `undefined symbol` ile ölüyor** — ama masaüstü build'i, 59 süit ve
tüm örnekler yeşil kalıyor, çünkü hiçbiri o hedefi derlemiyor.

Ölçüldü: `wasm/dist` beş gündür bayattı ve scene3d'nin **her** web derlemesi
altı eksik sembolde patlıyordu (`tm_window_resizable`, `tm_fullscreen`,
`tm_is_fullscreen`, `tm_maximize`, `tm_window_resized`, `tm_master_volume`).
`android/dist`'te eksik sayısı **31**. Arşivler tazelendi; web hedefi
(`scene3d_collector` ve editörün kendisi) yeniden derleniyor.

Asıl düzeltme uyarının kendisinde. `build.sh suites` zaten "arsiv BAYAT"
diyordu ve doğru diyordu — ama "olabilir" diyordu, "kırık" demiyordu, ve
sarı bir "olabilir" satırı birkaç koşumda gürültüye dönüşüyor (bu satırı
yazan da dahil kimse okumadı). Yeni `tests/dist_archive_audit.py` builtin
tablosunu okuyup arşivde **eksik sembolleri adıyla** sayıyor:
- Arşiv **yoksa** atlanıyor — o hedef kullanılmıyor demektir ve emsdk'sı
  olmayan bir geliştiriciyi kırmızıya boğmak yanlış olur.
- Arşiv **varsa ve eksikse**: web'de HATA (emsdk depoda vendored, yani her
  geliştirici tazeleyebilir), Android'de UYARI (NDK vendored değil —
  düzeltilemeyen bir kırmızı, kırmızıyı görmezden gelmeyi öğretir; bu
  denetimin kapatmaya çalıştığı hatanın ta kendisi).

Zaman damgası denetimi yedek yola indi: yalnız python3 yokken koşuyor. Aynı
arşiv için iki ayrı sarı satır basmak uyarıyı yine gürültüye çevirirdi.

CLAUDE.md'deki "5 noktalı binding" yönergesine altıncı adım eklendi: tame
builtin'i eklediysen arşivleri de tazele.

**Android arşivleri de tazelendi ve yol üstünde ikinci bir kusur çıktı:** NDK
araması iki yerde yazılıydı — sürücüde (`aot_pipeline.cpp`, derlemeyi yapan)
ve betikte (`build_tame_android.sh`, arşivleri üreten) — ve ikisi de yalnız
`~/Android/android-ndk-*`'a (tek başına indirilen NDK) bakıyordu. Android
Studio ise NDK'yı SDK'nın içine, `~/Android/Sdk/ndk/<sürüm>` altına kuruyor.
Sonuç: makinede çalışır bir NDK dururken hem betik hem sürücü "NDK
bulunamadı" diyordu. İkisi de artık `$ANDROID_HOME/ndk`, `$ANDROID_SDK_ROOT/
ndk`, `~/Android/Sdk/ndk`, `~/Library/Android/sdk/ndk` ve
`~/Android/android-ndk-*` yollarına bakıyor; sürüm sırası sözlük sırası değil
(düz karşılaştırma "9.x"i "30.x"in üstüne koyuyordu) ve seçilen aday
`llvm-ar` ile doğrulanıyor. Denetim ayrışmayı da sınıyor: aynı kural iki
dosyada yazılıysa aynı olduklarını ölçmek gerekiyor.

Android hedefi uçtan uca doğrulandı: `scene3d_collector` iki ABI'ye derlendi,
`package_apk.sh` imzalı bir APK üretti (24 MB).

### Added — SAHNE DENETİMİ: iki sessiz durum daha görünür oldu

**Yol bulma açık ama katı duvar yok.** `nav_build3d` duvarsız sahnede erken
dönüyor (haklı olarak: her hücre açık olurdu ve `chase3d` düz çizgiyi zaten
bedavaya buluyor), ama sonuç şu: editörde "duvarlari dolas" anahtarını
açıyorsun, hiçbir şey değişmiyor ve sebebi hiçbir yerde yazmıyor. Denetim
artık söylüyor. "Katı" şartı da önemli — katı olmayan duvar bir dekor, ne
yolu keser ne ızgaraya girer.

**Öteki bölümlerde oyuncu denetimi.** Denetim yalnız YAŞAYAN bölümü
görüyordu; çok bölümlü bir sahnede geri kalanlar hiç bakılmadan kalıyordu.
3. bölümde oyuncu yoksa bunu ancak oraya geçince fark ediyorsun — ya da hiç
fark etmeyip oyunu öyle yayınlıyorsun. Saklanan bölümlerin JSON'u zaten elde,
yüklemeden bakmak yetiyor. Yaşayan bölüm **atlanıyor**: saklanan kopyası
bayat olabilir (`_ed_level_store3` henüz çalışmamış olabilir) ve zaten canlı
denetleniyor — atlamasaydı, bir oyuncuyu silip henüz saklamamış kullanıcıya
olmayan bir sorun bağırırdı.

2 regresyon testi (646 → 648) ve 6 bozma denemesi. Biri kaçtı ve öğreticiydi:
"yaşayan bölümü atla" korumasını silen bozma yakalanmadı, çünkü testte
saklanan kopya canlı sahneyle aynıydı — yani iki kez bakmak da aynı cevabı
veriyordu. Korumanın var olma sebebi olan BAYAT kopya durumu kurulunca
yakalandı.

### Added — MOTOR: A* yol bulma artık SAHNEDEN de erişilebilir

`chase_path3d` motorun en iyi düşman AI'ıydı ama yalnız **elle yazılan
koddan** erişilebiliyordu: editörün ürettiği `kovala` davranışı düz
kovalamaya düşüyor ve U biçimli tuzaktan çıkamıyordu. Yani editörle oyun
yapan biri motorun en iyi parçasını kullanamıyordu.

Ayrı bir davranış türü açılmadı; `kovala`'ya bir **bayrak** eklendi
(`Bh3.c`). İş aynı — "en yakın hedefi kovala" — ve yalnız gezinme stratejisi
değişiyor; ayrı tür, hedef bulma ve menzil mantığını ikinci kez yazmak
olurdu. Bayrak motorun kendi kararını da yansıtıyor: `chase3d` varsayılan
kalıyor, A* opt-in (her çağrıda ızgara taraması demek ve çoğu oyunun ihtiyacı
yok). Biçimde `"path": 1` ve yalnız açıkken yazılıyor. Editörde anahtar:
**"duz git" / "duvarlari dolas"**.

**Izgara tembel kuruluyor** — ilk yol bulma isteğinde, dağıtımın içinde.
Kurulmasaydı `chase_path3d` sessizce düz kovalamaya düşerdi: editördeki
anahtar açık görünür, hiçbir şey yapmazdı. Düz kovalama ızgara kurmuyor
(opt-in kararı bunu gerektiriyor) ve elle kurulmuş bir ızgara ezilmiyor.
**Bölüm değişimi ızgarayı geçersiz kılıyor**; kılmasaydı 2. bölümün düşmanı
1. bölümün labirentini dolaşırdı — duvarlar başka yerde, yol saçma, hata yok.

Izgaranın statik olması artık **sessiz değil**: sahne denetimi hareketli
duvar ile yol bulma birlikteyken uyarıyor. Uyarı yalnız DUVAR hareketliyse
çıkıyor — devriye gezen düşman ızgarayı bozmuyor ve ona uyarmak uyarıyı
gürültüye çevirirdi.

7 regresyon testi (639 → 646) ve 12 bozma denemesi. Ayırt edici test mevcut
A* testinin desenini izliyor: aynı cep sahnesi, aynı süre, tek fark davranışın
bayrağı — düz kovalama takılmak, yol bulan varmak ZORUNDA. Bir bozma kaçtı
(etiket denetimini silmek): testte hareket eden tek şey duvardı, yani
"devriye gezen düşman uyarı sebebi değil" durumu hiç kurulmamıştı.

### Added — MOTOR: ayarlar ekranı ve ANA ses seviyesi (`tm_master_volume`)

Motorda ana ses seviyesi **yoktu**: yalnız müzik başına `music_volume` vardı,
yani yayınlanmış bir oyunda sesi kısmanın yolu yoktu. Yeni tame binding'i
`tm_master_volume` (sarmalayıcılar `master_volume`/`ana_ses`) ses ve müziğin
ikisini birden ölçekliyor; müzik başına ayar onun üstüne biniyor, yani oyun
kendi karışımını kurup üstünden tek düğmeyle kısabiliyor.

Seviye **ses aygıtı açılmadan önce de** ayarlanabiliyor: aygıt ilk ses
yüklendiğinde açılıyor, doğrudan `SetMasterVolume` çağırmak `setup` içinde
yapılan ayarı sessizce düşürürdü. Değer C tarafında saklanıyor ve aygıt
açılınca uygulanıyor. Seviye ayarlamak aygıtı AÇMAK için bir sebep değil —
headless'ta açılamaz ve hata basardı.

Duraklat menüsüne **Ayarlar** girdi (Devam / Yeniden / Ayarlar / Çıkış).
Başlık ekranında değil: dikey liste en çok dört düğme taşıyor ve başlık zaten
dördünü kullanabiliyor; duraklat da oyunun her yerinden bir tuş uzakta.
Ayarlar ekranı tek satır — motorun gerçekten sahip olduğu tek ayar ses
seviyesi; dil sistem yerelinden geliyor ve FPS'i motor sürmüyor, onları
listelemek çalışmayan düğme demek olurdu. "Geri" duraklata dönüyor, oyuna
değil. Diske yazmak opt-in (`kayit_ac3d`), kaydın geri kalanıyla aynı kural.

Yol üstünde bir tuzak yakalandı: duraklat dağıtıcısı **konuma** göre
çalışıyordu ve araya "Ayarlar" girince "Çıkış"ı sessizce ayarlara bağladı —
mevcut bir regresyon testi kızardı. Duraklat da başlık gibi TÜRE göre
dağıtılıyor artık. Dahası, tür sabitleri konumlarla çakışmasın diye kaydırıldı
(`_PB_* = 10..13`, `_TB_* = 20..23`): 0,1,2,3 iken eşleme birim fonksiyondu ve
dağıtıcıyı `a - 1`'e çeviren bir bozma hiçbir şeyi bozmadan **kaçıyordu** —
soyutlama sırayı değiştiren ilk düzenlemeye kadar yalnız kâğıt üstündeydi.

7 regresyon testi (632 → 639) ve 9 bozma denemesi. Biri kaçtı (yukarıdaki
dejenere eşleme), bir tanesi de önceki bozma turunun diske bıraktığı artığı
okuyup yanlış yere kızardı — ikisi de [[Tuzaklar]]'a yazıldı.

### Added — MOTOR: bölüm seçme ekranı ve "Devam" (kayıt sistemi sözünü tutuyor)

Kayıt sistemi bitirilen bölümleri **zaten** diske yazıyordu
(`_s3_mark_level_done`) ve kaldığın yeri **zaten** hesaplıyordu
(`unlocked_level3d`) — ama hiçbir yer o cevabı sormuyordu: fonksiyon yalnız
testlerden çağrılıyordu ve beş bölüm bitiren oyuncu ertesi gün yine 1.
bölümden başlıyordu. "Bölüm ilerlemesi kalıcı" sözü tutulmuyordu.

Başlangıç ekranı artık **Başla / [Devam (Bölüm N)] / [Bölümler] / Çıkış**.
Köşeli parantezliler koşullu: **Devam** yalnız gerçekten ilerleme varsa
("Devam (Bölüm 1)" ile "Başla" aynı şeydir ve iki düğme olarak durmaları
olmayan bir soru sordururdu), **Bölümler** yalnız çok bölümlü VE kayıt açık
sahnede (kayıt yoksa hiçbir bölüm açılmaz, ekran çıkmaz olurdu).

Dağıtım **konuma göre değil TÜRE göre** (`_s3_title_kind3`): liste duruma göre
uzayıp kısalıyor, sabit eşleme araya bir düğme girdiğinde sessizce yanlış işi
yaptırırdı — menü şeridinde tam olarak bu yaşanmıştı. ESC de sabit bir sayıya
değil "son düğme"ye gidiyor.

Bölüm ızgarasında **kilitli bölüm çiziliyor ama seçilemiyor**: gizlemek "kaç
bölüm var" bilgisini de götürürdü, seçilebilir yapmak oyunu atlanabilir
kılardı. Açıklık kuralı tek yerde ve `unlocked_level3d`'den geliyor — yani
kesintisiz: 3 bitip 2 bitmediyse 3 açılmıyor. Seçim **ertelenmiş geçiş**
kuruyor (`goto_level3d`), oyun içindeki bölüm değişimiyle aynı yol, ve
`goto_level3d` "bitti" işaretlemiyor — seçmek ilerlemeyi uydurmuyor.

İki yan düzeltme yol üstünde çıktı. Dikey düğme listesinin adımı sabit 0.15'ti
ve dördüncü düğme ekranın **tam alt kenarına** dayanıyordu (0.44 + 3×0.15 +
0.11 = 1.00, sıfır boşluk); adım artık tavandan türüyor. Izgaranın hücre boyu
da sabitti ve ekranda kaydırma olmadığı için ~25 bölümden sonra alt sıra
görünmez oluyordu; boy artık sığmaya göre küçülüyor ve ızgara tanımlı bir
bandın içinde ortalanıyor.

Örnek: `examples/scene3d_arena.tpr` (üç bölüm + `kayit_ac3d`) ikinci açılışta
iki düğmeyi de gösteriyor.

9 regresyon testi (623 → 632) ve 17 bozma denemesi. Üçü ilk turda kaçtı, üçü
de testin kendi kurulumundandı: yerleşim testi tek ölçekte koşuyordu (taşma
ancak 25 bölümde görülüyor), iki koşullu bir kuralın sınanmayan koşulu zaten
sağlanmıyordu, ve `_lvlN` ile `_lvl_js3` karışmıştı. Üçü de [[Tuzaklar]]'a
yazıldı.

### Fixed/Added — EDİTÖR: yazılan sayı geri alınabiliyor, bölge varlıkla aynı jestlerden geçiyor

**Sayı alanına YAZILAN değer geri alınamıyordu.** Alanın iki düzenleme yolu
var; sürükleme jestin başında bir kez işaret bırakıyordu, yazma **hiç**
bırakmıyordu. Belirti sinsi: CTRL+Z çalışıyor gibi görünür ama bir ÖNCEKİ işi
geri alır, yazdığın değer geçmişte hiç yer almadan kaybolur. Yazma artık
`_g_num_commit3`'ten geçiyor ve işaret yalnız değer gerçekten değiştiyse
bırakılıyor (aynı sayıyı yazmak 40'lık yığını boş adımlarla doldurup geri
alma tuşunu işe yaramaz hâle getirirdi). ESC iptal, oradan geçmiyor.

**Bölge artık varlıkla aynı jestlerden geçiyor.** Tutamaklar geldikten sonra
kalan farklar kapandı: bölge **tutulup sürükleniyor** (zemin düzleminde,
kavrama ofsetiyle), oklar **Y'yi ittiriyor** (eskiden XZ veriyordu ve
gerekçesi "bölgede tutamak yok"tu — o gerekçe düştü), **CTRL+D ile
çoğaltılıyor** (+ panelde düğme).

Kavrama ofseti artık **tek fonksiyonda** (`_ed_grab_offset3` /
`_ed_drag_point3`): iki kopya, birinde düzeltilen bir hatanın ötekinde
yaşaması demekti. Testi gidiş-dönüşten — tutup hiç kıpırdamadan sürükleme
noktasını okumak cismin merkezini vermeli. Bölgenin **klavye yolu da tek
kapıdan** geçiyor: eski kopya kendi `0.1` tabanını taşıyor ve ızgaraya hiç
oturmuyordu, yani aynı bölgeyi klavyeyle ittirmek ile tutamakla çekmek farklı
yerlere koyuyordu.

Çoğaltmanın alan listesi `_ed_zone_delete3`'inkiyle **aynı** olmak zorunda
(biri alan eklenip öteki unutulursa silme kaydırır, çoğaltma düşürür — ikisi
de sessiz), ve test listeyi kopyalamıyor: silme fonksiyonunun **kaynağından**
okuyup çoğaltmada arıyor. Üyelik kayıtları kopyalanmıyor — onlar bölgenin
tanımı değil, "şu an içeride kim var" durumu.

9 regresyon testi (614 → 623) ve 21 bozma denemesi, hepsi doğru testi
kızarttı.

### Added — EDİTÖR: bölge tutamakları, kutu seçimi, sürükleme hayaleti

Üç ayrı boşluk, tek ortak tema: **jest var ama görünmüyordu.**

**Bölgenin de tutamakları var.** Varlığın üç dönüşümünün de tutamağı vardı,
bölgenin hiçbirinin yoktu — oysa lav çukuru ya da kazanma bölgesi tam olarak
gözle yerleştirilen şey. TAŞI ve ÖLÇEK kipleri artık seçili bölgede de aynı
okları çiziyor; oklar **varlıkla aynı fonksiyondan** geliyor, ayrı bir kopya
değil. DÖNDÜR kipinde bölgede tutamak **yok**: bölgenin yaw'ı yok (biçimde de
içerik testinde de eksen hizalı kutu), halka hiçbir şey yapmayan bir tutamak
olurdu. Küre bölgede hangi ok çekilirse çekilsin **yarıçap** değişiyor —
kürenin tek ölçüsü var ve eksene göre üç sayı yazmak hiçbir şeyi
kıpırdatmazdı. Boy bir ızgara adımının altına inmiyor (ters yüz bir kutu HİÇ
tetiklenmez ve bunu söyleyen bir şey yok); kelepçe tek yerde, sayı alanı da
tutamak da oradan geçiyor.

**Kutu seçimi.** Üç dönüşüm de seçimin tamamını işliyor, yani darboğaz seçimi
KURMAK'tı: tek tık ile "tümünü seç" arasında hiçbir şey yoktu. Boş bir yere
basıp sürüklemek artık kutu açıyor; CTRL basılıysa küme korunup üstüne
ekleniyor (CTRL+tıkın kuralı). Kutu **boşluktan** başlıyor çünkü cismin
üstünde başlayan sürükleme onu taşımak demek; eşiğin altı hâlâ sade tıklama.
Seçim **merkeze** bakıyor — kutuya değen her şeyi almak kocaman bir zemini
her seçime katardı. Bunun için dünya→ekran yansıtması geldi ve `_ed_ray3`'ün
**tersi** olarak, tek bir kamera tabanından türetildi; testi beklentiyi
bağımsız yoldan alıyor (ekran noktası → ışın → dünya → geri yansıtma aynı
piksele düşmeli). Kameranın arkasındaki nokta yansıtılamıyor.

**Sürükleme hayaleti — ve önizlemedeki bir yalan.** Panel sürüklerken imlecin
altında artık panelin hayaleti (başlık şeridi + gövde) duruyor. Asıl düzeltme
vurgulanan alan: ekranın kabaca üçte biri boyanıyordu ve bu **yanlıştı** —
yuvada zaten panel varsa gelen panel üçte biri değil payına düşeni alır,
üstelik yuva genişliği kullanıcının çektiği sınıra bağlı. Önizleme artık
sonucun **kendi fonksiyonundan** çıkıyor: model geçici olarak hedefe
kuruluyor, `_dk_rect3` okunuyor, model geri alınıyor. Geri koymak (yuva **ve**
pay) testle korunuyor — bir tek kare atlasa panel bırakılmadan taşınmış olur
ve "geçersiz bölgeye bırak = iptal" sözü sessizce bozulurdu.

Kısayol listesi (H) kutu seçimini de sayıyor: yazmayan bir jest, olmayan bir
jesttir.

21 regresyon testi (593 → 614) ve 30 bozma denemesi; üçü ilk turda kaçtı ve
üçü de testin kendi kurulumundandı — kameranın arkasındaki cisim listenin
sonundaydı (bir önceki cismin değerlerini miras alıyordu), önizleme testi
döngünün sonunda ölçüyordu (son çağrı panelin kendi yuvasınaydı) ve adil-pay
adımı varsayılan yerleşimde zaten fark yaratmıyordu. Üçü de [[Tuzaklar]]'a
yazıldı.

### Fixed — EDİTÖR: yineleme (CTRL+Y) yapısal işi geri getirmiyor, sahneyi siliyordu

"Bölüm ekle → CTRL+Z → CTRL+Y" ölçüldü: bölüm geri gelmiyor ve üstüne 1.
bölümün içeriği de gidiyordu. Hiçbir hata yok, hiçbir uyarı yok — yalnız
boşalmış bir sahne.

Kök neden geri alma ile yinelemenin **takas ettiği** durumun biçiminde:
görüntüler iki biçimde olabiliyor (tek bölümün içeriği `scene_json3d`, ya da
bölüm yapısının da sahibi olan tam belge `scene_json_levels3d`), ama
`ed_undo3d`/`ed_redo3d` yığına bıraktıkları KARŞI durumu her zaman tek bölüm
olarak saklıyordu. Yapısal bir görüntüyü uygularken bıraktığımız durum da
yapısaldır: yineleme yığınına o an açık olan BOŞ bölümün içeriği giriyor,
yineleme onu geri gelen sahnenin ÜSTÜNE yazıyordu.

Kural artık tek yerde ve **yığının tepesindeki etiket** söylüyor
(`_ed_karsi_bicim3`). Etiketin İŞARETİ biçimi, BÜYÜKLÜĞÜ bölümü taşıyor
(`_ed_snap_tag3`/`_ed_snap_lvl3`) — yani "+ BOLUM EKLE"yi geri alan kullanıcı
çalıştığı bölümde kalıyor, 1. bölüme düşmüyor. Tam belge yakalanmadan önce
yaşayan bölüm diziye yazılıyor (`_ed_level_store3`), yoksa yineleme
götürdüğünden azını geri getiriyordu.

Yol üstünde ikinci bir hata: yeni yardımcı, var olan bir `_ed_capture3()` ile
**aynı adı** taşıyordu — Tulpar bunu sessizce derliyor ve biri ölü kalıyor.
Süitteki `t_no_duplicate_function_names` adı vererek yakaladı.

Altı regresyon testi (`tests/scene3d_engine.test.tpr`, 588 → 593) ve altı
bozma denemesi; kural testi, karşı görüntünün biçimini sabite çevirmeyi de
yakalıyor.

### Added — sahne artık VERİ: JSON sahne biçimi + davranışlar + kurallar

Bir sahne buraya kadar yalnız KOD olarak vardı: `setup()` içinde elle yazılmış
`spawn3(...)` çağrıları. Bu, motoru kullanmanın tek yolunu "önce Tulpar öğren"
yapıyordu ve konumları gözle ayarlamak imkânsızdı — sayıyı tahmin et, derle,
bak, düzelt. Görsel bir editörün ön koşulu sahnenin veri olması.

**Sahne biçimi.** `scene_load3d`/`sahne_yukle3d`, `scene_file3d`, `scene_json3d`,
`scene_save3d`, `find3d`/`bul3d`. Anahtarlar İngilizce ve tek yazımlı: API'de
TR+EN ikizler var ama bir VERİ biçiminde iki yazım belirsizlik üretir ve
ayrıştırıcıyı ikiye katlar.

Kendi sayı yazıcısı var (`_sc_num3`): `toString(120.0)` `"1.2e+02"` veriyor —
JSON bunu kabul eder ama üretilen Tulpar kodu etmez, insan da okumaz. 3
ondalıkta yuvarlamak gidiş-dönüşü ayrıca DURAĞAN yapıyor.

Gidiş-dönüş testi gerçek bir hata buldu: `camera_orbit(d,h)` `_cam_dist`'e
yörünge YARIÇAPINI (`sqrt(d²+h²)`) yazıyor, geçilen yatay mesafeyi değil. Ham
değeri kaydeden serileştirici her tur kamerayı biraz daha geri itiyordu
(16 → 18.87 → 21.35). Ters dönüşüm tam: `r²-h² = d²`.

**Davranışlar** — `move`, `chase`, `patrol`, `spin`, `bob`, `shoot`. Hepsi
motorda ZATEN var olan işlevlerin üstüne biniyor; yeni fizik yazılmadı, yalnız
veriden sürülüyor. Böylece davranışla kurulmuş oyun ile elle yazılmış oyun aynı
kodu koşturuyor. KOD VERİYİ EZER: davranışlar `update()`ten önce işliyor.

**Kurallar** — `{"on":"hit","a":"player","b":"item","do":"collect","n":50}` ve
`{"on":"cleared","tag":"item","do":"win"}`. Tek dağıtıcı mevcut `on_hit3d`'nin
üstüne biniyor, kurallar için ikinci bir çarpışma taraması yok.

`examples/scene3d_data_game.tpr` + `examples/scenes/toplayici.scene.json`: tek
satır oynanış kodu içermeyen, oynanabilir bir oyun.

### Added — 3B örneklerin İngilizce ikizleri (+ `examples/en/` artık test ediliyor)

`examples/en/` altında arcade oyunlarının ikizleri vardı, 3B'nin yoktu. On beş
dosya eklendi: sekiz `scene3d_*` (arena, camera, character, collector,
data_game, editor, export, terrain) ve yedi `tame3d_*`.

Bu iş sırada başka bir boşluk buldu: **`examples/en/` hiç test edilmiyordu.**
Örnek koşucusu yalnız `examples/*.tpr` üzerinde geziyordu, yani ikizler
kaynaktan ayrışsa — yeniden adlandırılmış bir API, kaldırılmış bir builtin —
kimse görmezdi. Hepsi artık compile-only olarak koşuyor; ayrışmanın belirtisi
zaten "derlenmiyor" oluyor.

İkizleri yazarken İngilizce API adlarının bir kısmı yanlış tahmin edildi
(`zone3d`, `self3`, `title3d`…). Ölçüm düzeltti: hepsi VAR, yalnız başka
yazımla (`trigger3d`, `me3d`, `menu3d`). Yani iki dilli API sözü tutulmuş
durumda; eksik olan yalnız ikiz örneklerdi.

### Fixed — builtin denetimindeki 47 boşluğun hepsi kapandı

**Kırık vaatler (7).** `values`, `toBool`, `toUpper`, `toLower`, `clock`,
`socket_recv`, `socket_select` typeinfer tablosunda VARDI ama codegen'de
yoktu: çağıran "'values' adında bir fonksiyon bulunamadı" alıyordu. Kırık bir
vaat, imzasızlıktan kötüdür.

Dördü uygulandı: `values(o)` (`keys` ile AYNI sırada, yani `keys(o)[i]` ile
`values(o)[i]` eşleşiyor), `toBool(v)` (doğruluk kuralı `if` koşuluyla aynı —
ayrı bir kural uydurmak sessiz bir ayrışma yaratırdı), `toUpper`/`toLower`
(`upper`/`lower` takma adları; ad doğal ve insanlar onu yazıyor).

Üçü tablodan çıkarıldı: `clock` (karşılığı zaten `time_ms`/`timestamp`),
`socket_recv` (gerçek ad `socket_receive`), `socket_select` (karşılığı
`socket_poll` — o da imzasızdı, aynı anda imzalandı ve dönüşü DİZİ, int
değil).

**Denetimsiz 40.** Tabloda olmayan bir builtin yalnız argümanları denetimsiz
bırakmıyor: çağrı VOID sayılıyor, o yüzden sonucun kullanıldığı her satır da
atlanıyor. Kırkı da imzalandı.

Dönüş tipleri okundu VE çalıştırılıp `isInt/isFloat/...` ile doğrulandı. İki
sürpriz çıktı, ikisi de tahminle yanlış yazılırdı:
- `min`/`max` **her zaman float** döndürüyor, int argümanlarda bile.
- `path_match` bool değil, `{matched, params}` JSON'u döndürüyor — router'ın
  yol eşleyicisi, bir yüklem değil.

En keskin yakalama `join`: argüman sırası ayırıcı-ÖNCE (`join("-", xs)`),
Python'daki `xs.join(sep)` refleksinin tersi. Ters yazmak hiçbir uyarı
üretmiyordu.

Denetim bu sırada 16 eksik LSP girdisi de buldu (`join`, `repeat`, `is*`
ailesi, tarih yardımcıları); onlar da eklendi.

`KNOWN_GAPS` artık **boş**: imzasız yeni bir builtin denetimi kırmızıya
çevirir.

### Added — `float[] x = []` sözdizimi

Ölçüm, kaydedilmiş şikâyeti düzeltti: tipli diziler dilde ZATEN vardı
(`arrayFloat`, `diziOndalık`, `arrayInt`, …). Eksik olan yalnız köşeli ayraç
YAZIMIydı — C, Java, Go ve TypeScript'ten gelen herkesin ilk deneyeceği biçim,
ve `float[] x = []` ayrıştırma hatası veriyordu.

`parse_type` artık taban tipten sonra `[]` soneklerini tüketiyor. `[`
görülmezse taban tip olduğu gibi dönüyor, yani mevcut hiçbir bildirim
etkilenmiyor. `int[][]` gibi iç içe biçimler düz `array`'e düşüyor: motorun
iç içe dizi için ayrı bir eleman tipi yok ve yanlış bir eleman tipi
uydurmaktansa tipsiz kalmak doğru.

İki yazımın AYNI tipe çözüldüğü bir typeinfer fixture'ıyla ölçülüyor. Bunu
çalışma zamanı süiti GÖREMEZ — diziler her iki yazımda da kutulu, program
ikisinde de çalışır — yani `int[]`'in sessizce tipsiz `array`'e düşmesi
hiçbir belirti vermeden bütün typecheck kazancını götürürdü. Nitekim tam o
bozma denendiğinde çalışma zamanı süiti yeşil kaldı, hatayı yalnız fixture
yakaladı.

Yeni süit: `tests/typed_array_syntax.test.tpr` + typeinfer `fail/09`,
`pass/08`.

### Fixed — fonksiyon referansı yanlış yeri gösteriyordu

Ölçüm, beklenenden farklı bir gerçek gösterdi: bir fonksiyon referansı çalışma
zamanında fonksiyonun ADIDIR (bir string) — `f + 0` yazınca `"selam0"` çıkması
bunun kanıtı. Yani `int f = selam; call(f)` **çalışıyor**; bozuk olan TANI idi.

typecheck bildirilen `int`'i doğru sayıyor, hatayı bir satır sonra `call(f)`
üzerinde "Argument 1 of 'call': expected str, got int" diye veriyordu — masum
olan `call`'ı gösteren bir mesaj. Artık bildirimin (ve atamanın) kendisi
işaretleniyor, çare adıyla söyleniyor (`var` kullan), ve sembol GERÇEKTE
tuttuğu tiple kaydediliyor ki ardından yanıltıcı ikinci hata gelmesin.

Asıl kazanç başka yerde: fonksiyon adı artık `str` olarak çıkarıldığı için
`sayi_al(selam)` gibi bir çağrı yakalanıyor. Eskiden SESSİZDİ — çalışma
zamanında string nesnesi üzerinde ham işaretçi aritmetiği yapıp çöp
üretiyordu (ölçüldü: `140276196302865`).

### Changed — typeinfer fixture'ları artık MESAJI da denetliyor

`tests/typeinfer/fail/*.tpr` içine `// EXPECT: <parça>` satırları konabiliyor;
her parça çıktıda geçmek zorunda. Yalnız çıkış koduna bakmak yetmiyordu ve bu
varsayım değil ölçüm: fonksiyon referansı tanısını kasten bozan iki deneme,
YANLIŞ ama yine de sıfırdan farklı çıkış veren bir hata sayesinde
fixture'lardan kaçtı. Reddedilmiş olmak, DOĞRU sebeple reddedilmiş olmak
demek değil.

### Fixed — `int` PARAMETREYE geçen `bool` gövdede hâlâ bool'du

`func f(int x)` çağrılırken `f(true)` yazılınca değer gövdeye **bool etiketiyle**
ulaşıyordu. Aritmetik yol bunu zorluyor (`x + 10` doğru sonuç veriyor), o yüzden
hata görünmedi; görünen yer karşılaştırma: çalışma zamanı ÖNCE tip etiketine
bakıyor, yani `x == 1` **her zaman false** oluyordu.

`lib/test.tpr`'daki `assert`'in sessiz no-op olması tam bu boşlukta doğmuştu ve
boşluk hâlâ açıktı — o hata yalnız typecheck tarafında kapatılmıştı, codegen
tarafında değil.

Çağrılan tarafın parametre önsözü artık bildirimle AYNI yardımcıyı çağırıyor
(`llvm_coerce_bool_tag_to_int`, `llvm_values.cpp`). Çağıran tarafta değil
ÇAĞRILAN tarafta: orada tek bir yer var ve doğrudan çağrı, `call()` ile dinamik
gönderim ve modül-takma-adlı çağrılar hepsi oradan geçiyor.

typecheck'in çağrı sınırındaki reddi de kalktı — kural codegen'in ESKİ
davranışını yansıtmak için yazılmıştı ve artık provably çalışan bir şeyi
reddediyordu. `tests/typeinfer/fail/06` bu çifti "kötü argüman" örneği olarak
kullanıyordu; fixture'ın asıl koruduğu şey içe aktarılmış imzaların
denetlenmesi olduğu için örnek `str`→`int`'e çevrildi (hiçbir şey string'i
int'e çevirmiyor), amacı korunarak.

TİPSİZ parametrede bool bool kalıyor: dönüşüm `int` BİLDİRİLDİĞİ için oluyor,
her yerde değil.

Yeni süit: `tests/bool_to_int_arg.test.tpr` (7 test) + `typeinfer/pass/06`.

### Fixed — bir typeinfer fixture'ı YEREL AYARA bağlıydı

`fail/07`'nin `EXPECT:` satırları tanı mesajının TÜRKÇE hâline göre
yazılmıştı. Mesaj `tr_en` üzerinden geçiyor ve dil `LC_ALL`/`LC_MESSAGES`/
`LANG`'a bakıyor, dolayısıyla fixture Türkçe yerel ayarlı bir makinede yeşil,
CI'da (İngilizce) kırmızıydı. Varsayım değil, ölçüm: CI tam olarak böyle
düştü.

`tests/typeinfer/run.sh` artık `LC_ALL=C` sabitliyor ve EXPECT satırları
İngilizce. Bozma ile sınandı: sabitleme kaldırılıp Türkçe yerel ayarda
koşulunca fixture yine kırmızıya dönüyor.

Bu sırada CLAUDE.md'de bir belge hatası çıktı: dosya `TULPAR_LANG=tr` /
`TULPAR_LANG=en` diye bir geçersiz kılma anlatıyordu ve **böyle bir değişken
kaynakta hiç yok**. Doğrusu standart POSIX yolu (`LC_ALL` / `LC_MESSAGES` /
`LANG`); düzeltildi.

### Fixed — `packages/` testleri CI'da bağlanamıyordu (yerelde görünmüyordu)

AOT bağlayıcısının arşiv arama yolları ÇALIŞMA DİZİNİNE göre üretiliyordu
(`./build-linux`). `packages/<ad>` altındaki testler oradan koşmak ZORUNDA —
paketin kendi `import "<ad>"`i çalışma dizinine göre çözülüyor — ve o dizinden
bakınca yol `packages/<ad>/build-linux` oluyor, yani yok. Sonuç:
"libtulpar_runtime.a mevcut mu?" deyip düşmek.

**Geliştirici makinesinde görünmüyordu**, çünkü `build.sh` arşivi depo köküne
kopyalıyor ve exe dizini önce aranıyor. CI ise `build.sh` ile değil doğrudan
`cmake` ile derliyor, dolayısıyla o kopya hiç oluşmuyor — ve orada kırmızıya
döndü. Yerelde birebir tekrar üretildi: kökteki arşivler kaldırılınca aynı
hata çıkıyor.

Adaylar artık hem çalışma dizinine hem EXE DİZİNİNE göre üretiliyor, yani
bağlama hangi dizinden çalışıldığından bağımsız.

### Added — SAHNE DENETİMİ: sessiz hatalar artık görünür

Veriyle kurulan bir oyunun hataları SESSİZDİR. Kazanma şartı olmayan sahne
çalışır ama bitmez. Hiç düşman bulunmayan bir etikete "bunlar bitince
kazandın" demek oyunu daha başlamadan kazandırır. Sahnede olmayan bir etiketi
kovalayan düşman hiç kımıldamaz. Hiçbiri hata mesajı üretmez — oyun "çalışır",
sadece oynanmaz.

Editör artık sahneyi denetliyor: durum çubuğunda uyarı sayacı, dünya panelinde
liste. Denetlenenler:
- oyuncu yok
- oyuncuda hareket davranışı yok (tuşlar işlemez)
- kazanma şartı yok (oyun bitirilemez)
- bir kural sahnede bulunmayan bir etikete bakıyor
- "şu bitince kazandın" kuralı ama o etiketten hiç yok (anında biter)
- kovalama/ateş davranışı sahnede olmayan bir hedefi gösteriyor
- düşman/eşya var ama hiçbir kurala girmiyor (zararsızlar / toplanamazlar)

MERMİ özel: sahneye konmaz, ateş davranışından çalışma zamanında doğar. Doğru
soru "mermi var mı?" değil "mermi ÜRETEN bir şey var mı?" — böylece ateş
davranışı olmadan konmuş, hiç ateşlenmeyecek bir mermi kuralı hâlâ
yakalanıyor.

UYARI, hata değil: yarım kalmış bir sahne geçerli bir ara adımdır ve editör
insanı durdurmamalı.

Denetim her kare değil, sahne DEĞİŞTİĞİNDE koşuyor — tarama varlık × kural ×
davranış geziyor. `_ed_dirty3` bir bayrak (0/1) olduğu için iki ardışık
düzenlemeyi ayırt edemezdi; ayrı bir sürüm sayacı eklendi.

Bu denetimler bir süre YALNIZ TESTLERDE yaşıyordu; asıl ihtiyaç duyan kişi
editördeki insan. Her denetim İKİ YÖNLÜ sınanıyor: bozuk sahnede uyarı
çıkmalı, sağlam sahnede çıkmamalı — hep uyaran bir denetim, hiç uyarmayan
kadar işe yaramaz.

### Added — OYUN ŞABLONLARI: tek tıkla oynanabilir bir oyun

"Yeni sahne" bomboş bir dünya açıyordu ve inceleyicide yalnız "secili varlik
yok" yazıyordu — yani editörün EN ÇOK görülen ilk ekranı boştu. Yeni gelen
kişi, oyunun hangi parçalardan yapıldığını hiç görmeden boşluğa bakıyordu.

Seçim yokken inceleyici artık **OYUN ŞABLONLARI** gösteriyor: `TOPLAYICI`,
`ARENA (nisanci)`, `PLATFORM`. Her biri TAM OYNANABİLİR bir sahne kuruyor —
oyuncu, zemin, duvarlar, davranışlar, kurallar ve kazanma şartı. "Oynat"a
basınca oyun çalışıyor. Öğrenme yolu da bu: çalışan bir şeyi kurcalamak, boş
sayfayı doldurmaktan çok daha kolay.

Yıkıcı bir işlem ama ONAY SORULMUYOR: `ed_mark3d` geri-al noktası bırakıyor,
CTRL+Z eski sahneyi geri getiriyor. Editörün geri kalanı da kipsiz; buraya bir
modal pencere yabancı olurdu. (Geri-alın gerçekten çalıştığı ayrıca test
ediliyor — çalışmazsa kullanıcı sahnesini geri alınamaz şekilde kaybederdi.)

Testler "birkaç cisim kondu" değil **"oynanabilir mi"** diye soruyor: oyuncu
var mı, canı var mı, kazanma şartı var mı, davranış var mı, ve en sinsisi —
her kuralın dokunduğu etiketin sahnede karşılığı var mı. Kuralı olan ama o
etikette hiç varlık bulunmayan bir sahne sessizdir: kural hiç ateşlenmez ya
da (kazanma kuralıysa) oyun ANINDA kazanılmış sayılır.

Yapısal denetim tek başına yetmiyor, çünkü kural bağlı görünüp de
ateşlenmeyebilir; toplayıcı için oyuncu bir altının üstüne taşınıp çarpışma
sürülüyor ve skorun gerçekten arttığı ölçülüyor.

Bu test yazılırken bir incelik çıktı: arena şablonu mermi-düşman kuralı
içeriyor ama sahnede MERMİ YOK — mermiler ateş davranışından çalışma
zamanında doğuyor. Doğru soru "mermi var mı?" değil "mermi ÜRETEN bir şey var
mı?" oldu; böylece ateş davranışı olmadan konmuş (hiç ateşlenmeyecek) bir
mermi kuralı hâlâ yakalanıyor.

### Added — ÇOK BÖLÜMLÜ SAHNE: editörle artık "ekran" değil OYUN yapılıyor

Sahne biçimi tek bir bölüm anlatıyordu: bir dosya = bir ekran. Motorda
`level3d(n, fn)` vardı ama bir FONKSİYON istiyordu, yani bölümler yalnız KOD
ile yazılabiliyordu — editörle yapılan bir oyun ilk ekranda bitiyordu.

Yeni `"levels"` anahtarı. **Ne paylaşılır, ne bölüme aittir:** dünya
(gökyüzü, sis, zemin, yerçekimi, kamera) ve şablonlar paylaşılır; varlıklar,
bölgeler ve kurallar bölüme aittir. Gökyüzünü her bölümde tekrar yazmak
dosyayı şişirir ve iki bölümün sessizce farklı görünmesine yol açar — asıl
değişen şey sahnenin İÇİDİR.

Tek bölümlü dosyalar AYNEN çalışıyor ve yeni anahtarı ALMIYOR: `"levels"`
yalnız birden çok bölüm varken yazılıyor, yoksa var olan her sahne dosyası
gereksizce değişirdi.

**Editörde:** hiyerarşinin üstünde bölüm şeridi — `◀ BOLUM 2/3 ▶` ve
`+ bolum` / `sil`. Tek bölümlü bir sahnede "+ BOLUM EKLE" sahneyi çok
bölümlüye ÇEVİRİYOR (yaşayan sahne 1. bölüm oluyor, kaybolmuyor).

En kritik davranış: **bölüm değiştirmek yapılan işi kaybetmez.** Yaşayan
sahne, geçmeden/kaydetmeden/oynatmadan önce diziye geri yazılıyor. Sessiz
kayıp bu editörde daha önce bir kez gerçekten yaşandı (oynanmış hâl dosyaya
yazılmıştı), o yüzden açıkça sınanıyor.

"Oynat" her zaman BİRİNCİ bölümden başlıyor: editörde 3. bölümdeyken oynatmak
3. bölümü test etmek gibi görünür ama oyunun başlangıcı hiç denenmemiş olurdu.

Bölüm silinince numaralar 1..N olarak YENİDEN kuruluyor. Delik kalsaydı
`bolum_gec3d` boşluğa düşer, oyuncu kazanmak yerine BOŞ bir sahneye inerdi —
ve bu sessiz olurdu. İki test bozması bu yolları ilk yazımda ıskalamıştı;
testler ölçülerek ayırt edici hâle getirildi.

Son bölüm silinmiyor: bölümsüz oyun yok.

Örnek: `examples/scenes/iki_bolum.scene.json` (motorla üretildi, elle JSON
yazılmadı) — `./data_game_desktop examples/scenes/iki_bolum.scene.json` ile
oynanıyor. `scene3d_data_game.tpr` artık sahne yolunu komut satırından alıyor
ve HUD'da bölüm sayacını gösteriyor.

### Changed — EDİTÖR: davranış parametreleri artık etiketli ve TAM

Davranış paneli iki **isimsiz** sayı kutusu gösteriyordu. Hangisinin hız
hangisinin menzil olduğu yalnız kaynağa bakınca anlaşılıyordu ve türden türe
değişiyordu — devriyede tek kutu HIZDI, ötekilerde ilk parametre. Panel
oynanışı yazmaya değil tahmin etmeye zorluyordu.

Dahası, gösterilmeyen parametreler hiç düzenlenemiyordu: **devriyenin uçları**,
**atışın ömrü ve menzili**, **kovalamanın hedef etiketi**. Bunları değiştirmek
için sahneyi elle JSON'dan düzenlemek gerekiyordu — yani editörün var olma
sebebine aykırı.

Artık her tür kendi etiketli alanlarını gösteriyor ve **tüm** parametreleri
kapsıyor; hedef etiketi de panelden döndürülüyor.

İki sütunlu yerleşim denendi ve ÖLÇÜMLE elendi: okunur bir etiket
("yukseklik", "mermi hizi") genişlik istiyor ve iki etiket + iki alan 280
piksellik inceleyiciye sığmıyordu (340 gerekiyordu). Etiketleri kısaltmak
çözüm değil — panelin var olma sebebi "bu sayı ne?" sorusunu bitirmek.
Parametre başına tek satır: her zaman sığıyor, panel zaten kaydırılıyor.

Yol boyunca üç şey daha çıktı:
- **Eski yerleşim testi VACUOUS'a dönmüştü.** `_ed_bhw3` yerleşim değişince
  ölü kaldı ve testi var olmayan bir şeyi doğruluyordu. Fonksiyon silindi,
  test gerçek yerleşime bağlandı (her ölçekte sığma dahil).
- **Widget kimlik adımı aralığı daraltıyordu.** Blok başına 6 widget × adım
  12, taban 20000'de kalsaydı 84. davranış KURAL satırlarına (21000+)
  çarpardı. Taban 30000'e taşındı.
- **Kimlik testi sabitleri TEKRAR EDİYORDU**, kaynaktan okumuyordu: adım 3'e
  düşürüldüğünde bloklar birbirine bindiği hâlde test yeşil kaldı (ölçüldü).
  Taban/adım/kullanılan-widget artık `_ed_bh_idbase3/idstep3/idused3`'ten
  okunuyor ve aynı bozma kırmızıya dönüyor.

### Added — A* yol bulma (kaçınmanın çözemediği şey)

`chase3d`in kaçınması TEK engeli çözüyor: duvara değince bir yana bağlanıp
kayıyor. Labirenti çözmüyor — çıkmaz bir koridora giren düşman orada kalıyor,
çünkü yerel bir karar küresel bir yolu bulamaz.

`nav_build3d(hucre, pay)` duvarlardan doluluk ızgarası kuruyor,
`chase_path3d` A* ile onu izliyor. Saf Tulpar; C tarafına dokunmuyor.

`chase3d` VARSAYILAN kalıyor. A* her çağrıda ızgara taraması demek, çoğu
oyunun ihtiyacı yok (arenada düz kovalama daha "aç gözlü" ve doğal duruyor)
ve varsayılanı değiştirmek yayınlanmış oyunların düşman davranışını haber
vermeden değiştirirdi. Izgara yoksa ya da yol bulunamazsa `chase3d`e
düşülüyor — bilinen davranış, sessiz bir durma değil.

Köşe kesme yasak: çaprazda iki ortogonal komşudan biri kapalıysa geçilmiyor.
Geçilseydi yol duvarın köşesinden sızar, gövdesi olan ajan oraya sığmaz ve
takılırdı — üstelik A* "yol buldum" dediği için sessiz bir hata olurdu.

Yazarken üç gerçek hata çıktı ve **üçü de sessizdi** (hiçbiri hata mesajı
üretmiyordu, belirti "düşman kımıldamıyor"du):
1. Izgara yalnız duvarlardan kuruluyordu, oysa ajanlar duvarların dışında —
   başlangıç hücresi ızgara dışına düşüyor ve A* hiç aramadan "yol yok" diyordu.
2. Kenar payı `pad`i saymıyordu; şişirilmiş duvar ızgara kenarına dayanıp
   cebi mühürlüyordu.
3. `scene3d_reset` nav durumunu temizlemiyordu — yeni sahne ESKİ duvarların
   ızgarasını kullanıyordu (aynı sınıf: `_slope_lim3`, parçacık ayarları).

Testler AYIRT EDİCİ olmak zorunda: aynı sahnede düz kovalama BAŞARISIZ, A*
BAŞARILI. Ölçüt "koşum boyunca ulaşılan en yakın mesafe" — son mesafe
yanıltıcıydı, çünkü iki katı gövde temas edince birbirini itip birlikte
sürükleniyor, yani A* vardıktan SONRA mesafe yeniden açılıyor.

Örnek: `examples/scene3d_labirent.tpr` — Y tuşu A*'ı açıp kapatıyor.

### Fixed — çarpışma O(n²)'den çıktı; ve asıl darboğaz çarpışma değilmiş

TODO "~800 entity üstüne çıkılmadıkça getirisi yok" diyordu. Ölçüm bunu
çürüttü: gerçek eşik ~300, çünkü 400 entity'de kare **15.9 ms** sürüyor ve
60 fps bütçesi (16.7 ms) zaten aşılıyor.

Ölçüm ayrıca darboğazın nerede OLMADIĞINI gösterdi. Uniform ızgarayı yazıp
çarpışma taramalarına uyguladım ve tablo **hiç değişmedi**. Sebep:
`_ramp_floor3`. Zemin sorgusu entity başına BÜTÜN entity'leri geziyor ve her
adımda bir `Ent3` struct kopyası alıyordu; fizik onu entity başına bir kez
çağırdığı için maliyet n² idi ve ÇARPIŞMADA değildi.

**1. Rampa dizini** (kare başına bir kez kurulan, O(n)). `_s3_physics` tek
başına, ms/kare:

| entity | önce | sonra |
|---|---|---|
| 100 | 0.99 | 0.17 |
| 400 | 15.94 | 0.66 |
| 800 | 69.43 | 1.28 |
| 1600 | 470.39 | 2.55 |

Dizin bir ÜST KÜME: ölmüş ya da slot'u yeniden kullanılmış girdiler kalabilir
ve `_ramp_floor3` her girdide `alive`/`shape` denetimini yine yapar. Böylece
dizini `kill3d` ile senkron tutma zorunluluğu yok — senkronu kaçırmak sessiz
bir hata olurdu, üst küme olmak değil.

**2. Uniform ızgara** (sarmalı, 64×64, kare damgalı kovalar) beş taramaya
uygulandı: duvar çözümü, hareketli-hareketli, mermi-duvar, kanca taraması,
veri-kural taraması. `_s3_physics` + `_s3_collision` birlikte, kancalı:

| entity | önce | sonra |
|---|---|---|
| 100 | 1.22 | 0.49 |
| 200 | 4.23 | 1.27 |
| 400 | 15.55 | 3.14 |
| 800 | 59.96 | 8.92 |

Hücre kenarı = en büyük kapsayan küre ÇAPI. Bu seçim 3×3 taramasını KORUMALI
yapıyor: çakışan iki cismin merkez mesafesi yarıçapları toplamını aşamaz, o
da bir hücre kenarını — yani en fazla komşu hücrededirler. Izgara sarmalı, o
yüzden dünya ne kadar büyük olursa olsun kova sayısı sabit; sarma yalnız uzak
cisimleri aynı kovaya düşürebilir ve bu fazladan bir dar-faz sorgusudur,
kaçırma değil.

Doğruluk KABA KUVVETLE karşılaştırılıyor — hem kanca hem veri-kural yolu
için. Hızlı ve yanlış bir geniş faz, yavaş ve doğru olandan kötüdür:
kaçırılan çarpışma sessizdir (oyuncu duvardan geçer, mermi düşmanı deler) ve
hiçbir hata mesajı çıkmaz. Kural yolunun iddiası SAYIM değil KÜME üzerinden
kurulu, çünkü `ACT_COLLECT` ötekini öldürdüğü için çağrı sayısı sıraya bağlı;
ölen eşya kümesi ise sıradan bağımsız.

### Fixed — rampa artık gerçek bir kama mesh'i (12 kademeli kutu değil)

raylib'de kama primitifi yok, o yüzden rampa yerel +Z boyunca 12 kademeli
kutu olarak çiziliyordu. Fizik analitik eğimi kullandığı için yürüyüş
pürüzsüzdü — merdiven yalnız GÖRÜNTÜDEYDİ, ama oradaydı.

Mesh'i artık tame kuruyor (`gen_wedge` / `tm3_gen` kind 7). Kutu gibi
ortalanmış ve eğim tanımı `_ramp_h3` ile birebir aynı; ayrışsalar görünen
rampa ile basılan rampa farklı yerlerde olurdu.

**Sarma yönü elle sıralanmıyor.** Her üçgen, kendisine verilen normale göre
köşe sırasını düzeltiyor. Sebebi ölçülebilirlik: bu mesh'i gözle doğrulamak
pencere açmayı gerektirir (depoda yasak) ve ters sarılmış bir yüz arkayüz
ayıklamasıyla sessizce GÖRÜNMEZ olur — yani hata "hata yok" gibi durur.

Denetim `tests/wedge_mesh_check.py` ile yapılıyor (`build.sh suites` içinde)
ve üçgen listesini C KAYNAĞINDAN okuyor, kopyasını tutmuyor: kopya tutsaydı C
değişince denetim eski hâli doğrulamaya devam ederdi. Üç şeyi ölçüyor — sarma
yönü, katının kapalı olması, eğimin fizikle aynı tanımda olması.

Denetim ilk yazımında eğim normalini KENDİSİ TÜRETİYORDU, kaynaktan
okumuyordu; o yüzden normali düz yukarı yapan bozma ondan kaçtı (üç bozmadan
yalnız ikisi yakalanmıştı). Normal de artık kaynaktan okunuyor.

Pencere yokken (headless test) mesh üretilemiyor ve çizim eski kademeli yola
düşüyor — motorun penceresiz sınanabilirliği korunuyor.

### Added — parçacıklarda dönme ve doku atlası

Parçacıklar tek boy DÜZ bir dörtgendi: yirmi tanesi de birbirinin aynısı
duruyordu, çünkü hepsi aynı anda aynı şekilde sönüyordu.

`tm3_billboard_pro` döndürülebilir ve atlas kareli billboard çiziyor,
`tm3_atlas_grid` bir dokuyu cols×rows ızgara olarak işaretliyor. Izgara
ÇİZİM ÇAĞRISININ değil DOKUNUN özelliği — her karede söylenseydi 12
argümanlık bir builtin gerekirdi (tame tavanı 8) ve aynı bilgi her çağrıda
tekrarlanırdı.

Dönme merkezi dörtgenin ORTASI; köşe olsaydı döndürme parçacığı kendi
konumundan kaydırırdı, yani dönme aynı zamanda yer değiştirme olurdu.

Parçacıklar `parcacik_doku3d(doku, sutun, satir)` ile flipbook oynatıyor:
ömür ilerledikçe atlas karesi ilerliyor ve son karede KALIYOR. Sarsaydı
patlama ölürken yeniden başlardı. Atlas olmadan aynı resim yalnız küçülüyor,
DEĞİŞMİYOR — duman/patlama sayfalarının varlık sebebi bu.

**Dönme varsayılan KAPALI.** Dokusuz parçacık dolu bir karedir ve dolu kare
dönünce silueti de döner (kare↔baklava): varsayılanı açmak yayınlanmış her
oyunun parçacıklarını haber vermeden değiştirirdi. Bir regresyon testi bunu
koruyor — ve o test ilk yazımında SIRAYA BAĞIMLIYDI, bir öncekinin bıraktığı
değeri ölçüyordu, yani varsayılanı açan bozma ondan kaçtı. Parçacık ayarları
artık `scene3d_reset()` ile sahneyle birlikte dönüyor (gerekçe `_slope_lim3`
ile aynı), test de bunu ölçüyor.

`examples/assets/smoke.png` — 4×4 duman sayfası, bu depoda üretildi.

### Added — konumsal seste stereo yön

Mesafe zayıflatması "ne kadar uzakta" diyordu ama "hangi yönde" demiyordu:
solundaki patlama ile sağındakini ayırt edemiyordun. `sound3d`/`ses3d` artık
kaydırmayı da uyguluyor.

raylib'in kaydırma anlamı TERS ve kolay kaçan bir tuzak — `raudio.c`'de
`left = pan; right = 1 - pan`, yani **pan=0 SAĞ kanaldır**. Çeviri scene3d
katmanında yapılıyor; `tm_sound_pan` builtin'i raylib'in anlamını olduğu gibi
taşıyor, çünkü ham tame kullanan kod raylib belgesine bakacak.

Kameranın sağ ekseni `move3d`'nin girdi döndürmesiyle AYNI ifadeden geliyor.
Ayrışsalar "sağa yürü" ile "sağdan duy" farklı yönleri gösterirdi ve bu kamera
döndükçe sessizce büyüyen bir hata olurdu — test iki ekseni keyfi bir açıda
karşılaştırıyor.

Kaydırma değeri çalmadan AYRI hesaplanıyor (`_snd_pan_val3`), yani ses aygıtı
olmayan bir makinede de sınanabiliyor — `_snd_vol3` ile aynı gerekçe.
`ses_yon_gucu3d(0.0)` kaydırmayı tamamen kapatır.

### Added — animasyon N klibe genelleşti

`anim3d` yalnız iki klip biliyordu (boşta + koşu). Çömelme, saldırı ya da
rastgele boşta klipleri için oyunun klibi doğrudan söyleyebilmesi gerekiyor.

"İki klip" aslında hiç özel değildi: harmanlama zaten (a, b, w) üçlüsüyle
çalışıyordu, özel olan yalnız HEDEFİ hesaplayan kuraldı. Şimdi hedef her kare
hesaplanıyor ve değişirse geçiş yeniden kuruluyor; otomatik locomotion bunun
bir özel hâli.

`anim_set3d(id, klip)` / `animasyon_sec3d` klibi oyun seçer, `anim_auto3d`
hıza geri bırakır, `anim_now3d` görünen klibi verir.

Geçiş makinesinin üç dalı da ayrı ayrı ölçülüyor, çünkü üçü de sessizce
yanlış olabilirdi:
- **Hedef zaten b ise dokunma.** Her kare sıfırlansaydı ağırlık asla
  ilerlemez ve sonuç tam olarak "harmanlama hiç çalışmıyor" gibi görünürdü.
- **Hedef a ise geçişi TERS çevir** (`w = 1-w`). Sıfırdan başlatmak,
  karakterin yarı yoldan önce tam koşuya gidip sonra dönmesi demek olurdu.
- **Üçüncü klipte BASKIN pozdan başla.** Üç yönlü harmanlama yok (tek ağırlık
  var), zayıf olandan başlamak görünür bir sıçrama olurdu.

Elle seçilen klip bir bayrakla korunuyor: otomatik kip her kare hedefi
yeniden yazdığı için, bayrak olmasa `anim_set3d` bir sonraki karede yok
olurdu.

Süitteki eski test AĞIRLIK üzerinden iddia kuruyordu; artık GÖRÜNEN KLİP
üzerinden kuruyor. N klip makinesinde ağırlık geçiş bitince sıfıra dönüyor,
yani "w == 1" iddiası makinenin iç detayına bağlı olur ve doğru davranışta
bile kırmızıya dönerdi.

### Added — animasyon harmanlaması: boşta↔koşu artık sıçramıyor

`anim3d` iki klip arasında TEK KAREDE geçiyordu; karakter yürümeye başlayınca
ya da durunca poz zıplıyordu — animasyonun "geldiğini" belli eden, oyunu ucuz
gösteren şey buydu.

Kendi iskelet kodumuz yok. raylib'in `UpdateModelAnimation`'ı pozu
`anim.framePoses[frame]` üzerinden okuyor; `tm3_anim_blend` tek karelik geçici
bir `ModelAnimation` kurup framePoses'ini harmanlanmış diziye bakacak şekilde
ayarlıyor. Skinning, kemik matrisi kurulumu ve GPU yüklemesi raylib'in kendi
(test edilmiş) yolundan geçiyor. Dönüşte SLERP: bileşen bileşen lerp kısa
yoldan gitmez ve dördeyin boyunu bozar, yani kemik uzar/kısalır.

Ağırlığı MOTOR sürüyor — oyun kodu yalnız hangi klibin boşta hangisinin koşu
olduğunu söylüyor. Geçiş **doğrusal**, üstel yumuşatma değil: üstelde ağırlık
hedefe hiç varmıyor, yani "boşta" pozu sonsuza kadar biraz koşu taşıyor.
Doğrusal olan uca tam oturuyor ve süresi tahmin edilebilir (1/hız saniye,
`anim_gecis_hizi3d` ile ayarlanır).

Harmanlamanın hız eşiği tek-poz seçicisiyle AYNI ifadeden geliyor; ayrışsalar
ağırlık koşuya yürürken seçici boştayı gösterirdi. Test bunu ölçüyor.

`examples/scene3d_karakter.tpr` — robot.glb kullanan ilk scene3d örneği.
Model bulunamazsa örnek yine de açılıyor (kutu oyuncuyla), çünkü eksik varlık
siyah ekran değil söylenen bir durum olmalı.

### Fixed — bayat `wasm/dist` / `android/dist` arşivleri artık önceden söyleniyor

Bu arşivler elle derleniyor (emsdk/NDK her makinede yok, CI'da hiç yok).
`tame_impl.c`'ye yeni bir sembol eklenip arşiv tazelenmeyince link
`undefined symbol: aot_tm3_...` diyor — sorunun ne olduğunu SÖYLEMEYEN bir
mesaj: eksik olan kodun kendisi değil, arşivin bayatlığı. Bu oturumda buna
iki kez daha çarpıldı.

Web ve Android link'inden önce arşiv zaman damgası `runtime/tame_impl.c`,
`runtime/tame_bindings.cpp`, `src/vm/runtime_bindings.cpp`, `src/vm/vm.cpp`
ile karşılaştırılıyor; eskiyse tazeleme komutunu söyleyen bir uyarı çıkıyor.
Uyarı, hata değil — bayat arşivde gereken semboller varsa link tutar ve
derlemeyi durdurmak gereksiz olurdu.

### Fixed — WEB'DE KAYIT SESSİZCE KAYBOLUYORDU

`kayit_yaz()` (ve onun üstündeki her şey: skorlar, `scene_save3d`) web'de
emscripten'in MEMFS'ine yazıyordu. MEMFS SAYFA ÖMÜRLÜDÜR: sekme yenilenince
yazılan her şey yok oluyor — ama çağrı `true` dönüyordu, yani oyun "kaydettim"
diyor, kullanıcı yenileyince ilerlemesi gitmiş oluyordu. Sessiz veri kaybı.

Ölçüldü (headless Chrome, aynı profille üç ardışık yükleme): düzeltmeden önce
her yüklemede okunan değer boş; sonra ikinci ve üçüncü yükleme yazılan değeri
geri veriyor.

Web'de artık localStorage kullanılıyor ("tulpar:" önekiyle, aynı kaynakta
duran başka uygulamalarla çarpışmasın diye). localStorage gizli sekmede ya da
site verisi kapalıyken ERİŞİMDE İSTİSNA atıyor — hepsi try/catch içinde:
kalıcılığın olmaması oyunun çökmesi anlamına gelmemeli.

Bu **bütün web oyunlarını** ilgilendiriyor, yalnız 3B editörü değil.

### Added — 3B EDİTÖR TARAYICIDA çalışıyor

`tulpar build --target=web examples/scene3d_editor.tpr`. Üç engel vardı:

**Font.** Web'de sistem font dizini yok, editör bitmap fonta düşüyordu (tam da
"okunması kolay değil" denen hâl). Aday listesinin başına varlık-göreli adlar
girdi — `assets/ui.ttf`, `fonts/ui.ttf`, `ui.ttf` — yani `TULPAR_WEB_ASSETS`
ile paketlenen font bulunuyor. Masaüstünde bu adlar normalde yok ve
`file_exists` koruyor, davranış değişmiyor.

**Dosya.** `scene_save3d`/`scene_file3d` web'de tarayıcının kalıcı deposuna
gidiyor ("sahne:<yol>" anahtarı; yol anlamlı kalıyor ki aynı sayfadaki iki
sahne birbirini ezmesin). Paketlenmiş dosya BAŞLANGIÇ hâli, kayıtlı iş onu
eziyor — yoksa her yenileme yapılanı geri alırdı.

Depo sayfanın İÇİNDE kalıyor, oysa asıl istenen sahneyi dışarı almak. Menü
şeridine yalnız web'de görünen **İNDİR** düğmesi eklendi (`scene_export3d()` /
`indir()`): web'de tarayıcı indirmesi, masaüstünde dosyaya yazma — oyun kodu
platform ayrımı yapmıyor. CDP ile doğrulandı: dosya adı ve içerik birebir.

**`args()`.** Tarayıcıda komut satırı yok; örnek web'de onu hiç yoklamıyor,
sabit bir ada düşüyor ve "depo kökünden çalıştır" mesajını vermiyor.

Yeni builtin'ler: `tm_download` (`download()`/`indir()`) ve `tm_is_web`
(`is_web()`/`web_mi()`).

**Görsel denetim yapılmadı** — pencere açılıyor ve GL bağlamı kuruluyor
(headless Chrome + swiftshader, abort yok), arayüzün görünüşü kullanıcının.

### Fixed — ayrılmış kelime PARAMETRE ADI olarak yanlış yeri gösteriyordu

`func indir(ad, metin)` — `metin` dilde `str` demek, yani ayrıştırıcı onu TİP
sanıp yutuyor ve hata bir sonraki sembolde ")" üzerinde "parametre adı
bekleniyordu" olarak patlıyordu. Suçlu kelime mesajda HİÇ geçmiyordu.

Değişken bildirimi için bu tanılama zaten vardı; parametre yolu ayrı olduğu
için kapsam dışıydı ve aynı tuzağa dördüncü kez düşüldü. Artık parametre
yerinde duran, tanımlayıcı olmayan ama harfle başlayan bir kelimeyi hemen
"," ya da ")" izliyorsa suçlu kelime adıyla söyleniyor. `build.sh suites`
ayrıca sınıyor.

### Fixed — küre ↔ DÖNÜK kutu çarpışması kutuyu eksen-hizalı sanıyordu

`set3yaw` ile döndürülmüş bir kutu, kutu-kutu çiftinde tam SAT'tan geçiyordu
ama küre-kutu çiftinde geçmiyordu: `_sph_box3` en yakın noktayı dünya
eksenlerinde kırpıyordu. Sonuç, döndürülmüş bir duvarın çarpışma kutusunun
görünen duvarla ayrışmasıydı — oyuncu duvarın içinden geçiyor ya da yanındaki
boşlukta duruyordu.

Küre merkezi artık kutunun yerel çerçevesine taşınıyor. Dönüş yönü `_seg_aabb3`
(ışın/kamera) ile AYNI ifadeden geliyor; ikisi ayrışırsa nişan aldığın yer ile
çarptığın yer farklı olurdu.

Testlerin kendisi bir kez zayıf çıktı: 90°'de kutu simetrik olduğu için dönüş
yönünü TERS çeviren bozma testlerden kaçtı. Testler 45°'ye taşındı — orada iki
köşegen ayrışıyor — ve beklenti koda değil, bağımsız yazılmış ışın testine
bağlandı (`_sph_box3` ile `_seg_aabb3` hemfikir olmak zorunda). Ayrıca iki
köşegenin gerçekten farklı cevap verdiği doğrulanıyor, yoksa test dönüşü hiç
sınamamış olurdu.

### Fixed — scene3d programları optimizasyonsuz derleniyordu

`[AOT] Warning: optimization produced invalid IR at every level` uyarısı
`scene3d` import eden HER programda çıkıyordu ve sonucu şuydu: 3B oyunlar
hiç optimize edilmeden derleniyordu. (Ölçüldü: tiny / tame / arcade /
02_basics temiz, yalnız scene3d kirli.)

Teşhis — LLVM 22'de iki ayrı kusur, ikisi de bizim IR'imizde değil (modül
optimizasyondan ÖNCE doğruluyor):
- **O2+**: `loop-idiom-recognize` yanlış mangle edilmiş bir `llvm.memset`
  üretiyor
- **O1**: `InstCombine.foldOpIntoPhi` boxed-karşılaştırma merge'ümüzden
  tipsiz bir phi çıkarıyor (kod içindeki eski yorum bu aileyi zaten tarif
  ediyordu)

Çözüm: geri düşüş merdivenine InstCombine ve döngü geçişleri olmayan
MUHAFAZAKÂR bir son basamak eklendi (`sroa, early-cse, simplifycfg,
reassociate, gvn, dce`). Ölçüm — hesap ağırlıklı 3B yük (60 düşman, 4000
kare fizik+çarpışma): **3690 ms → 3270 ms, ~%12**. LLVM yukarı sürümlerinde
kusurlar düzelirse merdiven O3'ü kendiliğinden seçer.

### Added — kod üretimi: sahne → okunabilir Tulpar kodu

`sahne_kod3d()` sahneyi Tulpar KODUNA çeviriyor. JSON çalışma zamanı biçimi;
kod ise öğrenme ve devam etme yolu — editörde kurduğun sahneyi açıp "bu böyle
yazılıyormuş" diyebilmek, sonra elle geliştirebilmek.

Üretilen şey tam bir program değil, tek bir FONKSİYON (`kur`). Sebebi
sınanabilirlik: aynı fonksiyon hem oyunun `kurulumda3` kancasına hem de "kur,
sonra sahneyi JSON olarak yazdır" biçimindeki bir doğrulayıcıya bağlanabiliyor.
Tam program üretseydik denkliği ölçmenin yolu olmazdı.

`examples/scene3d_export.tpr` aracı: `./tulpar examples/scene3d_export.tpr
sahne.json` kodu, `--dogrula` ise sahnenin JSON'unu veriyor.

**`build.sh suites` artık DENKLİĞİ ölçüyor:** üretilen kod derlenip
çalıştırılıyor ve kurduğu sahne yeniden serileştirilerek kaynakla
karşılaştırılıyor. Üretilen metni gözle okumak bu iddiayı doğrulamazdı — ilk
turda adların ve pencere bilgisinin taşınmadığı tam bu denetimle çıktı.

### Fixed — `tulpar script.tpr a b` argümanları programa iletmiyordu

`args()` eklendikten sonra ortaya çıkan tutarsızlık: `build` ile üretilen
ikili argümanları görüyordu ama `tulpar script.tpr ...` yolu görmüyordu.
Artık iletiliyor (kabuk alıntılaması tek tırnakla; boşluk ve `$` içeren
yollar bozulmuyor).

### Added — prosedürel bulutlar (`bulut3d`)

Gökyüzü bulutsuz bir degradeydi. Yıldızlarla aynı çözüm: gökyüzü kubbesinin
shader'ında üretiliyorlar — sıfır çizim çağrısı, sıfır asset ve örtüşme
kendiliğinden doğru (kubbe en arkada çizildiği için dağlar bulutları örtüyor;
2B çizilseydi dağların ÖNÜNE düşerlerdi).

Gürültü hash'lenmiş ızgara + üç oktav (fBm). Yön vektörü YATAY düzleme
izdüşürülüyor (`d.xz/d.y`), yani bulutlar sabit yükseklikte bir tabaka gibi
görünüyor ve ufka doğru sıkışıyorlar; düz `d.xz` onları kubbeye yapıştırırdı.
Zamanla sürükleniyorlar.

Gündüz-gece açıkken geceye doğru sönüyorlar — shader onları beyaza
karıştırıyor ve gece beyaz bulut yanlış görünürdü. Bu karar SAF bir
fonksiyonda (`_cloud_out3`) ki penceresiz sınanabilsin: yıldızlarda tam bu
sınanmadığı için bir bozma kaçmıştı.

### Added — suda kaldırma kuvveti (`yuz_davranis3d`)

Su fiziği cismi yavaşça BATIRIYORDU; kaldırma kuvveti yoktu, yani sandık ya
da varil gibi yüzen bir şey kurmanın yolu da yoktu.

Dünya ayarı değil DAVRANIŞ olarak eklendi, çünkü yüzüp yüzmemek cismin
özelliği: aynı suda taş batar, tahta yüzer. Dolayısıyla veri — serileşiyor,
editörden eklenebiliyor, üretilen koda giriyor.

Kaldırma yalnız cisim hedefin ALTINDAYKEN uygulanıyor. Yay gibi kurulsaydı
(üstte de uygulansaydı) havadaki cisim suya doğru emilirdi — yerçekimiyle
karışıp fark edilmesi zor bir hata; test bunu davranışsız bir ikizle
KARŞILAŞTIRARAK yakalıyor.

Ayrı bir sönümleme yok: su sürtünmesi zaten sönümlüyor. Ölçüldü — 900 karede
salınım genliği sönümlemeyle 1e-08, sönümlemesiz 1e-05 birim, ikisi de
görünmez. İkinci bir sönümleme yük taşımayan ama taşıyormuş gibi duran bir
satır olurdu.

### Added — `%` operatörü

`mod()` builtin'i vardı ama `%` yoktu: `7 % 3` sözcükleyici hatası veriyordu.
İkisi AYNI şeyi yapıyor — `%` yalnız her dilde beklenen, daha okunur yazım.
İşaret bölünenden geliyor (C ve çoğu dille aynı); farklı bir kural seçmek
`mod()` ile ayrışırdı. Önceliği `*` ve `/` ile aynı, ondalıkta `fmod`,
sıfıra bölmede bölmeyle aynı davranış.

### Added — `chr(c)` builtin'i

Dilde `ord` vardı ama tersi YOKTU. Bu bir asimetriydi ve pratik bir bedeli
oldu: metin girişi yazan kod (sahne editörünün metin alanı) Tulpar tarafında
bir ASCII tablosu taşımak zorunda kaldı. Artık builtin — tablo silindi.

Bayt düzeyinde, `ord` ile birebir eş (TulparLang dizeleri UTF-8 bayt dizisi
ve `length`/`substring` bayt tabanlı). 0-255 dışı boş dize döner; sessizce
çöp bayt üretmek metni bozardı.

### Added — prefab (şablon)

Bir varlığı adlı şablon olarak sakla, istediğin yere yerleştir. Şablon,
varlığın KENDİ SERİLEŞTİRMESİ olarak tutuluyor (`_sc_ent_js3`) ve yerleştirme
aynı yükleyiciden (`_sc_load_ent3`) geçiyor. Ayrı bir şablon biçimi yazmak,
varlık biçimi her büyüdüğünde ondan sapardı — davranışlar, can, katılık,
model hepsi bedava geliyor ve yeni alanlar kendiliğinden dahil oluyor.

`prefab_save3d` / `prefab_place3d` / `prefab_delete3d` (+ TR ikizleri),
sahne JSON'unda `"prefabs"`. Aynı ad ÜZERİNE yazılıyor; şablonun adı kopyaya
TAŞINMIYOR (iki varlığın aynı adı taşıması ad aramasını belirsiz yapardı).

Inspector'da: "seçiliyi ŞABLON yap" ve şablon listesi (tıkla → seçilinin
yanına yerleştir, x → sil).

### Added — çoklu seçim

CTRL+tık (görünümde ve hiyerarşide) kümeye ekliyor/çıkarıyor. Taşıma, silme
ve çoğaltma kümenin tamamına uygulanıyor.

`_ed_sel3e` BİRİNCİL seçim (inspector onu gösteriyor, tutamaklar onun
üstünde) ve küme birincili DE içeriyor — iki ayrı gerçek kaynağı tutmak
"silinen neydi?" sorusunu belirsiz yapardı. Birincil kümeden çıkarılırsa
yerine kümeden biri geçiyor.

Toplu taşımada birincilin DELTASI ötekilere uygulanıyor; hepsini aynı mutlak
konuma taşımak onları üst üste yığardı. Çoğaltmada kopyalar seçili kalıyor
(Unity ve Blender de böyle yapıyor). Ölen handle'lar her karede kümeden
düşürülüyor — tutulsalardı sonraki toplu işlem geçersiz handle'larla
çalışırdı.

### Added — tetikleyici bölgeler sahne biçiminde ve editörde

Bölgeler biçimde YOKTU: editörden eklenemiyor ve bir sahne dosyası "buraya
girince şu olsun" diyemiyordu. Artık `"zones"` alanı taşıyor — geometri,
etiket, tek-atım ve etkinlik. KANCALARI taşınmıyor (onlar kod), ama editörün
yeniden yüklemesinde indeksle korunuyorlar; korunmasaydı TAB'a basmak
"girince/çıkınca" bağlarını sessizce koparırdı.

Editörde: hiyerarşide varlıkların altında ayrı bir grup, kendi özellik paneli
(etiket, şekil, konum, boyut/yarıçap, tek-atım, etkin, sil) ve sağ tık
menüsünde "+ bölge". Bölgeler oyunda görünmez ama editörde görünür yapılıyor
— düzenlenecek bir şeyin görünmemesi onu düzenlenemez kılar.

Bölge silme bütün paralel dizileri birlikte kaydırıyor ve üyelik kayıtlarını
düzeltiyor; biri unutulsa bölge verileri birbirine kayardı.

### Fixed — DERLEYİCİ: kapsam değişken tablosu SESSİZCE taşıyordu

En üst kapsam programın BÜTÜN global değişkenlerini tutuyor ve tablo 256
kayıtlıktı; `scene3d` tek başına 353 tanesine sahip. Taşınca
`scope_decl_slot` -1 döndürüyor, değişken hiç kaydedilmiyor ve okuması çöp
veriyordu — **hiçbir hata mesajı yok, derleme başarılı görünüyor.** Yanlış
çalışan bir ikili üretiliyordu.

Editöre dokuz global eklemek sınırı aştırdı ve hata şu şekilde ortaya çıktı:
scene3d test süitinin özeti "Fail: 0" yerine **"Fail: nullptr"** yazdı —
`lib/test.tpr`'nin sayacı, geç kaydolduğu için düşen değişkenlerden biriydi.

Tablo 4096'ya çıkarıldı (kapsam `calloc` ile ayrılıyor, yığın riski yok) ve
taşma artık **sesli**: fonksiyon tablosundaki gibi ölümcül hata veriyor.
Sınır dizinin kendisinden türüyor — ayrı bir sabit tutmak ikisinin
ayrışmasına açıktı. Hata yolunun gerçekten ateşlendiği sınırı 64'e düşürerek
doğrulandı.

### Added — editörde sağ tık bağlam menüsü

Sağ tuş zaten kamera bakışı. Unity/Unreal/Godot'taki ayrım uygulandı: sağ
tuşla SÜRÜKLEMEK bakış, sürüklemeden BIRAKMAK bağlam menüsü (4 piksellik
eşik; eşiksiz menü her bakış hareketinin sonunda açılırdı).

Varlık üzerinde: Çerçevele / Çoğalt / Zemine otur / Sil. Boşlukta: kutu /
küre / boru / duvar ekle — eklenen şey İMLECİN altındaki zemine konuyor,
kameranın konumuna değil.

Menü açıkken görüntü penceresi tıklama almıyor (menüdeki seçim aynı anda
arkadaki sahnede de bir şey seçerdi) ve menü çakışma denetiminin dışında
tutuluyor (altındakileri kasıtlı örtüyor).

### Added — `args()`: komut satırı argümanları (dil) ve `./editor <dosya>`

Dilde argv erişimi HİÇ yoktu: Tulpar ile yazılmış bir CLI aracı hangi
dosyayla açıldığını öğrenemiyordu. Üretilen `main` artık `(argc, argv)`
alıyor — `int main()` de `int main(int, char**)` de geçerli C, yani imzayı
genişletmek çağrı yerlerini etkilemiyor — ve girişte runtime'a veriyor.

`args()[0]` programın kendi yolu; C'nin argv sözleşmesiyle aynı, çünkü başka
bir sözleşme uydurmak "neden kaydı?" sorusunu doğururdu.

Editör bunu kullanıyor: **`./editor benim_sahnem.json`**. Dosya YOKSA bu bir
hata değil — yeni sahne yaratmanın en doğal yolu (`./editor yeni.json` → boş
sahne, F5 orayı yazar). Editörün tek bir gömülü dosyayı açabilmesi onu kendi
iş için kullanılamaz yapıyordu.

### Fixed — hiyerarşi sayacı konsolun içine taşıyordu

Çakışma dedektörü ilk gerçek bulgusunu verdi: hiyerarşinin alt sayacı
("1-15 / 18") konsol panelinin içine yazıyor ve kırmızı çerçeveyle
işaretleniyordu. Sebep yine ölçeklenmemiş bir sabitti — sayaç için ayrılan
yükseklik 14 piksel, ama 2x'te metin 20 piksel. Konum artık satır
yüksekliğinden türüyor ve "metnin altı paneli aşmıyor" değişmezi her ölçekte
sınanıyor.

Konsol yüksekliği de satır SAYISINDAN türüyor: sabit tabanla 3x ölçekte tek
satır gösteriyordu ve tek satırlık konsol işe yaramıyor.

### Fixed — iç içe geçmiş yazılar: satır aralığı ölçekle büyümüyordu

Çakışma dedektörü hiçbir şey bildirmiyordu ama ekrandaki yazılar iç içe
görünüyordu. İki sebep vardı ve ikisi de aynı kör noktadan geliyordu.

**Satır aralığı sabitti.** Panel içindeki dikey ölçüler 1x tasarımının
değerleriydi (`y + 3`, `r * 12`) ve ölçeğe bağlanmamıştı. 2x'te font 20
piksele çıktı ama konsolun satır aralığı 12 kaldı — yani ARDIŞIK SATIRLAR 8
PİKSEL ÜST ÜSTE BİNDİ. Satır yüksekliği ve dikey merkez artık ölçekten
türüyor (`_g_lh3` / `_g_cy3` / `_g_ly3`), ve bir test her ölçekte satır
aralığının fonttan büyük olduğunu sınıyor.

**Dedektör metinleri görmüyordu.** Yalnız widget kutuları kaydediliyordu;
kutular çakışmadığı için denetim sessiz kalıyordu. Artık düz metinler de
kaydediliyor. Widget'ın KENDİ etiketi kutusunun içinde durduğu için "içeren"
durum çakışma sayılmıyor — saymak dedektörü her karede yüzlerce sahte
uyarıyla kullanılamaz yapardı.

Tespit ile raporlama ayrıldı (`_g_count_overlaps3(report)`): tespit saf, yani
penceresiz sınanabiliyor. Birleşik olduklarında dedektörün kendisi test
edilemiyordu — bu oturumda "sınanamayan yerdeki hata" defalarca tekrarlandı.

### Fixed — arayüz çakışması: artık arayüzün KENDİSİ denetliyor

Editörde bazı düğmeler hâlâ üst üste geliyordu. Tek tek yerleşim formülü
sınamak bunu garanti etmiyor: her yeni widget yeni bir formül, ve içerik
(metin genişliği, yazı tipi, ölçek, pencere boyutu) değiştikçe eski formüller
kayıyor. Gerçek font + 2x ölçek tam olarak bunu yaptı.

**Dedektör.** Her widget dikdörtgenini kaydediyor; kare sonunda ikili kesişim
aranıyor. Çakışma varsa suçlu dikdörtgenler KIRMIZI çerçeveyle gösteriliyor ve
konsola widget numaralarıyla yazılıyor. Kenar teması çakışma sayılmıyor — yan
yana dizilmiş düğmeler tam bitişik olabiliyor.

**Araç çubuğu yeniden yazıldı.** Orta grup (OYNAT/DUR) doğrudan `W/2`'ye
konuyordu ve solun nerede bittiğine BAKMIYORDU. Artık önce ölçülüyor sonra
yerleştiriliyor: orta grup ortalanıyor ama sol grubun bitişinin gerisine
düşemiyor. Izgara ve UI düğmeleri yalnız orta gruba çarpmadan sığıyorsa
çiziliyor — bir editörde ızgara düğmesinin kaybolması, üst üste binmiş iki
düğmeden iyidir. Durum metni de orta gruptan sonra yer kalırsa çiziliyor.

**Menü şeridi** aynı yaklaşımla: her düğme çizilmeden önce sığdığı
denetleniyor.

Ölçekle büyümeyen sabit boşluklar (`2`, `10`, `16`) da ölçeğe bağlandı.

### Changed — editör gerçek bir yazı tipi kullanıyor

raylib'in varsayılan fontu 10 piksel tabanlı bir BITMAP: ölçeklenince
pikselleşiyor ve uzun süre bakılan bir editör arayüzünde yorucu. Editör artık
sistemden bir TTF yüklüyor (Noto Sans → DejaVu Sans → Liberation Sans →
Adwaita Sans sırasıyla; `editor_yazitipi3d(yol)` ile kendi fontun).

Font depoya GÖMÜLMÜYOR: iyi bir UI fontu ~600 KB ve ikiliye gömmek onu editör
kullanmayan her oyuna da taşırdı. Bulunamazsa varsayılan fonta düşülüyor ve
konsolda söyleniyor — sessizce çirkinleşmek "editör neden böyle?" sorusunu
cevapsız bırakırdı.

Çizim ve ölçüm TEK kapıdan geçiyor (`_g_draw3` / `_g_w3`): ikisinin ayrı
yollardan gitmesi, ölçümün çizimden sapmasına ve yerleşimin sessizce kaymasına
yol açardı — editörün bütün sütun genişlikleri ölçülen metne dayanıyor. Yeni
`tm_font_width` bağlaması çizimle aynı harf aralığını kullanıyor.

Ölçek değişince font hedef boyda YENİDEN yükleniyor: TTF rasterize edildiği
boyda net, eskisini ölçeklemek bulanıklaştırırdı.

### Changed — editör UX'i sektör standardına çekildi

**Kısayollar.** WASD/QE artık yalnız SAĞ TUŞ BASILIYKEN uçuruyor — Unity,
Unreal ve Godot'ta ayrım tam budur. Sürekli uçuş harf tuşlarını rehin
alıyordu: W aynı anda "ileri uç" demek olduğu için standart araç kısayolları
imkânsızdı. Artık Q/W/E/R seç/taşı/döndür/ölçekle (1-4 de duruyor),
CTRL+S kaydet, CTRL+Z/Y geri/ileri, G ızgara, DEL/CTRL+D sil/çoğalt.

**F ile çerçeveleme.** Editörlerin en çok kullanılan tuşlarından biriydi ve
yoktu: uzaktaki bir varlığı seçtikten sonra oraya elle uçmak gerekiyordu.
Mesafe cismin BOYUTUNDAN türüyor (sabit mesafe küçüğü görünmez, büyüğü kadraj
dışı bırakırdı) ve kullanıcının kurduğu bakış AÇISI korunuyor.

**Üzerine gelince vurgulama.** İmlecin altındaki varlık soluk bir çerçeveyle
gösteriliyor; tıklamadan önce neyi seçeceğini bilmek her editörde var ve
yokluğu "tıkladım ama yanlış şey seçildi" hissi veriyordu.

**Kaydedilmemiş değişiklik.** Menü şeridinde dosya adının önünde yıldız.
Editörde en sinsi kayıp "kaydettim sanmak"tı. Ayrıca "Yeni" artık yıkıcı
olduğunu biliyor: kaydedilmemiş sahnede düğme kendisi "EMIN MISIN?"e
dönüşüyor (modal pencere makinesi kurmadan ikinci bir karar noktası).

**Yön göstergesi.** Sahne görünümünün köşesinde X/Y/Z okları. Serbest uçan
bir kamerada "hangi yöne bakıyorum?" sürekli sorulan soru. İzdüşüm
ortografik — gösterge yönü anlatıyor, konumu değil.

**Araç ipuçları.** Kısaltılmış etiketler ("kure", "toh", "arlk") tek başına
anlaşılmıyordu; üzerine gelince ne olduğunu ve kısayolunu söyleyen bir kutu
çıkıyor. Widget imzaları değişmedi — ipucu çağrıdan SONRA soruluyor, çünkü
`_g_hot3` zaten imlecin altındaki widget'ı tutuyor.

**Hiyerarşi araması.** Ada ya da etikete göre süzme; sahne büyüdükçe listede
gezinmek imkânsızlaşıyordu. Eşleşme büyük/küçük harf duyarsız.

**Durum çubuğu** seçili varlığın adını ve konumunu gösteriyor. Silindir
ekleme düğmesinin etiketi "sil." idi ve "sil" gibi okunuyordu — "boru" oldu.

### Changed — arayüz ölçeklenebilir oldu (varsayılan 2x)

Arayüz elemanları çok küçüktü. Yazı tipi yalnız 10/20/30 puntoda net olduğu
için ara boy sunulamıyor (aradaki her punto harfleri birbirine sokuyor); onun
yerine **bütün arayüz** aynı katsayıyla ölçekleniyor: 1x / 2x / 3x, varsayılan
**2x**. Araç çubuğundaki "UI 2x" düğmesi döndürüyor.

Yalnız puntoyu büyütmek yetmezdi: sütun genişlikleri panel genişliğinden
türüyor, yani metin panelden taşardı. Paneller de ölçekle büyüyor — ama DOĞRU
ORANTILI değil (3x'te ikisi birden editör penceresinin yarısını yerdi):
sabit taban + ölçek payı. Bir test her üç ölçekte de sütunların panele
sığdığını, sayı alanlarının okunabilir kaldığını ve şerit/panel toplamlarının
pencerenin yarısını geçmediğini sınıyor.

### Added — kural düzenleyici ve panel kaydırma

**Kurallar artık editörden kurulabiliyor** (DÜNYA panelinin altında): çarpışma
kuralı (etiket + etiket → eylem + miktar) ve "bitince" kuralı. Eylemler
topla/hasar/öldür/vur/kazan/kaybet arasında dönüyor. Kurallar sahneyi OYUN
yapan şey; şimdiye kadar yalnız JSON'a elle yazılabiliyordu, yani editörde
kurulan bir sahne oynanabilir bir oyun olamıyordu.

**Inspector kaydırılabiliyor** ve panele KIRPILIYOR. İçerik panelden uzun
olabiliyor (çok davranışlı varlık, dünya ayarları + kurallar); kırpma olmadan
taşan satırlar alttaki konsolun üstüne çiziliyordu. İnce bir kaydırma çubuğu
nerede olunduğunu gösteriyor.

Yeni tame bağlamaları (5 nokta, denetim temiz): `tm_scissor`,
`tm_scissor_end`. Alternatif her widget çağrısından önce elle sınır denetimi
yapmaktı — her yeni widget o borcu büyütür ve yarı görünür satırlar yine
kırpılamazdı.

### Changed — DÜNYA hiyerarşide bir nesne; oynarken fare oyuna geçiyor

**Dünya artık hiyerarşinin ilk satırı** ve bir nesne gibi seçiliyor (Godot'nun
WorldEnvironment'ı ile aynı fikir). Yerçekimi, gökyüzü, sis, su, arazi ve
gündüz-gece de sahnenin parçası; onları ayrı bir sekmede saklamak "sahnede ne
var?" sorusunun cevabını eksik bırakıyordu. Inspector'daki sekme düğmeleri
kaldırıldı — iki ayrı seçim yolu (liste + sekme) tutmak hangisinin geçerli
olduğu konusunda sürekli bir tutarsızlık kaynağı olurdu.

**İmleç:** düzenlerken serbest (panellere tıklanacak), OYNARKEN yakalı (oyun
normal davranmalı, fare bakışı çalışmalı). Editörde **ESC oyunu DURDURUR** ve
düzenlemeye döner — duraklat menüsü açmaz. Önce yalnız imleci serbest
bırakıyordu; fare geri geliyor ama simülasyon sürüyordu ve bu yarım bir
davranıştı. Durdurmak hem beklenen hem daha az durumlu: düzenlemeye dönünce
imleç zaten serbest kalıyor.

### Added — editörde dünya ayarları ve varlık adı

Inspector artık iki sekmeli: **VARLIK** ve **DÜNYA**. Dünya sekmesinde
gökyüzü (aç/kapa + üst/alt renk), sis, zemin, yerçekimi, ışık/gölge, su
(seviye/renk/alfa), arazi (tepe/tohum + yeniden üret + doğal boya),
gündüz-gece (saat + gün uzunluğu) ve eğim sınırı düzenlenebiliyor. Bunların
hepsi sahne biçiminde zaten taşınıyordu; eksik olan tek şey editörden
değiştirilebilmeleriydi — elle JSON yazmak gerekiyordu.

Varlık **adı** da düzenlenebiliyor (yeni metin alanı widget'ı). Ad önemli:
kamera hedefi ve kurallar varlıklara ADLA atıfta bulunuyor, yani adsız bir
varlık sahne dosyasında hedeflenemiyor. `rename3d`/`ad_ver3d` eski kaydı
düşürüyor — aynı handle için iki ad kalsaydı serileştirme eskisini yazardı.

### Fixed — gölge geçişi render texture'ı bozuyordu (sahne görünümü boş kalıyordu)

Editörün sahne görünümü paneli koyu mavi bir dikdörtgen olarak kalıyordu ve
sahne panellerin arkasında çiziliyordu. Sebep tek bir satırdı: gölge geçişi
kendi framebuffer'ına geçip işi bitince `rlDisableFramebuffer()` çağırıyor,
yani VARSAYILAN framebuffer'a — ekrana — dönüyordu. Editör sahneyi bir render
texture'a çizdiği için gölge geçişinden SONRAKİ her şey ekrana gidiyor,
dokuda yalnız temizleme rengi kalıyordu. "Koyu mavi" tam olarak o temizleme
rengiydi.

Gölge geçişi artık ÖNCEKİ hedefe dönüyor (`tame_restore_target`): render
texture etkinse ona, değilse ekrana. Aynı düzeltme framebuffer kurulumundaki
dönüşe de uygulandı.

Bununla birlikte `screen_width()`/`screen_height()` artık ETKİN HEDEFİN
ölçüsünü veriyor. Render texture'a çizerken pencere boyutunu döndürmek,
hedefe göre yerleşen her şeyi (sağa/alta yaslı HUD) dokunun dışına atıyordu.

### Fixed — sahne görünümü boş görünüyor, sahne editörün arkasına taşıyordu

Üç ayrı kusur aynı belirtiyi üretiyordu.

**Sessiz geri düşüş.** Render texture kurulamazsa sahne TAM EKRANA çiziliyordu
ve paneller onun üstüne biniyordu — yani hata tam olarak "görünüm paneli boş,
sahne editörün arkasında" gibi görünüyordu. Artık öyle bir durumda 3B çizim
atlanıyor ve görünüm panelinde sebebi yazıyor. Sessizce yanlış çizmektense
görünür şekilde başarısız olmak.

**Boş sahne sessizdi.** Sahne dosyası bulunamazsa editör boş bir dünya açıp
yalnız konsola yazıyordu; ekranda hiçbir işaret yoktu. Artık görünüm panelinde
"SAHNE BOŞ" ve ne yapılacağı yazıyor. Editör ayrıca sahne dosyasını birkaç
aday yolda arıyor, yani depo kökü dışından çalıştırılınca da buluyor.

**Oyunun kendi HUD'ı çağrılmıyordu.** Çizim bloğunu editör için yeniden
düzenlerken `call(_hud3_fn)` satırı düştü; oyunların kendi HUD'ı hiç
çizilmiyordu. Geri kondu.

Durum çubuğu artık görünüm dikdörtgenini ve render hedefi tanıtıcısını
gösteriyor — bu sınıftan bir sorun bir daha çıkarsa ekrandan teşhis edilebilir.

### Fixed — editörde fare imleci kayboluyordu

Editör sahneyi yörünge kamerasıyla açıyor, o da fare bakışını yani İMLEÇ
KİLİDİNİ istiyor, kilit de imleci gizliyor. Sonuç: editöre girince imleç
kayboluyor ve panellere tıklanamıyordu.

Kilit kararı döngünün içine gömülüydü, dolayısıyla penceresiz sınanamıyordu.
Saf bir fonksiyona (`_s3_want_lock3`) alındı ve editör kabuğu açıkken —
oynarken bile — hiç kilitlenmiyor. Oyun içi fare bakışı o hâlde sağ tuş
sürüklemesine düşüyor; alternatifi "DUR düğmesine ulaşamamak" olurdu.

### Changed — editör artık BAĞIMSIZ UYGULAMA (TAB kaplaması kaldırıldı)

Editör, çalışan oyunun üstüne TAB ile açılan bir kaplamaydı ve bu sektör
standardı değildi: Unity/Unreal/Godot'ta editör UYGULAMADIR, oyun onun
içindeki bir panelde koşar. Geçiş de garip duruyordu. TAB yolu kaldırıldı.

`examples/scene3d_editor.tpr` (derlenmiş hâli `./editor`) editörü açıyor:
menü şeridi (Yeni/Aç/Kaydet/Geri/İleri), araç çubuğu (araçlar solda,
**OYNAT–DUR ortada** — Unity'nin imzası), solda hiyerarşi, ortada SAHNE
GÖRÜNÜMÜ, sağda özellikler, altta konsol ve durum çubuğu.

Sahne görünümü artık bir **render texture**: 3B sahne ekrana değil dokuya
çiziliyor ve panele yerleştiriliyor. Doğrudan çizip kırpmak (scissor)
yetmezdi — kamera izdüşümü pencerenin en-boy oranını kullanır, görüntü ezik
ve merkezi kaymış çıkardı. Dokuya çizince raylib izdüşümü hedefin
boyutundan türetiyor. Seçim ışını da görünüm dikdörtgenine göre kuruluyor.

OYNAT ekrandaki düzenlenmiş sahneyi yazarlık durumu olarak sabitleyip
KOPYASINI koşturuyor; DUR kopyayı atıyor. Oyunun kendi HUD'ı yalnız
oynarken ve sahne görünümünün içinde çiziliyor.

Yeni tame bağlamaları (5 nokta, denetim temiz): `tm_rt_new`, `tm_rt_free`,
`tm_rt_w`, `tm_rt_h`, `tm_rt_begin`, `tm_rt_end`, `tm_rt_draw`.

### Fixed — editör arayüzü baştan yazıldı: yazı tipi ve taşan yerleşim

Kullanıcı ekranda "yazılar üst üste gelmiş gibi" gördü ve haklıydı. İki ayrı
sebep vardı, ikisi de ölçülerek doğrulandı.

**Yazı tipi.** raylib'in varsayılan fontu 10 piksel tabanlı bir bitmap ve
`DrawText` içinde harf aralığı `fontSize/10` ile TAMSAYI, glif ölçeği ise
`fontSize/10.0` ile KESİRLİ bölmeden geliyor. Yani 13 punto istediğinde
glifler 1.3 kat büyüyor ama aralık 1 pikselde kalıyor — harfler birbirine
giriyor. İlk sürüm 12/13/14/15 kullanıyordu. Arayüz artık baştan sona 10
punto; başlıklar puntoyla değil RENK ve zemin şeridiyle ayrılıyor. Bir test
puntonun 10/20/30 dışına çıkmasını engelliyor.

**Yerleşim.** Sütun genişlikleri elle yazılmış mutlak sayılardı ve üç yerde
taşıyordu (960 piksellik pencerede ölçüldü): alt yardım satırı 434 piksel,
araç çubuğu durum metni KAYDET düğmesinin üstüne, davranış satırı inspector
panelinin 6 piksel dışına. Artık her konum panel dikdörtgeninden türüyor,
metinler `text_width` ile ÖLÇÜLEREK yerleştiriliyor ve sığmayan metin
kesiliyor. Araç çubuğunun durum metni yalnız yer kalırsa çiziliyor.

Yerleşim aritmetiği parametreli fonksiyonlara alındı, böylece penceresiz
sınanabiliyor — metin genişliği ölçülemiyor (MeasureText pencere istiyor) ama
taşmanın kaynağı ölçüm değil aritmetikti.

### Fixed — editör denetimi: sahne yüklemesi geri koyamayacağı şeyi siliyordu

Bir alt-ajan denetimi editörde bir dizi hata buldu; en ciddisi sessiz durum
kaybıydı ve ölçülerek doğrulandı.

**Yükleme artık tam teardown yapmıyor.** `scene_load3d` `scene3d_reset()`
çağırıyordu, yani sahne JSON'unda KARŞILIĞI OLMAYAN her şeyi de siliyordu:
tetikleyici bölgeler, kalıcılık (rekor), nişan modu, kamera ayarları. Ölçüm:
editöre girip çıkmak bölge sayısını 1'den 0'a, kayıt durumunu 1'den 0'a,
nişan modunu AIM_LOOK'tan AIM_FLAT'e düşürüyordu — ve aynı yol her Ctrl+Z'de
işliyordu. Düzeltme tek tek "şunu da koru" listesi DEĞİL (o liste motora
eklenen her yeni durumla sessizce eskirdi); yükleme artık yalnız GERİ
YÜKLEYEBİLDİĞİNİ temizliyor (`_sc_clear_for_load3`).

**SHAPE_MODEL varlıklar ilk TAB'da gri kutuya dönüyordu:** yazıcı "model"
üretiyor, okuyucu o dalı tanımayıp SHAPE_CUBE'e düşürüyordu. Model ve
animasyon tanıtıcıları artık taşınıyor; `ed_duplicate3d` de onları kopyalıyor.

**Diğerleri:** editörde ESC/BACKSPACE artık duraklat menüsü açmıyor (sayı
alanında bir rakam silmek örtüyü açıyordu); `_g_focus3` kip geçişinde
temizleniyor (takılırsa editörün tüm klavyesi ölüyordu); sürüklemede KAVRAMA
OFSETİ saklanıyor (uzun bir duvarın ucuna tıklamak onu merkezi imlece
gelecek şekilde ışınlıyordu); geri-al işareti yalnız gerçek bir jest
başlarken konuyor (boş tıklamalar 40'lık geçmişi yiyordu); fare tekerleği
panel üstündeyken kamerayı sürmüyor (liste kaydırmak aynı anda kamerayı da
kaydırıyordu); widget kimlik aralıkları ayrıldı; davranış alanları artık
TÜRE GÖRE gösteriliyor (serileştirilmeyen alanlar düzenlenebiliyor ama ilk
kayıtta sessizce geri dönüyordu).

### Added — eksen tutamakları (gizmo)

Seçili varlıkta üç ok: X kırmızı, Y yeşil, Z mavi. Bir oka tutununca hareket
(ya da ölçek) O EKSENDE kalıyor. Buna kadar sürükleme yalnız YATAY düzlemdeydi:
yüksekliği fareyle değiştirmenin yolu yoktu ve hareket tek eksene
kilitlenemiyordu.

Matematik saf ve pencere istemiyor: ışın ile eksen DOĞRUSU arasındaki en yakın
yaklaşım kapalı formda. Ekran uzayında çizip piksel mesafesine bakmak kamera
açısına göre bozulurdu — tepeden bakınca dikey ok bir noktaya çöker ve
tıklanamaz olurdu.

Tutamak boyu EKRANDA sabit (kamera mesafesiyle ölçekleniyor, alt/üst sınırlı):
dünya birimi sabit olsaydı uzaktaki varlığın okları görünmez, yakındakinin
okları ekranı kaplardı.

Üç ok merkezde kesiştiği için "ilk eşleşeni al" kamera açısına göre YANLIŞ
ekseni verirdi; en yakın olan seçiliyor.

### Added — tam editör arayüzü (Unity/Unreal düzeni)

Araç çubuğu (Oynat, kip seçimi, ızgara, geri/ileri, kaydet), hiyerarşi paneli
(canlı varlık listesi, kaydırma, hızlı ekleme düğmeleri) ve inspector (etiket,
şekil, konum/boyut/yaw, renk, katılık, can, davranış listesi ve ekle/sil).

Arayüz "anlık kip" (immediate mode): kalıcı widget nesnesi yok, her kare
yeniden çiziliyor ve tıklama aynı çağrıda dönüyor. Saklanan tek şey odak ve
sürükleme gibi JESTLER — onlar zaten kareler arası. Widget kimliği çağıran
tarafından veriliyor; otomatik sayaç, liste uzunluğu değişince kimlikleri
kaydırır ve yanlış alan odakta kalırdı.

Sayı alanları Unity'deki gibi çift işlevli: SÜRÜKLE değeri tarar, TIKLA yazmaya
geçer. İkisi tek alanda olmazsa ya ince ayar ya hızlı tarama kaybolur.

Fare panellerin üstündeyken görüntü penceresi seçim ışınını atlıyor, ve bir
sayı alanına yazılırken klavye kısayolları kapanıyor ("3" yazmak kamerayı
uçurmamalı, "d" varlığı çoğaltmamalı).

Yeni tame bağlamaları: `tm_text_width` (MeasureText) ve `tm_char_pressed`
(GetCharPressed) — panel yerleşimi ve metin girişi için.

### Fixed — AOT fonksiyon tablosu 1024'te doluyordu

Editör katmanı eklenince tek bir program sınırı aştı ve derleme "function
table overflow" ile durdu. Tablo 4096'ya çıkarıldı. Sınır artık DİZİDEN
türetiliyor: ayrı bir `kMaxFunctions` sabiti tutmak, biri büyütülüp diğeri
unutulduğunda ya erken hata ya sessiz taşma demekti.

### Added — editör kipi: sahneyi gözle kurmak

`TAB` ile açılıyor ve oyunu DONDURUYOR (editör bir oyun kipi değil; fizik
çalışırsa düzenlediğin şey ayağının altından kayar). Serbest uçuş kamerası,
fareyle varlık seçme, ızgaraya oturan sürükleme, ölçek/döndürme,
sil/çoğalt/zemine-otur, ve `F5` ile sahneyi JSON dosyasına geri yazma —
yeniden derleme yok.

Katman ikiye ayrık: SAF matematik (ışın kurma, seçim, ızgara, düzlem
kesişimi) ve KOMUTLAR (taşı/ölçekle/döndür/sil/çoğalt). Girdi işleme yalnız
ince bir kabuk, çünkü tarayıcıdaki editör (Faz 5) aynı komutları çağıracak.

Işın testlerinin beklentisi kodun formülünden değil **fov'un tanımından**
geliyor: ekranın dikey kenarından geçen ışın ileri yönle tam fov/2 açı yapar.
Aynı formülü tekrarlayan bir test aynı yanlışı onaylardı.

Seçim, kamera-engel taramasının kullandığı `_seg_aabb3`'ü çağırıyor — ayrı
bir ışın-kutu testi yazmak aynı geometriyi iki yerde tutmak olurdu. Dönük
kutuların doğru seçilmesi bu yüzden bedava geldi.

### Fixed — katı-katı temas kancaları hiç atmıyordu

`_s3_collision` önce MTV ile cisimleri TAM ayırıyor, kanca taraması ise ondan
SONRA çakışma arıyordu — ayrılmış iki cisim tam teğet duruyor, yani çakışma
yok. Sonuç: `carpisinca3(TAG_ENEMY, TAG_PLAYER, ...)` kaydeden her oyun o
kancayı hiçbir zaman çağırmıyordu. Gönderilen `scene3d_arena` örneği dahil:
düşmanlar dokununca hasar vermiyordu, ve kodun kendi yorumu tersini söylüyordu.
Hata SESSİZDİ çünkü katı-KATISIZ çiftler (eşya, mermi) ayrılmadıkları için
çalışıyordu.

Düzeltme fizik motorlarının standardı: temas taraması cisimleri küçük bir payla
(6 cm) şişirerek bakıyor. Pay AABB/küre/silindir/SAT ayrımını bilmiyor —
boyutlar geçici olarak büyütülüp AYNI `_overlap3` çağrılıyor, çünkü şekil
matematiği ikinci bir yerde tekrarlansaydı er geç ondan sapardı.

### Added — 3B tetikleyici bölge: "buraya girince şu olsun"

`scene3d`'de kapı, kontrol noktası, tuzak, bonus pedi, boss arenası yoktu; hepsi
`solid3d(id, false)` + `carpisinca3` ile **taklit** ediliyordu. O taklidin iki
kusuru vardı ve bu katmanın var olma sebebi ikisi:

1. **Kanca çakışılan her karede çağrılıyordu** — saniyede 60 kez. İstenen ise
   "girince bir kez"; her oyun bu bayrağı kendi elinde tutmak zorundaydı.
2. **Bölge bir entity oluyordu**: çiziliyor, slot yiyor, geniş faza ve MTV
   çözümüne giriyor, `alive_count3d()` sayıyordu. Görünmez bir işaret için
   fazla bedel.

Bölgeler artık entity **değil**, ayrı düz dizilerde duruyor ve kare başına
giriş/çıkış **kenarı** hesaplanıyor.

- `trigger3d(x,y,z, sx,sy,sz, tag)` / `bolge3d` — kutu bölge (entity ile aynı
  "tam boy" sözleşmesi). `trigger_sphere3d(x,y,z, r, tag)` / `bolge_kure3d` —
  küre bölge; "şunun N birim yakınına gelince" için kutu kurmak tuhaftı.
- Üç kanca: `on_enter3d`/`girince3d` (bir kez), `on_exit3d`/`cikinca3d` (bir
  kez), `on_stay3d`/`icindeyken3d` (her kare — eski taklidin davranışı, artık
  *seçilerek*). Kanca içinde `ben3()` giren entity'yi, `trigger_id3d()` /
  `bolge_no3d()` hangi bölgenin tetiklediğini söyler; `oteki3()` **-1**, çünkü
  bölge entity değil ve önceki çarpışmadan kalan değeri bırakmak sessiz hataya
  davetiye olurdu.
- `trigger_once3d`/`bolge_bir_kere3d` — tek atım (kontrol noktası, bir kere
  anlatılan mesaj). **Tek gerçekten tek**: bölgede aynı anda iki gövde varsa
  bile giriş bir kez atar, çünkü tarama her entity için `_trg_on` bayrağını
  yeniden okuyor.
- `trigger_on3d`/`bolge_etkin3d`, `trigger_move3d`/`bolge_tasi3d` (asansör
  güvertesi, hareketli tuzak, aura), `inside3d`/`icinde3d`,
  `trigger_count3d`/`bolge_sayisi3d`, `trigger_show3d`/`bolge_goster3d`
  (tel kafes ayıklama çizimi — bölgeler normalde görünmez, bütün mesele o).
- **Kapatmak üyeliği de düşürür ve çıkış atmaz.** Kapalı bölge olay üretmez;
  aksi hâlde tek atımlık bir bölge arkasında sahte bir "çıkış" bırakırdı.
- **İçeride ölen entity için çıkış atılmaz**, üyeliği sessizce düşer: handle
  zaten geçersiz, kanca onunla bir şey yapamazdı. Ölümü izlemek `olunce3d`'nin
  işi.
- **Bölgeler bölümle birlikte gider.** Bölge *yerleştirilmiş geometridir* (kapı,
  tuzak); `carpisinca3`/`olunce3d` ise *kuraldır* ve bölümü aşar. Ayrım bilerek.
- Sıralama: bölgeler fizik ve çarpışmadan **sonra** (entity duvara itilmiş,
  nihai konumda), bölüm geçişinden **önce** (bir bölge kancası `bolum_gec3d()`
  çağırabilsin).
- `examples/scene3d_arena.tpr` üç kancayı da kullanıyor: bölüm başına tek atımlık
  **bonus pedi** (kutu, +50 skor + `iyilestir3d`), **zehir havuzu** (küre, her
  kare `hasar3d` — dokunulmazlık penceresi ısırığı kendisi sınırlıyor) ve
  havuzdan **çıkınca** kıvılcım + HUD göstergesinin sönmesi.
- 12 yeni regresyon testi (`tests/scene3d_engine.test.tpr`, 80 → 93). Hepsi
  bozma enjekte edilerek doğrulandı: kenar tespiti, etiket süzgeci, küre
  bölgenin *gövde* ölçmesi, ölüm-çıkış bastırması, bölüm temizliği, kapatma
  sessizliği ve iki gövdeli tek atım — her biri ilgili bozmada kırmızıya döndü.

### Added — gökyüzünde prosedürel yıldızlar

Gökyüzü düz bir degradeydi; gündüz-gece döngüsü geldikten sonra gecenin boş
olması iyice göze batıyordu.

Yıldızlar **gökyüzü shader'ında** üretiliyor: bakış yönü bir ızgaraya
yuvarlanıp hash'leniyor, eşiği geçen hücre bir yıldız oluyor. Parlaklık
hücreden hücreye değişiyor ve ufka yakın olanlar sönüyor.

Bu yerleşim bilinçli. Alternatif — yıldızları 2B nokta olarak çizmek — **dağların
önüne düşerdi**: 2B katman 3B sahneden sonra çizildiği için arazi onları
örtemezdi. Gökyüzü kubbesi zaten en arkada ve derinliğe yazmadan çiziliyor,
dolayısıyla örtüşme kendiliğinden doğru. Üstelik sıfır çizim çağrısı, sıfır
asset, ve web/Android'de de çalışıyor (iki shader varyantına da eklendi).

- `sky_stars3d(i)` / `yildiz3d(i)` — tame katmanı (0 kapalı, 1 tam)
- `stars3d(x)` / `yildiz3d_sabit(x)` — scene3d'de elle sabitleme
- `stars_auto3d()` / `yildiz_oto3d()` — **varsayılan**: gündüz-gece döngüsü
  açıkken gece çöktükçe beliriyorlar, gündüz kayboluyorlar

2 yeni test (142 → 144). Shader çıktısı penceresiz doğrulanamıyor; test
edilebilen şey **karar** — hangi saatte hangi yoğunluğun istendiği. İlk
sürümde bu karar `if` ile dağıtılmıştı ve "elle sabitleme yok sayılıyor"
bozması hiçbir testi kızartmıyordu; karar tek bir saf fonksiyona
(`_dn_star_out3`) alınınca yakalanır oldu.

### Added — su yüzeyi

Arazi geldiğinden beri vadiler kuruydu. Su, dünya çapında tek bir **yatay
düzlem** (göl/deniz seviyesi): arazinin o seviyenin altında kalan her yeri
sular altında.

- `water3d(y)` / `su3d`, `water_off3d`, `water_color3d(renk, alfa)` / `su_renk3d`
- `under_water3d(id)` / `su_altinda3d`, `under_water_at3d(x,y,z)`,
  `water_level3d()` — oyun mantığı için (nefes, hız, ses)
- **Yüzme fiziği** (`water_physics3d` ile kapatılabilir): suda yerçekimi
  azalıyor, üstel sürtünme başlıyor ve `jump3d` **zemin gerektirmiyor** —
  her basış bir yüzme vuruşu. Bu son madde olmadan suya düşen oyuncu dibe
  çakılıp bir daha çıkamazdı.

**Su en sonda çiziliyor.** Saydam ve dünyanın büyük kısmını kapladığı için,
opak cisimlerden önce çizilirse derinlik tamponuna yazıyor ve suyun *altında*
kalan her şey eleniyor — su, dibi göstermek yerine düz bir levhaya dönüyor.
(Entity'lerin iki geçişli çizilmesinin sebebi de aynı.) Saydam görünebilmesi
ışık shader'ındaki alfa düzeltmesine bağlıydı; ondan önce su opak bir levhaydı.

Sorgu, entity'nin **merkezini** ölçüyor (yarı bel hizası); ayak ucu ölçüsü su
kenarında yürürken sürekli açılıp kapanırdı.

Gerçek kaldırma kuvveti bilerek modellenmedi: cisim suda yavaşça batıyor.
Basit ve öngörülebilir; "kendiliğinden yüzen sandık" TODO'da.

5 yeni test (137 → 142). Çizim GPU'da ve penceresiz doğrulanamıyor ama fizik ve
sorgu saf matematik: yerçekimi azaltmasını, yüzme vuruşunu ve fizik kapatmasını
sökmek ilgili testleri kırmızıya döndürüyor. `examples/scene3d_terrain.tpr`
artık göllü.

### Added — builtin tablosu ↔ codegen ↔ LSP tutarlılık denetimi

Bir builtin üç yerde birden bilinmek zorunda (codegen, typeinfer tablosu, LSP)
ve bunlar **elle** senkron tutuluyordu. Ayrışmışlardı; ayrışmanın iki yönü de
sessizdi ve ikisi de ölçüldü:

- **Tabloda var, codegen'de yok (7):** `clock`, `toBool`, `toLower`, `toUpper`,
  `values`, `socket_recv`, `socket_select`. typecheck "sorun yok" diyor,
  kullanıcı çalışma anında "fonksiyon bulunamadı" alıyor.
- **Codegen'de var, tabloda yok (96):** o çağrılar **hiç denetlenmiyor**.
  Ölçülen fark: `str s = len("abc")` yakalanıyor ama `str s = pow("a","b")`
  sessizce geçiyordu — tabloda olmayan builtin'in dönüşü VOID sayıldığı için
  sonraki denetimler de atlanıyor.

`assert`'in yıllarca sessiz no-op kalması tam bu aileden bir hataydı: bir liste
gerçekliği yansıtmıyordu ve bunu söyleyen hiçbir şey yoktu.

- **`tests/builtin_audit.py`** üç listeyi kaynak dosyalarından çıkarıp
  karşılaştırıyor; `build.sh suites` ve CI'da koşuyor (derleme gerektirmez).
  Denetimin kendisi de bozma ile doğrulandı: tabloya hayalet bir isim eklemek
  ve tablodan gerçek bir builtin çıkarmak ayrı ayrı kırmızıya döndürüyor.
- **14 matematik builtin'i typeinfer tablosuna** eklendi (`pow`, `atan2`,
  `acos`, `hypot`, `round`, `trunc`, …). Dönüş tipleri `runtime_bindings.cpp`'den
  **okundu**, tahmin edilmedi — hepsi `VM_FLOAT`.
- **17 builtin LSP'ye** eklendi (tamamlama/hover yoktu): trigonometri ailesi,
  `startsWith`/`endsWith`/`indexOf`, `keys`, `clone`, `env`, `sha256`.
- Kalan **47 boşluk `KNOWN_GAPS` içinde takip ediliyor** — kapatılmadı ama
  artık görünür ve listeden silmek imza eklemek demek. Kullanıcı yüzü olmayan
  42 iç sembol (`wings_*`, `tls_*`, `arena_*`, …) `INTERNAL` listesinde,
  gerekçesiyle.

### Fixed — kalabalık oyuncuyu duvarın içine sokabiliyordu (duvardan geçme zinciri)

Çarpışma çözümü şu sırayla çalışıyordu: **(1)** hareketli gövdeleri duvarlardan
dışarı it, **(2)** hareketli gövdeleri birbirinden ayır. İkinci adım ayırmayı
yarı yarıya paylaştığı için, düşmanlar oyuncuyu duvara bastırdığında oyuncu
duvara doğru yarım adım geri gidiyordu — ve o kare bir daha düzeltilmiyordu.

Ölçüldü: kuzey duvarına bastıran kalabalıkta kalıcı batma **0 düşmanda 0.00,
4 düşmanda 0.15, 8 düşmanda 0.30 birim** (~0.33'te doyuyor). Köşede ve 45°
dönük duvarda da ~0.25.

Oyuncu duvarın içinde durunca kamera ışını **geometrinin içinden başlıyor** ve
kullanıcının bildirdiği zincir buradan geliyor: kameranın bozulması, duvarın
öbür tarafını görme, ulaşılmaması gereken yerlere çıkma. (Bu, oyunlarda tanıdık
bir sınıf: kamerayı geometriye sokup dünyanın dışına çıkmak.)

**Duvar çözümü artık kare sonunda TEKRAR çalışıyor** — dünya geometrisi
cisimlerden daha otoriter olmalı ve bunu söyleyen şey sıralamadır. Ölçüm
sonrası: 14 düşman ve 20 birim/sn baskıda bile batma 3.6e-07 (kayan nokta
gürültüsü). Köşeler ve dönük duvar da tam yüzeyde duruyor.

2 yeni test (120 → 122); ikinci geçiş kaldırıldığında ikisi de kırmızıya
dönüyor.

### Fixed — kamera dünyanın dışına çıkıyordu ("duvarların içinden geçiyorum")

Röntgen eklenirken duvar taraması kapatılmıştı ("saydamlık zaten görüş
sağlıyor"). Yanlıştı ve kullanıcı testinde çıktı: saydamlık kamerayla oyuncu
**arasındaki** cismi çözüyor, kameranın duvarın **arkasına** geçmesini değil.
Sırtını duvara dayayınca kamera arenanın dışına çıkıyor, dışarıdan bakınca
duvarlar arka yüz ayıklamasıyla kayboluyor — oyun "duvarların içinden
geçiyorum, yükseklik algım gitti" gibi görünüyor. Kamera dünyanın içinde kalmak
**zorunda**; saydamlık onun yerine geçemez, yanına gelir.

Duvar taraması geri geldi ve çözüm **iki aşamalı** oldu:

1. **Önce YÜKSELT** — engelin üstünden bakmayı dene (en fazla 74°, beş adım).
   Oyuncu ekranda aynı boyda kalır, yönelim korunur. Sırtını duvara dayamanın
   doğal karşılığı kameranın duvarın üstüne çıkmasıdır, oyuncunun ensesine
   yapışması değil — ilk şikâyet buydu.
2. **Yetmezse yakınlaştır** (dünya birimi tabanla). Son çare.

Katı gövde çarpışmasının sağlam olduğu ayrıca ölçüldü: arenanın dört duvarı,
silindir sütunu ve 45° dönük çapraz duvarı oyuncuyu tam yüzeylerinde durduruyor
(z=−14.9, x=14.9, …). Yani "içinden geçme" tamamen kamera kaynaklıydı.

### Added — engele yürümek tırmandırmıyor, zıplamak gerekiyor

Kullanıcı isteği üzerine davranış ölçüldü ve **regresyon testine bağlandı**:
alçak bir kutuya yürüyen oyuncu önünde duruyor (0.4, 1.0, 3.0 yüksekliklerinde
de), üstüne çıkmak için zıplamak gerekiyor. MTV en az batma eksenini seçtiği
için yanlış ayarlanmış bir çözüm burada "bedava tırmanma" üretebilirdi; iki test
(tırmanmama ve zıplayarak aşabilme) bunu artık kilitliyor.

### Changed — kamera artık engelden kaçmıyor, engeli SAYDAMLAŞTIRIYOR

Kamerayı duvara çarptıkça içeri çekmek yanlış çözümdü: duvara sırtını dayamak
kamerayı oyuncunun dibine sokuyor, yönelimi tamamen kaybettiriyordu. Aşağıdaki
mesafe düzeltmesi bunu yumuşattı ama kökten çözmedi — kullanıcı testinde hâlâ
"kamera engele takılıyor" olarak görüldü.

Üçüncü şahıs oyunlarının standart çözümü uygulandı: **kamera yerinde kalıyor,
kamerayla oyuncu arasına giren cisim saydam çiziliyor.** Oyuncu her zaman
görünür. Varsayılan AÇIK; eski davranış `kamera_seffaf3d(false)`.

- `camera_xray3d` / `kamera_seffaf3d`, `xray_alpha3d` / `seffaflik3d` (alfa 70).
- Röntgen açıkken duvar taraması kamerayı **çekmiyor**; arazi/zemin taraması ise
  her hâlükârda sürüyor — kameranın yerin altına girmesi saydamlıkla
  çözülebilecek bir şey değil, orada gerçekten dünyanın altını görürsün.
- Oyuncunun **kendisi** ve mermiler asla saydamlaşmaz (ilki amacın tersi olurdu,
  ikincisi yanından geçen her mermide duvarı yanıp söndürürdü).

**Çizim iki geçişe ayrıldı ve bu zorunlu:** saydam cisim opaklardan önce
çizilirse derinlik tamponuna yazar ve arkasındaki oyuncu elenir — yani duvar
saydam değil, delik gibi görünür. Saydamlar en sona kalıyor, böylece oyuncunun
pikselleri tamponda hazırken üstlerine karışıyorlar.

**Işık shader'ında alfa düzeltildi — saydamlığın çalışmasının ön koşulu bu.**
Stok raylib ışık shader'ı opak varsayımıyla yazılmış: `colDiffuse +
vec4(specular, 1.0)` terimi alfaya 1.0 **ekliyor**, ambient terimi de üstüne
pay koyuyor. 70/255 = 0.27'lik bir tint alfası böylece 1.54'e çıkıp 1.0'a
kırpılıyordu, yani saydam çizmek imkânsızdı — röntgen işaretlemesi doğru
çalıştığı hâlde ekranda hiçbir şey değişmiyordu (kullanıcı bildirimiyle
yakalandı). Alfa artık açıkça `texelColor.a * colDiffuse.a`: yüzeyin kendi
alfası çarpı tint alfası. Opak çizimlerde ikisi de 1 olduğu için mevcut
görüntü değişmiyor; 3B'de alfa kullanan tek yer bu özellik.

3 yeni test (115 → 118). **Dürüst sınır:** iki geçişin SIRASI ve alfa
karışımının kendisi penceresiz doğrulanamıyor (ikisi de GPU'da); işaretleme
mantığı test altında, çizim tarafı akıl yürütme + görsel testle doğrulandı.

### Fixed — arkada engel varken kamera oyuncunun dibine giriyordu

Kamera-engel çözümünde hem geri çekilme payı hem de "en yakın mesafe" **oran**
olarak ifade edilmişti: taban `0.12`, yani yörünge mesafesinin %12'si. Sonuç,
kameranın ne kadar uzakta kurulduğuna göre değişiyordu — `kamera_yorunge(p, 16,
...)` diyen bir sahnede arkadaki engel kamerayı oyuncunun **1.9 birim** yakınına
sokuyordu (pratikte kafasının içine), 40'lık bir kamerada ise 4.8 birime.
"En yakın mesafe" kavramının oranla ifade edilmesi baştan yanlıştı.

- `_cam_near3` (varsayılan 2.2) ve `_cam_pad3` (0.35) artık **dünya birimi** ve
  yörünge mesafesinden bağımsız. Ayarlanabilir: `camera_near3d`/`kamera_en_yakin3d`,
  `camera_pad3d`/`kamera_pay3d`, `camera_ease3d`/`kamera_yumusatma3d`.
- **Yumuşatma eklendi ve bilerek asimetrik:** içeri anında (yoksa kamera bir kare
  duvarın içinde kalır), dışarı kademeli — engelin arkasından çıkarken kameranın
  geri fırlaması, girmesinden daha rahatsız edici.
- Engel `near`'dan da yakınsa kamera duvara biraz girer. Bilinçli takas;
  alternatifi oyuncunun kafasının içinden bakmak.
- Kamera hedefi değişince (`camera_orbit`) yumuşatma durumu sıfırlanıyor, yeni
  bölüm önceki sahnede sıkışmış mesafeyi miras almıyor.

Karar mantığı saf fonksiyonlara ayrıldı (`_cam_allowed3`, `_cam_smooth3`) —
kamera konumu raylib'e yazıldığı için geri okunamıyor, dolayısıyla test
edilebilmesinin tek yolu buydu. 4 yeni test (111 → 115); eski oransal mantık
geri konduğunda ikisi, yumuşatma asimetrisi sökülünce biri kırmızıya dönüyor.

### Added — gündüz-gece döngüsü

Gökyüzü sabitti: sahne hangi saatte kurulduysa sonsuza kadar o saatteydi.

- `daynight3d(seconds_per_day)` / `gunduz_gece3d` — tam bir günün gerçek süresi.
- `set_time3d(hour)` / `saati_ayarla3d`, `freeze_time3d` / `saati_dondur3d` —
  "sahnem hep gün batımında olsun" isteyen oyun saati kurup dondurur.
- `time_of_day3d` / `gunun_saati3d`, `is_night3d` / `gece_mi3d`,
  `sun_height3d` / `gunes_yuksekligi3d` (+1 tepe, 0 ufuk, -1 ayaklar altında).

Gökyüzü gradyanı, güneşin **yönü ve rengi**, ortam ışığı ve sis rengi birlikte
değişiyor; şafak/gün batımında turuncu bir alacakaranlık bandı devreye giriyor.
**Gölgeler bedava dönüyor** — gölge haritası 0 numaralı ışığın yönünden türüyor,
o da güneşle birlikte dönüyor: sabah uzun gölgeler, öğlen kısa.

**Işık yönü gün boyu kesintisiz dönüyor ve ufkun altına inmiyor.** İlk sürümde
gece ışığı "güneşin tam karşısındaki ay"dı; bu, güneşin ufku geçtiği **karede**
ışık yönünü 180° atlatıyordu — gölgeler tek karede öbür tarafa sıçrıyor ve
ekran kare düşürmüş gibi görünüyordu (kullanıcı bildirimiyle yakalandı). Ayrıca
ufka paralel ışık gölge haritasını dejenere ediyor, gölgeler uzayıp titriyor;
şafak ve gün batımı tam o iki an. Işığın yüksekliği artık 0.22'nin altına
inmiyor, gece/gündüz farkını **renk ve ortam ışığı** taşıyor. Ölçüldü: adımın
CPU maliyeti kare başına ~0.5 µs, yani hissedilen şey işlem yükü değil bu
süreksizlikti.

Tamamen `lib/scene3d.tpr` içinde — tek satır C eklenmedi. Gerekli her şey
zaten vardı (`sun`, `ambient_light`, `sky`, `fog_sky` hepsi her kare
çağrılabilir ve ucuz: gökyüzü kubbesi bir kez kuruluyor, sonrası birkaç float).
Sis rengi her kare ufuktan yeniden alınıyor; alınmasaydı sis bütün gün
şafak rengiyle kalırdı. Saat duraklatmada donuyor — oyun durduysa zaman da
durmalı, yoksa menüden çıkınca gece olmuş buluyorsun.

6 yeni regresyon testi (105 → 111). Gökyüzü GPU'da çiziliyor ama saati süren
şey saf matematik ve hepsi penceresiz doğrulanıyor: saat sarmasını kaldırmak,
dondurmayı yok saymak ve renk karışımının kırpmasını sökmek ilgili testleri
kırmızıya döndürdü. Süreksizlik için ayrı bir test var — saati 18:00'in iki
yanından ince adımlarla geçirip ışık yönünün kare başına küçük değiştiğini
sınıyor; eski "karşı yöndeki ay" mantığı geri konduğunda kırmızıya dönüyor.

### Added — arazi katman boyama: çim / toprak / kar + eğimde kaya

Arazi tek renkti — yüz yirmi birimlik bir dünyanın tamamı aynı yeşil. Oysa
yükseklik de eğim de zaten elimizdeydi (fizik ikisini de kullanıyor), yani bu
iş yeni **veri** değil, o veriyi göstermeyi istiyordu.

- `terrain_paint3d(low, mid, high, rock, mid_y, high_y, rock_slope)` /
  `arazi_boya3d` — eşikler **dünya Y'si**, eğim derece. `terrain_natural3d(peak)`
  / `arazi_dogal3d` tek satırlık hazır palet.
- `terrain_layer3d(x, z)` / `arazi_katmani3d` — o noktada hangi katman
  (`LAYER_LOW/MID/HIGH/ROCK`). Oyun mantığı için **keskin** cevap verir (ayak
  sesi, hız, "karda mısın"); mesh boyaması ise sınırlarda yumuşak geçer. Göz
  gradyan ister, oyun kesin cevap.
- **Eğim yüksekliği ezer:** dik yüzeyde çim de kar da tutmaz, kaya çıkar.

Uygulama tarafında iki karar taşıyıcı:

1. **Renk mesh'in tepe noktalarına yazılıyor, shader'a değil.** Arazi sıradan
   bir model olarak kalıyor: doku, ışık, gölge ve sis yollarının hiçbiri
   değişmiyor, ayrı materyal yönetilmiyor. Mesh'i kendimiz üretmiyoruz da —
   `GenMeshHeightmap`'in üçgenlemesi tek doğruluk kaynağı olarak kalsın diye
   yalnız renk VBO'su ekleniyor (`tm3_terrain_height` o üçgenlemeyi taklit
   ediyor; ayrışırlarsa fizik görselden kayar).
2. **Işık shader'ı düzeltildi:** `texelColor` artık `fragColor` ile çarpılıyor.
   Stok raylib ışık shader'ı tepe rengini vertex'ten fragment'a taşıyıp
   **kullanmıyordu**, yani boyama görünmezdi. Renk tamponu olmayan mesh'lerde
   raylib öznitelik varsayılanını beyaz yaptığı için bu değişiklik mevcut
   hiçbir çizimi etkilemiyor.

**Sıra önemsiz:** katman ayarı mesh üretim anında uygulandığı için "önce
katman, sonra arazi" zorunluluğu doğardı — yanlış sırada hiçbir şey olmayan,
hata da vermeyen sessiz bir tuzak. Onun yerine `scene3d` arazi parametrelerini
saklıyor ve katman değişince araziyi yeniden kuruyor.

Varsayılan eşikler (tepenin %35'i / %62'si) **ölçülerek** seçildi: Perlin
gürültüsü pratikte `sy`'ye ulaşmıyor, tepe genelde %80 civarında kalıyor —
oranları doğrudan yüksek tutmak karı "en uç iki noktaya" düşürüyordu. Seçilen
değerler üç ayrı tohumda da dengeli dağılım veriyor.

3 yeni regresyon testi (102 → 105). Mesh boyaması GPU'da olup bitiyor ve
penceresiz doğrulanamaz, ama **sınıflandırma** saf matematik ve yükseklik
verisi pencere olmadan da saklanıyor — boyama ile oyun mantığı aynı eşikleri
okuduğu için asıl kural test altında. Eşikleri ters çevirmek ve (C tarafında)
eğim kuralını devre dışı bırakmak ilgili testleri kırmızıya döndürdü.

### Added — 3B'de gamepad: çubuk, tetik, menü

tame'de bağlamalar zaten vardı (`gamepad_down`, `gamepad_axis`, ...); `scene3d`
onları **hiç okumuyordu**, yani 3B oyunlar kolla oynanmıyordu. Artık kol takılıysa
kendiliğinden çalışır — oyunun tek satır girdi kodu yazması gerekmez.

- **Sol çubuk hareket, sağ çubuk bakış, A zıpla, START duraklat.** Klavye ve
  dokunmatik aynı anda açık kalır; biri diğerini kapatmıyor.
- **`move3d` artık analog büyüklüğü koruyor.** Eskiden girdi vektörü *koşulsuz*
  normalize ediliyordu, yani her girdi tam hızdı. Klavye/dokunmatik için farksız
  (ikisi de zaten 1 üretiyor), kol için analogluğun tamamen kaybı demekti —
  çubuğu yarım itmek koşmakla aynı şeydi. Büyüklük 1'i **aşarsa** hâlâ normalize
  ediliyor, yani çapraz gitmek düz gitmekten hızlı değil.
- **Ölü bölge yeniden ölçekliyor.** Eşiği ham değere uygulayıp bırakmak, çubuk
  eşiği geçtiği anda hızın 0'dan 0.22'ye sıçraması demekti; kalan aralık 0..1'e
  yayılıyor.
- **Menülerde imleç.** Duraklat menüsünde üç düğme var ve Enter hep ilkine
  gidiyordu — kolla "Yeniden" seçilemezdi. Yukarı/aşağı (D-pad, sol çubuk,
  klavye okları) + A/Enter onay, B/ESC geri. İmleç 0'da başladığı için eski
  "Enter = ilk düğme" davranışı birebir korunuyor; uçlarda **sarmıyor**.
- Ayarlar: `gamepad3d`/`kol3d` (kapat/aç), `gamepad_id3d`, `stick_deadzone3d`,
  `gamepad_look_speed3d`, `gamepad_active3d`/`kol_bagli_mi3d`.
- **Okuma tek yere hapsedildi** (`_read_gamepad3()`, `play3d` içinden kare başına
  bir kez) — dokunmatikle birebir aynı desen. Sebebi mimari: raylib'in girdi
  çağrıları pencere ister, motorun fizik/çarpışma katmanı ise pencere **açmadan**
  test ediliyor. Ölü bölge matematiği de cihaz okumasından ayrı bir saf
  fonksiyona (`_gp_curve3`) alındı, aynı gerekçeyle.
- 7 yeni regresyon testi (95 → 102), hepsi bozma enjekte edilerek doğrulandı:
  koşulsuz normalize, normalize'ın hiç olmaması, ölçeklenmeyen ölü bölge,
  sınırsız imleç ve seçimi yok sayan onay — beşi de ilgili testi kırmızıya
  döndürdü.

### Fixed — kapanan tetikleyici bölge sahte "çıkış" atıyordu

Tek atımlık bir bölge, **tarama ortasında** kapanabiliyor: bölgede zaten duran
bir gövde işlendikten sonra ikinci bir gövde girip bölgeyi kapatırsa, birincisi
o karenin üyelik kümesine çoktan yazılmış oluyordu. Sonraki kare onu "artık
kümede yok" diye görüp `cikinca3d` kancasını çağırıyordu — oyuncu bölgeden hiç
çıkmamışken. Çıkış geçidi artık bölgenin açık olduğunu da kontrol ediyor:
**kapalı bölge hiçbir olay üretmez.**

Kapatmanın üyeliği düşürmesi bunu tek başına engellemiyordu; iki ayrı iş
yapıyorlar (üyelik düşürme `inside3d()`'nin kapanır kapanmaz doğru cevap
vermesi için). Tek gövdeyle senaryo hiç görünmüyor — mevcut `tek atım` testi
bu yüzden yakalayamıyordu; iki gövdeli yeni bir regresyon testi eklendi ve
koruma sökülerek kırmızıya döndüğü doğrulandı.

### Added — `heal3d` / `iyilestir3d`: can vermenin doğru yolu

Şifa için tek yol `damage3d(id, -n)` ya da `health3d(id, n)` idi; ikisi de
yanlış araçtı:

- `damage3d(-n)` **dokunulmazlık penceresi açıyor**, yani şifa alan oyuncu bir
  de hasara bağışık kalıyordu. Şifa "vurulmadın" demek değil.
- `health3d(n)` can sistemini **yeniden kuruyor** (hp *ve* hpmax = n), yani
  120 canlı bir gövdeye 100 uygulamak canını düşürürdü.

`heal3d` hpmax'ı aşmadan ekler, dokunulmazlığa dokunmaz, can sistemi kurulmamış
entity'yi yok sayar. `examples/scene3d_arena.tpr` bonus pedi artık bunu
kullanıyor.

### Added — 3B kalıcılık: rekor ve bölüm ilerlemesi artık kaydediliyor

tame `save_data`/`load_data` veriyordu (masaüstünde CWD, Android'de
`internalDataPath`) ama `scene3d` kullanmıyordu: rekor da, açılan bölüm de oyunla
birlikte yok oluyordu. arcade'de ikisi de vardı.

**OPT-IN (`save_progress3d()` / `kayit_ac3d()`), bilerek:** kalıcılık *diske
yazmak* demek ve motor bunu istenmeden yapmamalı — aksi hâlde her örnek
çalıştırması çalışma dizinine dosya bırakırdı. Açan oyun tek satırla açar.

- **Rekor.** `best_score3d()` / `rekor3d()`, `new_record3d()` /
  `rekor_kirildi3d()`. Skor **doğal kontrol noktasında** işleniyor —
  `game_over3d()` içinde, çünkü hem kaybetme hem kazanma oradan geçiyor. Her
  `score3d_add` için diske yazmak saçma olurdu.
- **Bölüm ilerlemesi.** `level_done3d(k)` / `bolum_bitti_mi3d`,
  `unlocked_level3d()` / `acik_bolum3d`. `next_level3d()` çağrılması "bu bölüm
  TEMİZLENDİ" demektir, işaretleme orada; `goto_level3d(n)` ise serbest atlama
  (menü, hile, yeniden başlatma) ve **işaretlemiyor** — yoksa oyuncu hiç
  görmediği bölümü geçmiş sayılırdı.
- `unlocked_level3d()` **kesintisiz** sayıyor: 3. bölüm bitmiş ama 2. bitmemişse
  cevap 2. Aksi hâlde oyuncu atladığı bölümü hiç görmezdi.
- Anahtar sahne başlığından türüyor, yani iki farklı oyun birbirinin rekorunu
  ezmiyor. arcade ile aynı dosya deseni, farklı önek (`scene3d_best_*`,
  `scene3d_lvl_*`); `.gitignore`'a arcade'inkilerin yanına eklendi.
- Menü katmanı bağlandı: başlangıç ekranı rekoru, oyun-bitti ekranı ya rekoru ya
  da **"YENI REKOR!"** rozetini gösteriyor. `restart3d()` rozeti sıfırlıyor
  (rozet yeni ele ait), kalıcı rekorun kendisi duruyor.
- `scene3d_reset()` **belleği** sıfırlıyor, **diski** değil: "sahneyi baştan kur"
  ≠ "oyuncunun rekorunu sil".

**Android'de gerçek bir çökme çıktı ve emülatör kurulumu olmasa görülmezdi.**
`kayit_ac3d()` üst düzeyde, yani `oyna3d()`den — dolayısıyla `InitWindow`'dan —
önce çağrılıyor. Android'de raylib'in dosya yolu göreli adlar için
`AAssetManager`'a düşüyor (`LoadFileText` → `android_fopen` →
`AAssetManager_open`) ve asset manager ancak aktivite ayağa kalkınca kuruluyor;
öncesinde NULL mutex üzerinde SIGSEGV. Masaüstünde raylib düz `fopen` kullandığı
için 80 testin hepsi geçiyordu — hata yalnız cihazda vardı. İki yerden düzeltildi:

- `tame_impl_save_data`/`load_data` artık **yalnız Android'de** pencere hazır mı
  diye bakıyor ve hazır değilse çökmek yerine "veri yok" diyor. Guard'ı her
  platforma koymak motorun **headless test edilebilirliğini** kırardı (arazi
  fiziğinde bilerek korunan özellik) — nitekim ilk denemede kalıcılık testleri
  tam bu yüzden düştü, o yüzden `PLATFORM_ANDROID` ile sınırlandı.
- `play3d()` pencereden **sonra** kalıcılığı koşulsuz yeniden okuyor (idempotent).
  Doğru okuma anı orası; üst düzeydeki ilk okuma Android'de boş dönüyor.

7 test eklendi; üçü bilerek hata sokularak doğrulandı. **Bir test zayıf çıktı ve
bu ölçülerek bulundu:** `goto_level3d`'yi "bitti" saydıran bozma testi
geçiyordu — çünkü test `scene3d_reset()` sonrası doğrudan `goto_level3d(3)`
çağırıyordu ve `_cur_lvl3` hâlâ 0 olduğu için işaretleme zaten erken dönüyordu.
Test artık önce gerçekten 1. bölüme giriyor, sonra atlıyor.

### Added — düşman engelden kaçınıyor: `chase3d` artık duvara toslamıyor

`chase3d` düz çizgi kovalıyordu: düşman duvara dayanıp orada titriyordu. Bir 3B
oyunda en çok göze batan kusur buydu. **Varsayılan AÇIK** — bu bir özellik değil
kusur düzeltmesi; eski davranışı isteyen (uçan düşman, duvarsız arena)
`chase_direct3d()` / `chase_avoid3d(false)` diyebilir.

Navmesh/A* değil, bilerek: bu bir preset motor, sahne tamamen dinamik ve
duvarlar da entity. Yön taraması **durum tutmuyor**, her karede sıfırdan karar
veriyor — duvar hareket etse, yıkılsa ya da yeni duvar doğsa hiçbir veri yapısını
tazelemek gerekmiyor. Bedeli belgeli: tek başına U biçimli bir tuzaktan çıkamaz
(yerel minimum); gerçek labirent isteyen oyun kendi yolunu `set3vel` ile sürer.

İki şey **ölçülerek** bulundu, ikisi de load-bearing:

- **Tarafa bağlanma şart.** İlk sürüm her karede "hedefe en yakın açık yön"ü
  sıfırdan seçiyordu. Simetrik bir duvarın önünde bu taraf değiştirip duruyor,
  düşman ilerlemeden titriyordu — ölçüldü: `vx` her kare **+6.5 ↔ −6.9**
  arasında zıplıyordu. Artık seçilen taraf `Ent3.avoid`da saklanıyor ve yol
  açılana kadar korunuyor; seçili taraf tamamen kapanırsa taraf çevriliyor
  (köşede kalıcı kilit olmasın).
- **Engel, hareket edenin yarıçapı kadar ŞİŞİRİLMELİ.** Işın sıfır kalınlıkta,
  gövde değil: merkezden "açık" görünen yol gövdeyi duvarın köşesine takıyordu.
  Ölçüldü — düşman köşede **tam olarak** donuyordu (konum 7 basamağa kadar
  sabit: fizik ilerletiyor, çarpışma birebir geri itiyordu). Klasik
  "konfigürasyon uzayı" numarası: engeli yarıçap kadar büyüt, nokta için açık
  olan yol gövde için de açık olsun.

Y aralığı örtüşmeyen duvarlar taramada atlanıyor, yani üst geçit gibi yapılar
yolu kapatmıyor.

Mevcut bir testin **niyeti ile ölçtüğü şey ayrıştı** ve düzeltildi:
`t_enemy_blocked_by_wall` "240 kare sonra z < 5" diye bakıyordu, oysa niyeti
katı-gövde garantisiydi. Kaçınma gelince düşman duvarın **etrafından** dolaşıp
z > 5'e çıkıyor — hiçbir şeyin içinden geçmeden. Test artık gerçek değişmezi
ölçüyor (simülasyon boyunca duvarla hiç örtüşmeme) ve ikiye ayrıldı: kaçınma
kapalıyken geçemez, açıkken dolaşarak geçer. 6 yeni test; üçü bilerek hata
sokularak doğrulandı (bağlanmayı kaldır, şişirmeyi kaldır, kaçınmayı kapat).

### Added — arazi eğimi: yamaç sınırı, kayma, ve kamerayı tepeden çıkarma

Faz 10 dünyayı sürekli bir yüzey yaptı ama iki ödün bırakmıştı: oyuncu dik
yamaçları da tırmanabiliyordu ve kamera tepenin içine girip sahneyi topraktan
gösteriyordu. İkisi de kapandı.

**Yeni bir C binding'i gerekmedi.** STATUS.md `tm3_terrain_normal(x, z)`
öneriyordu; ama `terrain_height3d` zaten mesh'in üçgenlemesini birebir taklit
ettiği için yüzey normali komşu örneklerden **merkezi farkla** saf Tulpar'da
türetilebiliyor. Böylece 5 noktalık bağlama da, `wasm/dist` + `android/dist`
arşivlerini yeniden derlemek de tamamen atlandı ve özellik üç hedefte anında
çalıştı. Merkezi fark hücre sınırlarını ayrıca yumuşatıyor — üçgen bazlı kesin
normal keskin sıçrar ve kayma titrerdi.

- **`slope_limit3d(derece)` / `egim_siniri3d`** — bundan dik yamaçlarda entity
  tırmanamaz, yamaç aşağı kayar. **Varsayılan kapalı**, bilerek: eğim sınırı
  doğruluk değil **tasarım tercihi** (bazı oyunlar serbest tırmanma ister).
  Açmayan sahne bit-bit eskisi gibi çalışır.
- **`slide_accel3d(a)` / `kayma_ivmesi3d`** — kayma ivmesi.
- **`terrain_up3d(x, z)`** yüzeyin "düzlüğü": normalin Y bileşeni, yani eğim
  açısının **kosinüsü** (1 = düz, 0 = dik duvar). Derece değil, çünkü dilde
  `acos` yok ve karşılaştırma zaten kosinüs üzerinden yapılıyor — açıya çevirip
  geri dönmek hem gereksiz hem kayıplı olurdu. `terrain_steep3d` /
  `arazi_dik_mi3d` sınırla karşılaştırıp doğrudan cevap veriyor.
- Yamaç aşağı yön ayrıca hesaplanmıyor: normalin **yatay bileşeni** zaten
  tepeden dışarı, yani yamaç aşağı bakıyor.
- **Kamera ışını artık zemini görüyor.** Arazide kapalı biçimli bir kesişim yok,
  o yüzden ışın boyunca 14 örnek yürünüp zeminin altına düşülen ilk yer
  bulunuyor. `_floor_at3` kullanıldığı için **rampalar da bedavaya** kapsandı —
  onlar da `TAG_WALL` olmadıkları için eski kutu taramasının dışındaydı.

6 regresyon testi eklendi (61 → 67) ve üçü bilerek hata sokularak doğrulandı.
**Yön testinin ilk hâli yetersizdi ve bu ölçülerek bulundu:** "bitiş zemini
başlangıçtan alçak" diye ölçüyordu ve kayma yönü tersine çevrilince bile
geçiyordu — entity yamaç yukarı kayıp arazinin **ayak izinden çıkıyor**, dışarıda
yükseklik taban 0'a dönüyor ve "alçaldı" sanılıyordu. Test artık yönü doğrudan
ölçüyor (hareket vektörünün yamaç-aşağı yönüyle iç çarpımı; ters kurulumda
−9.5) ve entity'nin ayak izinde kaldığını ayrıca sabitliyor.

Yan düzeltme: `scene3d_reset()` eğim durumunu da temizliyor. Temizlemediği için
testler sıraya bağımlıydı — "varsayılan kapalı" testi bir öncekinin bıraktığı
sınırı ölçüyordu.

### Added — 3B menü/UI katmanı: başlangıç ekranı, duraklat, yeniden başla (Faz 11)

Motor Faz 7-10'da "üstüne oyun yazılabilir" hale gelmişti ama **yayınlanabilir**
değildi. Oyun-bitti ekranı yalnız yazı basıyordu: hiçbir tuş iş yapmıyor,
yeniden başlamanın yolu yok, tek çıkış pencereyi kapatmak. `arcade`'de bunların
hepsi vardı; 3B'de yoktu.

**Ön koşul bir tame binding'i çıktı.** raylib `InitWindow`'da çıkış tuşunu ESC'ye
kuruyor — ESC'ye basıldığında `WindowShouldClose()` true dönüyor ve oyun döngüsü
bitiyor, yani ESC Tulpar tarafında **hiç yakalanamıyordu**. Duraklat menüsünün
kurulamamasının tek sebebi buydu. `tm_exit_key(k)` eklendi (sarmalayıcılar
`exit_key` / `cikis_tusu`); `scene3d` açılışta `exit_key(K_NONE)` çağırarak
kestirmeyi kapatıyor ve ESC sıradan bir tuşa dönüşüyor.

- **`menu3d(baslik, altbaslik)` / `baslangic3d`** — başlangıç ekranı, **opt-in**.
  Çağırmayan sahne bit-bit eskisi gibi doğrudan oyuna girer.
- **Duraklat** (ESC / P / GERİ): Devam · Yeniden · Çıkış. Duraklatınca oyun
  gerçekten **donar** — bakış, `update`, fizik, çarpışma ve parçacık adımlarının
  hepsi atlanır; sahne yine çizilir, yalnız ilerlemez.
- **Oyun-bitti ekranı** artık gerçek bir ekran: skor + "Tekrar Oyna" · "Çıkış".
- **`restart3d()` / `yeniden3d()`** sırayla: bölüm kaydedilmişse en küçüğüne
  döner; yoksa `on_restart3d(fn)` kancasını çağırır; o da yoksa yalnız
  skoru/durumu sıfırlar. Sonuncusu **belgelenmiş bir sınır**: sahneyi kuran şey
  `setup` ve setup kancaları da kaydediyor — motorun onu tek başına tekrarlaması
  kancaları çoğaltırdı.
- Her düğme **klavye + fare + dokunmatik** ile çalışıyor (Android hedefi), ölçüler
  pencereye oransal. Menü açıkken imleç kilidi otomatik bırakılıyor; FPS modunda
  imleç kilitli geldiği için aksi hâlde düğmeye tıklanamazdı.
- Yan kazanç: **`is_over3d()`/`bitti_mi3d()`** ve **`alive_count3d()`** —
  `arcade`'de karşılıkları vardı, 3B'de yoktu. İkincisi ölü slot'ları saymıyor
  (`length(_e3)` slot geri kullanımı yüzünden yanıltır).

9 regresyon testi eklendi (`tests/scene3d_engine.test.tpr` 52 → 61). Biri
yazılırken gerçek bir hata yakaladı: yeniden-başlatma kancası `int` global'de
saklanıyordu ve fonksiyon referansı natif i64 global'e yazılırken kırpılıyordu,
`call()` hiçbir şey çağırmıyordu — dosyadaki diğer kancalar (`_setup3_fn`,
`_update3_fn`, `_hud3_fn`) zaten `var` kullanıyordu.

Üç hedefte de doğrulandı: Linux, Android (arm64 + x86_64, emülatöre kuruldu),
web (wasm). Yeni binding yüzünden `android/dist` ve `wasm/dist` arşivleri
yeniden derlendi.

### Fixed — fonksiyon yereli aynı adlı global'i eziyordu (AOT codegen)

```tulpar
func inner() { int p = 0; while (p < 5) { p = p + 1; } }
int p = 99;  inner();  print(p);   // 99 değil, 5
```

Sessizce yanlış sonuç veren bir derleyici hatası; her Tulpar programını
etkiliyordu, 3B'ye özgü değildi. Faz 9'da bir çarpışma hatası ararken beni bir
kez yanlış ize sürüklemişti (probe üst-düzey `int p` kullanıyordu).

**Sebep:** `AST_VARIABLE_DECL`'in iki global kısayolu da — natif `int` global ve
boxed VMValue global — yalnızca *"bu adda bir modül-düzeyi global var mı?"* diye
soruyor, bildirimin **fonksiyon gövdesi içinde** olup olmadığına bakmıyordu.
Fonksiyonun kendi `int p = 0;`i doğrudan global'e yazıyor ve yerel hiç
ayrılmıyordu; sonraki `p = p + 1` de doğal olarak global'i sürüyordu.

**Neden bu kadar keyfî görünüyordu:** parametreler etkilenmiyordu (fonksiyon
girişinde gerçek alloca alıyorlar), salt-okuyan fonksiyonlar da. Ölçülen matris:
yerel `int`/`float`/`str` bildirimi ve `for`-init bozuk; parametre ve salt-okuma
sağlam.

**Düzeltme:** her iki kısayol da yalnız kök scope'ta geçerli. Main'in scope'u
kök (parent'ı yok) ve her fonksiyon/lambda gövdesi onun üstüne biniyor — bir
fonksiyonun global'i *okuyabilmesinin* sebebi zaten bu, yani doğru sinyal
kodda hazırdı. Üst düzey `if`/`while` blokları bilerek "üst düzey" sayılıyor:
bloklar scope açmıyor ve blok kapsamı olmayan bir dilde oradaki yeniden bildirim
gerçekten aynı değişkendir.

`tests/global_shadow.test.tpr` (10 test) yalnız ezilmemeyi değil **ters
sözleşmeyi** de sabitliyor: fonksiyon global'i hâlâ okuyabilmeli ve
ATAYABİLMELİ — `scene3d`'nin `_lvl_pending3 = n` deseni, `arcade`/`wings`'in
tamamı buna dayanıyor; fazla hevesli bir düzeltme her şeyi bozardı. Düzeltme
geri alınarak doğrulandı: 6 test kırmızıya döndü, 4 ters-sözleşme testi yeşil
kaldı.

### Performance — çarpışmaya geniş faz: 200 entity'de 15.4 ms → 1.12 ms

`_s3_collision` her kare tüm çiftleri gezip her biri için `_overlap3` / `_mtv3`
çağırıyordu. Önce **ölçüldü**, ve ölçüm beklentiyi yanlışladı.

Maliyet (headless, 60fps bütçesi 16.6 ms): 50 entity 0.87 ms, 100 → 3.88,
**200 → 15.4** (bütçenin %92'si), 400 → 57, 800 → 258.

Şüpheli `Ent3` struct kopyalarıydı — her çift testi diziden iki struct çekiyor.
Mikro-ölçüm (200 entity = 40.000 çift) onu çürüttü: boş döngü ~0 ms, çift başına
iki struct kopyası 1.8 ms, gerçek `_overlap3` **23.7 ms**. Yük kopyada değil,
zincirin kendisindeydi: şekil seçimi, `Ent3`i **değerle** alan yardımcılar
(`_is_round3`, `_radius3`), tekrar tekrar dizi okuması. Yani doğru hamle zinciri
hızlandırmak değil, **hiç çağırmamak**.

- **Geniş faz.** Kareye bir kez düz float dizilerine konum + kapsayan küre
  yarıçapı yazılıyor; kapsayan küreleri ayrık olan çiftler zincire hiç girmiyor.
  Eleme struct kopyasından **önce** duruyor, böylece o 1.8 ms de kazanılıyor.
- **Yarıçap = kutunun köşegen yarısı.** Üç şeklin de üstünü örtüyor, o yüzden
  eleme korumalı: kutuyu tanımı gereği kapsar ve **yaw'dan bağımsızdır**
  (döndürme kürenin yarıçapını değiştirmez → OBB/SAT güvende); küreyi kapsar
  (yarıçapı `sx*0.5`, köşegen yarısı ondan büyük); silindiri Minkowski
  eşitsizliği gereği kapsar.
- **Diziler yalnızca eleme için.** `alive`/`tag`/`solid` kararları hâlâ `_e3`ten
  okunuyor — bir kanca ortasında `kill3d`/`spawn3` çağırırsa otorite tek yerde
  kalsın. Konum ise elemeyi doğrudan etkilediğinden üç mutasyon noktasında
  senkron tutuluyor: `_apply_mtv3` (ayırma taramanın ORTASINDA entity oynatır),
  `set3pos` (kancadan ışınlanma), `_alloc_slot3` (geri kullanılan slot'ta ölen
  entity'nin konumu duruyordu).

**Sonuç:** 200 entity 15.4 → **1.12 ms** (bütçenin %92'si → %6.7), 800 entity
258 → 16.8 ms. Her ölçekte ~14×; pratik tavan ~200'den ~800 entity'e çıktı.
Algoritma **hâlâ O(n²)** — uniform grid asimptotik çözüm olmayı sürdürüyor, ama
artık çok daha ucuz, çünkü düz konum/yarıçap dizileri grid'in zaten ihtiyaç
duyacağı zemin.

Üç regresyon testi eklendi ve üçü de **bilerek hata sokularak** doğrulandı:
elemeyi fazla hevesli yapmak `_bp_far3 ⟹ ¬_overlap3` değişmezini 26 ihlalle
düşürdü (ve gerçek bir oynanış testini de kırdı), elemeyi sessizce devre dışı
bırakmak `_prunes`i, senkronu kaldırmak `_sync_after_push`ı kırmızıya döndürdü.

### Fixed — typecheck artık `import`'u takip ediyor (`assert` hatasının kök nedeni)

`assert`'in bool koşullarda hiç başarısız olmaması tek bir yazım hatası değildi;
**yapısal bir körlüğün belirtisiydi.** Denetim onu kovaladı ve zincirin tamamını
buldu.

- **`assert_eq_bool` de no-op'muş.** İmzası `(int actual, int expected)`,
  normalleştirmesi `actual != 0`. Bool için `!= 0` **her zaman true** — iki taraf
  da 1'e normalleşiyor, iddia asla başarısız olamıyor. **15 dosyada 77 çağrı**
  hiçbir şey doğrulamıyordu. `assert` ile aynı düzeltme: parametreler tipsiz,
  kontrol doğruluk-değeri üzerinden. Düzeltmeden sonra 54 paket hâlâ geçti —
  iddialar doğruymuş, yalnızca denetlenmiyorlarmış.

- **Asıl bulgu: typeinfer hiçbir modülün kaynağını açmıyordu.** Argüman denetimi
  zaten vardı ve `assert(x < y, msg)`'yi (`bool` → `int cond`) ilk görüşte
  reddederdi — ama `assert`'ün imzasını hiç görmedi. Yani `test`, `wings`,
  `router`, `orm`, `scene3d`, `arcade`: **tüm stdlib çağrıları denetimsizdi.**
  `typeinfer_program` artık AOT ile aynı çözüm sırasını (gömülü stdlib → düz yol
  → `<ad>.tpr` → `tulpar_modules/`) kullanarak modülleri parse ediyor ve yalnızca
  **imzalarını** kaydediyor. Gövdeler denetlenmiyor: stdlib içini her kullanıcı
  derlemesinde denetlemek hem yavaş hem gürültülü olurdu, üstelik modülün kendi
  tanıları onu düzenleyene aittir. Ön-geçiş maliyeti ölçüldü: fark yok (~6ms).

- **Yeni tanı — sabit karşılaştırma.** `==`/`!=` operandları farklı skaler
  tiplerse uyarı verilir. Çalışma zamanı önce tip etiketine baktığından `b == 1`
  hep false, `b != 0` hep **true**'dur ve hiçbiri çağrı yerinde görünmez.
  `int`/`float` bilerek dışarıda: sayısal terfi `1 == 1.0`'ı gerçekten doğru
  yapar.

- **Üç yanlış pozitif ayıklandı.** İmzalar görünür olunca kod tabanında 461 uyarı
  belirdi; **418'i tek bir sebeptendi** — `json` katı bir tip gibi ele alınıyordu,
  oysa Tulpar'ın dinamik tipi. Artık iki yönde de uyumlu. Kalan ikisi: `if
  (<tipsiz parametre>)` ve `if (<json>)` — scene3d/arcade/wings'in on/off ev
  stili, tip bilgisi taşımadıkları için uyarmak yapısal olarak yanlış pozitif;
  ve `int x = <bool>` **store**'da serbest, çünkü AOT gerçekten dönüştürüyor
  (`tests/bool_to_int_coerce.test.tpr`). 461 → 6, ve kalan 6'nın hepsi bu
  çalışmadan önce de vardı (ölçülerek doğrulandı). Net etki: `lib/scene3d.tpr`
  eskiden 5 yanlış pozitif üretiyordu, artık üretmiyor.

**Dilde kalan asimetri:** `int x = true` ve `x = true` dönüşüyor, `f(true)` →
`int` parametresi **dönüşmüyor**. `assert` hatası tam olarak bu boşlukta doğdu.
Typecheck artık yakalıyor; asıl çözüm parametre bağlamayı store ile aynı hale
getirmek olur (STATUS.md backlog'unda 🟡).

Regresyon: `tests/typeinfer/{pass,fail}/` altına 6 fixture — biri doğrudan
`assert`'in ölüm senaryosu (`assert_eq_int(true, false)` reddedilmeli), biri de
`int`/`float` ile `json` jokerinin serbest kaldığını sabitliyor. Üç `fail`
fixture'ının **doğru mesajla** reddedildiği tek tek doğrulandı.

### Added — gerçek arazi: yükseklik haritalı dünya (Faz 10)

Faz 9'un rampası dünyayı düz düzlemden kurtardı ama sınırlıydı: kama biçimli
entity'ler, kademeli çizim, elle yerleştirme. Arazi gerçek çözüm — bir yükseklik
haritasından üretilmiş **tek mesh** ve her `(x, z)` için **sürekli yükseklik**.

- **`tm3_terrain_gen(res, sx, sy, sz, base, scale, seed)`** — Perlin
  gürültüsünden prosedürel arazi; **asset dosyası gerekmez**.
  **`tm3_terrain_load(path, ...)`** — gri tonlamalı yükseklik haritası
  dosyasından. İkisi de **normal bir MODEL handle'ı** dönüyor: çizim, gölge,
  ışık ve gölge geçişinin display-list kaydı zaten model handle'ı üzerinden
  çalıştığı için arazi üçünü de bedavaya alıyor. Ayrı bir `Model` tutulsaydı
  hepsini elden bağlamak gerekirdi.
- **`tm3_terrain_height(x, z)`** — yüzeyin dünya Y'si. Örnekleme
  `GenMeshHeightmap`'in **üçgenlemesini birebir taklit ediyor**, düz bilineer
  değil: mesh her hücreyi köşegenden iki üçgene bölüyor ve bilineer o köşegende
  mesh'ten sapıyor — oyuncu görünürde zeminin altına gömülür ya da üstünde
  yüzerdi. Fizik ile görselin uyuşması buna bağlı.
- **`scene3d`:** `terrain3d` / `arazi3d`, `terrain_file3d` / `arazi_dosya3d`,
  `terrain_color3d`, `zemin_yukseklik3d`. Zemin yüksekliği artık tek bir yerden
  (`_floor_at3`) geliyor: arazi varsa onun yüzeyi, yoksa düz zemin — **rampalar
  her iki durumda da üstüne binebiliyor**. Yerçekimi, zıplama ve kamera
  otomatik uyum sağlıyor; arazi kullanmayan sahneler bit-bit aynı kalıyor.

**Yükseklik verisi ile mesh kasten ayrı tutuluyor.** Gri değerleri çıkarmak saf
CPU işi, mesh üretmek ise GPU'ya yükleme yapıyor (`GenMeshHeightmap` sonunda
`UploadMesh` çağırıyor). Pencere yokken yükseklik verisi yine saklanıyor ve
model handle'ı `-1` dönüyor — böylece **arazi fiziği pencere açmadan headless
test edilebiliyor**, yalnız çizim devre dışı kalıyor. Motorun arazi testleri
(5 adet) bu ayrım sayesinde var.

Örnek: `examples/scene3d_terrain.tpr` — 120×120 birimlik prosedürel açık dünya;
altınlar `arazi_yukseklik3d` ile tam yüzeye oturtuluyor. Motor **49 headless
birim test**.

### Removed — natif Windows desteği bırakıldı; Windows artık WSL üzerinden

**3.13.0'dan itibaren TulparLang natif Windows'u desteklemiyor.** Windows
kullanıcıları **WSL** (Windows Subsystem for Linux) içinde Linux sürümünü
kullanıyor: `wsl --install`, ardından WSL içinde normal Linux tek-satır
kurulumu. Derleyici, Wings, `tame`/`arcade`/`scene3d` oyun katmanları ve **web
ile Android hedefleri** orada olduğu gibi çalışıyor — Android tarafı zaten
WSL'den Windows SDK araçlarını interop ile sürebiliyor.

Kaldırılanlar:
- CI'daki `build-windows` işi (MSYS2/MinGW LLVM ile derleme, DLL paketleme,
  Inno Setup adımı) ve release'lerdeki tüm Windows varlıkları
  (`tulpar-windows-x64.exe`, `tulpar-setup-windows-x64.exe`,
  `libtulpar_runtime-windows-x64.a`, beş MinGW/OpenSSL DLL'i).
- `build.bat`, `build.ps1`, `run_tests.bat`, `run_tests.ps1` ve
  `installer/` (Inno Setup betiği + sihirbaz görselleri).
- `COMPILE_ONLY_TESTS` artık **tek yerde**: `build.sh`. Eskiden aynı listenin
  `run_tests.ps1`'deki `$compileOnly` ile elle senkron tutulması gerekiyordu.

**Kaynak içindeki `PLATFORM_WINDOWS` / `_WIN32` dalları bilerek bırakıldı.**
`src/common/platform*.h` shim'lerinden sökmek soket/thread/dl/yol katmanlarına
yayılan büyük ve riskli bir refactor olurdu ve desteklenen platformlarda hiçbir
kazanç sağlamazdı. Bunlar artık **bakımsız ve test edilmemiş** sayılıyor:
hiçbir şey onları derlemiyor ya da çalıştırmıyor.

> **Migrasyon:** Windows'ta `tulpar.exe` kullanan varsa WSL'e geçmeli. Mevcut
> yayınlanmış sürümlerin Windows varlıkları GitHub Releases'te duruyor; yalnız
> yeni sürümler Windows varlığı içermeyecek.

> **Depo ayarı (elle yapılmalı):** `main`'in branch protection kurallarında
> `build-windows` hâlâ **zorunlu status check** olarak listeli. Kaldırılmazsa
> PR'lar hiç raporlanmayacak bir check'i bekleyip kilitlenir.

### Added — 3D oyun motoru: oynanış, his ve dünya geometrisi (Faz 7-9)

Faz 4-6'nın üçü de render'dı (ışık, gölge, doku) + kamera. Sahne iyi görünüyor
ve gezilebiliyordu ama `scene3d`'nin **oynanış tarafı toplayıcı-demo
seviyesindeydi**: bölüm yok, düşman yok, mermi yok, can yok. Bu üç faz motoru
"gezilebilir sahne"den "üstüne oyun yazılabilir"e taşıyor.

**Ön koşul — entity slot geri kazanımı.** `spawn3` ham dizi index'i dönüyor,
`kill3d` yalnız `alive=0` yapıyordu: boş slot asla geri kullanılmıyordu, yani
mermi eklendiği an entity store sonsuza kadar büyürdü. arcade'in
**generation'lı handle** deseni (`gen * 2^20 + slot`) `scene3d`'ye taşındı;
bayat handle sessizce yok sayılıyor, böylece ölmüş bir entity'nin id'sini tutan
kod, o slot yeniden kullanıldıktan sonra yanlışlıkla YENİ entity'yi oynatmıyor.

**Faz 7 — oynanış (saf Tulpar).**
- **Bölüm:** `level3d(n, fn)` / `bolum3d`, `next_level3d()` / `bolum_gec3d()`,
  `goto_level3d`, `won3d()` / `kazandin_mi3d()`. Geçiş **kare sonunda**
  uygulanır (`_lvl_pending3`) — çarpışma döngüsünün ortasında entity store'u
  silmek, o döngünün elindeki slot'ları ayağının altından çekmek olurdu.
  Geçişte entity'ler silinir ama **kancalar korunur**.
- **Düşman AI:** `chase3d` / `takip_et3d`, `patrol3d` / `devriye3d`,
  `in_range3d` / `menzilde3d`.
- **Mermi:** `bullet3d` / `mermi3d` — sahibin baktığı yöne, gövdesinin önünde
  doğar; yerçekimi ve zemin teması işlemez. Ömrü dolan, dünya sınırını aşan ya
  da duvara giren mermi ölür. **Mermi sahibine çarpmaz** (sahip handle olarak
  saklı, karşılaştırma slot üzerinden — bayat handle yanlış eşleşmez).
- **Can/hasar:** `health3d` / `can3d`, `damage3d` / `hasar3d`, `on_death3d` /
  `olunce3d`, `invuln3d`. **Dokunulmazlık penceresi varsayılan 0.6 sn** —
  olmasaydı temas eden düşman 60 FPS'te saniyede 60 hasar vururdu. HUD'da can
  barı (yalnız `health3d` çağrılmışsa görünür).

**Faz 8 — "his" katmanı.**
- **`tm3_billboard` builtin'i** (raylib `DrawBillboard`): her zaman kameraya
  dönük dörtgen. Parçacık küre/kutuyla çizilseydi yandan bakınca incelirdi.
  Dokusuz billboard destekleniyor (içeride 1×1 beyaz doku) — parçacık için
  kullanıcıyı "önce doku yükle" adımına zorlamak anlamsızdı. Işık uygulanmaz:
  parçacık ışık kaynağıdır.
- **`tm3_screen_x` / `tm3_screen_y`**: dünya→ekran izdüşümü. Billboard 3B can
  barı / isim etiketi / hasar sayısı veremez (metin dörtgene sığmaz); izdüşüm
  verir. Yanında `on_hud3d(fn)` / `hud_ciz3` kancası — 2B çizim sahneden sonra.
- **Parçacık havuzu** (saf Tulpar): `particles3d` / `parcacik3d`, `burst3d` /
  `patlat3d`, `particle_gravity3d`. Parçacıklar bilinçli olarak entity DEĞİL —
  oyun onlara tek tek başvurmaz, o yüzden handle makinesi gereksiz. Ölü slot'lar
  geri kullanılır, 400'lük tavan (dolunca yeni parçacık düşer; kare hızı görsel
  şıklıktan önemli).
- **Karakter animasyonu:** `anim3d(id, bosta, kosu, fps)`. `anim_play` builtin'i
  baştan beri vardı ama `scene3d` kullanmıyordu — modelli entity donuk duruyordu.
  Motor kare sayacını sürüyor, "yatay hız > 0.35 ise koşu" seçimi otomatik.
- **Konumsal ses:** `sound3d` / `ses3d`, `sound_range3d`.

**Faz 9 — dünya geometrisi.**
- **Kamera-duvar çarpışması** (varsayılan AÇIK): hedeften kameraya ışın, duvara
  çarparsa kamera içeri çekilir. Kameranın duvarın içinden bakması sanat yönü
  tercihi değil kusurdur (gölge kararıyla aynı gerekçe). `camera_collide3d(false)`
  ile kapanır; açık alanda maliyeti yok.
- **Şekil farkında çarpışma:** küre-küre, küre-kutu (en yakın nokta), silindir
  (dikey kapsül). **İkisi de eksen-hizalı kutuysa eski ucuz AABB yolunda kalır**,
  yani mevcut sahnelerin davranışı değişmez.
- **Dönen kutu (OBB):** XZ düzleminde 4 eksenli SAT. Eksen-hizalı test dönük bir
  duvarda hem yanlış pozitif hem yanlış negatif veriyordu.
- **Rampa / eğimli zemin:** `ramp3d` / `rampa3d`. Dünya artık tek düz düzlem
  değil. Çizim kademeli (raylib'de kama primitifi yok) ama **fizik analitik
  eğimi kullanır**, yani yürüyüş pürüzsüz. Gerçek arazi (heightmap) ayrı bir iş.
- **Katı gövde sistemi:** `Ent3.solid` + `solid3d` / `kati3d`. Duvar itmesi
  eskiden **yalnız `TAG_PLAYER`** için çalışıyordu — düşmanlar duvarların
  içinden geçiyordu. Artık her hareketli katı gövde statik geometriye karşı
  itiliyor, iki hareketli gövde çarpışınca ayrılma **yarı yarıya** paylaşılıyor
  (biri diğerini tek başına sürseydi hafif olan duvara sıkışırdı). Toplanabilir,
  mermi ve rampa katı değil.

Örnek: `examples/scene3d_arena.tpr` — üç fazı birden kullanan 3B arena
(3 bölüm, kovalayan/devriye gezen düşmanlar, parçacık, 3B'ye bağlı can barları,
rampa, dönük duvar, kapsül sütun). Motor **44 headless birim test**.

### Fixed — `assert` sessizce hiçbir zaman başarısız olmuyordu

`lib/test.tpr`'deki `func assert(int cond, str msg)` gövdesinde `cond == 0` ile
bakıyordu. Doğal her kullanım (`assert(x < y, ...)`) bir **bool** geçiriyor ve
bool VMValue'su `int 0`'a eşit çıkmıyor — sonuç: **`assert` hiçbir koşulda
başarısız olmuyordu**, yalnız düz `0` tamsayısı çalışıyordu. Projedeki tüm
`assert(...)` çağrıları boşa çalışıyor, test paketi yersiz yere yeşil yanıyordu.
`func assert(cond, str msg)` + `if (!cond)` ile düzeltildi; ardından ortaya çıkan
gerçek test hataları da giderildi. (Aynı aile: `assert_eq_str`'deki #40 notu.)

### Fixed — SAT ayırma vektörünün işareti tersti

Faz 9'un dönük-kutu çarpışmasında minimum ayırma vektörü **ters yöne**
hesaplanıyordu: `d = merkez_a - merkez_b` olduğu için `dist > 0` iken cisim
zaten +u tarafındadır ve ayırmak için +u'ya itilmelidir; kod -u'ya itiyordu.
Sonuç: oyuncu duvardan dışarı değil **içine** sürülüyor, karşı taraftan
çıkıyordu. `move3d` her karede oyuncunun yaw'ını hareket yönüne çevirdiği için
bu yol pratikte neredeyse her duvar çarpışmasında devreye giriyordu.
Regresyon testi artık itmenin YÖNÜNÜ doğruluyor — "artık çakışmıyor" demek
yetmez, ters işaret de o testi geçer.

### Fixed — Arch/CachyOS gibi dağıtımlarda derleme

`llvm_map_components_to_libnames` statik LLVM bileşen adları üretiyor; Arch'ın
LLVM 22 paketi statik bileşenleri **göndermiyor** (kalan birkaç `.a` da LTO
bitcode olduğu için GNU `ld` okuyamıyor). CMake artık `find_library` ile
**statik bileşenlerin diskte gerçekten var olup olmadığına** bakıyor: varsa
eskisi gibi bileşen bileşen, yoksa paylaşımlı `libLLVM`.

Ölçüt olarak LLVM'in `LLVM_LINK_LLVM_DYLIB` bayrağı **yetmiyor** — MSYS2/MinGW
LLVM 22 paketinde bayrak açık ama statik bileşenler de var; bayrağa uyulunca
`tulpar.exe` `libllvm-22.dll`'e bağlanıyor ve CI'ın DLL paketleme koruması
düşüyor. Windows dağıtımı kendi kendine yeten tek dosya olmalı.

### Added — 3D kamera: yörünge ve birinci şahıs (Faz 6)

3B sahnenin kamerası bugüne kadar **hiç dönmüyordu**: oyuncunun sabit +Z
arkasında durup onu izliyordu, dolayısıyla W tuşu her zaman dünya ekseninde
-Z demekti. Oynanabilir tek tür, tek açıdan izlenen sahnelerdi — oyuncu
etrafına bakamıyor, arkasını dönemiyordu. Faz 6 kamerayı serbest bırakıyor.

- **Üç kamera modu** (`scene3d`): `camera_follow(hedef, mesafe, yukseklik)`
  eskisi gibi SABİT; `camera_orbit(...)` / `kamera_yorunge(...)` üçüncü şahıs
  yörünge; `camera_fps(hedef, goz_yuksekligi)` / `kamera_fpv(...)` birinci
  şahıs. Yörünge, `camera_follow` ile **birebir aynı açıdan başlar** (aynı
  mesafe/yükseklik küresel koordinata çevrilir) — fark, artık döndürebilmen.
  Birinci şahısta hedef entity **çizilmez** (kamera gövdenin içindedir) ve
  gövde bakış yönüne döner.
- **Hareket artık kameraya göre:** `move3d` yön girdisini kamera yaw'ıyla
  döndürüyor — "ileri" kameranın baktığı yön. Sabit kamerada yaw hep 0 olduğu
  için dönüşüm birim matris kalır, yani **mevcut sahnelerin kontrolü ve
  görüntüsü değişmez**.
- **Bakış girdisi üç yoldan:** fare (birinci şahısta imleç kilitli, sürekli;
  yörüngede SAĞ tuş basılıyken sürükleme), ekranın **sağ yarısına parmakla
  sürükleme** (mobil — dokunup çekmek hâlâ zıplatır, çünkü zıplama parmak
  KALKINCA ve parmak kaymadıysa tetiklenir), ve **Q/E** klavye yedeği
  (tarayıcı Pointer Lock vermediğinde de kamera çevrilebilsin). Tekerlek
  yörüngede yakınlaştırır. Eğim ±85°'de kırpılır (kamera takla atmasın),
  yörüngede üst sınır 25° ve kamera zeminin altına düşürülmez.
- **Yeni API:** `camera_sens3d` / `camera_touch_sens3d` (hassasiyet),
  `camera_look3d(yaw, pitch)` (sahneyi çerçevele), `camera_yaw3d()` /
  `camera_pitch3d()` / `camera_dist3d()` (okuma), `camera_zoom3d(min, max)`,
  `camera_lock3d(on)` (imleç kilidi) — hepsinin Türkçe alias'ı var.
  `scene3d_reset()` kamerayı da sıfırlar.
- **4 yeni tame builtin:** `tm_mouse_dx` · `tm_mouse_dy` (kare içi fare
  deltası — imleç kilitliyken `mouse_x()` sabit kaldığı için bakışın tek girdi
  kaynağı) · `tm_cursor_lock` · `tm_cursor_locked`. Sarmalayıcılar:
  `mouse_dx`/`fare_dx`, `mouse_dy`/`fare_dy`, `cursor_lock`/`imlec_kilitle`,
  `cursor_locked`/`imlec_kilitli`. Web'de imleç kilidi tarayıcının Pointer
  Lock'ıdır; pencere yokken (headless) sessiz no-op.
- Örnek: `examples/scene3d_camera.tpr` — 1/2/3 ile üç mod canlı değiştirilir.

### Fixed — tuş sorgusu sayısal kodu yok sayıyordu

`key_down(87)` gibi **ham raylib tuş kodu** verilen çağrılar her zaman `false`
dönüyordu: binding argümanı yalnız string ad ("W", "SPACE") olarak açıyor,
sayı gelince `NULL`'a düşüp tuşu "basılı değil" sayıyordu. Kendi tuş
sabitlerini tutan `scene3d`'nin (`K_W = 87`, `K_LEFT = 263` …) **tüm klavye
girdisi bu yüzden ölüydü** — 3B sahneler yalnız dokunmatikle sürülebiliyordu.
`tm_key_down` / `tm_key_pressed` / `tm_key_released` artık ad VEYA kod kabul
ediyor (tip runtime'da ayrılıyor).

### Added — 3D doku, gökyüzü ve materyal (Faz 5)

3B sahneler artık **düz renk olmak zorunda değil**: yüzeylere doku döşenebiliyor,
arkalarında gradyan bir gökyüzü var ve parlaklıkları ayarlanabiliyor.

- **Doku bir DURUM'dur:** `texture3d(t, tile_u, tile_v)` / `doku3d(...)` bir kez
  ayarlanır, sonraki her primitif (kutu/küre/silindir/düzlem) onu kullanır;
  `no_texture3d()` / `doku3d_kapat()` düz renge döner. `tile`, dokunun yüzey
  boyunca kaç kez tekrarlanacağı — 60×60 birimlik bir zemine tek bir 128×128
  karo dokusunu 24×24 döşemek böyle olur. Renk (çizim çağrısının son
  parametresi) dokuyla **çarpılır**: beyaz ver, doku olduğu gibi çıksın; renkli
  ver, dokuyu boya. Modeller kendi dokularını korur (`model_texture`) — GLB
  materyalini ezmek yıkıcı olurdu.
- **Prosedürel damalı doku:** `checker(w, h, cells, c1, c2)` / `damali(...)`
  dosyasız doku üretir ve normal bir doku handle'ı döner (2B'de de kullanılır).
  Motorun geri kalanı (gömülü shader'lar, `gen_*` primitifleri) gibi asset
  gerektirmeme çizgisinde: kimse basit bir zemin karosu için PNG taşımasın.
- **Materyal:** `material3d(shine, spec)` / `materyal3d(...)` — `shine`
  specular üssü (büyük = küçük ve keskin parlama, "cilalı"; küçük = geniş ve
  yayvan, "mat"), `spec` parlamanın gücü (0 = tamamen mat). Hazır iki uç:
  `mat3d()` / `matte3d()` ve `parlak3d()` / `glossy3d()`. Varsayılan 16 / 1.0,
  yani **Faz 5 hiçbir mevcut sahnenin görüntüsünü değiştirmez.**
- **Gökyüzü:** `sky(tepe, ufuk)` / `gokyuzu(...)`, `sky_off()` /
  `gokyuzu_kapat()`. Cubemap veya 6 resim yok — kameranın konumunda duran büyük
  bir kürenin rengi **bakış yönüne** göre hesaplanıyor, yani yukarı bakınca
  zenit, aşağı bakınca ufuk rengi geliyor (2B gradyan arka planın yapamadığı
  şey bu). Küre derinliğe yazmaz, sahnenin geri kalanından önce çizilir.
- **`scene3d` entegrasyonu:** `sky3d(tepe, ufuk)` / `gokyuzu3d(...)` ve
  `ground_texture3d(t, tile)` / `zemin_doku3d(...)`. Işık ve gölgenin aksine
  gökyüzü **varsayılan kapalı** — o bir sanat yönü kararı, algı düzeltmesi
  değil; karanlık/stilize bir sahneye zorla açık mavi gökyüzü koymak yanlış
  olurdu. Zemine doku verilince ızgara çizgileri çizilmez (doku zaten ölçeği
  gösteriyor).
- **Mesafe sisi:** `fog(renk, yogunluk)` / `sis(...)`, `fog_off()` /
  `sis_kapat()`. Üssel-kare eğri — yakında hiç yok, uzakta hızlı doyuyor; düz
  doğrusal sisin "her şey biraz soluk" görüntüsünü vermez. Sisin doğru rengi
  gökyüzünün **ufuk** rengidir (uzaktaki cisim arkasındaki gökyüzüne
  karışmalı, başka bir renge değil — yoksa "kirli cam" gibi görünür), o yüzden
  `fog_sky(yogunluk)` / `sis_gokyuzu(...)` rengi `sky()`'den kendisi alır. Sis
  ışık shader'ında hesaplandığı için `lights_off()` ile ışık kapatılırsa sis de
  çizilmez (gölgeyle aynı bağımlılık). `scene3d`'de `fog3d(yogunluk)` /
  `sis3d(...)`, varsayılan kapalı.
- Örnek: `examples/tame3d_texture.tpr` (BOŞLUK / dokunuş ile dokuyu aç-kapat;
  aynı küre solda parlak, sağda mat).

**7 yeni builtin:** `tm3_texture` · `tm3_material` · `tm3_sky` · `tm3_sky_off` ·
`tm3_fog` · `tm_checker` (+ Faz 4b'den `tm3_shadows_active`). Masaüstü GL 3.3,
web GLES2 ve Android GLES2'nin üçünde de derleniyor.

### Added — 3D gölgeler (shadow mapping)

Yönlü ışık (güneş) için **gölge haritalama**: nesneler zemine ve birbirlerine
gölge düşürüyor — "havada yüzüyor" hissi gidip "yerde duruyor" hissi geliyor.
Yumuşak kenar için 3×3 PCF, yüzeyin kendini gölgelemesine (shadow acne) karşı
eğime göre bias + gölge geçişinde ön-yüz ayıklama.

- **3 yeni builtin:** `tm3_shadows` (aç/kapat) · `tm3_shadow_area` (kapsanan
  alanın yarı-genişliği) · `tm3_shadows_active` (gölge GERÇEKTEN çalışıyor mu).
  Sarmalayıcılar: `shadows_on`/`golge_ac`, `shadows_off`/`golge_kapat`,
  `shadow_area`/`golge_alani`, `shadows_active`/`golge_aktif`.
- **Gölge haritası bir RENK dokusudur, derinlik dokusu değil:** derinlik
  shader'da RGBA8'e paketleniyor. Sebep aşağıda (GLES2) — bu yöntem masaüstü,
  web ve Android'de aynı kod yolunu kullanır.
- **Dürüst durum bildirimi:** `shadows_on()` çağırmış olmak gölgenin çalıştığı
  anlamına gelmez. FBO kurulamazsa gölgeler kapatılıp açık bir mesaj basılıyor,
  **ışıklandırma çalışmaya devam ediyor**, ve `shadows_active()` oyun koduna
  gerçeği söylüyor — demo bunu ekranda gösteriyor.
- Örnek: `examples/tame3d_shadows.tpr` (BOŞLUK / dokunuş ile aç-kapat; zıplayan
  kürenin gölgesi büyüyüp küçülür).
- Teşhis: `-DTAME_SHADOW_DEBUG` ile derlenirse gölge haritası ekranın sol
  üstünde gösterilir (varsayılan kapalı).
- **`scene3d`'de gölgeler VARSAYILAN AÇIK** (ışık gibi) — motoru kullanan oyun
  sıfır konfigürasyonla gölgeli görünür. Işık kapalıysa gölge de çizilmez.
  `golge3d(false)` / `shadows3d(false)` ile kapanır,
  `golge_alani3d(a)` / `shadow_area3d(a)` ile alanı daralır (varsayılan 24.0;
  küçültmek gölgeyi keskinleştirir).

**Mobil/GLES2'de dört ayrı hata çıktı, hepsi düzeltildi** — masaüstünde
şans eseri gizlenmişlerdi:

1. **Alfa harmanlama paketlenmiş derinliği bozuyordu.** raylib alpha blending'i
   varsayılan açık tutar; derinliği RGBA'ya paketlerken alfa kanalı da veri
   taşıdığı için rastgele bir opaklık gibi yorumlanıp her fragment arka planla
   harmanlanıyordu → benekli gölge haritası, noktalı/kayıp gölge. Derinlik
   geçişinde `rlDisableColorBlend()`.
2. **`mediump` yetmiyordu.** Derinlik karşılaştırması ~10 bit mantiste bozuluyor;
   gölge cismin üstünde tutuyor ama geniş zemin düzleminde hiç oluşmuyordu.
   Fragment shader `GL_FRAGMENT_PRECISION_HIGH` varsa `highp`. (Masaüstü GPU'lar
   `mediump`'ı zaten fp32 işlediği için web'de sorun görünmüyordu.)
3. **GLES2 yalnız-derinlik FBO'yu kabul etmiyordu.** Android emülatörü
   `OES_depth_texture`'ı DESTEKLEDİĞİ HALDE framebuffer "incomplete attachment"
   veriyordu (raylib boyutlu iç format kullanıyor; katı GLES2'de
   internalformat == format olmalı). Çözüm: renk dokusu + derinlik
   renderbuffer'ı.
4. **Paketlenmiş derinlik interpolasyona gelmez.** Bilinear örnekleme iki komşu
   paketin ortalamasını alıp anlamsız derinlik üretiyordu → `NEAREST` + `CLAMP`.

Mimari not: gölge sahneyi **iki kez** çizmeyi gerektirir (ışığın gözünden
derinlik + kameradan normal geçiş), ama tame'de çizimler `space_begin`/
`space_end` arasında anında yapılıyordu. Artık **gölge açıkken** çizimler bir
listeye kaydedilip `space_end` iki geçiş halinde oynatıyor; **gölge kapalıyken
eski anında-çizim yolu birebir korunuyor** (sıfır maliyet).

### Added — 3D ışıklandırma (Faz 4)

3D sahneler artık **ışık alıyor**: düz renkli geometri yerine gölgeli yüzeyler,
specular parlama ve yüze göre parlaklık. Blinn-Phong shader **kaynak içine
gömülü** (`LoadShaderFromMemory`) — `.vs/.fs` asset'i taşınmıyor, dolayısıyla
web/Android paketlerine ek dosya girmiyor ve "oyunu kopyaladım, ışık gitti"
sınıfı hata mümkün değil. Masaüstü (GLSL 330) ve GLES2 (GLSL 100, web+Android)
varyantları ayrı gömülü.

- **4 yeni builtin:** `tm3_lights` (aç/kapat) · `tm3_light_set` (slot 0-3,
  yönlü veya nokta) · `tm3_light_off` · `tm3_ambient`. Tulpar sarmalayıcıları
  çift dilli: `lights_on`/`isik_ac`, `sun`/`gunes`, `point_light`/`nokta_isik`,
  `dir_light`/`yonlu_isik`, `light_off`/`isik_sil`, `ambient_light`/`ortam_isik`.
- **En çok 4 ışık**; nokta ışıklar **mesafeye göre zayıflıyor** (yakındaki
  ışığın sahneyi patlatmasını önler). Işık açıldığında hiç ışık tanımlı değilse
  makul bir güneş otomatik verilir — "ışığı açtım, ekran simsiyah" tuzağı yok.
- **`scene3d` motorunda ışık VARSAYILAN AÇIK** (güneş + ortam ışığı): motoru
  kullanan oyun sıfır konfigürasyonla gölgeli görünür. `lights3d(false)` /
  `isik3d(false)` ile kapatılıp eski düz-renk görünüme dönülebilir.
- Örnek: `examples/tame3d_lights.tpr` (BOŞLUK ile ışık aç/kapat — aynı sahnenin
  iki hali).

Uygulama notu (iki raylib gerçeği bu tasarımı zorunlu kıldı): `BeginShaderMode`
rlgl'in anlık shader'ını değiştirir ama `DrawMesh` `material.shader` kullanır →
**modeller BeginShaderMode'dan etkilenmez**, materyallerine ayrıca atanır. Ve
`DrawSphereEx`/`DrawCylinder` **normal üretmez** → ışık altında yanlış
gölgelenirdi; bu yüzden ışık açıkken küre/silindir/düzlem/kutu, normal'i doğru
olan **cached birim mesh'ler** üzerinden `DrawModelEx` ile çizilir (ışık
kapalıyken eski immediate-mode yolu birebir korunur).

### Fixed

- **Web (wasm) derlemesi `tame_impl.c`'yi platform bayrakları olmadan
  derliyordu** (`android/build_tame_android.sh` veriyordu, `wasm/build_tame_web.sh`
  vermiyordu). Sonuç: ışık shader'ı web'de sessizce MASAÜSTÜ varyantını seçiyor
  ve `'in' : storage qualifier supported in GLSL ES 3.00 and above only` ile
  derlenmiyordu — sahne ışıksız çiziliyordu. Script artık Android ile aynı
  bayrakları geçiyor; ayrıca shader seçimi `__EMSCRIPTEN__`/`__ANDROID__` gibi
  derleyicinin kendi tanımlarına da bakıyor, tek bir build bayrağına güvenmiyor.

### Added — 3D oyun katmanı (tame3d + scene3d)

TulparLang artık **3D oyun** yapabiliyor. Vendored raylib'in zaten derlenen 3D
modülü (`rmodels.c`, kamera/mesh/model) `tm3_*` binding ailesiyle açığa çıkarıldı
ve üzerine saf-Tulpar bir preset motoru (`scene3d`) kondu. Web (WASM/WebGL) +
masaüstü + Android link doğrulandı; sahneler headless Chrome/CDP ile görsel teyit
edildi.

- **~28 yeni `tm3_*` builtin** (5-nokta bağlı, çift dilli TR/EN sarmalayıcı,
  `tm3_` codegen prefiks kapısı):
  - **Faz 0 — temel:** `camera3d` · `space_begin/end` · `cube` · `cube_wires` · `grid`.
  - **Faz 1 — primitifler + raycast:** `sphere` · `sphere_wires` · `cylinder` ·
    `plane` · `line3d` · **`pick_box`/`pick_sphere`** (ekran ışını ile tıklama-seçim)
    · `vec3_len`/`vec3_dist`.
  - **Faz 2 — modeller + animasyon:** `load_model` (OBJ/GLTF/GLB/IQM) · **7 `gen_*`
    prosedürel şekil** (cube/sphere/plane/cylinder/torus/cone/knot) · `draw_model` ·
    `draw_model_rot` · `model_texture` · **iskelet animasyonu** (`anim_count`/
    `anim_frames`/`anim_play`) · `unload_model`. Model registry doku/font registry
    deseniyle; `close()`'ta otomatik boşaltma.
- **`lib/scene3d.tpr` — 3D preset motoru (arcade'in kardeşi, saf Tulpar).**
  Modern `struct Ent3` **dizisi** (paralel-dizi mirası yok — struct-in-array +
  alan-yazma artık çalışıyor). Motor her kare: girdi → hareket → yerçekimi/zemin →
  **AABB çarpışma + duvar itme (MTV)** → takip kamerası → shape'e göre çizim → HUD.
  Kullanıcı yalnız `setup`/`update`/çarpışma kancası yazar (`on_hit3d`,
  `me3d()`/`other3d()` bağlamı). "~40 satırda 3D toplayıcı".
- **Örnekler:** `examples/tame3d_cube.tpr` (Faz 0), `tame3d_primitives.tpr` (Faz 1),
  `tame3d_models.tpr` (Faz 2), `scene3d_collector.tpr` (Faz 3 — yürü/zıpla/topla).
- **Doğrulama:** scene3d motoru **8/8 headless birim test** (yerçekimi, zemin,
  zıplama, toplama+skor, duvar itme); 4 sahne WebGL'de görsel; Android `.so`
  (arm64-v8a + x86_64) `-Wl,--no-undefined` ile linklendi.
- Prebuilt arşivler (`wasm/dist`, `android/dist/<abi>`) yeni `tm3_*` sembolleriyle
  yeniden derlendi; `kMaxFunctions` 1024 (launcher + 3D için).

Third mobile wave — full app shell, per-game juice, three new games, and a
full-stack global leaderboard. All verified live on the Android emulator.

### Added (third wave)
- **Per-game effects + centralized audio across all games.** Every arcade game
  now sprays a `patlama()` particle burst at its scoring/collision/death points
  (10 games). Sound + haptics are centralized in the engine (DRY): `skor_ekle`
  blips, `game_over` plays a lose tone + death rumble, level-up / win / new-record
  each get their own tone — so all games gained audio with one edit, not ten.
- **App shell.** In-app **Settings** screen (Sound / Haptics / Language TR↔EN
  toggles, persisted via `save_data`, live-retranslates the whole shell UI),
  a **Pause** overlay (Resume / Restart / Menu, opened with the Android **Back**
  button / ESC), and a gear button on the menu. `sound_on()/ses_ac()`,
  `haptics_on()/titresim_ac()` gate every engine beep/vibrate.
- **Juice.** Floating `+N` score popups (anchored at the collision point),
  a purely-visual **combo/streak** indicator (`SERI x3` — never changes the
  score, so best-scores stay fair), and a short **menu↔game fade** transition.
- **Three new games** (13 total in the launcher): **2048** (swipe/arrow merge,
  colored tiles), **Pong** (vs a beatable AI, endless rally = score), and
  **Vur** (whack-a-mole reaction, pure tap, speeds up).
- **Global leaderboard (full-stack Tulpar).** `examples/arcade_app/skor_sunucu.tpr`
  is a Tulpar Wings server (`POST /skor`, `POST /tablo` → top-10). The engine's
  `skor_tablosu_url(url)` + `oyuncu_adi(name)` make every game submit its score
  on game-over and fetch + render the global top-5 on the game-over screen — a
  Tulpar game talking to a Tulpar backend, verified end-to-end (emulator →
  server). Off by default (`_lb_url==""` → no network); the launcher enables it
  from the `TULPAR_LB_URL` env var at generation time.

### Added (third wave, follow-ups)
- **Per-game music themes + larger touch targets + 3 more browser games.**
  `music_theme(n)` / `muzik_tema(n)` picks one of three in-game tracks (default,
  tense, bouncy); shooters/space use the tense theme, the platformer the bouncy
  one. Touch **hit-areas** are enlarged without changing the visuals (direction
  buttons and the action button are more forgiving to tap). The three endless
  games (2048, Pong, Whack/Vur) gained **English twins** and joined the bilingual
  browser gallery — 14 games now, each TR + EN. Diagonal top-down movement is
  normalized (was ~41% faster diagonally) and the joystick dead-zone is tighter.
- **Progression: per-level stars + level-select + badges (all games unlocked).**
  Tapping a leveled game now opens a **level-select screen** first — a grid of its
  levels, each showing a gold star if completed — and you pick which level to play
  (or Back). **Each level earns its own star** the moment you clear it, persisted
  per level (`arcade_lvl_<game>_<k>.txt`); the launcher card shows **completed/total**
  (e.g. ★ 4/6). Endless games (2048/Pong/Vur) have no levels, so a tap plays
  immediately and their card keeps a 0–3 star rating from score thresholds
  (`yildiz_hedef(a,b,c)` / `star_goals`). A **trophy button** on the menu opens a
  **Badges** screen with 5 local achievements — First Win, Record Breaker, Three
  Stars (3 total), Collector (15), Master (30) — each persisted, with a toast +
  jingle when newly earned. No locks: any game is always playable, and you can
  replay any earlier level. Level counts + completion are discovered at launcher
  start by probing each game's (side-effect-free) setup. Verified headless
  (`tests/arcade_progression.test.tpr`, 4/4: per-level marking, start-at-level,
  badge unlock+persist, endless thresholds). The launcher's function table also
  outgrew the old 512-symbol AOT cap (13 namespaced games + arcade + tame); raised
  to 1024 in `llvm_backend.{hpp,cpp}`.
- **Procedural background music (fileless chiptune).** A new volume-controlled
  synth builtin `tm_tone(freq, ms, vol)` (the `tm_beep` sibling; `beep` = full
  volume) drives an arcade music sequencer that plays a soft looping melody —
  a calm A-minor arpeggio on the menu/settings/pause screens and an upbeat
  pentatonic loop during active play — timed against `elapsed()` so tempo is
  frame-rate-independent. Notes play *under* the SFX (≈0.26 volume) so effects
  stay audible. No audio files → **zero APK-size cost**. Toggle via the new
  **Music / Muzik** Settings row (persisted in `arcade_mus.txt`), independent of
  the SFX (Sound) toggle; public `music_on()/muzik_ac()`. Settings now has 6 rows
  (Sound / Music / Haptics / Language / FPS / Records), re-spaced to fit.
- **Config-driven build target — `tulpar build` reads `tulpar.toml`.** A new
  `[build]` section (`target = "desktop"|"web"|"android"|"apk"|"aab"`, plus
  optional `entry` and `output`) lets a bare `tulpar build` (no flags, no file)
  pick the target, source, and output name from the manifest. CLI flags still win
  (`--target=…`, positional src/out override the manifest). So updating the mobile
  app is now just `cd examples/arcade_app && tulpar build` — which produces the
  signed `tulpar-arcade.apk` with the correct `dev.tulparlang.arcade` / "Tulpar
  Arcade" identity, instead of remembering the long `--target=android … out_apk`
  invocation (which silently produced a generic app).
- **More levels — every leveled game is now 6 levels (was 3).** +3 levels each
  for topla, zipla, nisan, tugla, uzay, labirent, karsiya, ucus, goktasi, yilan
  (2048/Pong/Vur stay endless by design), with escalating difficulty. Parameter
  games ramp tempo/speed/target; layout games get new hand-built boards. The
  labirent boards (M4–M6) are generated by a recursive-backtracker maze generator
  and **verified solvable by flood-fill** (every key reachable, every patrol on a
  horizontal corridor) — no unbeatable levels. Platformer (zipla) boards respect
  the documented jump-arc limits (≤80px vertical / ≤140px horizontal).
- **Fixed joystick.** The touch joystick base is now anchored at a fixed
  bottom-left position instead of spawning under (and drifting with) the finger —
  on some phones it could creep toward the screen center and the player's hand
  would block the view. Direction is read as the finger's offset from the fixed
  center; the base no longer moves. Its activation area is now a small circle
  around the fixed base (was the whole bottom-left quadrant), so touching the
  screen center — or anywhere off the joystick — no longer spawns a stick.
- **Professional game-over / win screen.** Ending a game now shows a full-screen
  overlay with the big score, best/record line, optional global top-4, and two
  buttons — **Tekrar Oyna / Play Again** and **Ana Menu / Menu** (in standalone
  `play()` the second is **Cikis / Quit**). Tapping the screen at random no longer
  restarts the game (only the buttons act; keyboard R/Enter = restart, Esc/Back =
  menu). A finished game can no longer be paused. The three go-to-menu paths
  (home button, pause→Menu, game-over→Menu) share one `_lx_goto_menu()` helper.
- **FPS counter (Settings-toggled).** A 4th Settings row (**FPS**, off by
  default, persisted via `arcade_fps.txt`) shows the live frame rate top-center
  during play (`tm_fps()` = raylib `GetFPS`; no C++ change needed). Public
  `show_fps()/fps_goster()`.
- **Reset records (Settings).** A 5th Settings row (**Rekorlar / Records**) wipes
  every game's persisted best score, with a two-tap confirm (`Sil`→`Emin?`→wiped)
  so it can't fire by accident; menu best-badges clear immediately.

### Fixed (third wave)
- **Launcher HOME↔gear tap cascade.** The in-game HOME button and the menu's
  gear (Settings) button share the top-right corner; tapping HOME used to
  cascade into opening Settings the same frame. Going home now consumes the
  touch (`_ar_touch_prevn`). Caught by on-emulator testing.

### Changed (third wave)
- **Pong now uses the vertical (▲▼) touch scheme** instead of the 4-button dpad —
  a paddle only moves up/down, so the horizontal buttons were dead. `kontrol_semasi("dikey")`.
- **2048 is swipe-only on mobile** (`kontrol_semasi("yok")`): no on-screen
  buttons, the swipe gesture drives it (arrow keys still work on desktop).

---

Second mobile wave — "juice", real device sensors, and store-ready packaging.
Every item below was verified live on the Android emulator (screencap /
logcat / dumpsys / bundletool validate).

### Added
- **Particle + screen-shake + flash effects in `arcade` (pure Tulpar).**
  `patlama(x,y,renk)` / `explode` (+ `patlama_n` count variant) spray
  gravity-affected sparks from a slot-recycling parallel-array pool; `sars()`
  / `shake()` (damped random offset — the whole scene shudders) and `parla()`
  / `flash()` (white full-screen). `game_over()` now auto-triggers shake+flash,
  so all ten games gained impact feedback with zero code changes. Effects keep
  animating on the game-over screen. `sars_x()/sars_y()` expose the offset for
  games that draw their own scene (snake).
- **Persistent per-game high scores in `arcade`.** The engine saves each game's
  best score (`save_data`, keyed by scene/launcher title) and shows a gold
  "NEW RECORD!" / "En iyi: N" badge on the game-over screen **and** on the
  launcher menu cards (loaded once at launch, no per-frame IO). Survives cold
  boot + reinstall (verified).
- **F1 — accelerometer / tilt controls.** `tm_accel_x/y/z`,
  `tm_accel_available` (NDK `ASensorManager`, **no JNI**, callback-driven event
  queue drained through raylib's existing looper poll) + `accel_x()/egim_x()`
  … wrappers; arcade `kontrol_semasi("egim")` (scheme 6) reads tilt as a
  **deviation from a captured neutral baseline** (auto-calibrates to however
  the phone is held, so gravity doesn't false-trigger). Desktop/web return 0 →
  keyboard still drives.
- **F2 — `tm_beep(freq, ms)` / `beep()` / `bip()`.** Fileless SFX: synthesises a
  sine wave (with attack/decay envelope) on the fly and plays it through a
  round-robin `Sound` pool — short game sounds with no asset shipping. Same on
  desktop/web/Android (pure raylib audio); AAudio stream open verified on device.
- **G1 — screen stays awake.** `AWINDOW_FLAG_KEEP_SCREEN_ON` set alongside
  fullscreen in the vendored `rcore_android.c` (TULPAR PATCH); the device no
  longer dims/sleeps mid-game (`dumpsys` shows `fl=KEEP_SCREEN_ON`).
- **G2 — background lifecycle.** On `APP_CMD_LOST_FOCUS`/`GAINED_FOCUS` the
  Android backend now `SetMasterVolume(0/1)` so audio mutes when the app is
  backgrounded and resumes on return (the loop already freezes = auto-pause).
  `tm_active()` / `aktif_mi()` exposes foreground state to game code.
- **G3 — splash background + adaptive/round icon.** The driver writes a
  `TulparSplash` theme (window background = splash colour, killing the black
  cold-start flash) plus an `res/mipmap-anydpi-v26/ic_launcher.xml`
  adaptive-icon (foreground = your PNG, background = splash colour) and
  `android:roundIcon`. Colour via `tulpar.toml [android] splash_color="#RRGGBB"`.
- **G4 — `tulpar build --aab`.** Emits a Play-Store-ready **Android App
  Bundle** via `android/package_aab.sh` (aapt2 `--proto-format` link →
  bundletool `build-bundle` → jarsigner). bundletool is invoked from the
  gradle-cached jar with an assembled classpath when no fat jar is present;
  `bundletool validate` passes (base module carries both ABIs + adaptive icon).
- **H1 — synchronous HTTP on Android.** `INTERNET` permission is now always
  written to the manifest; the existing blocking `http_request`/`http_get`
  works on-device over bionic sockets (verified: live `GET` returns status 200).
- **`tm_view_left/right/top/bottom` + `view_left()`/`ekran_sol()` … wrappers.**
  Report the visible screen's edges in world coordinates.

### Changed
- **Touch controls now anchor to the real screen edges (Android camera model).**
  Previously raylib letterboxed the scene and the ortho projection was the game
  world's size, so the on-screen joystick/buttons were cramped into the world's
  small inner area instead of reaching the phone's real corners. Now on Android
  `window(w,h)` opens **fullscreen** and centres the `w×h` world via a
  `Camera2D` (zoom+offset); `frame_begin/end` wrap `BeginMode2D/EndMode2D` and
  touch/mouse read back through the inverse transform — **no game code
  changes**. arcade anchors the joystick, ◀▶/dpad/vertical buttons, action
  button, home button and full-screen flash to `tm_view_*` (the real
  bottom-left / bottom-right / top-right corners). Desktop/web keep the camera
  off → byte-identical behaviour.
- `examples/arcade_uzay.tpr` (+ EN `invaders`) burst an orange explosion when an
  invader is shot; `examples/arcade_yilan.tpr` sparks gold when food is eaten.

## [v3.12.0]

Tulpar goes properly mobile: the arcade launcher becomes the official
ten-game **Tulpar Arcade** app, Android packaging collapses to a single
`tulpar build --apk` command with full app identity from `tulpar.toml`,
games gain assets/sound, persistent saves, haptics, swipe gestures,
per-game touch control schemes and hardware-back handling — every item
verified live on the Android emulator.

### Changed
- **Modern mobile touch controls in `arcade` — dynamic analog joystick +
  context-aware action button.** The fixed 4-arrow D-pad is replaced by a
  **floating analog joystick** (circle-within-a-circle): pressing anywhere in
  the movement zone spawns the base under the finger, the knob follows the
  finger, and the base *trails* the finger past the ring so a long drag never
  loses control — direction persists as long as the finger stays down (modern
  virtual-stick feel). The analog vector is thresholded into the same 8-way
  booleans the movement presets already consume, so every game and the desktop
  keyboard path are unchanged. The **action/fire button now only appears in
  games that actually read it** (`action_pressed`/`action_held`/`fire_pressed`
  or the platformer jump preset lazily flag intent) — collector/dodge/maze
  games (Topla, Tugla, Labirent, Karsiya, Goktasi) no longer show a dead
  button. **The joystick is context-aware too**: it only appears in games that
  read directional input, so a tap-only game (Ucus/flight) shows just the
  action button. And the joystick is **corralled to a bottom-left region** —
  the base spawns under the finger clamped into that region and stays fixed
  until release, so it can never wander across the screen. New public
  direction readers `left()/sol()`, `right()/sag()`, `up()/yukari()`,
  `down()/asagi()` (keyboard OR joystick) let games that drive movement
  manually join in: Tugla/Uzay/Goktasi (+ EN twins breakout/invaders/dodge)
  switched from raw `key_down("LEFT")` to them — making those games
  touch-playable for the first time — and Ucus/flight + shooter/invaders
  fire now goes through `fire_pressed()`. The launcher resets both flags per
  game so one game's controls don't linger on the next. Verified on the
  Android emulator: Nisan shows joystick+fire, Topla joystick-only, Ucus
  button-only (tap flaps), and Tugla's paddle moves by touch with the
  joystick pinned to the bottom-left corral.
- **Per-game control schemes (`kontrol_semasi` / `control_scheme`).** A
  joystick doesn't fit every game, so the touch layout is now a preset picked
  per game: `"joystick"`, `"dpad"` (4 arrow buttons in a cross), `"yatay"`/
  `"horizontal"` (◀ ▶ only), `"dikey"`/`"vertical"` (▲ ▼ only), `"yok"`/
  `"none"`, or the default `"auto"` — which infers the layout from the
  directions the game actually reads: left/right only → ◀ ▶ buttons, up/down
  only → ▲ ▼, both axes → joystick, none → no movement control. Buttons are
  round, semi-transparent, bottom-left, with pressed-state highlight, and
  hold-to-move semantics. Labirent + Karsiya (and EN maze/crossing) opt into
  `"dpad"`; everything else relies on auto (Tugla/Uzay/Goktasi/Zipla get
  ◀ ▶, Topla/Nisan the joystick, Ucus nothing but the flap button). The
  launcher resets the scheme per game; `tools/make_arcade_launcher.py` folds
  `kontrol_semasi`/`control_scheme` into generated setups. Verified on the
  Android emulator: Tugla shows ◀ ▶ (auto) and the held ▶ drives the paddle,
  Karsiya shows the 4-button dpad with ▲ climbing lanes, Topla still gets the
  joystick. A companion `dokunuldu()`/`tapped()` reader (any-finger tap edge)
  lets tap-only games use the whole screen as the control: Ucus/flight flaps
  on a tap anywhere — no button, no joystick, nothing drawn. Nisan/shooter and
  Goktasi/dodge pin `"yatay"`/`"horizontal"` explicitly (◀ ▶ buttons; Nisan
  keeps the fire button next to them).

### Added
- **One-command Android packaging + app identity (`tulpar build --apk`,
  `tulpar.toml [android]`).** `tulpar build --apk game.tpr out` now goes all
  the way to an installable **signed `out.apk`** in a single command (it
  implies `--target=android`, then drives `android/package_apk.sh` — aapt2 →
  zipalign → apksigner — automatically; `TULPAR_ANDROID_TOOLS` points at the
  script dir for non-repo layouts). App identity comes from a new
  `[android]` section in `tulpar.toml`: `package` (applicationId — finally
  lets two Tulpar games install side by side; default stays
  `dev.tulparlang.game`), `name` (launcher label), `icon` (a PNG the driver
  copies into `res/mipmap/ic_launcher.png` and package_apk.sh compiles via
  `aapt2 compile`), `orientation` (`landscape`/`portrait`/`sensor`), and
  `version_code`/`version_name`. Release distribution: pointing
  `TULPAR_ANDROID_KEYSTORE` (+ `_KS_PASS`, `_KEY_ALIAS`, optional
  `_KEY_PASS`) at your own keystore signs with it instead of the debug key —
  a Play-Store-uploadable APK. Verified on the emulator: a
  `dev.tulparlang.arcade` / "Tulpar Arcade" build with a custom icon
  installed **alongside** the default-identity APK, shows its own icon+label
  in the app drawer, and `apksigner verify` prints the release certificate.
- **Game assets inside the APK — Android games get sound and sprites.**
  `[android] assets = "<dir>"` in `tulpar.toml` (or `TULPAR_ANDROID_ASSETS`,
  mirroring the web target's `TULPAR_WEB_ASSETS`) stages a directory into the
  APK's `assets/` **preserving the path as written** — the same relative
  paths the game uses on desktop (`load_texture("assets/top.png")`) resolve
  on-device through raylib's AAssetManager integration, so no code changes
  per platform. Files are added to the zip by the packer itself rather than
  `aapt2 -A` because Windows aapt2 writes backslashed entry names that
  AAssetManager can never match. Verified on the emulator: a PNG loaded from
  the APK renders at its true 64×64 size (rotating, scaled, alpha intact)
  and a WAV `load_sound`/`play_sound` opens an AAudio output stream with
  zero raylib file warnings.
- **Mobile quality-of-life batch: persistent saves, haptics, hardware back,
  swipe gestures, portrait games.** Five additions that make Tulpar games
  feel native on a phone, all verified on the emulator:
  - `save_data`/`kayit_yaz(name, text)` + `load_data`/`kayit_oku(name)`
    (tame): persistent key-file storage through raylib's file layer — on
    Android it lands in the app's internal storage, on desktop in the CWD,
    so a high score written with the same two lines survives force-stop and
    relaunch on-device (proved: counter 3 → kill → relaunch → still 3).
  - `vibrate`/`titret(ms)` (tame): real device vibration via JNI from the
    NativeActivity (`getSystemService("vibrator")`); the driver always adds
    the `VIBRATE` permission to the manifest; desktop/web are silent no-ops.
    The vibrator service recorded our exact 150 ms step. Gotcha fixed on the
    way: `android/build_tame_android.sh` compiled `tame_impl.c` without
    `-DPLATFORM_ANDROID`, silently no-op'ing every Android-only branch — it
    now uses the same flags as raylib.
  - **Hardware BACK button** (`"BACK"`/`"GERI"` key name in tame; raylib
    keeps it away from the OS): the arcade launcher now treats BACK like
    ESC in-game (returns to the menu) and exits the app from the menu
    (focus verifiably returns to the previous task).
  - `kaydirildi`/`swiped("sol|sag|yukari|asagi|left|right|up|down")`
    (arcade): touch swipe gesture, classified on finger release with a
    dominant-axis threshold — snake-style games play with no on-screen
    controls at all (a right-swipe moved the test box exactly +80 world px).
  - **Portrait games**: `[android] orientation = "portrait"` + a portrait
    `window(480, 800)` render a proper vertical game (verified full-screen
    portrait on-device). `dokunuldu()`-style tap games pair naturally.
- **Yilan (Snake) rewritten on the arcade engine + official "Tulpar Arcade"
  app + APK download on the website.** `examples/arcade_yilan.tpr` is a full
  arcade-engine snake (grid state in plain arrays, zero entities, drawing via
  `ciz_ustune`, 3 levels with speed-up + obstacle walls, haptic feedback on
  eat/crash) steered by **swipe gestures, dpad buttons or arrow keys** — the
  launcher now bundles **ten** games (the menu grid auto-flows to 4 columns).
  `examples/arcade_app/` holds the official app identity (tulpar.toml:
  `dev.tulparlang.arcade` / "Tulpar Arcade" + icon) so
  `tulpar build --apk ../arcade_launcher.tpr tulpar-arcade` reproduces the
  shipping APK. The games page generator (`web_demo/gen_index.py`) gained a
  bilingual "Android — play on your phone" card linking `tulpar-arcade.apk`,
  and the site repo carries the APK + regenerated index (Astro build passes;
  publish pending). Emulator-verified: 10-card menu, snake turns via swipe
  and via the held ▲ dpad button, wall crash → engine game-over, tap
  restarts.
- **Arcade launcher — multiple games in one window / one APK (`launcher()`).**
  `import "arcade"` gains a game-registry + menu layer so a single native
  binary (desktop, web, or Android APK) can hold several games behind a
  touch/keyboard menu. `oyun_ekle(name, setup)` / `add_game(name, setup)`
  registers a game as a 0-arg **setup** function — it does the usual
  `baslangicta`/`her_kare`/`carpisinca`/`bilgi` registrations but *not*
  `sahne`/`oyna`, because the window and loop belong to the launcher.
  `launcher()` (alias `oyun_menusu()`) draws a responsive card grid and runs a
  menu↔game state machine: picking a card (tap, or arrows + ENTER) **fully
  resets the engine's registration state** — sahne callbacks, level registry,
  collision rules, hint/HUD, physics — before calling the chosen game's setup,
  so games never bleed into one another. An on-screen home button (top-right)
  or ESC returns to the menu; `menu_basligi(s)` / `launcher_title(s)` sets the
  title. Example `examples/arcade_launcher.tpr` bundles **all nine shipped
  arcade games** (Topla / Zipla / Nisan / Tugla / Uzay / Labirent / Karsiya /
  Ucus / Goktasi) in one APK — generated by `tools/make_arcade_launcher.py`,
  which namespaces each `examples/arcade_*.tpr` game's top-level functions +
  globals with a per-game prefix and folds its registration block into a
  `<prefix>_setup()` (the source games still run standalone). Verified on the
  Android emulator: the 3×3 menu renders, games launch with clean per-game state
  (e.g. Uzay's custom-tag fleet, Goktasi's countdown), and the home button /
  ESC return to the menu.

## [v3.11.0]

The Tame 2D game library and its two new compile targets — WebAssembly
(`tulpar build --target=web`) and **native Android**
(`tulpar build --target=android`) — land together, turning pure-TulparLang
games into browser and mobile apps. The `import "arcade"` preset engine gains a
level system, entity slot recycling, generation-tagged handles, and on-screen
touch controls, so all 10 bundled games are touch-playable on-device. Alongside
the game work, a batch of language/runtime correctness fixes — struct↔array
round-trips, `call()` N-argument dispatch, method-style calls on any receiver,
closures on the native fast path, and `try`/`catch` handler-stack hygiene. All
backwards-compatible.

### Added
- **Native Android target — `tulpar build --target=android game.tpr out`.**
  Tame/arcade games now compile to real Android apps (NativeActivity +
  raylib GLES2), verified rendering + animating + reading touch on the
  Android Studio emulator. One compiled module is emitted for both ABIs
  (arm64-v8a for devices, x86_64 for the emulator) and linked with the NDK
  into `lib/<abi>/libtulpargame.so`, then an APK is staged with a
  NativeActivity manifest. Mirrors the web target's architecture:
  `android/build_tame_android.sh` cross-compiles the runtime + raylib
  `PLATFORM_ANDROID` + `native_app_glue` + tame bindings into per-ABI
  static archives; `android/package_apk.sh` runs aapt2 + zipalign (16KB
  pages) + apksigner (driving the Windows SDK tools over WSL interop when
  there's no Linux SDK); `android/install_run.sh` does adb install + launch
  + screencap. The whole arcade preset engine (`import "arcade"` — entity
  store, MTV collision, level system, `call()`-based hooks) runs on-device
  unchanged. `async` is unsupported on Android (bionic has no
  makecontext/swapcontext, same as web).
- **Tame touch input — `touch_count()` / `touch_x(i)` / `touch_y(i)` /
  `touched()`** (bilingual: `dokunma_sayisi`/`dokunma_x`/`dokunma_y`/
  `dokunuldu`). Multi-touch finger positions for mobile games; on desktop a
  single touch still maps to the mouse so existing `mouse_*` code keeps
  working. 52 `aot_tm_*` bindings now.
- **Arcade touch controls — on-screen D-pad + action button.** The `import
  "arcade"` preset engine now draws and reads a translucent control overlay
  (bottom-left 4-way D-pad, bottom-right action/jump/fire button), auto-
  enabled on the first touch, so all 10 shipped arcade games are playable
  on touch-only devices — verified on-device. Movement presets read combined
  keyboard-OR-touch input (desktop keyboard play unchanged); game-over
  restart accepts a screen tap; `action_pressed()`/`action_held()` and
  `fire_pressed()`/`ates_basildi()` (+ TR aliases) let games read the action
  button (the two shooter examples adopt it). `touch_controls(true/false)`
  forces the overlay.
- **Tame — 2D game library (`import "tame"`).** Open a window, draw shapes
  and text, and read keyboard/mouse input from pure TulparLang — Pong-class
  games in ~40 lines (`examples/tame_hello.tpr`):
  - **Native layer:** vendored raylib 5.5 (`lib/raylib/`, zlib license, same
    model as SQLite) + 26 `aot_tm_*` builtins in a **separate**
    `libtulpar_tame.a` (`runtime/tame_impl.c` + `tame_bindings.cpp`, two-TU
    split so raylib.h never meets the runtime/windows headers). The AOT
    pipeline links it **only when the program imports "tame"** (or calls a
    `tm_*` builtin), so ordinary binaries gain no GL/window dependency —
    and even a tame binary dlopens X11/GL at runtime rather than linking
    them (GLFW module loader + glad), so it stays portable.
  - **Tulpar layer:** embedded `lib/tame.tpr` wraps the `tm_*` builtins with
    game-friendly names — `window/running/frame_begin/frame_end/clear/rect/
    circle/line/pixel/text/key_down/key_pressed/mouse_x/...` — plus
    `rgb()/rgba()`, the full named raylib palette (`GOLD`, `SKYBLUE`, ...,
    packed `0xRRGGBBAA` ints), and helpers (`rect_overlap`, `point_in_rect`,
    `clamp`). Keys are addressed by name (`"W"`, `"SPACE"`, `"LEFT"`,
    `"F1"`...), no key-constant table to learn.
  - Codegen binds the family table-driven (`k_tame_builtins` in
    `llvm_backend.cpp` — one row per builtin instead of 26 hand-rolled
    dispatch blocks); type inference accepts int **or** float for
    coordinates; all 26 symbols documented in the LSP hover/completion table.
  - Headless/no-DISPLAY runs fail gracefully (bilingual error, clean exit)
    instead of crashing — includes an upstream-matching patch to vendored
    raylib's `InitWindow` (5.5 ignored `InitPlatform()` failure and
    segfaulted in `rlglInit`).
  - **Sprites, fonts, audio (Phases 3-4):** `load_texture/draw_texture/
    draw_texture_ex(scale, rotation)/texture_width/height/unload_texture`,
    `load_font` (TTF) + `text_font`, `measure_text` (centering);
    `load_sound/play_sound/stop_sound/sound_volume` and
    `load_music/play_music/stop_music/music_volume`. Resources are int
    handles in slot registries (the DB-handle pattern); the audio device
    opens automatically on first load, playing music streams are pumped
    automatically inside `frame_end()`, and `close_window()` tears
    everything down in the right order (GL resources before the context,
    sounds before the device).
  - **Managed game loop (Phase 5):** `run(update, draw)` — the Wings
    `listen()` model for games. Takes two function refs, owns the loop,
    frame pacing, **and frame memory**: one `arena_save` before the loop,
    `arena_restore` every frame, `arena_drop` + window close on exit, so
    per-frame strings/objects never accumulate. Same rule as Wings:
    persistent game state lives in globals. Plus `triangle()` (vertex
    winding auto-corrected — raylib's silent CCW-only trap is closed) and
    `screenshot(path)` (PNG, written to the working directory).
  - **Named gamepad input:** `gamepad_available(id)`, `gamepad_name(id)`,
    `gamepad_down(id, btn)`, `gamepad_pressed(id, btn)`,
    `gamepad_axis(id, axis)` — the keyboard's name-based pattern extended
    to controllers: buttons `"A"/"B"/"X"/"Y"` (PS synonyms
    `"CROSS"/"CIRCLE"/...`), dpad `"UP"/"DOWN"/...`, shoulders/triggers
    `"LB"/"RB"/"LT"/"RT"` (`"L1"/"L2"...`), `"START"/"SELECT"/"GUIDE"`,
    stick clicks `"L3"/"R3"`; axes `"LX"/"LY"/"RX"/"RY"` (-1..1) plus
    `"LT"/"RT"` triggers. Without a controller everything degrades
    gracefully (false / `""` / 0.0).
  - Verified live under WSLg: every draw primitive, sprite scaling and
    rotation, and centered text confirmed pixel-level via `tm_screenshot`
    output; 60 FPS pacing (`frame_time` = 0.0167 s); reversed-winding
    triangle rendered; audio device opened; `run()` ran 480 frames stable.
  - `tame_hello.tpr`, `tame_sprite_demo.tpr`, and `tame_run_demo.tpr` are
    compile-only in the test suites (a window would block on machines with
    a display); compiling them end-to-end exercises the whole
    import → codegen → link chain. Test assets live in
    `examples/tame_assets/`.
- **Web target: `tulpar build --target=web` (or `--web`).** Compiles the
  program to a `wasm32-unknown-emscripten` object with the same LLVM
  backend (WebAssembly components now linked on every arch) and links it
  with `em++` against the `wasm/dist` archives produced by
  `wasm/build_tame_web.sh` (async-free runtime + raylib `PLATFORM_WEB` +
  the tame bindings) → `game.html + .js + .wasm`, runnable in a browser.
  `-sASYNCIFY` turns Tulpar's blocking `while (running())` game loop into
  browser-friendly cooperative yielding (raylib's web backend calls
  `emscripten_sleep` in `EndDrawing`). Game assets are embedded with
  `TULPAR_WEB_ASSETS=<dir>` (`--preload-file`). Two ABI notes for
  maintainers: on wasm32 the VMValue C ABI is sret+byval like Win64 — the
  codegen picks it at runtime via `vmvalue_abi_uses_sret()`
  (`llvm_values.cpp`) — and `tulpar_async` is excluded from the web
  runtime (stackful ucontext coroutines don't exist under Emscripten).
- **Arcade: entity slot recycling + generation-tagged handles.** A killed
  entity's slot now returns to a free-list and is reused, so a game that spawns
  bullets forever no longer grows the parallel arrays without bound (a shooter
  creating ~133 entities over 600 frames now plateaus at 22 slots). Reusing a
  raw index would silently alias: code holding a dead entity's id would start
  driving whoever took the slot. So ids handed out are now **handles** —
  `_egen[slot] * 2^20 + slot` — and killing bumps the slot's generation, making
  every existing handle to it stale at once. The whole public id API resolves
  through `_slot_of()`; a stale handle is ignored (setters no-op, getters return
  a neutral value, `alive()/yasiyor()` honestly returns false) instead of
  corrupting the new occupant. `entity_count()/entity_sayisi()` counts *allocated
  slots*, not live entities — new `live_count()/canli_sayisi()` gives the live
  count. Verified on native and web.
- **Arcade: levels (`bolum()/level()`).** Multi-level games are now an engine
  feature instead of something each game re-implements — register a 0-arg setup
  function per level and call `next_level()/bolum_gec()` when its win condition
  is met. New (bilingual, as everything in arcade): `level(n, fn)/bolum`,
  `next_level()/bolum_gec`, `level_no()/bolum_no`, `level_count()/bolum_sayisi`,
  `is_won()/kazandin_mi`, plus `tag_count(tag)/tag_sayisi` (live entities with a
  tag — for "all items collected?" conditions, since `live_count()` also counts
  the player and walls) and `get_vx()/get_vy()` (`vx_of`/`vy_of`).
  - **Semantics:** loading a level runs `clear_entities()` → the global
    `on_start`/`baslangicta` function → that level's function. **Score is kept
    across levels** (it's the player's running total); `R` restarts from level 1
    with score 0. `_ar_state` gained `2 = won`, drawn as a KAZANDIN screen with
    the total score; the HUD gains a `Bolum n/N` indicator (top-right) and a
    ~1.2 s "Bölüm N" banner on each transition. `is_over()/bitti_mi()` now means
    `state != 0` (winning is also an ending).
  - **Backwards compatible:** with no level registered, state 2 never occurs and
    behaviour is exactly as before (`on_start` + OYUN BITTI + R). Level
    registrations survive `clear_entities()/temizle()` — like collision rules,
    they are part of the game's definition, not its entities.
  - **`next_level()` defers the switch** (a `_lvl_pending` flag applied at end of
    frame in `_ar_update`/`step`) rather than swapping levels in place: it is
    typically called from a collision callback, i.e. while `_ar_collisions()` is
    iterating the parallel arrays — calling `clear_entities()` right there would
    mutate the array being walked.
  - Regression suite: `tests/arcade_levels.test.tpr` (headless via `step()/adim()`).
- **Levels in the four bundled games (3 each).** `arcade_zipla` (easy → zigzag
  climb → narrow platforms + a moving lethal obstacle), `arcade_topla` (3 items/1
  enemy → 5/2 → 6/3 fast), `arcade_nisan` (cumulative target score 30 → 60 → 100
  as spawn rate and speed rise), and `tame_snake` (built on raw tame, not arcade,
  so its level flow is hand-rolled: 5 food per level, `MOVE_FRAMES` 8→6→4, plus
  obstacle walls and a win screen in level 3). All four are also built for the
  web in `web_demo/` with a refreshed index page.
- **Four more arcade games, 3 levels each** — each one exercises a different part
  of the engine, so together they double as a feature sweep:
  - `arcade_tugla.tpr` (Breakout): bricks are `item()`s, the ball is a
    `TAG_BULLET` + `MV_VELOCITY` entity, the paddle is `MV_NONE` driven
    horizontally from `on_frame` (`MV_TOPDOWN` would move in 4 directions).
    Levels: flat wall → pyramid → gapped wall + faster ball.
  - `arcade_uzay.tpr` (Space Invaders): a fleet that moves as one body (reverses
    and drops a step at the edge), so the invaders are `MV_NONE` and driven from
    `on_frame`. Levels: 3×5 slow → 4×6 fast → 4×7 + the fleet shoots back (a
    custom tag `6` for enemy bullets, alongside the built-in `TAG_*`).
  - `arcade_labirent.tpr` (maze): layouts are written as ASCII rows and read with
    `ord()` (`#` wall, `P` player, `A` key, `E` patrol), so adding a level means
    writing 15 strings. The player is `MV_TOPDOWN` and rides the engine's MTV wall
    resolution; patrols are `MV_VELOCITY` (which ignores walls), so their corridor
    bounds are computed at setup by scanning the map. Levels: open → symmetric /
    2 patrols → dense / 3 fast patrols.
  - `arcade_karsiya.tpr` (Frogger): lanes of `MV_VELOCITY` traffic wrapped around
    at ±660 — the wrap has to happen *before* the engine's own "64px outside the
    world" auto-kill. Levels: 3 slow lanes → 4 → 5 fast.
- **Arcade: engine-drawn HUD is bilingual (`language()/dil()`).** The strings the
  engine renders itself — the score prefix, the `Level n/N` indicator, the
  `Level N` banner, GAME OVER / YOU WIN and the restart hint — are now drawn in
  Turkish or English by a language code. It defaults to the system UI language
  (`sys_lang()`), and `language("en")` / `dil("tr")` overrides it. Turkish stays
  the default and byte-for-byte the old output, so existing games are unchanged.
  The `controls()/bilgi()` strip is game-supplied, so its language is the calling
  game's choice.
- **English twins of all eight games (`examples/en/`).** Each Turkish game has a
  full English counterpart — English API aliases (`player()`, `level()`,
  `next_level()`, …; every arcade function already has a TR+EN name), English
  comments, English `scene()` title and `controls()` text, and a `language("en")`
  call. `jump`, `collect`, `shooter`, `snake`, `breakout`, `invaders`, `maze`,
  `crossing`. They live in `examples/en/` so the `examples/*.tpr` test runner
  doesn't double-count them; verified by direct compile + browser screenshot.
- **`web_demo` is bilingual.** `web_demo/index.html` (generated by a small script
  from the game sources, so it stays in sync) has a page-level TR/EN switch, a
  Play (TR) / Play (EN) button per game — both language builds are published
  (`zipla.html` + `jump.html`, …) — and a "See code / Kodu gör" panel with TR/EN
  tabs showing the actual embedded source, so a visitor sees each game written in
  both languages.

### Fixed
- **The regex builtin family is now registered in the type checker and LSP.**
  `regex_match` / `regex_search` / `regex_capture` / `regex_replace` worked at
  runtime but were invisible to tooling (no completion/hover, unknown to
  inference) and had zero test coverage. Registered with real signatures and
  documented semantics: `regex_match` is full-string match, `regex_search` is
  substring, an uncompilable pattern is a safe no-op.
- **StringBuilder was dead on arrival — the first `sb_append` segfaulted.**
  Its VMValue argument was declared as the raw by-value aggregate — the SysV
  lowering trap documented at `llvm_make_vmvalue_func_type` — so the callee
  read a corrupted value and dereferenced garbage. The argument now travels
  through the `aot_*_ptr` pointer ABI; all `sb_*` entry points gained
  null-handle guards (`sb_append(0, …)` is a no-op, not a crash); and the
  undocumented creator `StringBuilder(capacity)` is now in the LSP table.
- **`write_file`/`append_file` now actually return the documented bool.** Both
  are typed `-> bool` (type checker + LSP) but returned VOID unconditionally —
  a failed write (bad directory, no permission) was indistinguishable from
  success. True only when the file opened and every byte landed.
- **Wings: request-header lookup is now case-insensitive (RFC 7230).** Headers
  are stored with the client's exact casing and every internal read was a
  hand-rolled 2-case probe (`"Cookie"` then `"cookie"`) — any other casing
  (`COOKIE`, `AUTHORIZATION`, `CONTENT-TYPE`, …) silently missed: cookies
  dropped, `jwt_guard` 401'd valid bearer tokens, gzip never engaged, ETag 304s
  never matched. New `req_header(req, name)` public accessor (+ internal
  `_hdr_ci`) resolves case-insensitively; all five internal sites (cookies,
  jwt, `form_data`, If-None-Match, Accept-Encoding) use it. Stored casing is
  untouched, so existing exact-case reads keep working.
- **Closures created in a native-fast-path function computed garbage.** The
  all-int-signature fast path has no closure support, but its gate accepted
  lambda-initialized decls (`var f = () => i;` fits the i64 decl shape), so
  `func f(): int` bodies with a lambda silently produced wrong numbers. A new
  `expr_has_lambda` check bails return/assignment/decl statements with a
  value-position lambda to the boxed codegen.
- **Top-level lambdas couldn't capture top-level scope-locals.** Capture slots
  were only computed for function/lambda nodes, never the program root, so a
  lambda capturing a top-level for-init var (`for (int k …) { var g = () => k; }`)
  resolved nothing and returned nullptr (globals were always fine). The program
  root now gets the same capture analysis and `main` allocates an env array
  like any capturing function. Loop-created closures share the frame's one
  slot per variable (JS-`var`/Python semantics: they see the final value).
- **`try`/`catch`: leaving a `try` via `return`/`break`/`continue` leaked the
  handler frame.** The setjmp frame was only popped on normal fall-through, so
  a later `throw` could longjmp into a stack frame that no longer existed
  ("longjmp causes uninitialized stack frame" abort). Codegen now tracks open
  try scopes: `return` pops them all (after evaluating its expression),
  `break`/`continue` pop down to the loop's entry depth, and lambdas
  save/reset both try and loop tracking so a nested body can't pop the outer
  function's frames. A bare `throw` followed by more statements also corrupted
  its basic block ("Terminator found in the middle of a basic block") — throw
  now spawns a dead continuation block like `break` does.
- **`parse_iso8601` accepted impossible calendar days.** The day was only
  range-checked 1..31, so `"2026-02-30…"` silently normalised to March 2
  instead of failing — a data-corruption trap for a parser that returns -1 on
  every other malformed input. Days are now validated against the month's real
  length with the full Gregorian leap rule (2024-02-29 and 2000-02-29 parse;
  2025-02-29, 1900-02-29, Apr 31, Feb 30 → -1).
- **`contains()` / `indexOf()` silently failed on arrays.** Both were
  string-only: `contains([1,2,3], 2)` returned false and `indexOf` returned -1
  (with a spurious `expected str` typecheck warning), so the only way to test
  array membership was a manual loop. They now also search arrays by value
  (int/float/bool/string) — `contains([1,2,3], 2)` → true,
  `indexOf(["a","b"], "b")` → 1 — while the string-substring behaviour is
  unchanged. Signatures are now polymorphic in the type checker.
- **Float-to-string lost precision and printed scientific notation
  (`toString(1000000.5)` → `"1e+06"`).** Float formatting used `"%g"` (6
  significant figures), which dropped the fraction of larger values and
  switched to scientific notation. Tulpar floats carry 32-bit precision, so a
  naive bump to higher fixed precision instead exposed float32 rounding noise
  (`3.14` → `"3.14000010490417"`). Float display now prints the **shortest
  decimal that round-trips to the same float32** (new `aot_format_float`, used
  by toString / print / string-concat / JSON alike): `3.14` → `"3.14"`,
  `1000000.5` → `"1000000.5"`, `0.1 + 0.2` → `"0.3"` — matching how Python/Go/Rust
  render floats.
- **String ordering comparisons (`<`, `>`, `<=`, `>=`) were always false.** In
  `vm_binary_op` the string/string type pair fell through to a
  `default: VM_BOOL(0)` for the four ordering operators, so any `"a" < "b"`
  returned false regardless of the operands — and sorting an array of strings
  silently did nothing. (`==`/`!=` already used `strcmp`.) The four operators
  now compare lexicographically via `strcmp`, so `"apple" < "banana"` is true,
  `"abc" <= "abc"` is true, and bubble/insertion sorts over string arrays work.
- **Returning a non-trivially-unboxable struct from a function returned zeros —
  and this also unblocked nested structs.** A struct with float / string /
  nested-struct fields is a boxed `VM_OBJECT`, not a native aggregate, but both
  the call site and the `return` codegen assumed the native res-pointer ABI, so
  `P e = mk(1.5, 2.5)`, `push(a, mk())`, and `arr[i] = mk()` all yielded a zero
  placeholder, and a struct containing a struct (`Body { V pos; }`) didn't work
  at all. The native res-ptr write ABI (and its zero-placeholder fallback) is
  now gated on `struct_is_trivially_unboxable`; every other struct flows as a
  normal boxed `VMValue` return — the function stores its boxed object into the
  result slot and the caller loads it. Nested structs now round-trip
  (`bs[0].pos.x`, `bs[0].mass = 99`), as do float/string/mixed-field structs
  returned from constructors. Trivially-unboxable (int/bool) struct returns keep
  the native fast path unchanged.
- **`call(fn, a, b, …)` forwards N arguments (was a segfault).** Dynamic
  dispatch only knew the 0- and 1-argument shapes; calling a by-name function
  with 2+ args silently dropped the extras, so the boxed callee read an
  unpassed pointer parameter as garbage and crashed. Added `aot_call_dynamic_n`
  / `aot_invoke_boxed_n` (`runtime_bindings.cpp`), which invoke the target
  through its *registered arity* (0–8), padding missing params with VOID and
  ignoring extras so the pointer count always matches the callee (wasm's typed
  `call_indirect` included); a codegen branch (`argument_count >= 3`) stashes
  the args in a stack VMValue array, and `call` is now treated as variadic in
  the type checker. Callbacks no longer have to be 0-arg + global context — a
  `func on_hit(a, b)` handler can be `call()`-ed directly. The existing
  1-argument path (Wings `call(handler, req)`) is unchanged.
- **A native (int/bool) `struct` stored in an array lost field access.**
  `push(arr, s)` then `arr[i].x` reported "Invalid index or target". Trivially
  unboxable structs (all int/bool fields) lower to a native LLVM aggregate;
  once the static type is gone inside a dynamically-typed array, `arr[i].x` is
  a runtime string-key lookup, which the compact int-indexed `ObjStruct` can't
  serve. Float-carrying structs already lived as key-value objects and worked.
  The push/array-literal boxing now converts a native struct to the same
  string-keyed `VM_OBJECT` (`box_native_struct_as_object` in `llvm_backend.cpp`),
  so `struct Ent { int x; int y; }` works in an array with `ents[i].x = …` —
  no more parallel-array workaround. Static `s.x` on a typed local is
  unchanged; no regression across the 76-example suite.
- **Pulling a struct back out of a dynamic array (`Ent e = arr[i]`) read
  zeros.** The extraction path unpacked an int-indexed `ObjStruct`, but after
  the fix above a struct in an array is a string-keyed `VM_OBJECT`, so the
  fields didn't line up. `aot_struct_unpack_named` now resolves fields BY NAME
  from an object (and still copies an `ObjStruct` by position, so a `match`
  subject keeps working); codegen emits the declaration-ordered field-name
  table. `Ent e = ents[i]` now copies the stored fields with value semantics
  (mutating `e` leaves `ents[i]` untouched).
- **Assigning a struct value into an array element (`arr[i] = mk(…)`) stored a
  zero placeholder.** A struct-returning call / struct local on the RHS of an
  element assignment now boxes through the same string-keyed object path as
  `push`, via the shared `codegen_struct_expr_as_object` helper (which also
  backs `push` and array literals — deduplicated). As a side benefit, an array
  literal of struct-returning calls (`[mk(3,4), mk(5,6)]`) now works too (the
  old push/array-literal code only recognised struct *identifiers*).
- **Method-style calls now work on any receiver, not just a bare identifier.**
  `r.area()` worked, but `ents[i].area()` (array element) and `mk(3,5).area()`
  (call result) fell through to a field-closure call and crashed with "Null
  closure". The parser now rewrites `<expr>.<name>(args)` for any head, and
  `resolve_qualified_call` sends a non-identifier receiver straight to method
  dispatch (`name(recv, args)`) — it can never be a module alias. A boxed
  struct receiver (e.g. an array element) is unpacked into the struct
  parameter (`emit_unpack_boxed_struct_into`), so `ents[i].area()`,
  `rs[0].scaled(4)`, and `js[0].wide()` all resolve. Existing identifier /
  json / module-alias call sites are unchanged.
- **Arcade: `arcade_topla` read enemy velocity with a handle.** The bounce logic
  indexed the engine's parallel arrays directly (`_evx[enemy_id]`), but ids are
  handles (`gen * 2^20 + slot`), so it read past the array rather than the
  enemy's velocity. Use the new `vx_of()/vy_of()` getters, which resolve the
  handle to a slot.
- **Arcade: `overlaps()/degiyor()` had the same handle bug.** It took entity ids
  but indexed the parallel arrays with them directly, so the manual overlap test
  read out of bounds for every id (every id is a handle since slot recycling
  landed). It now resolves through `_slot_of()` and returns false for a stale or
  dead handle.
- **`tulpar build --target=web -o game.html` produced `game.html.html`.** The web
  output name is a *base*: the `.html` shell, `.js` and `.wasm` are all appended
  to it, so spelling the extension (the natural thing to write) doubled it and
  also produced `game.html.js`. A trailing `.html` is now stripped once, so
  `-o game` and `-o game.html` both emit `game.html` + `game.js` + `game.wasm`.
- **A local redeclared in a sibling block lost its initializer.** `if`/`else`
  blocks don't open a scope (only functions, lambdas, `for` and main do), so two
  declarations of the same name in sibling branches landed in the *same* scope.
  `add_local` appended a second entry while every lookup scans front-to-back and
  returns the first hit, so the later declaration's initializer store went to an
  alloca nothing ever read: the variable read back as the first branch's value,
  or — when that branch never ran — as uninitialised stack garbage. A
  declaration now reuses the existing slot, so the most recent one wins.
  Surfaced as the arcade platformer reading a garbage speed
  (`float s = _espeed[i]`) and slamming the player into the screen edge.
  Regression suite: `tests/scope_redecl.test.tpr`.
- **Silently wrong code from the native (all-int) fast path.** Functions typed
  `func f(int p): int` are emitted by `codegen_native_func_def`, a hand-rolled
  i64 statement subset that **silently drops** any statement it has no explicit
  case for. Its eligibility gate (`native_codegen_supports_stmt`) was far more
  permissive than the emitter, so ordinary typed code was miscompiled with no
  diagnostic:
  - `if (c) { return 1; } else { return 2; }` never emitted the else branch —
    every input taking the else returned **0**.
  - `if (c) { int a = 1; return a; }` dropped the declaration, leaving `a`
    unregistered and **crashing the compiler** (segfault).
  - a nested `if` inside a `while`/`for` body was dropped (loop bodies only
    emitted assignments and declarations), so accumulator loops computed the
    wrong result.

  The gate now mirrors the emitter exactly; anything richer falls back to the
  boxed VMValue codegen, which handles the full language. Guarded recursion
  (`if (n < 2) { return n; }` in `fib`) still takes the native path.
  Regression suite: `tests/native_fastpath.test.tpr`.
- **A builtin call in a native loop body was silently dropped** (open since
  2026-07-03). Native locals are i64, but `codegen_typed_expr` returns a *boxed*
  VMValue whenever an expression isn't statically int — typically when it
  contains a call. The while/for body emitters stored only the
  `INFERRED_INT`/`BOOL` case and discarded anything else without a diagnostic,
  so the store never happened:
  - `while (i < 3) { toplam = toplam + mod(n, 10); i = i + 1; }` returned **0** —
    the accumulator kept its old value.
  - `while (b != 0) { b = mod(a, b); ... }` (iterative Euclid GCD) never updated
    `b` → **segfault**.
  - `while (n > 0) { n = toInt(n / 10); ... }` never updated `n` → **infinite
    hang**.

  Loop bodies now unbox the payload (field 2), the same treatment the loop
  *condition* already applied to a boxed compare. `for` bodies had the identical
  defect and got the identical fix. This is the long-standing "while loop +
  builtin call miscompiles, use `for`/recursion instead" workaround — it is no
  longer needed.

## [v3.10.0]

A terminal-UI builtin suite for building flicker-free, app-like TUIs in pure
TulparLang, a locale probe, string-escape parsing, and an AOT codegen
correctness fix for comparison-heavy programs on LLVM 22. All
backwards-compatible.

### Added
- **Full-screen TUI builtins.** The flicker-free details (alternate screen,
  synchronized output, cursor home, line-wrap off) are hidden behind clean
  builtins so apps read like Python and never write raw ANSI themselves:
  - **`screen_open(): void`** — enter the alternate screen, hide the cursor,
    disable line-wrap, clear. **`screen_close(): void`** — the inverse (restore
    the normal screen, cursor, and wrap).
  - **`screen_render(frame: str): void`** — draw one frame atomically via
    synchronized output with the cursor homed, so a full repaint never tears or
    scrolls. The app builds the frame as a normal string; unlike `print()` it
    adds no trailing newline.
  - **`style(s: str, spec: str): str`** — wrap `s` in ANSI styles from a
    space-separated spec (`bold dim italic underline invert`; color names
    `red green yellow blue magenta cyan white gray`; `bright-<color>`;
    `on-<color>` backgrounds) instead of hand-written escapes.
  - **`display_width(s: str): int`** — visible terminal column width of `s`,
    ANSI- and UTF-8-aware (color codes count 0, wide/emoji 2, combining marks 0).
    Correct for alignment where byte-based `length()` is not.
  - **`fit_width(s: str, width: int): str`** — fit `s` to exactly `width`
    columns: truncate at a code-point boundary with `…`, or right-pad with
    spaces. For laying out TUI columns.
  - **`term_width(): int` / `term_height(): int`** — controlling-terminal size
    (columns / rows), falling back to 80 / 24 when it can't be queried. For
    responsive layout.
  - **`read_key_timeout(ms: int): str`** — like `read_key()` but waits at most
    `ms` milliseconds, returning `""` on timeout. Turns a blocking key read into
    the event loop a live/animated TUI (spinners, progress, auto-refresh) needs.
- **`sys_lang(): str`** — the OS UI language as a lowercase ISO-639 code
  (`"tr"`, `"en"`, …), or `""` when undeterminable. For app localization.
- **Octal and hex string escapes.** String literals now accept `\NNN` (octal,
  e.g. `\033`) and `\xNN` (hex, e.g. `\x1b`) alongside the existing
  `\n \t \r \e \\ \"`, so ANSI/control sequences can be written directly.
- **`ord(s: str, i: int): int`** — the unsigned byte value (0–255) at byte index
  `i` of `s`, or `-1` if out of range. Strings are UTF-8 byte sequences and
  `length()` / `substring()` are byte-based, so `ord` is the missing primitive
  for hand-rolled UTF-8 handling — e.g. deleting a whole multi-byte code point by
  walking back over continuation bytes (`0x80`–`0xBF`), which a naive
  drop-one-byte would corrupt.

### Fixed
- **Invalid O3 IR for comparison-heavy programs on LLVM 22.** The AOT backend's
  boxed-comparison fast-path merge (int / float / runtime-fallback) built its
  boolean result three different ways, so when a later truthiness check let
  LLVM 22's InstCombine `foldOpIntoPhi` sink the compare through the merge phi,
  it could leave a transient PHI with mismatched operand types
  (`phi i1 [ i1, i1, i64 ]`). It is self-correcting at InstCombine fixpoint, but
  the O1/O2/O3 pipelines run InstCombine with a bounded iteration count, so the
  invalid state could reach the verifier and force the whole module down to
  unoptimized. Two changes fix it: (1) the runtime-fallback path now rebuilds a
  comparison's boolean as the same `zext(i1)` shape as the fast paths, so all
  three phi operands are uniform and the fold is clean; and (2) if the
  in-process verifier still rejects the transient state, `llvm_backend_optimize`
  recovers by round-tripping the module through the IR printer/parser and
  re-verifying, keeping the full optimization level (it only ever emits a module
  that passes the verifier). LLVM 18 was unaffected; the toolchain-specific
  `TULPAR_AOT_DEBUG_O3=1` hook remains for diagnosis.

## [v3.9.0]

New backwards-compatible builtin for interactive terminal UIs.

### Added
- **`read_key(): str`** — blocks for a single keypress with no Enter and no echo,
  and returns its name. Arrow keys resolve to `"up"` / `"down"` / `"left"` /
  `"right"`; other special keys to `"enter"` / `"esc"` / `"space"` / `"tab"` /
  `"backspace"`; printable keys return the character itself. Backed by `_getch`
  on Windows and a `termios` raw-mode read on POSIX (with a graceful plain-read
  fallback when stdin is not a TTY). This is the missing primitive for building
  real app-like TUIs — arrow-key navigation, live selection, in-place repaint —
  instead of line-based `input()` prompts.

## [v3.8.1]

### Fixed
- **Windows console UTF-8 for AOT programs.** AOT-compiled binaries run their
  own entry point and call `aot_runtime_init()`, which set the UTF-8 locale and
  started Winsock but never switched the console code page. On Windows this made
  `print(...)` output with box-drawing, emoji, or Turkish characters render as
  code-page mojibake. `aot_runtime_init()` now calls `SetConsoleOutputCP(CP_UTF8)`
  / `SetConsoleCP(CP_UTF8)` (the compiler driver already did this for itself), so
  every compiled program renders UTF-8 correctly with no per-program workaround.

## [v3.8.0]

New backwards-compatible builtin plus a native-codegen correctness fix.

### Added
- **`sys_run(cmd: str): int`** — runs a shell command with inherited stdio (its
  output streams live) and returns the process exit code (`0` = success). Lets
  Tulpar programs drive external tools such as `winget`, `git`, or any CLI.
  Wired through the standard builtin path: runtime binding (`aot_sys_run`),
  typeinfer signature, LSP doc, and LLVM codegen dispatch.
- `TULPAR_AOT_EMIT_LL_PRE=1` — dump the pre-optimization LLVM IR (debug aid,
  companion to `TULPAR_AOT_EMIT_LL`).

### Fixed
- Native (all-int) fast-path codegen mis-compiled two cases exposed by
  value-returning functions that read globals:
  - `while` / `for` conditions that come back boxed (e.g. `i < length(arr)`)
    were emitted as `br i1 true` — an infinite loop. The boxed payload is now
    tested `!= 0`, matching the `if`-condition path.
  - reading an array/object subscript (`arr[i]`) inside a native function
    returned garbage; such statements now fall back to the boxed VMValue
    codegen, mirroring the existing subscript-assignment bail.

## [v3.7.0]

Backwards-compatible **developer-experience round** (design doc:
[WINGS_DX.md](WINGS_DX.md), cheatsheet: [WINGS_CHEATSHEET.md](WINGS_CHEATSHEET.md)).
No breaking changes — every rename keeps the old name as a delegating wrapper.

### Added — ORM v2 (lib/orm.tpr, pure Tulpar)
- **Model handles + UFCS:** `database(path)` + `model(table, schema)` return a
  plain-json handle used method-style — `Note.create({...})`, `Note.find(id)`,
  `Note.all()`, `Note.where("done = ?", [0])`, `Note.first(cond, params)`,
  `Note.count()`, `Note.update(id, {...})`, `Note.save(obj)` (upsert),
  `Note.remove(id)`, `Note.raw(where_sql)` (escape hatch).
- **Schema shorthands** shared with `body_schema` vocabulary: `"pk"`, `"str"`,
  `"int"`, `"float"`, `"bool"` (+ `!` = NOT NULL); anything unrecognized passes
  through as raw SQL (`"TEXT UNIQUE"`). `"bool"` columns are cast to
  `true`/`false` on read — no more hand-written `row_to_note()` converters.
- **Parameterized SQL everywhere:** every generated statement binds values via
  the 3-arg `db_query`/`db_execute` (`?` placeholders); nothing is ever
  string-interpolated into SQL. Multiple databases work — each handle carries
  its own connection.
- New regression suite `tests/orm.test.tpr` (11 cases).

### Fixed — ORM
- **Zero/empty values are no longer silently dropped.** v1 selected columns by
  value truthiness, so `orm_update(id, {"done": 0})` (or `""`/`false`) wrote
  nothing. Column selection now iterates `keys(attrs)` — explicit `0`/`""`/
  `false` persist. Applies to the v1 wrappers too (intentional behavior fix).

### Added — wings DX layer (lib/wings.tpr, pure Tulpar)
- **`resource(path, Model[, opts])`** — automatic REST CRUD from an ORM model
  handle: `GET/POST path`, `GET/PUT/DELETE path/:id`, request schema derived
  from the model (`"str!"` → required, others optional → auto-422), rows
  bool-cast, `/docs` + OpenAPI fed automatically.
  `opts: {"only": [...]}` / `{"except": [...]}`
  (actions: index/show/create/update/destroy). A persistent CRUD API is now
  7 lines (`examples/wings_orm_resource.tpr`).
- **`serve(port, workers)`** — one front door for the server:
  `serve()` → 8484, `serve(8080)` → explicit port, `serve(8080, 4)` →
  `listen_pool`. The `listen*` family remains as advanced modes.
- **Short names (old names still work):** `cookies(req)` (`wings_cookies`),
  `ws_upgrade/ws_send/ws_close/ws_pong` (`wings_ws_*`), `sse_headers/sse_event`
  (`wings_sse_*`), `metrics_prom()` (`wings_metrics_prom`), `gzip(min?)`
  (`enable_gzip`), `delete(path, h)` (`del`), `accepts(schema)` (`body_schema`),
  `returns(schema)` (`response_model`).
- New regression suite `tests/wings_dx.test.tpr` (10 cases: route wiring,
  only/except filters, schema derivation, CRUD envelope statuses, aliases).

### Changed — tooling & docs
- LSP builtin table (`src/lsp/builtins.cpp`): added the wings DX layer, the
  previously unregistered `patch/head/options`/`body_schema`/`response_model`
  and request readers (`param`/`query`/`form`), and the **entire ORM v2
  surface** (ORM had zero LSP presence before) — everything now shows up in
  completion/hover.
- `examples/wings_notes_db.tpr` modernized: bound-parameter SQL (its comments
  wrongly claimed parameterized queries don't exist — stale since v3.3.0),
  function-ref handlers, `accepts()`/`delete()`; repositioned as the
  "hand-rolled SQL" teaching counterpart to `wings_orm_resource.tpr`.
- `examples/api_wings_crud.tpr` modernized: `req` parameter + `req.json`
  instead of the `_request` global, function-ref handlers, `accepts()` schema,
  `serve(3000)`.
- README: modern 8-line hello (function refs + `serve`), new 7-line
  persistent-CRUD showcase, `serve()` documented as the front door.
- New docs: `WINGS_DX.md` (design study), `WINGS_CHEATSHEET.md` (one-page
  UFCS-first API map).

## [v3.6.0]

Backwards-compatible feature round on top of v3.5.0: **wings completeness**
(the framework-parity follow-up from HANDOFF §2). No breaking changes.

### Added — wings (lib/wings.tpr, pure Tulpar)
- **Cookie SET side:** `set_cookie(res, name, val, opts)` /
  `delete_cookie(res, name)` build the `Set-Cookie` response header
  (opts: `path`, `domain`, `max_age`, `same_site`, `secure`, `http_only` —
  HttpOnly + SameSite=Lax + Path=/ by default). One cookie per response
  (response headers are a dict; last call wins).
- **Signed cookies:** `set_signed_cookie(res, name, val, secret, opts)` /
  `get_signed_cookie(req, name, secret)` — value carries an
  `hmac_sha256(secret, name + "." + value)` MAC (name-bound, so cookies
  can't be swapped); tampered/absent → `""`. MAC comparison is
  double-HMAC'd so string-compare timing reveals nothing.
- **Server-side sessions:** `session_start(req, secret)` (existing valid
  signed `tsid` cookie or fresh `secure_token(32)` id),
  `session_attach(res, sid, secret)`, `session_set/get(sid, key[, val])`,
  `session_destroy(sid)`. In-memory (`_wings_sessions` global, auto-persist);
  process-lifetime only.
- **Configurable CORS:** `cors(origin, {credentials, methods, headers,
  expose, max_age})` replaces the static wildcard defaults; sets
  `Vary: Origin` for specific origins and supports
  `Access-Control-Allow-Credentials: true` (the wildcard can't — the exact
  gap the registry frontend hit). Startup-only, covers the automatic
  OPTIONS/preflight 204.
- **Rate limiting:** `rate_limit(max, window_s)` — fixed-window,
  `use()`-based middleware keyed on `X-Forwarded-For`/`X-Real-IP` (first
  hop) with a global-bucket fallback; over-limit → 429 + `Retry-After`.
  Table resets each window, so memory stays bounded.
- **JWT guard:** `jwt_guard(secret)` — bearer-token middleware
  wire-compatible with the `wings_jwt` package (HS256, base64url segments,
  hex-MAC signature). Missing/bad/expired → 401; valid → claims injected as
  `req["jwt"]`. `jwt_public(path)` exempts paths (exact or trailing-`*`
  prefix); `/healthz`, `/metrics`, `/docs`, `/openapi.json` exempt by
  default. Also flags bearer auth in the OpenAPI doc.
- **HTML + templates:** `html(body)` (text/html response) and
  `render(tpl, vars)` — `{{key}}` substitution over a vars dict.
- **Typed path params:** `param(req, name, fb)` / `param_int` /
  `param_bool` — mirrors of the query helpers for `:name` route params.
- **ETag / conditional requests:** `cached_get` routes now serve a strong
  body-derived `ETag` and answer a matching `If-None-Match` with an empty
  `304` instead of the cached body.
- **Response compression:** `enable_gzip(min_bytes)` — transparent gzip for
  responses ≥ threshold when the client sends `Accept-Encoding: gzip`
  (adds `Content-Encoding: gzip` + `Vary: Accept-Encoding`; skips
  `cached_get` routes, whose pinned bytes are shared by all clients; skips
  when compression doesn't shrink the body).
- **OpenAPI completeness:** `response_model` schemas now document the 200
  response body in `/openapi.json`; `jwt_guard()` (or
  `docs_security("bearer")`) advertises a `bearerAuth` security scheme so
  Swagger UI shows Authorize.

### Added — runtime / language
- **`gzip_compress(s: str) -> str`** — gzip (RFC 1952) stream of the input
  bytes via a new **in-tree DEFLATE** (`runtime/tulpar_gzip.cpp`: fixed
  Huffman + greedy LZ77 over a 32K window + CRC-32). No zlib dependency —
  AOT user binaries stay self-contained. Binary-safe both directions
  (length-tracked strings). Wired through runtime, AOT codegen, typeinfer,
  LSP. Verified byte-exact against Python `gzip.decompress` and
  `curl --compressed` (CRC checked) on text, full-byte-range binary and
  random payloads; 16.4 KB HTML compresses to 274 B (1.7%).

### Fixed
- **`response_model` no longer drops `_headers`** — the output filter now
  preserves the `_headers` envelope key, so `set_cookie(...)` /
  `redirect(...)` headers survive response-model filtering.

### Tests / examples
- `tests/wings_features.test.tpr` — 13/13 (cookie builder, signed-cookie
  round-trip + tamper, sessions, CORS, rate-limit buckets, path params,
  JWT verify + middleware, html/render, `_headers` preservation, OpenAPI
  extensions, gzip).
- `examples/wings_features_api.tpr` — live showcase of the whole round
  (compile-only in CI; every endpoint verified with curl: sessions
  visits 1→2, tamper → 401, 100×200 → 429 + per-IP isolation, ETag → 304,
  gzip byte-exact).

## [v3.5.0]

Backwards-compatible feature on top of v3.4.0. No breaking changes.

### Added
- **`hmac_sha256(key: str, msg: str) -> str`** — keyed message
  authentication (HMAC-SHA256, RFC 2104) as a lowercase 64-char hex digest,
  built on the in-tree SHA-256 (no OpenSSL). The signing/verification
  building block for signed cookies, webhook signatures and JWT-style
  tokens — verify by recomputing the MAC and comparing. Wired through
  runtime, AOT codegen, typeinfer and the LSP builtin table. Validated
  against the RFC 4231 test vectors.
- **First registry package: `wings_jwt`** (`packages/wings_jwt/`) — HS256
  signed session tokens for wings apps (`sign` / `sign_ttl` / `verify` /
  `decode` / `from_header`), zero dependencies, 8/8 tests. Built on
  `hmac_sha256` + `base64_encode`. The first real, installable content for
  the `api.pkg.tulparlang.dev` registry beyond smoke packages.

### Fixed
- **`db_execute` typecheck return type** restored to `bool` (was wrongly
  changed to `int` in v3.3.0 when the parameterized-SQL overload was added).
  The runtime always returned `VM_BOOL(rc == SQLITE_OK)`, so the catalog lied
  — under `strict = true` this rejected the idiomatic `bool ok = db_execute(…)`
  with "expected bool, got int", which silently broke strict-mode builds of
  the `tulpar-be` registry. `int ok = db_execute(…)` still works (AOT bool→int
  decl coercion is unaffected).

### Docs
- New **Crypto & security** section in the built-ins reference (EN + TR)
  documenting `sha256` / `hmac_sha256` / `password_hash` / `password_verify`
  / `secure_token` / base64 with guidance on which to use where.

## [v3.4.0]

Backwards-compatible feature on top of v3.3.0. No breaking changes.

### Added
- **`secure_token(n: int) -> str`** — cryptographically secure random base62
  string of length `n`, backed by `std::random_device` (OS CSPRNG / `/dev/urandom`),
  unbiased via rejection sampling. Use this — **not** `randint`/`random` (the
  non-crypto `rand()` seeded with `time()`) — for session tokens, salts and any
  other security-sensitive randomness. Wired through runtime, AOT codegen,
  typeinfer and the LSP builtin table.

## [v3.3.0]

Backwards-compatible features on top of v3.2.1. No breaking changes.

### Added (v3.3.0)
- **Parameterized SQL queries.** `db_query(db, sql, params)` and
  `db_execute(db, sql, params)` now accept an optional array of bound values for
  `?` placeholders (`sqlite3_bind_*`), so user input never touches the SQL text —
  injection-safe without manual quote-escaping. The 2-arg forms are unchanged;
  the cached prepared-statement path is reused (constant SQL = one cache entry).
  `db_execute` returns a success bool.
- **Password hashing KDF.** New `password_hash(pw)` and
  `password_verify(pw, stored)` builtins implementing PBKDF2-HMAC-SHA256
  (100k iterations, random 16-byte salt, self-describing
  `pbkdf2_sha256$iters$salt$dk` string, constant-time verify). Built on the
  in-tree SHA-256 — no OpenSSL dependency. Use these for auth instead of bare
  `sha256`.
- **Wings `patch` / `head` / `options` route helpers.** First-class verbs
  alongside `get`/`post`/`put`/`del` (the router matches the method string
  generically, so PATCH/HEAD/OPTIONS requests dispatch correctly).

### Added (earlier, v3.1.0–v3.2.1)
- **SQLite parallel reads under WAL.** A DB handle is now a `DbConn` descriptor
  index (user API unchanged); file-backed databases open a per-thread `sqlite3`
  connection lazily so `listen_pool` workers read in parallel instead of
  serializing on one connection's mutex. Measured read-by-PK throughput
  23.8k → 35.1k RPS (~+47%); RSS stays flat (~9.9 MB). `:memory:`/temp DBs keep
  a single shared connection.
- **`db_open` server-friendly defaults.** `busy_timeout=5000` + WAL +
  `synchronous=NORMAL` on file-backed DBs (write throughput ~2.3× in the stress
  harness). Opt out with `TULPAR_DB_NO_WAL=1`.
- **Wings ergonomics (FastAPI-level).** Function-reference handlers
  (`get("/users", list_users)`), `req` parameter (`req.params.id`, `req.json`),
  response helpers (`ok`/`created`/`not_found`/…), automatic JSON body parse,
  invisible auto-persist (writes to globals survive the per-request arena),
  schema validation (`body_schema({...})` → automatic 422), automatic `/docs`
  (Swagger UI + `/openapi.json`), and a branded default port 8484.
- **Language: `async` `gather(...)`** (concurrent awaits) and **`match`
  destructuring** — arrays (`[head, ..tail]`), json/object fields
  (`{role: "admin", name}`), typed-struct variants (`Circle{r}`), and nested
  patterns.
- Benchmark + stress harness: Wings vs FastAPI comparison and a multi-threaded
  HTTP + SQLite load generator (`benchmarks/`).

### Fixed
- **Thread-safety audit of the AOT runtime** (affects `listen_pool` /
  `listen_async`):
  - `toString()` used a shared, non-thread-local scratch buffer; concurrent
    callers could clobber it, yielding an empty result → malformed SQL → ~1.1%
    spurious 404s. Now `thread_local`.
  - The exception-handler context (`eh_main`/`eh_cur`) was global; a pooled
    handler using `try`/`throw` could `longjmp` across worker threads
    (crash/UB). Now `thread_local`.
  - The dynamic-call cache published its slot key with a plain store — correct
    on x86 TSO but not on ARM/aarch64 (an Apple Silicon / aarch64 target could
    read a stale function pointer). Now an `std::atomic` release/acquire publish.
- **Per-request memory leak on the Wings hot path** — per-request malloc region
  + runtime write-barrier keep RSS flat (ASan clean).
- `db_last_insert_id` / `db_error` codegen signatures (LLVM module-verification
  warning on every DB program).
- Default arguments (missing trailing args pad to boxed `0`), `\e`/`\0` string
  escapes, boxed unary-minus, and a clean Ctrl+C exit (no misleading
  "compile/link failed").

### Repo hygiene
- Stop tracking accidentally-committed local dirs (`github/` dot-less duplicate
  of `.github/`, `claude/` Claude Code lock, `.opencode/` tool config).

## [3.0.0] — 2026-06-15

### Changed (breaking)
- **AOT-only architecture.** The bytecode VM interpreter, the AST→bytecode
  compiler, and the REPL were removed — Tulpar now follows the C/Rust/Go model
  with a single AOT/LLVM execution path. `--vm`/`--run` are ignored with a
  warning; `--repl`/`-i` print a removal notice. An AOT failure is now a hard
  error (no VM fallback).

### Added
- **`async`/`await` v1** — stackful coroutines + event loop (POSIX `ucontext` /
  Windows fibers), non-blocking `sleep_async`, coroutine-aware exception context.
- **`match` v1.1** — literal / `_` / `|`-alternatives / inclusive ranges.
- Cross-platform async build (macOS `ucontext`, Windows fibers, MinGW).

## [2.2.0] — 2026-06-01

### Changed
- CI switched to **stable-only versioning** — releases are cut only on `v*` tag
  pushes (no more rolling per-commit releases).

### Fixed
- VM typed-struct params pass by value (mirrors AOT semantics); bool→int
  coercion at typed local var declarations; wired 8 utility builtins (arena,
  cpu/time, input, `string_pin`).

[Unreleased]: https://github.com/hamer1818/TulparLang/compare/v3.13.1...HEAD
[v3.13.1]: https://github.com/hamer1818/TulparLang/compare/v3.13.0...v3.13.1
[v3.13.0]: https://github.com/hamer1818/TulparLang/compare/v3.12.0...v3.13.0
[v3.12.0]: https://github.com/hamer1818/TulparLang/compare/v3.11.0...v3.12.0
[v3.11.0]: https://github.com/hamer1818/TulparLang/compare/v3.10.0...v3.11.0
[v3.10.0]: https://github.com/hamer1818/TulparLang/compare/v3.9.0...v3.10.0
[v3.9.0]: https://github.com/hamer1818/TulparLang/compare/v3.8.1...v3.9.0
[v3.8.1]: https://github.com/hamer1818/TulparLang/compare/v3.8.0...v3.8.1
[v3.8.0]: https://github.com/hamer1818/TulparLang/compare/v3.4.0...v3.8.0
[v3.4.0]: https://github.com/hamer1818/TulparLang/compare/v3.3.0...v3.4.0
[v3.3.0]: https://github.com/hamer1818/TulparLang/compare/v3.0.0...v3.3.0
[3.0.0]: https://github.com/hamer1818/TulparLang/compare/v2.2.0...v3.0.0
[2.2.0]: https://github.com/hamer1818/TulparLang/releases/tag/v2.2.0
