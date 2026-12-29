# Tulpar Dil Tanımı — v0 (parça parça büyür)

> **Durum (2026-11-26):** ilk sürüm. Bu belge dilin **bugünkü** davranışını tanımlar;
> derleyicinin tek uygulaması (AOT/LLVM) referanstır. Her ` ```tpr ` örneği **çalıştırılır**:
> `tests/spec_ornekleri.py` örneği derler, çıktısını `// cikti:` satırlarıyla, derleme hatasını
> `// hata:` satırıyla karşılaştırır (`build.sh suites`'te). Belge ile derleyici ayrışırsa kapı
> kırmızı — belge eskiyemez. Bir bölüm eksikse bu, o konunun **henüz tanımlanmadığı** anlamına
> gelir; tanımsız davranışa dayanmayın.
>
> Ayrıntılı kaynaklar: bellek için [Memory Model](mindmap/Memory%20Model.md) ve "RFC: Tulpar
> Bellek Sözleşmesi v0"; kararlar için [Decisions](mindmap/Decisions.md); durum için
> [STATUS](../STATUS.md).

## 1. Sözcük yapısı

- Kaynak **UTF-8**; dosya uzantısı `.tpr`. Satır sonu anlamsızdır, deyimler `;` ile biter.
- Yorumlar: `// satır sonuna kadar` ve `/* blok */`.
- Tanımlayıcı: harf ya da `_` ile başlar, harf/rakam/`_` ile sürer. Türkçe harfler geçerlidir.
- **Anahtar kelimeler** İngilizce ve Türkçe eşleriyle (ikisi de ayrılmıştır, ad olarak
  kullanılamaz):

| İngilizce | Türkçe eşleri |
|---|---|
| `if` `else` | `eğer`/`eger`, `yoksa`/`değilse`/`degilse` |
| `while` `for` `in` | `iken`/`tekrar`, `için`/`icin`, `içinde`/`icinde` |
| `break` `continue` `return` | `dur`, `devam`/`devam_et`, `döndür`/`dondur`/`don`/`geri_döndür` |
| `func` `struct`/`type` `enum` | `fonksiyon`/`fonk`/`işlev`, `tip`, `sayım`/`sayim` |
| `var`/`let` `const` `move` | `değişken`/`degisken`, —, `taşı`/`tasi` |
| `try` `catch` `finally` `throw` | `dene`, `yakala`, `sonunda`, `fırlat`/`firlat` |
| `match` `async` `await` `import` | `eşle`/`esle`, —, `bekle`, `içe_aktar`/`ice_aktar` |
| `true` `false` `null` | `doğru`/`dogru`, `yanlış`/`yanlis`, — |
| `int` `float` `str` `bool` `array` `json` | `tamsayi`, `ondalik`, `metin`, `mantiksal`, … |

```tpr
// Ayrılmış kelime ad olamaz — hata kelimenin kendisini söyler.
int dur = 3;
// hata: dur
```

- **Literaller:** tamsayı (64 bit, `0x` onaltılık), ondalık (`1.5`, `1e3`), dizgi (`"..."`,
  kaçışlar `\n \t \" \\`), `true`/`false`, `null`, dizi `[1, 2]`, nesne `{"a": 1}`.

```tpr
print(0x1F + 1);
print(1.5 * 2);
print("a\tb");
print([1, 2, 3]);
// cikti:
// 32
// 3
// a	b
// [1, 2, 3]
```

## 2. Tipler

| Tip | Anlam |
|---|---|
| `int` | 64 bit işaretli tamsayı |
| `float` | 64 bit IEEE-754 |
| `bool` | `true` / `false` |
| `str` | değişmez UTF-8 dizgi |
| `int[]` `float[]` `str[]` `bool[]` `json[]` | tipli dizi (`arrayInt` … eski yazım) |
| `array` | tipsiz dizi (elemanlar her tip) |
| `json` | dinamik değer: nesne, dizi ya da skaler |
| `var` | tip çıkarımı yapılan / dinamik yerel |
| `struct Ad { ... }` | adlandırılmış kayıt |
| `enum Ad { ... }` | adlandırılmış **tamsayı** sabitleri; üye veri taşıyorsa (`Daire(float r)`) ayrı bir tip (2.2) |

Statik tipler **derleme öncesi denetlenir** (`[typecheck]` uyarısı; `--strict` ile hata).
Çalışma zamanında her değer bir tip etiketi taşır; tipli yollarda kutusuz koşulur.

```tpr
int a = 7;
float b = 2.5;
str s = "x";
bool t = true;
print(a / 2);
print(a % 3);
print(b * 2);
print(s + "y");
print(t);
// cikti:
// 3
// 1
// 5
// xy
// true
```

**Tamsayı bölmesi** `int / int` sonucu `int`'tir (sıfıra doğru keser). Farklı skaler tipler
arasında `==` derleme öncesi **sabit** diye raporlanır (çalışma zamanı önce etiketi
karşılaştırır).

### 2.1 Struct ve yöntem

Alanlar bildirim sırasıyla; tüm alanları `int`/`float`/`bool` olan struct kutusuz (değer)
temsil edilir. `func Tip.ad(...)` bir **yöntemdir**; gövdede örtük ilk parametre `self`.
`x.ad()` çağrısı alıcının statik tipine göre çözülür; serbest fonksiyon da yöntem gibi
çağrılabilir (`alan(r)` ≡ `r.alan()`).

```tpr
struct Kare { int k; }
func Kare.alan(): int { return self.k * self.k; }
func cevre(Kare q): int { return 4 * q.k; }
Kare q;
q.k = 3;
print(q.alan());
print(q.cevre());
// cikti:
// 9
// 12
```

Başlangıçsız `str s;` boş dizgi, sayı 0'dır. Yazılmamış `str` alanı `""`, dizi alanı `[]` olur (2026-12-28).

Bildirilmemiş alan **derleme hatasıdır** (`--strict` gerekmez): `p.z`, `p.z = 1` ve
`P p = { z: 1 }`. Tüm alanları skaler olmayan (kutulu) struct'ta `k.z` okuma/yazması bugün
yalnız `[typecheck]` uyarısıdır, `--strict` ile hata.

```tpr
struct Nokta { int x; int y; }
Nokta p = { x: 1, z: 2 };
// hata: struct 'Nokta' has no field 'z'
```

### 2.2 Enum

`enum Renk { KIRMIZI, YESIL = 5, MAVI }` → 0, 5, 6. `Renk.YESIL` ayrıştırıcıda tamsayı
sabitine katlanır; `Renk` tip adı olarak `int` demektir. Bildirim sırası önemsizdir.

```tpr
enum Renk { KIRMIZI, YESIL = 5, MAVI }
Renk r = Renk.MAVI;
print(r);
// cikti:
// 6
```

**Veri taşıyan enum.** En az bir üye alan taşıyorsa enum tamsayı değil, kendi başına bir tiptir. Değer
`Ad.Uye(...)` ile kurulur, içi yalnız `match` ile okunur. `match` **tam** olmalıdır: karşılanmayan üye ve
`_` yokluğu derleme hatasıdır. Alt desen ad, `_`, sabit ya da iç içe desendir.

```tpr
enum Sekil { Daire(float r), Dik(float en, float boy), Nokta }
func alan(Sekil s): float {
    return match s {
        Sekil.Daire(r)     => 3.0 * r * r,
        Sekil.Dik(en, boy) => en * boy,
        Sekil.Nokta        => 0.0
    };
}
Sekil[] hepsi = [Sekil.Daire(2.0), Sekil.Dik(2.0, 5.0), Sekil.Nokta];
for (s in hepsi) { print(s, alan(s)); }
print(toJson(hepsi));
// cikti:
// Sekil.Daire(2) 12
// Sekil.Dik(2, 5) 10
// Sekil.Nokta 0
// [{"Daire":{"r":2}},{"Dik":{"en":2,"boy":5}},"Nokta"]
```

```tpr
enum Sekil { Daire(float r), Nokta }
Sekil s = Sekil.Nokta;
match s { Sekil.Daire(r) => { print(r); } }
// hata: match is not exhaustive: 'Sekil' members not covered: Nokta
```

Enum kendini içerebilir (`enum Ifade { Sayi(int v), Topla(Ifade sol, Ifade sag) }`). Bütün alanları
`int`/`float`/`bool` olan enum kutusuzdur ve `Ad[]` dizisi kurulabilir; ötekiler için `array` kullanılır.
Değişken başlangıç değeri ister; `struct` alanı olarak verilmezse ilk üye ya da boş değerdir. Statik tipi
bilinmeyen (`json`) özne enum değeri değilse `_`siz `match` çalışma zamanı hatası fırlatır.
Yok: jenerik enum, veri taşıyan enum'da `= sayı`, desenler arasında `|`, varsayılan parametre değeri olarak enum.

### 2.3 Çoklu dönüş

`func f(): (float, float)` bir tuple döndürür; `float x, y = f();` açar.

```tpr
func bol(int a, int b): (int, int) { return a / b, a % b; }
int q, k = bol(17, 5);
print(q + k * 10);
// cikti:
// 23
```

### 2.4 Jenerikler (tip silme)

`func f<T, U>(...)` ve `struct Kutu<T> { T deger; }`. **Tip silme** ile uygulanır: tek gövde,
`T` çalışma zamanında dinamik (kutulu) değerdir. Tip denetimi `T`'yi her **çağrı yerinde**
bağlar: aynı `T`'nin iki farklı tipe bağlanması ve bağlanan dönüş tipinin yanlış kullanımı
raporlanır. Tip argümanı açıkça da verilebilir: `ilk<int>(xs)` — argümanı olmayan bir
jenerikte (`bos<str>()`) `T` yalnız buradan bağlanır. `ad<...>(` yazımı yalnız `ad` bir jenerik
fonksiyonsa tip argümanıdır; değilse `<` karşılaştırmadır.

```tpr
func ilk<T>(T[] xs): T { return xs[0]; }
func bos<T>(): T[] { return []; }
struct Kutu<T> { T deger; }
Kutu<str> k;
k.deger = ilk(["a", "b"]);
str[] b = bos<str>();
print(ilk([4, 5]) + 1);
print(ilk<int>([9]));
print(k.deger);
print(len(b));
// cikti:
// 5
// 9
// a
// 0
```

## 3. İfadeler

Öncelik (yüksekten düşüğe; aynı satır soldan birleşir):

| Düzey | İşleçler |
|---|---|
| 10 | `*` `/` `%` |
| 9 | `+` `-` |
| 8 | `<<` `>>` (toplamadan **gevşek**) |
| 7 | `<` `>` `<=` `>=` |
| 6 | `==` `!=` |
| 5 | `&` |
| 4 | `^` |
| 3 | `\|` |
| 2 | `&&` |
| 1 | `\|\|` |
| 0 | `c ? a : b` (sağdan birleşir) |

Tekli: `-x`, `!x`, `~x`. `&&` ve `||` kısa devre yapar. `+` iki dizgiyi birleştirir; dizgiye
sayı eklemek için `toString` kullanılır.

**Sayı olmayan işlenen (2026-12-28).** `- * / %` ve sıralama (`< > <= >=`) sayı ister; `bool` 1/0, `null` 0 sayılır
(sıralamada `null` hep `false`). Dizgi ya da dizi işlenen yakalanabilir hatadır; tipi derlemede belliyse `[typecheck]`
da uyarır. İki dizgi sözlük sırasıyla karşılaştırılır. Dizilerin `+`'sı yoktur. Dizinin alanı da yoktur
(`xs.length` hata; `len(xs)`).

```tpr
json j = { "n": "5" };
try { print(j["n"] * 2); } catch (e) { print("hata"); }
print(toInt(j["n"]) * 2, 1 + true, "a" < "b");
// cikti:
// hata
// 10 2 true
```

```tpr
print(1 + 2 * 3);
print(1 << 2 + 1);
print(true || false && false);
print(5 > 3 ? "evet" : "hayir");
// cikti:
// 7
// 8
// true
// evet
```

**Erişim:** `a[i]` (dizi, 0 tabanlı, sınır dışı çalışma zamanı hatası), `o["ad"]` ve `o.ad`
(nesne/struct alanı). `match` bir ifadedir (bkz. §4.3).

## 4. Deyimler

### 4.1 Kontrol akışı

`if/else`, `while`, C biçimli `for (init; koşul; adım)`, `for (x in xs)`, `break`, `continue`,
`return`. Blok `{ ... }` kendi kapsamını açar; içteki bildirim dışarıda görünmez.

```tpr
int t = 0;
for (int i = 0; i < 10; i++) {
    if (i % 2 == 0) { continue; }
    if (i > 7) { break; }
    t = t + i;
}
for (x in [100, 200]) { t = t + x; }
print(t);
// cikti:
// 316
```

`for (x in xs)` içinde `xs`, döngüye girmeden **bir kez** ve `x`'in kapsamı **dışında** değerlendirilir. Bu yüzden döngü
değişkeni dizinin adını taşıyabilir; döngü bitince ad yine dizidir.

```tpr
int[] a = [1, 2];
for (a in a) { print(a); }
print(len(a));
// cikti:
// 1
// 2
// 2
```

### 4.2 İstisnalar

`throw <değer>` herhangi bir değeri fırlatır; `try { } catch (e) { } finally { }`. Yakalanmayan
istisna mesajı basar ve süreç **1** ile çıkar.

```tpr
func bol(int a, int b): int {
    if (b == 0) { throw "sifira bolme"; }
    return a / b;
}
try {
    print(bol(4, 2));
    print(bol(1, 0));
} catch (e) {
    print("yakalandi: " + e);
} finally {
    print("son");
}
// cikti:
// 2
// yakalandi: sifira bolme
// son
```

Yakalama değişkeni yalnız `catch` bloğunda görünür: dıştaki aynı adlı değişkeni gölgeler, ona
dokunmaz. `finally` ve sonrası dıştakini görür.

```tpr
str e = "dis";
try {
    throw "ic";
} catch (e) {
    print(e);
    e = "degisti";
} finally {
    print(e);
}
print(e);
// cikti:
// ic
// dis
// dis
```

### 4.3 `match`

Desenler: sabit, `_`, dizi (`[a, b]`, `[ilk, ..kalan]`), nesne (`{x, y}`, `{tamam: true,
deger}` — sabit alan **kısıt**, ad **bağlama**), enum üyesi, veri taşıyan enum üyesi (`Sekil.Daire(r)`, 2.2).

```tpr
func tarif(json v): str {
    return match v {
        []        => "bos",
        [a]       => "tek",
        [a, ..r]  => "cok " + toString(length(r) + 1),
        _         => "?"
    };
}
print(tarif([]));
print(tarif([7, 8, 9]));
print(match {"x": 3, "y": 4} { {x, y} => x * x + y * y, _ => 0 });
// cikti:
// bos
// cok 3
// 25
```

## 5. Fonksiyonlar ve kapanışlar

- `func ad(int a, b): int { ... }` — tipsiz parametre (`b`) dinamik değerdir. Eksik sondaki
  argümanlar 0 alır (dolaylı çağrıda `null`) ve `[typecheck]` uyarısı verir; fazla argüman hatadır. **Aşırı yükleme yoktur**: aynı
  adlı ikinci üst düzey fonksiyon hatadır.
- Dönüş tipi yazılmış fonksiyonun her yolu `return`, `throw` ya da `exit()` ile bitmelidir; sona
  düşen yol 0 döner ve `[typecheck]` uyarısı verir (`--strict` ile hata, 2026-12-27).
- **Varsayılan parametre** (2026-12-27): `func ad(int a, int b = 5)`. Değer sabit olmalıdır (sayı, dizgi,
  `bool`, `null`, enum üyesi ya da bunlardan kurulu dizi/nesne) ve **her çağrıda yeniden kurulur**: `[]`
  çağrılar arasında paylaşılmaz. Varsayılanlı parametreden sonrakilerin de varsayılanı olmalıdır. Zorunlu
  argümanı atlamak `[typecheck]` uyarısıdır. Doğrudan çağrı, yöntem, `call`, `thread_create` ve `async`
  aynı değeri alır. Lambda ve iç fonksiyon parametresi varsayılan alamaz.
- Fonksiyon adı bir **değer** olarak geçirilebilir; `call(f, a, b)` adıyla çağırır.
- Lambda: `(x) => x * 2`. Kapanış çevreleyen yerelleri **referansla** yakalar.
- **Döngü kapanışları iterasyon başına bağlanır** (JS `let`, 2026-11-26): `for` başlığında ya da
  gövdesinde bildirilen yakalanan değişken her iterasyonda yenidir; döngüden **önce** bildirilen
  paylaşılır.
- Kapanış, yazıldığı yerde görünen **en içteki** bildirimi yakalar (2026-12-25): iç bloktaki ya da
  döngüdeki aynı adlı bildirim ayrı bir değişkendir, dıştakini (global'i de) ne ezer ne onunla karışır.
- Yakalama değişkeni paylaştırır, tipin değer/referans davranışını (8.1) değiştirmez: yakalanan kutusuz
  struct yine değerdir; parametre (lambda parametresi de) çağıranın struct'ının kopyasıdır.

```tpr
struct Nokta { int x; int y; }
func kur(Nokta p) { return () => { p.x = p.x + 1; return p.x; }; }
Nokta n = { x: 3, y: 4 };
var artir = kur(n);
print(artir(), artir(), n.x);
var sifirla = (Nokta p) => { p.x = 0; return p; };
print(sifirla(n), n.x);
// cikti:
// 4 5 3
// Nokta { x: 0, y: 4 } 3
```

```tpr
func uygula(fn, x) { return call(fn, x); }
func iki_kat(x) { return x * 2; }
var fns = [];
for (int i = 0; i < 3; i++) { push(fns, () => i * 10); }
print(uygula(iki_kat, 21));
print(call(fns[0]) + call(fns[1]) + call(fns[2]));
var a = 1;
var golge = [];
for (a in [7, 8]) { push(golge, () => a); }
push(golge, () => a);
print(call(golge[0]), call(golge[1]), call(golge[2]));
// cikti:
// 42
// 30
// 7 8 1
```

```tpr
func selam(str ad, str ek = "merhaba", int kez = 1): str { return ek + " " + ad + " x" + kez; }
func ekle(int x, int[] liste = []): int { push(liste, x); return len(liste); }
print(selam("can"), selam("can", "hey"), selam("can", "hey", 3));
print(ekle(1), ekle(2), call(ekle, 3));
// cikti:
// merhaba can x1 hey can x1 hey can x3
// 1 1 1
```

Dizi işlevleri (2026-12-27): `sort(d [, kars])` **yerinde** ve kararlı sıralar, aynı diziyi döndürür;
karşılaştırıcı sayı (negatif = ilk argüman önce) ya da `bool` (`true` = ilk argüman önce) döndürür.
Karşılaştırıcı hata fırlatırsa dizi değişmez. Karşılaştırıcısız sıralama yalnız tek türden (sayı,
dizgi, bool) dizide geçerlidir; `NaN` sona gider. `map(d, f)` ve `filter(d, f)` yeni dizi,
`reduce(d, f, ilk)` tek değer verir (`f(birikim, x)`). Aynı adlı kullanıcı fonksiyonu yerleşiği gölgeler.

```tpr
int[] d = [3, 1, 2];
print(sort(d), d);
print(sort(d, (a, b) => b - a));
print(d.filter((x) => x > 1).map((x) => x * 10), reduce(d, (t, x) => t + x, 0));
// cikti:
// [1, 2, 3] [1, 2, 3]
// [3, 2, 1]
// [30, 20] 6
```

`catch` değişkeni de yakalanır: dıştaki aynı adlı değişkenden ayrıdır, döngüde her iterasyonun
kapanışı kendi istisnasını görür.

```tpr
var e = "dis";
var fns = [];
for (int i = 0; i < 2; i++) {
    try { throw "h" + i; } catch (e) { push(fns, () => e); }
}
print(call(fns[0]) + call(fns[1]));
print(e);
// cikti:
// h0h1
// dis
```

## 6. Hata değerleri: `Result` ve `?`

`import "sonuc";` (ya da `"result"`) bir sonucu `{"tamam": bool, "deger": v, "hata": e}` olarak
taşır: `tamam(v)`/`hata(e)` (`ok`/`err`), `ac`, `ac_yoksa`, `donustur`, `sonra`, `sarmala`.
**`?`** bir fonksiyon gövdesinde, deyimin **sonunda** (bildirim, atama, `return`, ifade deyimi),
bir çağrının/değişkenin/erişimin ardından yazılır: değer hataysa **aynı sonuç hemen döner**,
değilse `deger` alınır.

```tpr
import "sonuc";
func bol(int a, int b): json {
    if (b == 0) { return hata("sifira bolme"); }
    return tamam(a / b);
}
func toplam(int a, int b, int c): json {
    int x = bol(a, b)?;
    int y = bol(x, c)?;
    return tamam(x + y);
}
print(ac(toplam(100, 5, 2)));
print(hatasi(toplam(1, 0, 2)));
// cikti:
// 30
// sifira bolme
```

```tpr
import "sonuc";
var x = tamam(1)?;
// hata: '?' yalniz fonksiyon govdesinde
```

## 7. Modüller

`import "ad";` çözüm sırası: gömülü standart kitaplık (`wings`, `router`, `test`, `sonuc`, …)
→ yüklü yerel eklentinin modülü (`--ext`) → içe aktaran dosyanın dizininde `ad.tpr` / `ad` →
çalışma dizini → `tulpar_modules/ad/ad.tpr` → `tulpar_modules/ad.tpr`. Modül kimliği mutlak
yoldur; ikinci içe aktarım no-op'tur. `import "m" as k;` modülün üst düzey fonksiyonlarını `k__ad`
olarak adlandırır; `k.ad(...)` ve `k__ad(...)` aynıdır.

## 8. Bellek modeli (özet)

Ayrıntı: "RFC: Tulpar Bellek Sözleşmesi v0" ve [Memory Model](mindmap/Memory%20Model.md).

- **Depolama sınıfları:** geçici dizgiler iplik **arenasında**; geçici dizi/nesneler açık bir
  kontrol noktası varken **bölgede** izlenir; global'e/kalıcı kaba yazılan değer **kalıcıya
  kopyalanır** (yazma bariyeri); dizgi sabitleri ölümsüz.
- **Kontrol noktası:** `int wm = arena_save(); ...; arena_drop(wm);` — arada üretilen geçici
  değerler drop'ta geri alınır. `arena_restore(wm)` aynı geri sarmayı yapar, kontrol noktasını
  bırakmaz. `@frame func f()` bunu otomatik yapar ve dönüş değerini kalıcılaştırır.
- **Döngü geri alması (2026-12-27):** derleyici, döngü turunda kurulan geçicileri her turda kendisi bırakır; dışarıdaki
  kaba yazılan nesne kalır ve paylaşılır, program davranışı değişmez. Dışarıdaki dizgiyi büyüten ya da kapanış kuran
  döngü eskisi gibi biriktirir — orada `@frame` ya da `arena_save` kullan.
- **Kural 2.1:** drop/restore'dan **sonra** o kontrol noktasında üretilmiş bir geçici değeri
  okumak tanımsızdır. `TULPAR_ARENA_ZEHIR=1` bu okumayı görünür kılar.
- **İç içe kontrol noktaları (2026-11-30):** bir değer, yazıldığı kaptan derin bir noktada
  kurulmuşsa kabın derinliğine kopyalanır; kopya o derinlik geri sarılınca bırakılır. Dış
  noktanın kabına iç noktadan yazılan dizgi, kap, anahtar ve kapanış iç drop'tan sağ çıkar.
  Kontrol noktası dışında kurulan arena kabı (`fromJson`, `keys`, `range` sonucu) da nokta
  içinden yazılabilir.
- **Noktayı aşan yerel (Kural 4.2, 2026-11-30):** `arena_save` çağıran fonksiyonda, yerelin
  bildirildiği noktadan derin bir noktada ona atanan değer (`=`, `+=`, struct dizisi yeniden
  kurma) yerelin derinliğine kopyalanır; `acc = acc + x` drop'tan sağ çıkar. Kopya, yerelin
  noktası geri sarılınca bırakılır; nokta **dışında** bildirilen yerelin kopyası kalıcıdır
  (elle `persist()` ile aynı bedel, atama başına bir kopya). Döngüde büyüyen yerel her turda
  kopyalanır. Kapsam dışı: noktayı başka fonksiyonda açan desen (yardımcı `arena_save`'i
  döndürüyorsa) — orada `persist()` kullan.
- Kalıcıya kaçış: global'e atama, async görev argümanı/sonucu, `gather` argümanı, thread argümanı
  — hepsi kopyalanır (promise kopyalanmaz, yerinde kalıcı olur; bölüm 9).
- `mem_stats()` sayaçları program içinden okur.

```tpr
json g = {};
func doldur() {
    int wm = arena_save();
    g = {"ad": "kalici-" + toString(1)};
    arena_drop(wm);
}
doldur();
print(g["ad"]);
// cikti:
// kalici-1
```

```tpr
func liste(): str {
    int w1 = arena_save();
    json kap = [];
    for (int i = 0; i < 2; i++) {
        int w2 = arena_save();
        push(kap, {"ad": "e-" + toString(i)});
        arena_drop(w2);
    }
    str r = persist(toString(kap));
    arena_drop(w1);
    return r;
}
print(liste());
// cikti:
// [{"ad": "e-0"}, {"ad": "e-1"}]
```

```tpr
func biriktir(): str {
    str acc = "bas";
    for (int i = 0; i < 3; i++) {
        int w = arena_save();
        acc = acc + "-" + toString(i);
        arena_drop(w);
    }
    return acc;
}
print(biriktir());
// cikti:
// bas-0-1-2
```

### 8.1 Atama: paylaşım ve kopya (RFC açık soru 2, 2026-11-27)

**Tek kural: paylaşım varsayılandır; global değişkene atama kopyadır.**

- **Değer tipleri** `int`, `float`, `bool`, dizgi (değişmez) ve **kutusuz struct** (tüm alanları
  `int`/`float`/`bool`) — atama, parametre ve dönüş kopyadır.
- **Referans tipleri** dizi, `json` ve **kutulu struct** (dizgi/dizi alanlı) — yerel atama,
  parametre, dönüş değeri ve bir kaba koyma (`push`, `k[i] = x`) **aynı nesneyi** gösterir;
  biri değiştirince öbürü görür.
- **İstisna, kalıcıya kaçış:** global bir değişkene atama (`g = x`, `g += x`; kaynak yerel de
  global de olsa) değerin **derin kopyasını** saklar; aynı iç değer iki yerden görünüyorsa kopyada da tek değerdir
  (`clone` gibi, 2026-12-29). Thread ve async argümanı/sonucu da kopyadır
  (bölüm 9). **Bildirimdeki ilk değer atama sayılmaz:** üst düzey `int[] h = g;` takma addır
  (`g`'yi paylaşır); yalnız geçici bir değer (kontrol noktası içinde kurulmuş) kopyalanır.
- **Tanımsız:** global bir kabın elemanına/alanına yazdıktan (`g[i] = x`, `g["k"] = x`) sonra
  `x`'i eski adıyla değiştirmenin `g[i]`'ye yansıyıp yansımaması. Bugün kontrol noktası içinde
  geçici `x` kopyalanır, dışında paylaşılır — buna dayanmayın; değiştirecekseniz önce yazın,
  ya da kabın içinden (`g[i][0] = ...`) değiştirin.

**Struct eşitliği (2026-12-26).** `a == b`: aynı struct tipi ve bütün alanları eşit; `!=` tersi. İki struct
türünde de (değer/referans) kural aynıdır, kimlik değil içerik karşılaştırılır:

- `int`/`float`/`bool`/dizgi alan dildeki `==` ile (NaN hiçbir şeye eşit değildir, kendini içeren
  struct dahil); struct, dizi ve `json` alan içeriğiyle, özyinelemeli.
- Farklı struct tipleri alanları aynı olsa da eşit değildir. `json` nesnesiyle karşılaştırmada
  anahtarlar alan adlarıyla eşleşir (sıra önemsiz), eksik olan 0 okunur.
- `contains` ve `indexOf` aynı kuralı kullanır.

**Dizi ve `json` eşitliği (2026-12-28).** İki dizi, uzunlukları ve sırayla bütün elemanları `==` ise eşittir;
iki `json` nesnesi, anahtar kümeleri aynı (sıra önemsiz) ve değerleri `==` ise. Karşılaştırma içerikledir,
özyinelemelidir ve dizinin nasıl kurulduğuna bakmaz (`int[]` ile aynı sayıları tutan `json` dizisi eşittir).
`null` elemanı 0'a, `true` 1'e, `"1"` 1'e eşit değildir; NaN içeren dizi kendisine de eşit değildir. Dizi, nesne,
dizgi ve skaler birbirine asla eşit olmaz. Fonksiyon değerleri kimlikle karşılaştırılır. 256 kattan derin iç içe
değerlerin karşılaştırılması yakalanabilir bir çalışma zamanı hatasıdır.

```tpr
int[] a = [1, 2, 3]; int[] b = [1, 2, 3];
print(a == b, a != b, a == [1, 2]);
json p = {"x": 1, "y": [2]}; json q = {"y": [2], "x": 1};
print(p == q, [1] == ["1"], [0] == [null]);
// cikti:
// true false false
// true false false
```

```tpr
struct N { int x; int y; }
struct K { str ad; int[] xs; }
N a = { x: 1, y: 2 }; N b = { x: 1, y: 2 };
print(a == b, a != b, a == { x: 1, y: 3 });
K k = { ad: "k", xs: [1, 2] }; K m = { ad: "k", xs: [1, 2] };
print(k == m);
N[] d = [{ x: 0, y: 0 }, a];
print(indexOf(d, b));
// cikti:
// true false false
// true
// 1
```

**Kopyalama: `clone(v)` (2026-12-29).** Atama ve parametre dizi ile `json`'u paylaşır; `clone` her kattaki diziyi,
`json` nesnesini ve struct'ı yeniden kurar, kopyada yapılan değişiklik kaynağa dokunmaz. Skalerler ve dizgiler olduğu
gibi döner; fonksiyon ve promise kopyalanmaz. Aynı iç değer iki yerden görünüyorsa kopyada da tek değerdir, kendini
içeren değer de kopyalanabilir.

```tpr
json a = {"n": [1, 2]};
json paylasan = a; json kopya = clone(a);
kopya["n"][0] = 9; paylasan["n"][1] = 7;
print(a, kopya);
// cikti:
// {"n": [1, 7]} {"n": [9, 2]}
```

Struct'ın değer mi referans mı davrandığının alan tiplerine bağlı olması v0'ın bilinen
bir tutarsızlığıdır (bkz. Ek A).

```tpr
int[] g = [0];
func f() {
    int[] a = [1];
    int[] b = a;
    a[0] = 2;
    print(b[0]);
    g = a;
    a[0] = 3;
    print(g[0]);
}
f();
// cikti:
// 2
// 2
```

```tpr
struct N { int x; }
struct K { string ad; int x; }
func f() {
    N n; n.x = 1;
    N m = n;
    n.x = 2;
    print(m.x);
    K k; k.ad = "a"; k.x = 1;
    K l = k;
    k.x = 2;
    print(l.x);
}
f();
// cikti:
// 1
// 2
```

```tpr
func doldur(int[] d) { d[0] = 9; }
int[] g2 = [0];
int[] h = g2;
int[] k = [0];
k = g2;
g2[0] = 5;
print(h[0]);
print(k[0]);
int[] c = [1];
doldur(c);
print(c[0]);
// cikti:
// 5
// 0
// 9
```

### 8.2 Kötü girdide ne olur (2026-12-29)

Aşağıdakilerin hepsi yakalanabilir hatadır; program çökmez, bellek bozulmaz:

- Dizgi en çok 2 GB, dizi en çok 2147483647 elemandır. Bunu aşan `repeat`, `replace`, `join`, `+`, `fit_width`,
  `sb_append`, `array_fill`, `range` hata verir; bellek yetmezse de öyle.
- `StringBuilder`, `mutex_create`, `thread_create` ve `tls_*` tutamaçları denetlenir: bırakılmış, uydurma ya da başka
  türden bir tutamaç hatadır. `0` ("açılamadı") sessizce yok sayılır.
- `randint(alt, ust)`: `alt > ust` hatadır.
- `call("ad")` yalnız Tulpar fonksiyonu bulur; C kitaplığının fonksiyonlarına bu yolla ulaşılamaz.
- `toJson`: kendini içeren ya da 512 kattan derin değer hatadır.

Sınırsız özyineleme **yakalanamaz**: Linux ve macOS'ta (`async` ve thread içinde de) `yigin tasmasi` mesajı yazılır
ve program 1 ile çıkar.

```tpr
int s = StringBuilder(8);
sb_append(s, "a");
sb_free(s);
try { sb_append(s, "b"); } catch (e) { print("yakalandi"); }
try { print(length(repeat("abc", 4000000000))); } catch (e) { print("yakalandi"); }
json a = {}; a["ben"] = a;
try { print(toJson(a)); } catch (e) { print("yakalandi"); }
// cikti:
// yakalandi
// yakalandi
// yakalandi
```

## 9. Eşzamanlılık (özet)

- `thread_create(isci, arg)` yeni işletim sistemi iş parçacığı (işçinin birinciden sonraki parametreleri `null`); `arg` **derin kopyalanır**,
  sonuç `thread_join` ile **kopya** olarak döner. İş parçacığı başına arena.
  İstisna kapanış: argüman olarak verilen kapanışın yakaladığı değişkenler **paylaşılır**, kopyalanmaz.
- **Üç ömür:** süreç > iş parçacığı > kontrol noktası. İşçide kontrol noktası dışında kurulan
  her değer **iş parçacığı ömürlüdür** ve iş parçacığı bitince bırakılır (arena, kaplar,
  argüman kopyası, async bağlamı — 2026-11-30). Bir değer, kabından kısa yaşıyorsa yazılırken
  kopyalanır: işçinin global'e ya da başka bir kalıcı kaba yazdığı veri (dizgi, kap, anahtar,
  kapanış, struct dizisi) kopya olarak gider ve iş parçacığı bittikten sonra da sağlamdır;
  işçinin kendi kabına iç kontrol noktasından yazılan değer de kopyalanır (istekler arası
  önbellek). Kopya olduğu için yazmadan sonra işçideki aslını değiştirmek globaldekine
  yansımaz (zaten §8.1'e göre tanımsız).
- Paylaşılan değişebilir global'e `mutex_*` ya da `atomic_*` ile erişilir; korumasız erişim
  veri yarışıdır: hangi değerin görüleceği tanımsızdır (güncelleme kaybolabilir, bekleme döngüsü sonsuza kadar dönebilir).
  Yarış **belleği bozmaz**: aynı dizi, `json` ya da `StringBuilder`'a kilitsiz eşzamanlı yazmak programı çökertmez,
  eşzamanlı `push` ve yeni anahtar ekleme kaybolmaz; okuyan eski ya da yeni değeri görür, ikisinin karışımını değil.
  Bunun dışında kalan: eklentinin (C) kendi açtığı iş parçacıkları. `@thread_local` iş parçacığı başına global.
- **Yarış denetimi:** derleyici, iki iş parçacığı bağlamının (aynı işçinin iki kopyası dahil) ortak bir mutex olmadan
  eriştiği ve en az birinin yazdığı global'i uyarır (`DATA RACE`; `--strict` ile hata). Yazma: atama, `++`, eleman/alan
  yazma, `push`/`pop`/`sort` gibi yerinde değiştiren yerleşikler ve bunları yapan bir fonksiyona argüman vermek. Emin
  olamadığı yerde susar; `g[<işçinin parametresi>] = ..` her işçinin kendi elemanı sayılır. Kapanışın yakaladığı
  değişkenlere bakmaz.
- `async func` + `await`: tek iş parçacığında kooperatif coroutine'ler (masaüstü, web ve Android).

**Async bellek kuralları** (Async Bellek RFC, 2026-11-27):

- Coroutine'ler ana akıştan ayrı bir arena bağlamında çalışır: ana akışın kontrol noktası
  `await` sırasında araya giren coroutine'in değerlerine dokunmaz. Ana akışta kontrol noktası
  açıkken `await` serbesttir.
- Coroutine içinde açılan kontrol noktası, bir sonraki `await`'ten **önce** kapanmalıdır;
  açıkken `await` yakalanabilir bir hata atar (`@frame async` aynı sebeple derlenmez).
- Görev argümanı, promise değeri ve `gather` argümanı zamanlayıcıya, yani iş parçacığı
  ömrüne kaçar (kontrol noktası değeriyse kopya).
- Promise sıradan bir nesnedir: kontrol noktası içinde kurulup yerine gelmiş promise drop'ta
  serbest kalır (sonra okumak Kural 2.1 gereği tanımsız); drop anında **bekleyen** promise
  kalıcıya terfi eder (`mem_stats()["promoted_promises"]` sayar). Global'e yazılan promise
  kopyalanmaz, kalıcı olur. Kontrol noktası dışında kurulan promise ölümsüzdür.
- Değer tipi struct (bölüm 8.1) async parametresi ve `thread_create` argümanı olarak da **çağrı
  anında** kopyalanır: coroutine askıdayken çağıranın yazması gövdeye, gövdeninki çağırana yansımaz.

```tpr
struct P { int x; int y; }
async func kaydir(P p, int d): P {
    await sleep_async(1);
    p.x = p.x + d;
    return p;
}
P a = { x: 3, y: 4 };
var pr = kaydir(a, 10);
a.x = 99;
P b = await pr;
print(b.x, b.y, a.x);
// cikti:
// 13 4 99
```

```tpr
func kare(n) { return n * n; }
int t = thread_create(kare, 12);
print(thread_join(t));
// cikti:
// 144
```

```tpr
json g = [];
func isci(int k): int {
    push(g, {"ad": "is-" + toString(k), "l": [k, k + 1]});
    return 0;
}
thread_join(thread_create(isci, 1));
print(g[0]["ad"] + " " + toString(len(g[0]["l"])));
// cikti:
// is-1 2
```

```tpr
var g_f = () => "";
func isci(int k): int {
    str ad = "is-" + toString(k);
    g_f = () => ad + "!";
    return 0;
}
thread_join(thread_create(isci, 3));
print(g_f());
// cikti:
// is-3!
```

```tpr
async func is(): int {
    int wm = arena_save();
    try {
        await sleep_async(1);
    } catch (e) {
        print(contains(toString(e), "await"));
    }
    arena_drop(wm);
    await sleep_async(1);
    return 1;
}
func sonuc_al(): int {
    int wm = arena_save();
    var p = is();
    arena_drop(wm);
    return await p;
}
print(sonuc_al());
// cikti:
// true
// 1
```

## 10. Yerel eklentiler (FFI, özet)

`tulpar-ext.json` bildirimiyle bir C kitaplığı derleyici yeniden derlenmeden bağlanır. Tipler:
`i32 i64 f32 f64 bool cbool str ptr void` ve `fn(...)` geri çağrı; `tulpar bindgen başlık.h`
bildirimi C başlığından üretir. Ayrıntı: [Eklentiler](mindmap/Eklentiler.md).

C'nin geri çağırdığı Tulpar kodundan kaçan istisna: dışarıda `try` yoksa süreç 1'le biter;
varsa sınırda yakalanır, C'ye hata kodu döner ve C fonksiyonu dönünce **yeniden fırlatılır**.
Bildirimde `"on_throw": "exit"` (kökte ya da fonksiyonda) bu ikinci yolu kapatır: istisna C
çerçevesini aşacaksa süreç her durumda mesajla 1'le biter.

## 11. Dosya sistemi

Yollar UTF-8; `/` her platformda ayraçtır. İşlevler istisna fırlatmaz: başarısızlık `false`, `-1`
(`file_size`, `file_mtime`) ya da `null` (`read_file`, `list_dir`) döner. NUL içeren yol reddedilir.

| İşlev | Anlamı |
|---|---|
| `delete_file(yol)` | Dosyayı siler; sembolik bağda bağın kendisini. Dizinde `false` |
| `delete_dir(yol)` | Yalnız **boş** dizini siler |
| `delete_tree(yol)` | Dizini içindekilerle siler; bağları izlemez. Kök, `.` ve `..` reddedilir |
| `move_file(a, b)` | Dosya ya da dizini taşır / yeniden adlandırır. Var olan dosyanın yerine geçer, var olan dizinin yerine geçmez. Başka diske yalnız dosya taşınır |
| `copy_file(a, b)` | Dosyayı kopyalar, hedefin üzerine yazar |
| `make_dirs(yol)` | Dizini üst dizinleriyle kurar; zaten varsa `true` |
| `list_dir(yol)` | Dizindeki **adlar** (yol değil), bayt sırasında |
| `is_dir`, `is_file`, `file_exists` | Bağ izlenir |
| `file_size`, `file_mtime` | Bayt; Unix saniyesi |
| `current_dir()`, `temp_dir()` | Windows'ta da `/` ile, sonda `/` olmadan |

```tpr
str d = temp_dir() + "/tulpar_ornek_" + uuid_v4();
make_dirs(d + "/alt");
write_file(d + "/a.txt", "merhaba");
move_file(d + "/a.txt", d + "/alt/b.txt");
print(list_dir(d), file_size(d + "/alt/b.txt"));
print(delete_dir(d));
print(delete_tree(d), file_exists(d));
// cikti:
// ["alt"] 7
// false
// true false
```

## Ek A — Bu sürümde tanımlanmamış

Dizgi indekslemenin bayt/karakter anlamı, `float` biçimlendirme kuralları, sayısal taşma
(64 bit sarma mı), modül döngüleri, `finally` içinde `return`, global bir
kabın elemanına yazılan değerin kopya mı paylaşım mı olduğu (8.1). Struct'ın değer/referans
davranışı bugün alan tiplerine bağlı (8.1); tek bir anlama indirilmesi sonraki sürümün kararı. Bunlara dayanan
kod bugünkü uygulamaya dayanır; sonraki sürümler tanımlayacak.
