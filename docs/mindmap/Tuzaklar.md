---
tags: [moc, traps, debugging]
---

# Tuzaklar — bir sorun çıktığında İLK bakılacak yer

> Bu not, bu projede **tekrar tekrar** yaşanmış hata sınıflarının indeksi.
> Yeni bir belirti gördüğünde önce burayı tara: çoğu "yeni" hata buradaki
> kalıplardan birinin başka bir yüzü.

## 1. "Testim yeşil ama hiçbir şey ölçmüyor"
En sık ve en pahalı sınıf. **Her düzeltme, hatayı bilerek enjekte edip doğru
testin kızardığı görülerek doğrulanır** ([[Testing]]).

### 1a. Karar sınandı, ÇAĞRI sınanmadı — BEŞ kez yaşandı
Yardımcı fonksiyonu doğrudan çağıran bir test, o yardımcının **çağrı yerinden
silinmesini** göremiyor. Çağrı çizim/döngü göbeğindeyse pencere olmadan
sürülemiyor ve bozma sessizce kaçıyor.

Yaşananlar: menü dağıtımı (`_s3_menu_act3`), pencere tazeleme
(`_ed_sync_window3`), bırakma kararı (`_dk_drop_result3`), kaydırma adımı
(`_ed_iscroll_step3`), yuva içi sınır (`_dk_div_pick3`/`_dk_div_apply3`).
**Çözüm hep aynı:** kararı ayrı bir SAF fonksiyona çıkar ve testi ONU sürsün.

**Saf fonksiyon YETMEDİĞİNDE:** çağrının kendisi fare/pencere istiyorsa
**KAYNAĞI OKUYAN** bir test yaz — `read_file("lib/scene3d.tpr")` + `split`
ile hem çağrının varlığını hem SIRASINI sına (`t_div_is_wired_into_the_frame`).
Sınırı açık ve dürüstçe yazılmalı: "bir yerden çağrılıyor" der, "her karede
çağrılıyor" demez. Aynı desen `t_no_duplicate_function_names`'te de var.

### 1b. Beklenti sınanan formülün kendisinden türetiliyor
Nişan yönü hatası (2026-08-14) böyle kaçtı: test, beklediği yönü sınadığı
formülden üretiyordu → 180°'lik hatayı onayladı. **Beklenti bağımsız bir
kaynaktan gelmeli.**

### 1c. Test sayıları TAM BÖLÜNÜYOR
Dock testlerinde üç bozma kaçtı çünkü 1440/2 ve 820/2 tam bölünüyordu — "son
panel artanı alsın" kuralı hiç sınanmıyordu. **Tek sayılı ölçü kullan**
(1000 genişlik, 821 yükseklik).

### 1d. Senaryo hiç kurulmuyor
- Yinele yığını testi hiç geri alma yapmıyordu → yığın zaten boştu.
- Tek-atım bölge testi tek gövdeyle senaryoyu üretemiyordu (iki gerekti).
- Üç ışıkta ortadakini silmek, kaydırma ile takasla AYNI sonucu veriyor
  (dört ışık gerekiyordu).

### 1e. Sıra bağımlılığı
Global durum testler arasında taşınıyor. `scene3d_reset()` bir şeyi
sıfırlamıyorsa sonraki test onu miras alır. İlerleme bayrakları (`_lvl_done3`)
ve geri-al yığınları bu yüzden reset'e eklendi.

### 1f. Eşitlik "sığıyor" sayılıyor
`içerik <= yükseklik` iddiası, payı sıfırlayan bozmadan KAÇIYOR. Görünür bir
pay ayrı bir iddia olmalı.

### 1g. Kaçan bozma = ÖLÜ KOD olabilir
Bozma kaçtığında ilk varsayım "test eksik" olmasın: koruma **gereksiz** de
olabilir. Yuva içi sınırda iki koruma böyle silindi — fareyi piksel olarak
kelepçeleyen satır (pay tabanı zaten sağlıyordu) ve "son panel artanı alır"
özel durumu (yığmalı toplamda son panelin bitişi zaten tam T). İki yerde
tutulan koruma, hangisinin yük taşıdığını sınanamaz yapıyor.

### 1i. Soyutlama DEJENERE, bozma bu yüzden kaçıyor
Duraklat menüsünün tür sabitleri 0,1,2,3'tü ve liste sırası da 0,1,2,3 —
yani "türe göre dağıt" eşlemesi birim fonksiyondu. Dağıtıcıyı `a - 1`'e
çeviren bozma **hiçbir davranışı bozmadan** çalıştı ve testten kaçtı.
Soyutlama gerçekten var olsun diye sabitler kaydırıldı (`_PB_* = 10..13`).
**Kural:** bir dolaylılık katmanı ekliyorsan, onu atlayan kestirmenin
GERÇEKTEN farklı sonuç vermesini sağla — yoksa katman yalnız kâğıt üstünde.

### 1k. Nöbetçi KEŞFETTİĞİNİ sayıyor, ÖLÇTÜĞÜNÜ değil — 50 dedi, 49 ölçtü
`stack_growth_smoke.py` builtin listesini kaynaktan türetiyor (doğru
tasarım: elle liste bayatlar) ve "50 builtin TEMİZ" diye kapanıyordu.
Gerçekte **49** ölçüyordu: `join`'in argüman metni tek tırnaklıydı, Tulpar
sözcükleyicisi tek tırnağı tanımıyor, program hiç derlenmiyordu ve tarayıcı
derlenmeyeni `if rc is None: continue` ile **sessizce atlıyordu**. Rapor
edilen sayı keşfedilenin sayısıydı.

Sivri yanı: atlanan tek ad, bir önceki turda "argüman sırasını ters yazmışım"
diye düzeltilen builtin'di. Düzeltme #12'yi kapatırken #11'i açtı.

**Asıl yapısal kusur ayrı:** kural #10 ("kırmızıya dönebildiğini gör") **elle**
uygulanıyordu. Kapıyı yazan kişi bir kez enjeksiyon yapıp yeşili görüyor,
sonra o kanıt **buharlaşıyor** — hiçbir şey onu tekrar koşmuyor. İki kapı
(TypedValue, #19) tam bu yüzden iki tur üst üste kör kaldı: ikisi de
geçtikleri BİÇİM için doğruydu, kaçan şey kapının koruduğunu SANDIĞI sınıfın
öbür biçimleriydi. Yani sorun duyarlılık değil **kapsam**dı.

Çözüm `tests/source_gates.py`: desen tek yerde tanımlı (`build.sh` onu çağırır,
kopya tutmaz — yoksa self-test kapıyı değil bir yeniden yazımını sınar) ve her
kapı yakalaMASI gereken **kaçış biçimleri** ile geçirMESİ gereken **meşru
biçimler** tablosunu taşır. Tablo her koşumda doğrulanıyor. Yeni bir kaçış
bulunduğunda önce tabloya eklenir (kırmızı verir), sonra desen düzeltilir.

**Kural:** bir tarama "N şeyi korudum" diyorsa, N **ölçülen** olmalı.
Keşfedilen ile ölçülen ayrı sayılır ve etikette ikisi birden yazılır
(`builtin taramasi (50/50)`). Atlama sessiz olamaz: ya şekli düzelt ya adıyla
muaf tut — ama "atladım" da bir sonuçtur ve raporlanır. Aynı desen her
"liste üzerinde gez" nöbetçisinde geçerli: `run.py`'nin çıktı mutabakatı da
derlenemeyen dili kümeden düşürür, yani 9 dil 3'e inse "hepsi aynı basıyor"
yine doğru görünür.

### 1l. Duvar saati EŞİĞİ, yük altında özelliği değil koşucuyu ölçer
`async.test.tpr`'nin "gather eşzamanlı mı" testi `assert(dt < 50)` yazıyordu:
20 ms'lik eşzamanlı süre ile 60 ms'lik seri süre arasında duran bir eşik.
Yüklü bir koşucuda eşzamanlı kol da 50 ms'yi aşıyor ve test, **gather
bozulmadan** kırmızı veriyordu — macOS/arm64 CI'da 2026-09-09 ile 09-11
arasında dört koşumda tam bu satır düştü. Yerelde (Linux) hiç görünmedi.

**İlk düzeltmem de yanlıştı ve aynı yerde patladı.** İki kollu farka çevirdim
(`assert(esz * 2 < seri)`) ve gerekçem *"yük ikisini de yavaşlatır, oran
korunur"* idi. macOS/arm64 bunu bir koşumda çürüttü.

Hata şurada: **`sleep_async` duvar saatidir, yükle uzamaz** — yalnızca çağrı
başına *ek yük* uzar. Yani iki kol aynı katsayıyla ölçeklenmiyor:

| | taban | yük altında |
|---|---|---|
| seri (3 uyku) | 60 ms | 60 + 3h |
| eşzamanlı (1 uyku) | 20 ms | 20 + h′ |

Seri kol 60 ms tabanlı olduğu için ek yükü **oransal olarak yutuyor**,
eşzamanlı kol (20 ms tabanlı) yutmuyor. Oran yük altında korunmuyor,
eşzamanlı kolun **aleyhine bozuluyor**. "Farkı ölç" doğru içgüdüydü; yanlış
olan, farkın **hangi büyüklüğe göre** normalize edildiğiydi.

**Kural:** zamanlama iddiası, ölçülen şeyin **BİR BİRİMİNE** göre
normalize edilir — ek yükü *tanımı gereği* içeren bir referansa. Burada birim,
tek bir awaited 20 ms uykunun gerçek maliyeti:

```
seri olsaydı   -> ~3 birim
eşzamanlı ise  -> ~1 birim
eşik 2 birimde -> her iki yönde de %100 pay
```

Platform ne kadar yavaşsa birim o kadar büyür, eşik onunla birlikte açılır.
Ölçülen değerler **basılıyor** (`[olcum] birim=… gather=…`): sayısı olmayan
bir eşik iki kez tahminle konuldu ve iki kez yanlış çıktı.

⚠ **Bu ders defterde ZATEN yazılıydı** — [[#6z. Duvar saati ORANI koruması —
sabit ek yük oranı platforma bağlı yapar]] aynı sınıfı aynı platformda
(macOS arm64) anlatıyor. 6z bir korumada düzeltildi, `async.test.tpr`'ye
uygulanmadı ve aynı hata ikinci kez CI'ı kırdı. **Bir tuzak yazıldığında
aynı sınıftan BÜTÜN yerler taranmalı**: `grep -rn "assert(.*time_ms\|dt <"
tests/` bunu bir dakikada verirdi.

### 1n. İki kol AYRI zamanlarda ölçülürse oran çöp olur — turla eşle
`build.sh`'ın ackermann gerileme kapısı her kolu **ayrı blokta** ölçüyordu:
önce zincirli üç kez, sonra zincirsiz üç kez, her birinin en iyisi. Aynı
kodda, aynı gün:

| | oran |
|---|---|
| yerel, 10 deneme | **0,873 – 0,925** (zincirli daha hızlı, yayılım 0,05) |
| CI Linux | **1,262** → kapı düştü |

~%40'lık bu kayma küçük gürültüyle açıklanamaz. Sebep tasarımdı: bir yavaşlama
**yalnız bir kola** denk geldiğinde oran çöpe dönüyor, ve kapı ölçtüğü özellik
kusursuz çalışırken kırmızı veriyor.

**Kural:** karşılaştırılan iki kol **milisaniyeler** arayla, aynı turda
ölçülür; sonra turların **medyanı** alınır. Aynı turda ölçülen iki kolu bir
yavaşlama birlikte vurur ve **oranda sadeleşir**. Doğrudan kanıt — düzeltilmiş
ölçümde bir deneme:

```
deneme 1  oran=%89  zincirli=11825us zincirsiz=13353us   <- mutlak süreler %30 yüksek
deneme 3  oran=%91  zincirli= 9461us zincirsiz=10371us   <- oran değişmedi
```

Medyan, ortalamadan üstün: ortalama tek bir bozuk turu içine alır, medyan onu
tanımı gereği dışarıda bırakır.

⚠ **Ölçümü ve eşiği AYNI ANDA değiştirme.** Kırmızıyı hangisinin düzelttiği
bilinmez olur. Burada yalnız ölçüm değişti; eşik (%125) sabit bırakıldı ve
kapının hâlâ **ayırt ettiği** ayrıca kanıtlandı: tarihsel gerileme
(`TULPAR_SELFREC_DEPTH=4`) yeniden üretilip **5/5** yakalandı (%126-129 —
belgelenen %29 gerilemeyle birebir).

Bu, [[#1l. Duvar saati EŞİĞİ, yük altında özelliği değil koşucuyu ölçer]] ve
[[#6z. Duvar saati ORANI koruması — sabit ek yük oranı platforma bağlı yapar]]
ile aynı ailenin **üçüncü** üyesi. Üçünün ortak dersi: *zamanlama kapısı
yazarken asıl soru "eşik kaç olsun" değil, **"neye göre normalize ediyorum"**.*

Nöbetçi: `tests/perf_pair.py` — tur eşlemesi + açılış çıkarma + medyan;
karar vermez, yalnız ölçer (eşiği çağıran koyar).

⚠ **Devamı (2026-09-13):** eşleme **gerekliydi ama sebep değildi**. Eşlenmiş
ölçüm ve 14 kat büyütülmüş sinyalle CI Linux yine %134, sonra %149 verdi.
Kırmızı gürültü değil, **koşucunun CPU'su**ydu — bkz. [[#1p. "Bazen düşen"
kapı gürültü değil MAKİNE SINIFI olabilir — [makine] satırıyla eşle]]. Bu
girdinin dersi geçerli (ayrı zamanlarda ölçmek oranı bozar); yanlış olan,
ölçüm düzeltilince **kalan** sinyalin de gürültü sayılmasıydı.

### 1o. KELEPÇE, "ölçemedim"i "geçti"ye çevirir
`build.sh`'ın fib zincir kapısı iş payını `t(N=32) - t(N=1)` ile ölçüyordu ve
sonucu `[ "$W" -lt 1 ] && W=1` ile kelepçeliyordu. Kelepçe, negatif bir farkı
(iş, süreç açılışının gürültüsünün altında kaldı → **ölçemedim**) 1'e çeviriyor;
1 ise `off_w > on_w * 2` eşiğinden rahatça geçiyor. CI macOS arm64, 2026-09-11:

```
ozyineleme zinciri calisiyor (is: 9835us -> 1us, acilis ~16329us cikarildi)
```

`-> 1us` kelepçenin kendisi. macOS'ta süreç açılışı ~16 ms ve zincirli
`fib(32)`'nin toplam süresi onun altında kalıyor. Kapı `9835 > 2` diye **yeşil**
verdi; zincirli kol **hiç ölçülmemişti**. Aynı kapı Linux'ta gerçek ölçüyor
(`4034 -> 270`) — yani hata platforma bağlı ve tek tarafta görünmez.

**Kural:** bir savunma değeri (clamp, `max(x,1)`, `?: varsayılan`) ölçüm
yolunda duruyorsa, **ölçülemeyen ile ölçülen aynı değere düşmemeli**.
Kelepçelenen durum sayılır ve çağırana bildirilir; kapı o zaman yeşil *iddia
etmez*, ne ölçemediğini ve **neyin hâlâ kapsadığını** söyler. Burada zincirin
varlığını IR düzeyindeki kapı (`@fib` içindeki öz-çağrı sayısı) her platformda
doğruluyor — kaybolan yalnız *kazanç ölçüsü*, ve bu artık sarı bir satırla
görünür. Gerileme değil, ölçüm sınırı: o yüzden kırmızı değil.

`tests/perf_pair.py` kelepçelenen tur sayısını dördüncü alan olarak döndürür.

### 1m. Koşmayan sonda, koşturulduğu gün SINADIĞI ŞEYİ suçlar
`wings_tls_smoke.py` "elle koşulur, CI'da değil" diye duruyordu. 2026-09-11'de
ilk kez koşulduğunda çıktısı şuydu:

```
FAIL: build failed
```

TLS hakkında bir hüküm. Gerçek sebep: ikili arayıcısı listenin başında
`tulpar.exe` arıyordu ve depo kökündeki **üç ay bayat PE32+ artığı**
seçiliyordu (native Windows 3.13.0'da kaldırıldı, `.exe` ölü ağırlık kaldı).
Wine onu çalıştırmaya kalkıyor, `libcrypto-3-x64.dll` bulunamıyor, sonda da
bunu "TLS derlenemedi" diye raporluyordu.

Sonda **var olduğu sürece bozuktu** ve hiçbir şey bunu söylemedi — çünkü
otomasyonda değildi. Otomasyon dışı bir sonda, "henüz yazılmamış" testten
daha kötüdür: yazılmamış test kimseyi yanıltmaz, koşmayan sonda ise
*"o taraf kapsanıyor"* hissi verir.

**Kural:** bir sondayı "manuel" bırakmak bir karar değil, **ertelenmiş bir
arıza**. Otomasyona alınamıyorsa sebebi yazılır (ör. donanım gerekiyor); o
sebep yoksa bağlanır. Bağlarken iki şey ölçülür: **güvenilirlik** (tekrarlı
koşum — [[#1l. Duvar saati EŞİĞİ, yük altında özelliği değil koşucuyu ölçer]])
ve **sessiz SKIP** — `exit 0` ile atlayan bir sonda kapıyı boşuna yeşil yapar,
o yüzden atlama GÖRÜNÜR olmalı.

### 1p. "Bazen düşen" kapı gürültü değil MAKİNE SINIFI olabilir — [makine] satırıyla eşle
Ackermann gerileme kapısı (K=1 zincirli ≤ %125 zincirsiz) CI Linux'ta "bazen"
düşüyordu. İki kez gürültü teşhisi kondu, iki kez ölçüm düzeltildi — tur
eşlemesi ([[#1n. İki kol AYRI zamanlarda ölçülürse oran çöp olur — turla eşle]])
ve sinyalin N=9→11 ile 14 kat büyütülmesi. İkisi de doğru düzeltmeydi ve
kırmızı bitmedi: %134, sonra %149.

Üçüncü bakışta sonuçlar koşumların `[makine]` satırıyla (`tools/hwstat.sh`)
eşlendi:

| koşucu CPU | oran (zincirli / zincirsiz) |
|---|---|
| EPYC 9V74 (Zen 4) | **%125 / %126 / %134 / %149** — 4/4 kırmızı ya da sınırda |
| EPYC 7763 (Zen 3) | %107 / %108 / %110 |
| EPYC 9V45 (Zen 5) | %66 |
| Ryzen 9800X3D (Zen 5, yerel) | %87–93 |
| Apple arm64 (macOS CI) | %62 |

Aynı ikili (ccache %100 isabet), aynı LLVM 18.1.3, aynı imaj; 8/8 koşumda CPU
modeli sonucu belirledi. Gürültü değildi — **kapı haklıydı.** K=1 zincir, iç
içe öz-çağrı şeklini (`ack(m-1, ack(m, n-1))`) Zen 4'te %49 yavaşlatıyor.
Yerel makine bunu **göremezdi**: orada aynı şey %9 hızlanma. Yerelde 10/10
kararlı olmak CI kırmızısını gürültü yapmaz; yalnızca yerelin o kırmızıyı
göremediğini gösterir (ölçüm aleti kendi ortamında doğru, başka ortamda kör).

**Yanlış cevaplar:** eşiği %150'ye çekmek (gerçek gerilemeyi gizler); kapıyı
sarıya almak (bilinen %49'luk gerileme kullanıcıya gider); koşucuyu sabitlemek
(gerilemeyi kullanıcı makinelerine taşır, CI'dan saklar).
**Doğru cevap** projenin kendi ilkesinden çıkıyor (*bazı programları yavaşlatan
optimizasyon HATADIR, bazılarına az kazandıran değil*): karlılık modeli
düzeltildi — bir öz-çağrının **argümanı içinde** başka bir öz-çağrı varsa
zincir kurulmuyor (`llvm_backend.cpp` `selfrec_scan`, `nested`). Oran her
çekirdekte tanım gereği 1,0. Bedeli ölçüldü ve kabul edildi: yerelde (Zen 5)
ack %9, tak %25; arm64'te ack %38 kazanç gidiyor. `fib` yan yana, etkilenmiyor.

Kapı da değişti: duvar saati artık **karar vermiyor**. İki belirlenimli ayak —
varsayılan derlemede `@ack` öz-çağrı sayısı zincirsizle **aynı**; zorla
`TULPAR_SELFREC_DEPTH=1` ile **artıyor** (pozitif kontrol: "zincirlenmedi"
kural yüzünden mi, kaza eseri mi) — artı çıktı eşitliği. Üçü de env
enjeksiyonuyla kırmızıya döndürüldü. Zorla-K=1 oranı `[bilgi]` satırı olarak
makine adıyla basılıyor: kural beş CPU'luk veriyle kondu, veri seti her CI
koşumunda büyümeye devam ediyor.

**2026-12-28:** zincir kalktı; `ack` artık O3'ten **sonra** açılıyor ve çağrı yeri
1 kalıyor (`llvm_ozyineleme.cpp`). Kapının pozitif kontrolü de değişti: zorla-K=1
yerine `@ack` gövdesinin büyüdüğüne bakıyor.

**Kural:** bir zamanlama kapısı CI'da "bazen" düşüyorsa, gürültü demeden önce
sonuçları `[makine]` satırıyla eşle (`gh run view --log | grep '\[makine\]'`).
CI filosu heterojen (bu depo üç EPYC nesli gördü), yerel makine **tek bir
mikromimaridir**. Model sonucu belirliyorsa iş ölçümde değil **iddiada**:
eşiği değil, karlılık modelini ya da kapının söylediğini düzelt.
Mekanizma bilinmiyor (K=1 `ack` 76→139 B, çağrı yeri 1→3, çerçeve aynı; Zen 4
elde yok) — kural ölçümün söylediğini kodlar, sebebini değil; bu da yazıldı.

### 1j. Disk artığı testler arasında taşınıyor
"Diske yazılmamış olmalı" testi, önceki bir **bozma denemesinin** yazdığı
dosyayı okuyup yanlış yere kızardı. Kayıt/dosya sınayan testler kendi
anahtarını ÖNCE temizlemeli (`save_data(key, "")`); enjeksiyon turları da
diske yazabilir.

### 1h-4. Test ÖLÇEĞİ sızıntıyı görünmez yapıyor
Bölüm ızgarasının "ekranda kalıyor" testi 10 bölümle koşuyordu; dikey
ortalamayı sabit bir tepeye çeviren bozma o boyutta hâlâ sığıyor ve
**kaçıyordu**. Taşma ancak satır sayısı büyüyünce görülüyor.
**Kural:** yerleşim testlerini tek boyutta değil, birkaç ölçekte koştur
(3 / 10 / 25 / 60) — sınır davranışı ancak ucunda görünür. Aynı testte
"kaç bölüm" gibi bir eksen varsa, o eksenin uç değerlerini de ölç.

### 1h-3b. Kurulum, ikinci koşulu zaten sağlamıyor
"Bölümler düğmesi kayıt kapalıyken çıkmamalı" testi kayıt KAPALI ama
**tek bölümlü** bir sahnede koşuyordu; düğme zaten çıkmazdı, yani kayıt
koşulunu silen bozma kaçtı. İki koşullu bir kuralı sınarken, sınanmayan
koşulun **sağlandığından** emin ol — yoksa test öteki koşulu ölçer.

### 1h-2. Testin kendi SIRASI sızıntıyı görünmez yapıyor
Kutu seçimi testinde kameranın arkasındaki cisim, listenin **sonunda**
duruyordu. Yansıtma başarısız olunca sonuç değişkenleri bir önceki cismin
değerlerinde kalıyor — sondaki cisim ekran dışındaki komşusunun değerlerini
miras alıyor ve kutuya girmiyordu. Bayrağı yok sayan bozma bu yüzden
**kaçtı**. Sızıntıyı görünür kılan şey sıralama: arkadaki cismi ekranın
ortasındaki cismin HEMEN ARDINA koymak.
**Kural:** "eski değeri okuma" hatalarını sınarken, okunacak eski değerin
testi kızartacak bir değer olduğundan emin ol.

### 1h-3. Döngünün SONUNDA ölçmek geri koymayı taklit ediyor
Önizlemenin modeli kirletmediğini sınayan test, sol/sağ/alt üçlüsünü
döngüde çağırıp sonunda ölçüyordu. Son çağrı panelin **kendi** yuvasına
olduğu için, geri koymayı silen bozma "geri koymuş" gibi göründü.
**Kural:** tek bir çağrıdan **hemen sonra** ölç ve hedefi asla nesnenin
bulunduğu yer seçme.

### 1h. Testin KENDİ kurulumu sınananı ortadan kaldırıyor
Yan yuvadaki panellerin alt yuvanın üstünde bitmesi hiç sınanmıyordu: paylaşım
testlerinin hepsi konsolu yan yuvaya taşıyor, yani **alt yuva boş kalıyor** ve
`- _dk_bh3()` çıkarmasını silmek hiçbir testi kırmıyordu. Aynı sınıf:
`goto_level3d` testi `_cur_lvl3 == 0` iken koşuyordu.
**Sor:** bu testin kurulumu, sınadığım şeyin ETKİSİNİ sıfırlıyor mu?

## 2. Enjeksiyon harness'ı yalan söylüyor
`lib/*.tpr` içinde **süslü parantez dengesi bozulursa** `cmake --build` yine
BAŞARILI döner (`.tpr` yalnız gömülü bir dize). Hata test programı
`import` edince çıkıyor → **test hiç koşmuyor, çıktı boş**. Boş çıktıyı
"kırılan yok" diye okuyan harness bunu **"KAÇTI"** diye raporluyor.

**Kural:** `Tests:` satırının VARLIĞINI denetle; yoksa "KOŞMADI" yaz.
Enjeksiyonları ifade düzeyinde yap (`if (cond)` → `if (true)`), satır
silerek blok yapısını bozma.

**İkinci yalan biçimi: harness YANLIŞ ADI arıyor.** `FAIL` satırı testin
ETİKETİNİ yazıyor (`"yineleme eklenen bolumu geri getiriyor"`), fonksiyon
adını (`t_redo_restores_a_structural_add`) değil. Beklenen testi fonksiyon
adıyla arayan harness altı bozmanın beşini **"KAÇTI"** diye raporladı —
oysa hepsi yakalanmıştı. Kural: eşleşmeyi `test("<etiket>", "<ad>")`
kayıtlarından KUR, iki adı elle eşleştirme. Beklentiyle çelişen bir "kaçtı"
raporunda önce harness'ın kendisinden şüphelen: kırmızı listesine BAK.

**Üçüncü yalan biçimi: iki `tulpar` aynı geçici yolu paylaşıyordu.**
`aot_compile_and_run_silent` derlediği ikiliyi **sabit** `/tmp/.tulpar_run`
yoluna yazıp çalıştırıp siliyordu. İki `tulpar` aynı anda koşunca biri
ötekinin ikilisini eziyor ve siliyor. Belirtinin iki yüzü var ve ikincisi
çok daha kötü:

- `/tmp/.tulpar_run: Böyle bir dosya yok` → paket boş çıktıyla **FAIL**
  görünüyor (tek başına koşturunca yeşil).
- **Sessizce YANLIŞ program koşuyor:** enjeksiyonla ölçüldü (2026-09-01) —
  iki farklı kaynak, iki süreç, **ikisi de aynı çıktıyı** bastı. Yani paket
  koşucusu bir paketin yerine BAŞKA bir paketin sonucunu raporlayabilir.

**Düzeltildi:** yol artık sürece özgü (`/tmp/.tulpar_run.<pid>`). Ders:
"testte regresyon" görünen bir FAIL'i düzeltmeye başlamadan önce paketi
**tek başına** koştur; eşzamanlı bir şey varsa şüpheyi önce ORAYA yönelt.

**Dördüncü yalan biçimi: `tulpar build` BAYAT ikili veriyordu.** Önbellek
yalnız ana kaynağı ve sürücüyü karşılaştırıyordu; `import` edilen YEREL bir
modülü (`import "lib/scene3d"`, `import "utils"`, `tulpar_modules/...`)
düzeltip yeniden derlemek `[AOT] Cache hit` alıp eski ikiliyi bırakıyordu.
Belirti son derece yanıltıcı: **düzeltmen "işe yaramamış" görünüyor.**
Ölçüldü (2026-09-01): kod üretimi iğnelemesinde üç ayrı bozma da aynı bayat
ikiliyi koşturdu; ikisi hiç ölçülmediği hâlde "yakalandı" gibi göründü ve
düzeltilmiş hâl bile kırmızı çıktı.

**Düzeltildi:** önbellek artık import edilen yerel dosyaların (özyinelemeli)
mtime'ını da okuyor (`newest_local_import_mtime`, `src/main.cpp`). Gömülü
stdlib adları diskte çözülmez — onları sürücünün mtime'ı kapsıyor.
**Kural:** iğneleme koşarken çıktı ikilisini SİL (`rm -f`), önbelleğe güvenme;
ve iğnelemenin gerçekten derlendiğini bir kez gözle doğrula.

**Beşinci yalan biçimi: gürültü tanıyı DIŞARI itiyor.** `build.sh suites`
başarısız pakette `grep -E 'FAIL|hata|error' | head -8` basıyordu. Bir
kütüphane stderr'e gürültü döktüğünde (ALSA'nın "ses aygıtı yok" satırları)
o gürültü `error` ile eşleşip **gerçek FAIL satırlarını dışarı itiyordu** —
CI kırmızı dönüyor ama HANGİ testin düştüğü çıktıda hiç görünmüyor. Ölçüldü
(2026-09-01): bir sürüm turu tam bu yüzden boşa gitti. `head`'in erken çıkması
ayrıca yukarıdaki grep'e SIGPIPE attırıp çıktıya "write error: Broken pipe"
satırları da ekliyordu. **Düzeltildi:** önce `^\s*FAIL` satırları (awk ile,
SIGPIPE'sız), genel gürültü yalnız FAIL satırı HİÇ yoksa yedek olarak.

**Altıncı yalan biçimi: `pipefail` + `echo "$out" | grep -q` — eşleşme VARKEN
kırmızı.** Aynı SIGPIPE, bu sefer kararın kendisinde. `grep -q` eşleşmeyi
bulunca okumayı bırakıp çıkıyor; `echo` hâlâ yazıyorsa SIGPIPE (141) alıyor ve
`set -o pipefail` borunun durumunu 141 yapıyor. Sonuç **belirlenimsiz**:
eşleşme olduğu hâlde koşul yanlış → sahte kırmızı; `! echo | grep -q`
biçiminde (çıktıda OLMAMASI gereken bir şey) ise sahte **YEŞİL**. Ölçüldü
(2026-10-05, Linux x86_64, bash 5.3, eşleşme ilk satırda, 200 tekrar): çıktı
3,9 / 6,4 / 24 KB → 0/200; 39 KB → 1/200; 49 KB → 12/200; 64 KB → 190/200;
73 KB ve üstü → 200/200. `grep -q … <<<"$out"` ve `[[ $out == *…* ]]` her
boyutta 0/200. Eşik pipe tamponuna bağlı (Linux 64 KB, macOS 16 KB'tan
başlıyor) — yani aynı test yerelde yeşil, CI'da ara sıra kırmızı. Yerelde
2026-10-05'te bir sahte kırmızı görüldü, önceki turlarda CI'da da; `int_golge.sh`
`cat a b | grep -q` biçimini daha önce tek başına düzeltmişti ama kalıp 19
dosyada (39 satır) yaşıyordu. Aynı mekanizma `grep -m N` ve `| head` için de
geçerli (çıkışı erken olan her okuyucu). **Düzeltildi:** 19 dosyada boru
here-string'e çevrildi (`perf_ipucu.sh`'deki `grep -A1 | grep -q` iki
aşamaya, `dinamik_bag_denetle.sh`'deki `printf | grep -qxF` `<<<"$(printf …)"`e).
**Kapı:** `tests/pipefail_grep_kapisi.sh` (`build.sh suites`'in başında):
`set …o pipefail` içeren her betikte ve iş akışı YAML'lerinde yorum dışı
`| grep … -q|-m|--quiet` satırını kırmızı yapar; pozitif kontrolü her koşumda
kasıtlı kalıplı iki örnek dosyayı kırmızı, düzeltilmiş/yorum/pipefail'siz iki
örneği yeşil görmezse kapının kendisi düşer. Düzeltme öncesi ağaçta kırmızı
(19 dosya, 39 satır), sonrası temiz.

## 3. Penceresiz ölçüm boşa çıkıyor
`text_width()` / `font_width()` **pencere yokken 0 döner** → her yerleşim
karşılaştırması `0 <= sınır` olur ve **her metin "sığıyor" görünür**.

**Savunma:** karakter bütçesi testi. `_t_fits3(label, boxw)` bütçeyi KUTU
GENİŞLİĞİNDEN türetiyor (`boxw * 2 / 23` ≈ 11.5 px/karakter, ölçülmüş).
Yeni bir panel/pencere eklerken metinlerini bu teste EKLE — eklendiği anda
her seferinde eski taşmalar çıktı ("tek atim: yok" 13/11, kural özeti
462/280, "birinci sahis" 13/11).

Gerçek ölçüm gerekiyorsa: web hedefi + başsız Chrome (CDP). Bu makinede
Chrome/Chromium ve Xvfb **YOK**.

## 3b. "Ses gelmiyor" TEK bir arıza değil
Aynı sessizlik en az **beş** ayrı sebepten geliyor ve hepsi kulakta aynı:

| sebep | gösterge |
|---|---|
| ses aygıtı hiç açılmadı | handle `-1` (stderr'de `[tame] Ses aygiti acilamadi`) |
| dosya bulunamadı | handle `-1`, aygıt açık |
| olay hiç olmadı (bölgeye girilmedi) | giriş sayacı 0 |
| olay oldu ama ses ÇAĞRILMADI | giriş artıyor, `ses_calma_sayisi3d()` artmıyor |
| ses çağrıldı ama SEVİYE 0'dı | çalma artıyor, `ses_son_seviye3d()` = 0 |

Bunları ayırmadan hata aramak, penceresiz sondaların hepsinin yeşil olduğu
(ve gerçekten de doğru olduğu) bir turda saatler yakıyor — **yaşandı**
(2026-09-01, arena bölge sesleri). Motor bu yüzden çalarken UYGULANAN
değerleri kaydediyor: `ses_son_seviye3d()`, `ses_son_kaydirma3d()`,
`ses_calma_sayisi3d()`.

**Araç:** `examples/scene3d_ses_testi.tpr` — beş istasyon, beşi FARKLI ses,
her katman ayrı: elle yükleme+konumsal · varlık kaydı+konumsal · bölgenin
kendi sesi (kutu) · bölgenin kendi sesi (küre) · konumSUZ düz çalma.
1..5 tuşları aynı sesleri bölgeye hiç girmeden çalıyor. Belirti → katman
eşlemesi doğrudan okunuyor.

### 3b-1. Altıncı sebep: ses ÇALDI ama duyulacak kadar sürmedi — **DOĞRULANDI**
Ölçüldü (2026-09-01): `ates.wav` **0.14 s**, `altin.wav` 0.24 s. Arena'nın
zehir havuzu sesini yalnız GİRİŞ kenarında, hasar parçacıklarının altında,
bir kez çalıyor; bonus pedi `bolge_bir_kere3d` olduğu için oturum başına
**bir kez** çalıyor.

**Sonuç:** tanı sahnesinde (`examples/scene3d_ses_testi.tpr`) kullanıcı beş
katmanı da tek tek denedi ve **hepsi sorunsuz çalıştı**. Yani arena'daki
sessizlik bir arıza değildi — **ölçüm penceresiydi**. Sebep listesinin altıncı
maddesi bu ve ötekilerden farkı şu: kodda yanlış bir şey YOK, yalnız geri
bildirim insan tarafından yakalanamayacak kadar kısa ve seyrek.

**Tasarım kuralı buradan çıktı:** tanı sahnesindeki hiçbir bölge tek-atım
DEĞİL (çıkıp gir, istediğin kadar) ve her çalışta ekrana bir bildirim düşüyor,
böylece duyduğunla gördüğün eşleşiyor. Bir geri bildirimi doğrulatacaksan onu
önce **tekrarlanabilir** ve **görülebilir** yap; yoksa kullanıcıdan gelen
"duymadım" cevabı hiçbir şeyi elemez.

## 3c. Geliştiricinin makinesinde OLAN şey, testi yeşil tutuyor
CI kırmızı, yerel yeşil — ve sebep koddaki bir fark değil, **donanım farkı**.
Yaşandı (2026-09-01, v3.13.0 sürüm PR'ı): `scene3d_engine` CI'da 654 testin
2'sini düşürdü, yerelde hepsi geçiyordu. Sebep: **CI'da ses aygıtı yok.**

Sahne denetimi "ses dosyası yüklenemedi" diye uyarıyordu; oysa dosyalar
sağlamdı, aygıt yoktu. Yani **denetimin kendisi 3b'deki hatayı yapıyordu**:
sessizliğin tek sebebi olduğunu varsaymak. Aynı kusur model denetiminde de
vardı (GL bağlamı yoksa her model -1 döner) ama tetiklenmemişti.

**Çare üç parçalı:**
1. Ayrım: *dosya diskte yok* (kesin kusur, aygıttan bağımsız, her zaman söyle)
   ile *dosya var ama yüklenemedi* (ancak o türden bir şey yüklenebiliyorsa
   söyle — `_chk_kind_ok3`).
2. Kararı SAF bir fonksiyona al (`_chk_asset_warn_n3`) ki küresel varlık
   kaydına dokunmadan sınanabilsin. Böylece regresyon testi **ses kartı olan
   makinede de** kırmızıya dönüyor — makineden bağımsız hâle geldi.
3. Sessiz makineyi taklit et ve iki koşumda da koş:
   ```bash
   env -u XDG_RUNTIME_DIR PULSE_SERVER=/nonexistent \
       ALSA_CONFIG_PATH=/nonexistent HOME=/nonexistent ./build.sh suites
   ```

### 3c-1. İki yan bulgu, ikisi de bu turu pahalılaştırdı
- **Testin kendi artığı.** `t_zone_sound_actually_calls_play` kayda sahte
  GEÇERLİ bir tutamak yazıp geri almıyordu; sonraki testler "ses aygıtı
  çalışıyor" sanıyordu. `scene3d_reset()` varlık kaydını temizlemiyor —
  kaydı bozan test onu **kendi geri almalı**. (Bkz. 1e, 1j.)
- **`bool` tipsiz parametreden geçince tag'ini kaybediyor.** `_chk_asset_warn_n3`
  ilk yazımda `if (tur_calisiyor == false)` diyordu ve parametre tipsizdi:
  farklı tipler arası `==` sabit `false` olduğu için fonksiyon HER koşulda
  `yok + bozuk` dönüyordu. Yerelde görünmedi çünkü ses aygıtı olan makinede
  `bozuk` zaten 0. **Parametreyi tiple** (`bool tur_calisiyor`) ve `== false`
  yerine `if (!x)` yaz.

## 3d. Denetim, ORTAM EKSİKLİĞİNİ kusur sanıyor
Bir denetim iki ayrı şeyi ayırmak zorunda: **ön koşul yok** (NDK kurulu değil,
`android/dist` arşivleri üretilmemiş, ses aygıtı yok) ile **kod kırık**. İkisi
de "başarısız" görünüyor ama yalnız ikincisi bir kusur.

Yaşandı (2026-09-01): Android derleme denetimi NDK yokluğunu atlıyordu ama
ARŞİV yokluğunu atlamıyordu. `android/dist` gitignore'lu ve yerelde NDK ile
üretiliyor — temiz bir checkout'ta (yani CI'da) hiç yok. Denetim kırmızı döndü,
oysa kodda hiçbir şey yoktu.

**Kural:** ön koşul eksikse **ATLA, ama SESSİZ ATLAMA** — sebebiyle birlikte
tek satır yaz (`android derleme denetimi: android/dist arsivleri yok —
atlandi`). Sessiz atlama, "asla kırmızıya dönemeyen denetim" tuzağıdır (bkz. 1).

### 3d-1. CI'yı yerelde taklit et — üç tur ucuza gitti
Bu sürüm PR'ında CI **üç kez** kırmızı döndü ve üçü de yereldeki ortam
farkındandı: ses aygıtı (3c), zaman bütçesi, Android arşivleri. Her tur ~15
dakika. Yereldeki tek komutla üçü birden yakalanabilirdi:

```bash
mv android/dist android/dist.bak; mv wasm/dist wasm/dist.bak
env -u XDG_RUNTIME_DIR PULSE_SERVER=/nonexistent \
    ALSA_CONFIG_PATH=/nonexistent HOME=/nonexistent ./build.sh suites
mv android/dist.bak android/dist; mv wasm/dist.bak wasm/dist
```

**Sürüm PR'ı açmadan önce bunu koş.** CI ortamı senin makinen değil: ses
aygıtı yok, pencere yok, önceden derlenmiş arşiv yok, çekirdek sayısı ~4 ve
saat daha yavaş.

### 3d-2. Zaman bütçesi de bir ölçüm — tahmin değil
`./build.sh test` adımının 10 dakikalık bütçesi tükenmişti ve **aynı ağacın
iki ardışık koşumu sınırın iki yanına düştü**: 9dk46sn (geçti, 14 sn pay) ve
>10dk (aştı). Bütçeyi koşucunun hız değişkenliği çevirebiliyorsa o bir koruma
değil, kumar.

Sebep dürüst: örnek sayısı 87 → 129 (`examples/en/` ikizleri 2026-08-25'te ilk
kez koşuma girdi) ve `scene3d_*` örnekleri dosya başına çok ağır — **her biri
`lib/scene3d.tpr`'yi (~16k satır) sıfırdan derliyor**, önceden derlenmiş modül
önbelleği yok. Yerel: 16 çekirdek @5GHz'de 100 sn; 4 çekirdekli koşucu ~7×
yavaş → ~12 dk. Bütçe 25 dakika (~2× pay).

**Bir zaman aşımı SONRAKİ HER ADIMI atlar.** O koşumda paketler hiç koşmadı,
ama "suites yeşil" diye okunabilirdi — adım listesine bak, çıktının son satırına
değil.

## 3e. Bir platform HİÇ sınanmıyorsa, orada her şey bozuk olabilir
macOS CI işi **test koşmuyor** — derliyor, artefaktı yüklüyor, bitiyor.
Sonucu (2026-09-02'de ölçüldü): **yayınlanan `tulpar-macos-universal` ile
hiçbir program derlenemiyordu.** `ld: library 'ssl' not found` — CMake OpenSSL'i
bulunca link satırına `-lssl -lcrypto` giriyor ama `-L` yolu girmiyordu ve
Homebrew OpenSSL'i keg-only bir dizinde tutuyor. Linux'ta görünmedi: `libssl`
orada `/usr/lib`de.

Hata aylarca durdu ve ancak TameEngine paketleme adımı macOS'ta **ilk kez bir
`tulpar build` çağırınca** ortaya çıktı. Yani bulunması bir tesadüftü.

**Ders:** "derleniyor" ile "çalışıyor" arasındaki fark bir platformda hiç
ölçülmüyorsa, o platform için hiçbir iddian yok. Bir artefaktı yayınlamak onu
sınamak değildir. Yayınlanan her platformda **en az bir uçtan uca iş** koşmalı
(bir `tulpar build` + çalıştır yeter).

## 3g. Windows (MSYS2) — üç kabuk tuzağı, üçü de ölçüldü (2026-09-21)

Windows CI geri gelince ilk koşumlar üç ayrı sebepten kırmızı döndü; üçü de kodun değil,
KABUĞUN davranışıydı ve Linux'ta taklit edilemiyor:
1. **MSYS2 `OS` değişkenini `MINGW64_NT-*` yapıyor.** `uname -s` / `$OS`'a bakan betikler
   `Windows_NT` beklerken bunu görüyor; `build.sh` platformu `MINGW*|MSYS*|CYGWIN*` ile
   tanıyor, yeni betik de öyle tanımalı.
2. **cmd.exe `.\` öneki ister, `./` değil.** Sürücü üretilen ikiliyi `system()` ile
   çalıştırdığında (cmd.exe) yol `./prog` ise bulunamaz.
3. **cmd.exe tek tırnağı alıntılamaz.** POSIX `'yol/dosya.json'` yazımı programa
   tırnaklarıyla birlikte ulaşıyordu (`sahne bulunamadi: 'examples/...'`). Argümanlar
   Windows'ta çift tırnak + CRT kuralıyla alıntılanıyor (`src/main.cpp`); kapı
   `tests/args_gecis.sh`.
Ders: bir platform uzun süre ölçülmezse, orada ilk kırılan şey çoğu zaman dil değil
çevre olur (bkz. §3e).

## 3f. `LLVMConstNamedStruct` tip uyuşmazlığını SESSİZCE `undef` yapıyor
Bu, bir performans işinden çıktı ama asıl ders C API'sinin kendisiyle ilgili.

`VMValue` LLVM'de `{i32, [4 x i8], i64}` diye modellenmişti. Dolgu bir **bayt
dizisi** olduğu için üretilen kodda her VMValue kopyası dört ayrı `movzbl` +
dört bayt store'a açılıyordu — dilin HER YERİNDE. Elek kıyaslamasının iç
döngüsünden okundu (2026-09-03):

```
mov    (%r12),%edx        ; etiket
movzbl 0x4(%r12),%esi     ┐
movzbl 0x5(%r12),%edi     │ dolgu, tek tek
movzbl 0x6(%r12),%r8d     │
movzbl 0x7(%r12),%r9d     ┘
mov    0x8(%r12),%rax     ; yük
```

Dolguyu düz `i32` yapmak yerleşimi değiştirmiyor ve ölçülen kazanç gerçek
(A/B, 9 tekrar × 2 tur: `sieve` 24,6/27,5 → 21,9/22,0 ms).

**Ama ilk denemede scene3d'nin 10 çarpışma/fizik testi düştü** ve sebebi üç
yanlış hipotez boyunca bulunamadı. Kilit gözlem şuydu: **düşen testin gövdesi
tek başına çalıştırıldığında DOĞRU sonuç veriyordu.** Aynı test pakette
düşüyordu. "Önceki testlerin bıraktığı belleğe göre değişen bir şey var" =
tanımsız değer izi.

Üretilen IR (`TULPAR_AOT_EMIT_LL_PRE=1`) tek bakışta söyledi:

```llvm
store %struct.VMValue { i32 1, i32 undef, i64 4580687789900693504 }, ptr @DEG2RAD3
```

**Sebep:** sabit VMValue kurucuları dolguyu üç ayrı yerde elle
`LLVMConstNull(LLVMArrayType(i8, 4))` diye kuruyordu. Alan `i32` olunca
`LLVMConstNamedStruct` tip uyuşmayan sabiti **hata vermeden `undef`e
çeviriyor**. Global'lere yazılan undef, hangi testin önce koştuğuna göre
değişen değerler üretti.

**Ders — C API'si tip uyuşmazlığında susuyor.** Bir struct alanının tipini
değiştiren, o alana sabit üreten HER yeri de değiştirmek zorunda; derleyici
uyarmıyor. Çare yazmayı ortadan kaldırmak: sabit artık tipini struct'ın
kendisinden alıyor (`llvm_vm_val_padding_zero` →
`LLVMStructGetTypeAtIndex(vm_value_type, 1)`), yani alan ne olursa olsun uyuyor.

**İkinci ders — "tek başına geçiyor, pakette düşüyor" bir imzadır.** Hesap
yanlış değil; tanımsız bellek okunuyor. Doğrudan IR'a bak, hipotez üretme.
(Denenip elenenler: dolguyu sıfırdan başlatmak, tip cezalandırmasını bit
işlemine çevirmek, alanları ayrı okumak — sonuncusu ayrıca **yavaşlattı**,
LLVM'in tek 16 baytlık taşımasını bozuyor.)

## 4. Grafik/pencere kuralı
**Asla raylib penceresi açma.** Pencere açan komutlar `DISPLAY=` altında
koşar. Görsel/oynanış testini **kullanıcı yapar**.

- `tame_impl_*` bağlamalarının çoğu `tame_window_ready` denetimi yapıyor;
  yapmayan biri pencere yokken **çöker**. (`tame_impl_scissor` böyleydi.)
- `screen_width()` pencere açılmadan **0** döner → 0'a göre kelepçelemek
  kayıtlı yerleşimi siler.

## 5. Koordinat/ölçek karışmaları
- **Kaydırma:** içerik yüksekliğini EKRAN koordinatında saklamak, sınırın
  kaydırdıkça küçülmesi demek → kaydırma yolun yarısında kilitleniyordu.
  Mutlaklaştırmayı **yazan** tarafta yap, okuyan tarafta değil (okuyan tarafta
  bir kare gecikme kalıyor).
- **Kırpma:** `kirp()` yalnız ÇİZİMİ kırpıyor. Widget kuyruğu ve fare denetimi
  ayrıca kırpma-farkında olmalı, yoksa görünmeyen widget hem çakışma
  dedektörüne kırmızı kutu çizdirir hem tıklamaları yer.
- **Yörünge kamerası:** `_cam_dist` YARIÇAP, biçimdeki "dist" YATAY mesafe.
  Ters dönüşüm tek yerde olmalı.

## 5b. İki ayrı "aynı" sayı
- **Bölüm sayısı İKİ yerde:** `level_count3d()` sahne JSON'undaki bölüm
  dizisini sayıyor; elle yazılmış oyunda (`bolum3d(1, "kur1")`) o dizi BOŞ ve
  oynanabilir sayı `_lvlN`'de. Menü ilk yazımda `level_count3d()` kullandı ve
  "Bölümler" düğmesi kod tabanlı oyunlarda hiç çıkmadı. Bir sayıyı sormadan
  önce **hangi soruyu** sorduğunu belirle: "kaç bölüm serileştirildi" ile
  "kaç bölüm oynanabilir" aynı şey değil.

## 6. Dil ve codegen tuzakları
- ~~**Yerel değişken GLOBAL'i gölgeliyor** (açık codegen hatası)~~ — DÜZELDİ
  (2026-08-06); nöbetçi `tests/global_shadow.test.tpr` (yeniden ölçüldü
  2026-09-28: `int g=5; func h(){ int g=1; return g; }` → h()=1, g=5).
- **Aynı adlı iki fonksiyon**: derleyici uyarmıyor, biri sessizce ölüyor.
  `bolum_git3d` iki kez tanımlıydı; sonra `_ed_capture3` (0 argümanlı eski
  hâli + yeni 1 argümanlı) aynı tuzağa düştü — belirtisi "düzeltmem hiç
  çalışmıyor" oldu. Koruma çalışıyor: `t_no_duplicate_function_names`
  kaynağı okuyup ADI VEREREK kırmızıya dönüyor. **Yeni yardımcıya ad
  verirken önce `grep "func <ad>("`.**
- ~~`%` yok~~ — VAR (`7 % 3` → 1); `mod()`/`fmod()` da duruyor. **`/` bir operand
  float ise float bölme.**
- ~~Çoklu dönüş yok~~ — VAR (P0.1, 2026-09-21: `func f(): (int, int)`, `a, b = f()`);
  eski kodda sonucun global ile döndüğü yerler (`_dk_rect3`, `_ed_ray3`) o günden kalma.
- Ayrılmış kelimeler: `len`, `tip`, `icinde`, `don`, `dene`, `move`, `metin`,
  `tekrar` — yerel değişken adı olarak kullanma.
- `toString(30.0)` bir ara `"3e+01"` veriyordu (düzeltildi) — üretilen Tulpar
  kodunda geçersiz.

## 6b. Önceden derlenmiş arşivler sessizce çürüyor
`wasm/dist` ve `android/dist` **gitignored** ve elle tazeleniyor. Yeni bir
`aot_tm_*` binding'i eklemek arşivi anında BAYAT yapıyor ve o hedefin her
derlemesi `undefined symbol` ile ölüyor — ama masaüstü build'i, süitler ve
örneklerin hepsi yeşil kalıyor, çünkü hiçbiri o hedefi derlemiyor.
- **Ölçüldü:** `wasm/dist` beş gün bayat kaldı; bu sürede scene3d'nin HER web
  derlemesi link'te patlıyordu. `android/dist`'te eksik sembol sayısı 31'e
  çıkmıştı. Uyarı vardı ve kimse okumadı.
- **Zaman damgası uyarısı yetmiyor:** "kaynak daha yeni" der, "kırık" demez.
  Sarı bir "olabilir" satırı birkaç koşumda gürültüye dönüşüyor.
- **Çare:** `tests/dist_archive_audit.py` — builtin tablosunu okuyup arşivde
  eksik sembolleri ADIYLA sayıyor. Arşiv yoksa atlıyor (o hedef
  kullanılmıyor); varsa ve eksikse web'de HATA (emsdk depoda vendored, yani
  tazelenebilir), Android'de UYARI (NDK vendored değil — düzeltilemeyen bir
  kırmızı, kırmızıyı görmezden gelmeyi öğretir).
- **Yeni binding eklerken:** beş noktayı bağladıktan sonra
  `wasm/build_runtime_web.sh` (ve NDK varsa `android/build_runtime_android.sh`;
  2026-11-30'a kadar adları `build_tame_*` idi) çalıştır, yoksa o hedefi kırmış olursun.

**Derleme YOLU da denetlenmiyordu.** Arşiv sembolleri tamam olsa bile
manifest yazımı / PIC reloc / link bayrakları / NDK bulma kırık olabilir.
Android hedefi "Temmuz'da emülatörde doğrulandı" diye duruyordu ve o günden
bugüne İKİ ayrı kırık sessizce birikti — masaüstü build'i, 59 süit ve tüm
örnekler bu süre boyunca yeşildi, çünkü hiçbiri o hedefi derlemiyordu.
`build.sh suites` artık NDK varsa bir programı Android'e derleyip iki
ABI + manifest üretildiğini denetliyor. 2026-11-30'a kadar bu bir scene3d
oyunuydu (tame arşivini de sınasın diye); tame hattı kalkınca düz bir `print`
programı oldu — runtime arşivini ve NativeActivity kabuğunu
(`libtulpar_android_kabuk.a`) birlikte sınıyor. NDK yoksa atlanıyor.
`TULPAR_NO_ANDROID_SMOKE=1` kapatır.

**Yan tuzak: paket kimliği herkeste AYNIYDI.** `tulpar.toml` yazmayan her
oyun `dev.tulparlang.game` alıyordu, yani cihazda ikinci oyunu kurmak
birincisini **siliyordu** — sebebi hiçbir yerde yazmadan. Kimlik artık çıktı
adından türüyor (`dev.tulparlang.<ad>`; geçersiz karakterler `_`, rakamla
başlıyorsa `g` öneki, Java anahtar sözcüğüyse `_` eki, tümü elenirse `game`).
toml'daki `package` yine eziyor ve **yayınlanmış bir oyunda orada
sabitlenmeli**: çıktı adını değiştirmek kimliği değiştirir, cihazdaki kurulum
güncellenmez, yanına ikinci kopya kurulur.

**Yan tuzak: NDK araması İKİ yerde yazılıydı** — sürücüde
(`aot_pipeline.cpp`, derlemeyi yapan) ve betikte
(bugünkü `build_runtime_android.sh`, arşivleri üreten). İkisi de yalnız
`~/Android/android-ndk-*`'a bakıyordu; Android Studio ise NDK'yı SDK'nın
içine (`~/Android/Sdk/ndk/<sürüm>`) kuruyor. Sonuç: makinede çalışır bir NDK
dururken ikisi de "NDK bulunamadı" diyordu ve Android hedefi kullanılamıyordu.
Artık ikisi de aynı beş yere bakıyor ve `dist_archive_audit.py` ayrışmayı
denetliyor — bir kural iki dosyada yazılıysa, aynı olduklarını SINA.

## 6c. Yayınlanan ARAÇLARIN hiç denetimi yoktu
`tulpar fmt` ve `tulpar typecheck` kullanıcıya doğrudan dokunan iki komut ve
**hiçbir otomasyonda yoklardı** (eski `*_smoke.py` harness'ları kaldırılmıştı).
Sonuç: üç ayrı bozulma birden hayatta kaldı ve hiçbiri bir koşumu kızartmadı.

| Hata | Sonuç |
|---|---|
| `i++` → `i + +` | biçimlendirici DERLENMEYEN kod üretiyordu (84 dosya `++` kullanıyor) |
| `=>` → `= >` | `match` ifadesi ayrışmıyordu |
| `/*` → `/ *` | blok yorumun İÇİ kod gibi dolgulanıyor, dosya ayrışmıyordu |
| `typecheck` ayrıştırma hatasında **0** dönüyordu | "ok" yazıp geçiyordu; bozulmayı yakalayacak tek kapı da kördü |

Kök neden ortak: biçimlendirici **karakter düzeyinde** çalışıyor ve iki
karakterli belirteçleri tanımıyordu; `//` ile dizgiler ele alınmıştı, `/*`
alınmamıştı. Blok yorum satırları artık **olduğu gibi** kopyalanıyor — içeride
hizalanmış tablo/şema olabilir ve onu "düzeltmek" biçimlendiricinin işi değil.

`typecheck` tarafında sayaç ZATEN vardı (`parser_get_error_count`, tam bu iş
için belgelenmiş) ve typeinfer ön-geçişi onu okuyordu; eksik olan yalnız bu
komuttu — **parser hatadan kurtulup kısmi AST döndürüyor**, yani `try/catch`
ve `!ast` denetimine güvenmek yetmiyor.

**Çare:** `tests/fmt_audit.sh` (`build.sh suites`, ~2 sn) her `examples/`,
`examples/en/` ve `lib/` dosyası için üç şeyi ölçüyor: fmt çalışıyor,
**idempotent** (fmt∘fmt = fmt — değilse kaydet-biçimlendir döngüsünde dosya
sonsuza kadar değişir), ve çıktı **hâlâ ayrışıyor**. Bozma denendi: `++`
düzeltmesini geri almak denetimi kızartıyor.

### `tulpar doc`: DERLEME başarısı, BELGE ön koşulu sanılıyordu
Belge üreteci kodgen hatasında **her şeyi atıp hiçbir şey basmıyordu**.
Ölçüldü: üç stdlib modülü (`router`, `middleware`, `http_utils`) hiç
belgelenemiyordu — çünkü KARDEŞ modüllerin sembollerine bakıyorlar
(`_router_port`, `_request`, `json_response`) ve tek başlarına derlenmiyorlar;
birlikte import edildiklerinde tamamen geçerliler.

Belge çıkarmak **bildirimlere** bakar, derlemenin başarısına değil — ve
indeks zaten kodgen'den bağımsız kuruluyordu (`aot_check_and_index` onu
koşulsuz inşa ediyor), `doc` yalnız atıyordu. Artık ayrım net: **ayrıştırma**
hatası belgeyi engelliyor (indeks güvenilmez), **kodgen** hatası yalnız bir
uyarı basıyor ve belge bildirimlerden üretiliyor.

### LSP: "ilan et ↔ uygula" ayrışması
`tulpar --lsp` de hiçbir otomasyonda yoktu. Ölçüldü ve **sağlamdı** — hover,
tanım, referans, tamamlama, imza yardımı ve yeniden adlandırma çalışıyor,
bozuk kodda tanı üretiyor. Yani burada düzeltilecek hata değil, korunacak
çalışan bir yüzey vardı. `tests/lsp_audit.py` (~0.03 sn) `initialize`ın
bildirdiği HER `*Provider` yeteneğini gerçekten çağırıyor: ilan edip
uygulamamak editörde "hiçbir şey olmuyor" demek ve tek bir log satırı bile
üretmiyor. Bozma denendi (hover işleyicisi kapatıldı) ve denetim kızardı.

> ⚠️ **Denetimin kendi aritmetiği de bir hata kaynağı.** İlk yazımda imleç
> sütunlarını elle yazdım, sonra örnek metni kısalttım ve aynı sütun
> parantezin içine düştü: denetim sunucuyu değil kendini kızarttı. Konumlar
> artık metinden hesaplanıyor (`line.index("topla") + 2`).

## 6d. Struct'a alan eklemek: yeniden adlandırma OKUMAları yakalar, eksik İLKLENDİRMEyi yakalamaz

`ObjArray`'e `idata` alanı eklerken (kutulanmamış diziler, 2026-09-03) bilinçli
bir hile kullanıldı: `items` alanı `items_` olarak yeniden adlandırıldı, böylece
ona **doğrudan dokunan her yer derlenmedi** ve 101 erişim noktası derleyici
tarafından tek tek önüme getirildi. Bu kısım işe yaradı.

**Ama yakalamadığı şey vardı:** `ObjArray` kurucuları alanları tek tek atıyor
(`calloc` değil, `malloc` + alan alan atama). Yeni alanı 20 kurucunun hiçbiri
sıfırlamıyordu ve derleyici bundan hiç şikâyet etmedi — yeni bir alanı
*okumamak* hata değil. Sonuç: `malloc`'tan gelen çöp değer NULL olmadığı için
sahte bir işaretçi `free()` edildi → **`free(): invalid pointer`**, 4 satırlık
bir programda bile.

Belirti aldatıcıydı: çöküş derleyicide değil, **üretilen kullanıcı ikilisinde**
oluyordu ve `tulpar` yalnızca 1 döndürüyordu; suite çıktısında tek satır
`free(): invalid pointer` görünüyordu, hangi testin patladığına dair hiçbir iz
yoktu.

**Kural:** alanları tek tek atayan bir struct'a yeni alan eklerken, kurucuları
saymakla yetinme — `grep`'le *her* kurucunun yeni alanı atadığını **programla**
doğrula:
```
python3 -c "..."  # 'type = OBJ_ARRAY' satirini takip eden satirda alan var mi?
```
Yeniden adlandırma hilesi okuma tarafını kapatır; yazma/ilklendirme tarafını
kapatmaz. İkisi ayrı denetim.

## 6e. TBAA doğruluğu çıktı testiyle ÖLÇÜLEMEZ

Dizi erişimini hızlandırmak için TBAA meta verisi eklendi (eleman deposu ile
ObjArray başlığı ayrı takma-ad sınıfı). TBAA yanlışsa sonuç sessiz
yanlış-derlemedir, o yüzden doğrulamak şart görünüyordu.

Yazılan stres testi (aynı döngüde okuma + `push` büyümesi + döngü ortasında
kutuya dönüş + yazıp hemen okuma) geçti. Sonra **kasten yanlış etiketleme
enjekte edildi** — eleman yazması `header` olarak işaretlendi, yani LLVM'e
"bu yazma eleman okumasını etkilemez" diye yalan söylendi.

**Test yine geçti.** Çünkü LLVM yanlış takma-ad bilgisini *sömürmek zorunda
değil* — sömürebilir. Yani yeşil bir test TBAA'nın doğru olduğunu göstermez;
yalnızca bu derleyici sürümünün bu programda o bilgiyi kullanmadığını gösterir.
Bu, [[Tuzaklar#1|hiçbir şey ölçmeyen test]] sınıfının derleyici hâlidir ve
enjeksiyon disiplininin **sınırını** işaretler.

**Güvence gerekçeden gelmeli:** eleman deposu (`malloc`/arena bloğu) ile başlık
(`ObjArray` struct'ı) ve değişken yuvaları (alloca/global) her zaman **ayrı
ayırmalar** — hiçbir bayt ikisi olarak erişilmiyor. Arena baytları geri
dönüştürebilir, ama bu ancak `arena_restore` çağrısıyla olur ve LLVM, nitelik
taşımayan dış çağrıların ötesine bellek işlemi taşıyamaz. Dolayısıyla tek bir
düz kod bölgesi aynı baytları iki tip olarak göremez.

TBAA değiştirirken: gerekçeyi yaz, teste güvenme.

## 6f. Tek atışlık kıyas ölçümü yalan söyler

Elek optimizasyonunu ayrıştırırken aynı ikili iki kez ölçüldü: **8.9 ms** ve
**12.2 ms**. Fark %37 — yani ölçüm, aranan etkiden büyüktü.

Sebep: her yapılandırma arka arkaya bir kez çalıştırılmıştı. Serideki **ilk**
koşu sistematik olarak yüksek çıkıyor (ısınma / frekans / önbellek). Sırayı
iç içe geçirip (`none, all, all, none` × 4 tur, her turda 5 koşunun en iyisi)
ölçünce tablo kararlı hâle geldi: 9.1 / 12.6.

Bu, "hızlandırdık" derken en kolay kandırılma biçimi — ve bu oturumda daha
önce de olmuştu (şanslı bir best-of-5'ten "18.8 ms" bildirilmişti, gerçek
~20.6–21.4). **Kural:** yapılandırmaları iç içe ve simetrik sırada, birden çok
tur, her turda min al. Tek seride arka arkaya ölçme.

## 6f-2. Tavan ölçümü: iki program TEK bir şeyde ayrılmıyorsa sayı yalan

Bir optimizasyona girişmeden önce "tavan ne kadar" diye C'de model yazmak
doğru refleks. Ama model programı kurmak, ölçmek kadar dikkat ister —
2026-09-06'da aynı gün **iki kez** yanlış sayı üretildi:

| deneme | ne yanlıştı | sonuç |
|---|---|---|
| `ceil.c` A vs B | A'nın DIŞ döngüsü yerel `i`, B'ninki global `g_i` kullanıyordu | bekçiye 0,93 ms fatura edildi, oysa farkın çoğu dış döngüydü |
| `ceil2.c` A/R/G/B | dört bicim `if (m=='A')` ile SICAK dış döngünün içinde seçiliyordu | 5M kez çalışan seçim farkı gizledi, "bekçi bedava" çıktı |

İkisi de kendi içinde tutarlı, ikisi de yanlış. Doğrusu üçüncü denemede:
tek bir kaynak, **tek** `#define` değişiyor (`width.c` / `width2.c`),
dallanma dışarıda. O zaman sayılar oturdu:

| ölçüm (elek, N=5M, pinlenmiş) | ms |
|---|---|
| C, int64 eleman, bekçisiz | 8,38 |
| C, int64 eleman, **bekçi + soğuk yol** | 9,35 |
| C, int32 eleman, bekçisiz | 7,78 |
| Tulpar bugün | 9,36 |

Yani Tulpar tam olarak "bekçili C" hızında; bekçi 0,97 ms, eleman
genişliği 0,60 ms.

**Kural:** tavan modelinde değişen tek şey ölçtüğün şey olmalı. Aynı
kaynak + `-D` ile derle; "mod" seçen bir `if` sıcak döngüye girmesin;
çıktıyı doğrula. Bir sayı beklentiye uymuyorsa önce **modeli** şüphelen.

## 6g. `a[i]` düğümünde taban İKİ ayrı alanda olabilir

Şekil önbelleği kodu yazıldı, testler geçti, tanılama "önbelleğe alındı" dedi
— ama üretilen makine kodu **hiç değişmedi**. Sessiz hiçbir-şey-yapmama.

Sebep: `AST_ARRAY_ACCESS` düğümünde taban ifadesi bazen `node->name`'de,
bazen `node->left`'te duruyor (parser iki biçimi de üretiyor; for-in şeker
açılımı `left` kullanıyor). Arama yalnız `name`e bakıyordu, elek de `left`
biçimini üretiyordu → arama hep boş döndü.

Aldatıcı olan: mevcut codegen zaten `if (node->name) ... else if (node->left)`
diye **iki biçimi de** ele alıyordu, yani doğru kalıp gözümün önündeydi; yeni
kod tek biçime baktı. Aday toplayıcı iki biçimi de ele aldığı için "aday
bulundu" logu doğru çıkıyor ve sorunu gizliyordu.

**Kural:** AST alanına yeni bir yerden erişirken, o alana **zaten erişen**
kodun nasıl yaptığına bak — tek alan yerine `array_base_name()` gibi ortak bir
yardımcı kullan. Ve bir optimizasyon eklendiğinde "test geçti" yetmez:
**üretilen kodun gerçekten değiştiğini** doğrula (objdump / ölçüm). Bu hata
hiçbir testi kırmaz, yalnızca kazanç vermez.

## 6h. Kullanıcı değişkeni libc sembolünü ezerse: derleme yeşil, ikili çöker

`int free = 3;` yazan bir Tulpar programı **derleniyor** — `[AOT] Successfully
created` — sonra ilk serbest bırakmada SIGSEGV atıyordu (çıkış 139), derleyici
tek kelime etmeden. `nm` çıktısı sebebi söylüyor: **`B free`**. Kullanıcı
küreselleri LLVM'e ham adla yazıldığı için üretilen ikilideki `free` sembolü
libc'nin `free()`'sini eziyor ve runtime'ın her `free()` çağrısı bir veri
adresine atlıyordu. `stdout` ve `malloc` da aynı.

Bu sınıfın tehlikesi: **hata derleyicide değil, bağlayıcıda ve sessiz.** Her
katman kendi işini başarıyla yaptığını bildiriyor.

Yanıltıcı olan yanı: `printf`, `strlen`, `memcpy`, `index`, `time`, `log`,
`remove`, `exit` gibi adlar denendiğinde **sağlam çıktı** — ama kural onlarda
da yoktu, yalnızca o sembollerin çözümlenme biçimi denk gelmişti. "Birkaç ad
denedim, çalışıyor" bu sınıfta kanıt değil.

Çözüm: kullanıcı küresellerinin sembol adı `tpr_g_` önekli (`gsym()` —
`llvm_backend.cpp`). Yaratma ve arama noktalarının **hepsi** oradan geçmeli;
biri atlanırsa küresel sessizce bulunamaz.

`internal` linkage de çözerdi ve önce o denendi — **ölçüldü: elek kıyasını %15
yavaşlatıyor** (9.6 → 11.0 ms). Önek bedava. Hipotez ("internal daha iyi
optimize edilir") ölçümle çürüdü; ölçmeden alınsaydı sessiz bir gerileme
girecekti.

Test yazarken düşülen tuzak: değişkenler **üst düzey** olmalı. İlk yazılışında
`func` içine konmuşlardı — yerel oldukları için hiçbir sembol üretmiyorlardı,
test yeşildi ve enjeksiyon hiçbir şey yakalamıyordu.

## 6i. Hızlı yol ile yavaş yol AYNI şeyi yapmalı — yoksa dil kendiyle çelişir

İki hata aynı kalıptan çıktı (2026-09-04, ikisi de sondalamayla bulundu):

**Tamsayı sıfıra bölme.** Kutulu yol doğruydu: "Sifira bolme" basıp 0
dönüyordu. Tipli hızlı yol ham `sdiv` üretiyordu — x86'da #DE, yani SIGFPE.

```
int n = toInt(env("YOK"));   // 0
print(10 / n);               // program BURADA ölüyor, tek kelime etmeden
print("bu satır hiç çalışmıyor");
```

Aynı programda `%` düzgün çalışıyordu. Yani **aynı dilde aynı işlem iki
farklı davranış** gösteriyordu, ve hızlı yolun davranışı sessiz ölümdü.
`INT_MIN / -1` de aynı tuzak ve o kutulu yolda da vardı.

**Yerleşik gölgeleme.** typeinfer'ın belgelenmiş kuralı "yerel tanım her zaman
kazanır"dı; codegen'de yerleşik kazanıyordu. `func exit(int x)` tanımlayan bir
program `exit(5)` çağırınca süreç 5 ile sonlanıyordu. 11 yerleşik aynı.

**Blok kapsamı.** `for` gövdesi yeni kapsam açıyordu, `if`/`while` gövdeleri
açmıyordu. Yani `if (true) { int x = 5; }` dıştaki `x`i eziyordu — sessizce.
Aynı dilde iki farklı kapsam kuralı.

**Kural:** bir işlemin iki uygulaması varsa (tipli/kutulu, satır içi/runtime,
`for` vs `if`), davranışları TEST EDİLEREK eşitlenmeli. "Hızlı yol yalnızca kısayol" demek
yetmez — kanıtlanmalı. Yeni bir hızlı yol eklerken sorulacak soru: *yavaş yol
bu girdide ne yapıyor?*

**Ölçüm tuzağı:** `10 / 0` sabitiyle yazılan bir test bu hatayı GÖREMEZ — LLVM
katlıyor. Bölenin katlanamaz olması gerek (ortamdan gelen değer). İlk sonda
sabitle yazılmıştı ve temiz görünüyordu.

## 6j. Sondalama: "doğru yazılmış program" testleri bu sınıfı hiç görmez

Paketler ve örnekler doğru yazılmış programları koşuyor. `tests/
silent_failure_probe.py` kenar durumlarını koşuyor ve özellikle **derleyicinin
"başarılı" deyip yanlış sonuç ürettiği / ikilinin çöktüğü** sınıfı arıyor.

**Sekiz** gerçek hata bununla bulundu: `int free = 3;` (libc sembol ezme,
[[Tuzaklar#6h]]), `func exit(...)` (yerleşik gölgeleme), `10 / n` (sessiz
SIGFPE), `a[0]++` (sessiz hiç-işlem), `if` gövdesinin kapsam açmaması, float
literallerinin float32'ye kırpılması, biçimleyicinin aynı kırpmayı yapması ve
`print`in `toString`den **farklı sayı** basması ([[Tuzaklar#6k]]). Hiçbiri 66
paketin veya 40 örneğin gözüne çarpmamıştı — çünkü hiçbiri böyle bir program
yazmıyor.

`a[0]++` özellikle öğretici: `parse_postfix`'te `match(TOKEN_PLUS_PLUS)` token'ı
**tüketiyor**, ama hedef `Identifier` değilse gövde çalışmıyordu — `++` yutulup
ifade `a[0];` olarak kalıyordu. **Token tüketen bir `match()`ten sonra her yolda
bir şey üretildiğinden emin ol**; üretmeyen dal sessiz hiç-işlem demek.

### fmt gidiş-dönüş
Sonda ayrıca her kaynağı `tulpar fmt`'den geçirip **yeniden koşuyor** ve aynı
sonucu bekliyor. Güçlü bir değişmez: `%=` eklenirken fmt onu `% =` diye bölüp
kodu BOZUYORDU — ve aynı sınıf daha önce `=>` için de olmuş (formatter.cpp'deki
yorum anlatıyor). Tek operatörü düzeltmek yetmez, değişmezi koy.

Sonda eklemek ucuz: `c("ad", "kaynak", "beklenen çıktı")`. Sonda `LC_ALL=C` ile
koşuyor, çünkü tanı metinleri yerele göre değişiyor.

**Sondanın kendi tuzağı:** bir sonda yanlış yazılırsa sessizce hiçbir şey
ölçmez. Ayrıca sonda bir sınıfı HİÇ göremez: tampon taşmasını görünür
çıktı testiyle yakalayamazsın ([[Tuzaklar#6m]]). `func exit` sondası önce fonksiyon İÇİNE yazılmıştı (yerel değişken →
hiç sembol üretmiyor), `len(dizgi)` sondası dizgiyi indekslemiyordu (önbelleğe
aday bile değil). İkisi de yeşildi ve ikisi de hiçbir şey ölçmüyordu. Her
sondayı enjeksiyonla sına.

## 6k. Bir varsayım üç katmanda tekrarlanınca kendini gizler

2026-09-05: Tulpar'ın `float`u çalışma zamanında **double** —
`backend->float_type = LLVMDoubleType`, `VMValue` payload'ı 8 bayt. Ama üç
ayrı yerde float32 varsayımı vardı ve **her biri diğerini görünmez kılıyordu**:

1. `ASTNode_C.value.float_value` alanı `float` idi (32-bit). Kaynaktaki her
   float literali C-köprüsünde kırpılıyordu: `float pi = 3.141592653589793;`
   gerçekte `3.1415927410125732` derleniyordu.
2. `aot_format_float` değeri önce `(float)`e yuvarlayıp en kısa **float32**
   gösterimini arıyordu. Gerekçesi kendi yorumundaydı: *"the LLVM backend uses
   a 32-bit float type"* — **yanlış**; `LLVMFloatTypeInContext` bu repoda hiç
   olmadı (`git log -S` ile bakıldı).
3. `print` o biçimleyiciyi hiç kullanmıyordu: codegen `aot_print_value` →
   `vm_print_value` (vm.cpp) → düz `printf("%g")`, altı anlamlı hane.

**Neden altı hafta görünmedi:** (1) değeri kırpıyor, (2) kırpılmış değeri
kırpılmış biçimde basıyor. İkisi *aynı yönde* yanlış olduğu için çıktı
tutarlı görünüyordu. (3) ise en üstte oturup ikisini birden `%g`nin arkasına
saklıyordu.

**Ders:** bir tür/genişlik varsayımı katmanlar arasında **tekrarlanıyorsa**,
uçlarını ayrı ayrı ölç. Buradaki ayırıcı sonda, hesabı sonucun kendisine
değil, *beklenen kırpılmış değere olan farka* bakmaktı:
`print((pi - 3.1415927410125732) * 1e12)` → kırpılmışsa tam `0`, double ise
`-87422.8`. `print(pi)` tek başına ikisini de `3.14159` gösteriyordu.

**İkinci ders — testin kendisi hatayı sabitleyebilir:**
`tests/float_format.test.tpr` içinde `toString(0.1+0.2) == "0.3"` yazıyordu.
Bu float32 yuvarlamasının *beklentiye çevrilmiş hâliydi*: düzeltme yapılınca
test kırmızıya döndü ve ilk refleks "düzeltme yanlış" demek oldu. Doğrusu
`0.30000000000000004` (Python/Go/Rust/JS de böyle basar). Bir test bir hatayı
kilitliyorsa, başlığındaki gerekçeyi oku — oradaki cümle de yanlıştı.

### Aynı değer, iki farklı biçimleyici
`print(x)` ile `print("" + x)` **farklı sayılar basıyordu** (`1e+06` ve
`1000000.5`): `toString` doğru biçimleyiciyi kullanıyordu, `print`
kullanmıyordu. `runtime_bindings.cpp`'deki doğru `print_value` /
`print_vm_value` çifti AOT yolunda **ölü koddu** (VM'den kalma). Bu
[[Tuzaklar#6i]]'nin (hızlı yol ↔ yavaş yol ayrışması) biçimleme hâli:
**aynı değeri metne çeviren iki yol varsa aynı fonksiyonu çağırmalılar.**

### Enjeksiyon bunu söyledi, ben değil
(3)'ü geri alınca `float_precision.test.tpr` **yeşil kaldı** — çünkü
assert'ler `toString`den geçiyor, `print`ten değil. `print`in biçimleyicisi
yalnız **stdout karşılaştıran** sondada görünüyor. Bir davranışı test etmek
istiyorsan, testin o davranışın *geçtiği yoldan* geçtiğini enjeksiyonla
doğrula ([[Tuzaklar#6j]] "sondanın kendi tuzağı").

## 6l. Runtime'a düşen her çağrı şekil önbelleğini bayatlatır

`a[i]++` ve `a[i] += 5` runtime'a giriyor: `vm_get_element` →
`vm_array_get` → `arr_items` → **`arr_debox`**, yani KUTUSUZ dizi kutulanıyor
ve `idata` **`free`** ediliyor. Döngü başında önbelleğe alınan `idata` o an
sarkıyor; aynı döngüdeki sonraki önbellekli erişim serbest belleğe yazıyor.
Ölçüldü: `malloc(): unsorted double linked list corrupted`.

Değişmez zaten vardı (`emit_shape_refresh_all`, `vm_get_element` /
`vm_set_element` çağrılarından sonra) — yeni eleman yolu onu **uygulamayı
unuttu**. Sağ taraf `a[j]` okuyabildiği için tazeleme `get`ten **sonra**,
okumadan **önce** olmalı.

**Regresyon testi 4096 eleman kullanıyor, bilerek:** ilk yazılan döngü testi 4
elemanlıydı ve `free` o boyutta belleği işletim sistemine geri vermiyor —
sarkan işaretçi hâlâ eski değerleri okuyor, test **yeşil geçiyordu**. Serbest
bellek hatasını arayan test, tahsisin gerçekten geri verileceği boyutta olmalı.

## 6m. Görünür davranış testi TAMPON TAŞMASINI göremez

2026-09-05: `sb_append(int)` rakamları doğrudan tampona yazacak şekilde
değiştirildi. Ayrılan yeri **24 bayttan 4 bayta düşüren** enjeksiyon
denendi — yani gerçek bir heap taşması — ve **68 paketin, 40 örneğin, 75
sondanın hiçbiri kırılmadı.**

Sebep: taşan baytlar `malloc`'un boş payına düşüyor. Program çökmüyor,
okunan değer doğru çıkıyor, görünür davranış aynı. Test doğru yazılmıştı;
**ölçemeyeceği bir şeyi ölçüyordu**.

Aynı sınıf o gün ikinci kez çıktı: şekil önbelleğindeki sarkan `idata`
([[Tuzaklar#6l]]) yalnız 4096 elemanda görünür oldu — 4 elemanlı ilk test
yeşil geçmişti, çünkü `free` o boyutta belleği işletim sistemine geri
vermiyor.

**Çözüm: `tests/runtime_asan.c` + `tests/run_asan.sh`.** Runtime giriş
noktalarını doğrudan çağıran, ASAN'la derlenen bir C koşum takımı. Aynı
enjeksiyonu deterministik yakalıyor:

```
==ERROR: AddressSanitizer: heap-buffer-overflow
WRITE of size 1 ... in aot_itoa
```

CI'da değil (ASAN derlemesi ~2 dk). **Runtime'ın belleğe dokunan bir
yerini değiştirdiğinde elle koş** — `bash tests/run_asan.sh`.

**Ders:** bellek güvenliği `.test.tpr` ile sınanamaz. Bir runtime
fonksiyonu ham işaretçiyle yazıyorsa (tampon, dizi, dizgi), doğruluğunun
kanıtı görünür çıktı değil, sanitizer'dır.

## 6n. Sıcak döngüde soğuk yolun VARLIĞI bedava değil

Döngü sürümleme (2026-09-05) buradan çıktı. Üç kademeli tavan ölçümü
(arrayiter, n=5M) kazancın nereden geldiğini söyledi:

| | ms |
|---|--:|
| normal | 5,53 |
| **A**: bütün bekçiler kaldırıldı | 3,51 |
| **B**: dal DURUYOR, yavaş yol ölü | **3,42** |

**B ≈ A.** Dal duruyor, kazanç aynı → maliyet dalın *çalışması* değil,
yanındaki kodun **döngü gövdesinde durması**. O kod LLVM'in sıcak yolu
açmasını/vektörleştirmesini engelliyor ve derleyiciye fazladan tümevarım
değişkeni (`add $0x10,%rbx`) taşıttırıyor.

İki uygulama, ikisi de bu ilkeden:
1. Şekil tazelemesini satır içinden **modül-yerel fonksiyona** almak.
2. `for (i=C; i<len(a); i+=K)` içinde `a[i]` için döngüyü **sürümlemek**
   — kanıtla bekçi de yavaş yol da tümden yok.

## 6o. Yığından TAŞAN OKUMA çıktı testiyle YAKALANMIYOR

`shape_access_proven`'ın "indeks tam olarak `i` olmalı" koşulu
kaldırıldı — yani `a[i + k]` de bekçisiz üretildi — ve **17 testin hepsi
yeşil kaldı**. Üç kez denendi, her seferinde daha agresif:

| deneme | sonuç |
|---|---|
| 64 elemanlı dizide `a[i+1]` | 0 döndü, yeşil |
| aynısı, toplamı denetlenerek | yeşil |
| **4 elemanlı dizide `a[i + 4096]`** (32 KB ötesi) | **0 döndü, yeşil** |

Yığından taşan okuma pratikte sıfır dönüyor: `malloc` bloğu yuvarlıyor,
ötesi de eşlenmiş sıfır sayfa. [[Tuzaklar#6m]]'in (taşan YAZMA) okuma
hâli — ama yazmayı ASAN yakalıyordu, bunu **hiçbir aracımız yakalamıyor**
(ASAN koşum takımı runtime C fonksiyonlarını sınıyor, üretilen kodu
değil).

**Ne yapıldı:** karar tek bir adlandırılmış fonksiyona toplandı
(`shape_access_proven`) ve sınanamadığı **orada** yazıldı. Güvence testte
değil, o fonksiyonun dar ve tek olmasında. Bir gün "indeks varsa yeter"
diye gevşetilirse hiçbir test kırmayacak — bunu bilerek kabul ediyoruz.

**Gelecek iş:** `tulpar build --sanitize` (üretilen IR'a ASan geçişi)
bu sınıfı kapatırdı. ~~Şu an yok.~~ **Geldi (2026-09-27, K166):**
`tulpar build --sanitize=address` optimizasyondan SONRA her fonksiyona
`sanitize_address` koyup LLVM `asan` geçişini koşturuyor ve
`-fsanitize=address` ile linkliyor; sızıntı denetimi varsayılan kapalı
(arena + ölümsüz kalıcılar LSan'a sızıntı görünür, `ASAN_OPTIONS=detect_leaks=1`
açar). Kapı: `tests/sanitize_smoke.sh`. Runtime arşivi hâlâ
enstrümante DEĞİL (onun için `tests/run_asan.sh`).

## 6p. Koşmayan kod, taşınabilirlik hatalarını SAKLAR

macOS işine dil paketleri eklenirken **iki gerçek hata** çıktı; ikisi de
macOS'ta *her* koşumu düşürürdü ve ikisi de fark edilmemişti:

- `build.sh suites` → çıplak `timeout 180`
- `tests/pkg_audit.sh` → çıplak `timeout 30`

`timeout` GNU coreutils'te; **macOS'ta yok** (orada `gtimeout`). Öğretici
olan: `build.sh test` bu sorunu zaten çözmüştü (`TIMEOUT_BIN` + `gtimeout`
yedeği) — yani biri bir kez farkına varmış, ama düzeltme **koşan** koda
girmiş, koşmayana girmemiş. Kod bir platformda hiç koşmuyorsa oradaki
hataları da hiç göstermiyor; hata "yok" değil, **görünmez**.

**Ders:** bir işi yeni bir platformda koşturmadan önce "orada zaten çalışır"
varsayma. Koşturduğun anda taşınabilirlik hataları *ilk kez* görünür hâle
gelir — ve genelde birden fazla olurlar.

### macOS = ARM64: tek doğrulama noktası
`macos-latest` Apple Silicon, Linux işi x86-64. `CMakeLists.txt` mimariye
göre ayrı LLVM backend'i linkliyor ve `vmvalue_abi_uses_sret()` ABI'yi
çalışma zamanında seçiyor — **AArch64 ayrı bir kod üretim yolu.** 2026-09-06
öncesinde o yolu yalnız `tests/aot_smoke.sh`'ın 4 vakası doğruluyordu; duman
"derleyici çalışıyor mu"yu ölçer, "dil doğru mu"yu değil.

### Hedef platformda koşturamıyorsan, en yakınını taklit et
macOS burada yok. Adım körlemesine bırakılmadı: `build/` dizinine temiz
derleme + **kökte arşiv yok** (CI'daki durum) + `TULPAR_NO_HWSTAT=1` ile tam
adım yerelde koşuldu. Kalan risk yalnız ARM64'ün kendisi. Taklit, ortam
farklarının çoğunu (yol, arşiv arama, telemetri) önceden yakalıyor.

## 6q. Yerel LLVM sürümü GEÇERSİZ IR'ı gizler

Döngü sürümlemenin bekçisiz okuma dalı, `arr.chk/fast/slow/done` blokları
**yaratıldıktan sonra** duruyordu ve erken `return` geriye **sonlandırıcısı
olmayan dört boş temel blok** bırakıyordu. Geçersiz IR.

| | sonuç |
|---|---|
| LLVM 22 (yerel) | tolere ediyor, 69/69 **yeşil** |
| LLVM 18 (CI) | **SEGFAULT** |

Yani yerelde yeşil olması bir şey kanıtlamıyordu — geçersiz IR üretiliyordu
ve yerel sürüm onu **temizliyordu**. CI kırmızısı ortam farkı değil, **gerçek
bir codegen hatasıydı**.

**Kural:** `LLVMAppendBasicBlock` ile blok yarattıktan sonra o yoldan
`return` etme. Erken çıkış dalları blok yaratımından **önce** olmalı. Kod
tarafında koşul yorumla işaretlendi ki bir daha aşağı kaymasın.

**Neden testler görmedi:** `.test.tpr` paketleri geçersiz IR'ı göremez —
görebilecekleri tek şey sonucu, ve LLVM 22'de sonuç doğru. Bu sınıfın
doğal aracı IR doğrulayıcısıdır; pipeline'da `VerifyEach` kapalı.

### CI'yı taklit et, 14 dakikalık döngüye mahkûm olma
Reprodüksiyon Docker'da yapıldı: `ubuntu:24.04` + `llvm-18-dev` + `clang`
(+ `zlib1g-dev libzstd-dev libtinfo-dev`, yoksa `LLVMExports.cmake`
`ZLIB::ZLIB` bulamıyor). Kaynak ağacı **salt-okunur mount edilemiyor** —
derleme `src/embedded_libs.h` yazıyor — o yüzden konteyner içinde
yazılabilir bir kopya çıkarılıyor. Daraltma sondası hangi biçimin çöktüğünü
tek tek gösterdi ve hata dakikalar içinde bulundu.

## 6r. Küresel LLVM bağlamı: doğrulayıcı düşer, optimizasyon SESSİZCE iner

En pahalı sessiz hata sınıflarından biri. LLVM-C'nin bazı çağrıları
**küresel bağlamı** kullanıyor; modülümüz ise `LLVMContextCreate()` ile
**ayrı** bir bağlamda:

```c
LLVMBasicBlockRef LLVMAppendBasicBlock(LLVMValueRef Fn, const char *Name) {
  return LLVMAppendBasicBlockInContext(LLVMGetGlobalContext(), Fn, Name);
}                                       // ^^^ KÜRESEL
```

Sonuç: aynı yazılan tip **iki ayrı `Type` nesnesi** oluyor. `<2 x i64>`
ile `<2 x i64>` eşit değil.

**Nasıl ortaya çıkıyor (2026-09-06 ölçümü):**

| belirti | görünen |
|---|---|
| `LLVMVerifyModule` | `MDNode context does not match Module context` |
| aynısı, vektörleşen döngüde | `Both operands to a binary operator are not of the same type!` |
| basılan IR | `add <2 x i64> %vec.ind, <2 x i64> splat (i64 2)` |
| o IR'ı `llvm-as`'e ver | **ayrıştırılamıyor** — `expected type` |

Son iki satır aynı şeyin iki yüzü: yazıcı ikinci işlenenin tipini
**ayrıca** basıyor, çünkü kendi gözünde de tipler farklı. Doğrulayıcının
kendi yazdığı metni kendi ayrıştırıcısı kabul etmiyorsa şüphelenilecek
şey LLVM değil, **bağlam karışmasıdır**.

**Bedeli:** doğrulama düşünce derleyici O3→O2→O1 merdivenine iniyor.
`arrayiter` bu yüzden **O1'de** derleniyordu: bütün testler yeşil, çıktı
doğru, kod **%25 yavaş**. Merdivenin varlığı hatayı gizliyordu —
"geri çekilme" tasarlanmış bir emniyet ağıydı ve tam da bu yüzden kimse
ağın her seferinde tutulduğunu fark etmedi.

**Vektörleşmenin kaybı ayrıca sinsi:** üretici (`IRBuilder`) bağlamını
**eklendiği bloktan** alıyor. Bloklarımız küresel bağlamdaysa, döngü
vektörleştiricinin bizim bloğumuzda ürettiği her sabit yanlış bağlamdan
geliyor.

**Kural:** yeni blok/tip yaratan HER çağrı modülün bağlamından geçmeli.
`append_bb()` (llvm_backend.cpp) tek kapı; 99 çağrı oradan geçiyor.
`LLVMDoubleType()`, `LLVMInt8Type()`, `LLVMVoidType()` gibi bağlamsız
kısayolların **hiçbiri** kullanılmamalı — `backend->float_type` vb. var.

**Nasıl yakalanır:** `./build.sh suites` artık küçük bir doldurma
döngüsü derleyip (a) "aggressive O3 IR invalid" notunun **çıkmadığını**,
(b) üretilen IR'da bekçisiz depo GEP'inin (`set.pep`) **bulunduğunu**
denetliyor. Bu bir HIZ özelliğinin doğruluk paketleri arasında
sınanması: sessizce yavaşlamak da bir gerilemedir ve başka hiçbir test
bunu görmüyor.

⚠ **Denetimin ne ölçtüğüne dikkat.** İlk iki taslak da hiçbir şey
ölçmüyordu ya da yanlış şeyi ölçüyordu:

1. "İkilide SIMD komutu var mı" — statik bağlanan çalışma zamanı zaten
   **6000+** tane içeriyor. Her zaman yeşil.
2. "`main` içinde `movaps|movdqa` var mı" — yığına yapılan sıradan bir
   16 baytlık kopya da onları üretiyor; vektörleşmeyen derleyicide bile
   1 bulunuyordu. Yine her zaman yeşil.
3. "`main` içinde `paddq|movdqu` var mı" — bu gerçekten ayırt ediyor
   (eski 0, yeni 4) **ama LLVM 18'de (CI'ın sürümü) doğru kod için de
   0**: LLVM 18 bu döngüyü vektörleştirmiyor. Docker'da ölçüldü. CI'ı,
   gerçek bir gerileme olmadan kırardı.

Kalan denetim (b) sürümden bağımsız, çünkü **bizim** ürettiğimiz şeyi
soruyor: bekçisiz depo. Vektörleşme LLVM'in aşağı akıştaki kararı ve
onu şart koşmak sürüm tahmini yapmak olurdu.

Ayrıca sonda programı bilerek **yalnız** doldurma döngüsünden ibaret:
bir indirgeme eklenirse o vektörleşir ve denetim yanlış yere yeşil
kalır.

## 6s. Kıyas süresinin YARISI programın kendisi değildi

`print(1)` yazan bir Tulpar ikilisi **1,15 ms** sürüyordu; aynı işi yapan C
programı 0,41. Bu vergi HER kıyasta vardı ve kimse ölçmemişti —
`arrayiter`in 2,2 ms'sinin yarısı, `fib`in dörtte biri.

Sebep bizim `aot_runtime_init`imiz değil (o ~0,08 ms). Bileşen bileşen
ölçüldü (2026-09-06, pinlenmiş, boş programlar):

| ikili | ms |
|---|---|
| düz C | 0,41 |
| C++ (libstdc++.so dinamik) | 0,72 |
| C + OpenSSL | 0,80 |
| C++ + OpenSSL | 1,00 |
| **Tulpar** | **1,08** |

Yani süre **paylaşımlı kütüphane yüklemekten** geliyordu. `print(1)` yazan
bir ikili **13 paylaşımlı nesne** açıyordu: libssl, libcrypto ve onların
libz/brotli/zstd bağımlılıkları dahil.

**Neden:** `runtime_bindings.cpp` — HER AOT ikilisine giren nesne —
OpenSSL'e doğrudan dokunuyordu (TLS sunucu primitifleri + HTTP istemcisi).
Bağlayıcı bir arşiv üyesini yalnız ihtiyaç duyulan bir sembolü tanımladığı
için içeri alır; o nesne her zaman gerektiği için OpenSSL de her zaman
gerekiyordu.

**Çözüm iki parça ve İKİSİ BİRDEN şart:**
1. OpenSSL'e dokunan kod ayrı bir derleme birimine (`src/vm/runtime_net.cpp`).
2. Bağlantıya `-Wl,--as-needed`.

Yalnız (2) işe yaramaz: sembol kullanıldığı sürece kütüphane düşmez.
Yalnız (1) de yaramaz: `-lssl -lcrypto` bayrakları satırda durduğu için
DT_NEEDED yine yazılır.

Sonuç: 13 → 6 paylaşımlı nesne, boş program 1,15 → 0,76 ms, fib
5,08 → 4,54. İkili boyutu değişmedi.

**Kural:** çalışma zamanına dışarıdan bir kütüphaneye dokunan kod
eklerken onu ayrı bir TU'ya koy. ~~Aynı sorun SQLite için hâlâ duruyor~~ —
**SQLite de ayrıldı (K214, 2026-09-27):** `src/vm/runtime_db.cpp`. Beklenen
"636 KB" değil **1,57 MB** çıktı: `print(1)` ikilisi 3 005 736 → 1 437 680
bayt (text 2,66 → 1,19 MB; ikilideki 293 `sqlite3_*` sembolü 0'a indi).
SQLite'ın kendi sembolleri 653 KB'tı; geri kalanı onun çektiği libc/libm
ve statik bağımlılıklar. Açılış değişmedi (0,251 → 0,243 ms, 400 tur).
Geri dönüşü `tests/source_gates.py` "sqlite ayri birimde" kapısı yakalıyor:
`runtime_bindings.cpp`'de `sqlite3_*`/`sqlite3 *`/`sqlite3.h` kırmızı.

### `-static-libstdc++` önce BIRAKILDI, sonra ALINDI — okuma sırası önemli
İlk ölçüm şunu dedi: açılıştan 0,26 ms kazandırıyor ama ikili 2,1 → 3,8 MB
**ve fib 4,75 → 6,35 ms**; "net zarar" denip geri alındı.

**Bu karar YANLIŞTI ve geri alındı** — sebebi hemen aşağıdaki 6t. Tek bir
ikiliye bakılmıştı; sekiz yerleşimde ölçülünce tablo tersine döndü ve bayrak
`--gc-sections` ile birlikte kalıcı olarak alındı. Bu paragrafı, "denendi ve
bırakıldı" sonucuna varmadan önce 6t ile birlikte oku.

## 6t. Kod YERLEŞİMİ ölçümü ±%27 oynatıyor — tek ikiliye bakma

`-static-libstdc++` bir kez ölçülüp **yanlış** karara bağlandı: fib
4,75 → 6,35 ms göründü, "net zarar" denip geri alındı. Gerçek sebep
bağlama biçimi değil, **fib'in adresiydi**.

Kanıt: aynı `fib_o.o`, aynı bağlama biçimi, tek fark önüne konan
dolgu nesnesinin boyutu (fonksiyonu 16'şar bayt kaydırıyor):

| dolgu | fib@ | ms |
|---|---|---|
| 0 | 0x418520 | 4,11 |
| 1 | 0x418530 | 4,30 |
| 2 | 0x418540 | 4,15 |
| 3 | 0x418550 | **5,59** |
| 4 | 0x418560 | 4,11 |
| 5 | 0x418570 | **5,41** |
| 6 | 0x418580 | 4,14 |
| 7 | 0x418590 | 4,26 |

**Aynı kod, aynı hizalama sınıfı (mod 16 / mod 32 / mod 64 hepsi eşit),
4,06 ile 5,59 arası.** Mekanizma tam belirlenemedi (dal hedefi
önbelleği / op-cache küme çakışması sınıfından; `perf` bu makinede yok),
ama etki tekrarlanabilir ve ikiliye özgü.

Eleme yöntemleri denendi ve hepsi ELENDİ:
- program adı uzunluğu (yığın hizası) — 8 farklı uzunluk, hepsi 5,3
- fonksiyon/döngü hizalaması — s_fib ile t_fib mod32 ve mod64'te AYNI,
  yine 1 ms fark
- ikili boyutu — aynı boyutlu iki ikili 1,45 ms fark ediyor

**Kural:** bir bağlama/kod-üretimi değişikliğini TEK bir ikilinin süresiyle
yargılama. Sekiz farklı yerleşimde ölç, medyanları karşılaştır. Doğru
deney tabloyu tersine çevirdi: statik medyan **4,01**, dinamik **4,20**.

Bu, [[Tuzaklar]] 6f-2'nin (tavan modelinde tek değişken) kardeşi: orada
model programı fazla değişkenliydi, burada ölçüm tek örnekliydi.

## 6u. LLVM ÖZYİNELEMEYİ satır içine almaz — gcc alır, fark 2,4 kat

`fib` kıyaslamasında gcc her LLVM dilini eziyordu ve bu aylarca "gcc işte,
olağan" diye geçildi. Sayı tutmuyordu: fib(32) ≈ 7 milyon çağrı, gcc 1,6 ms,
yani çevrim başına bir çağrı. İmkânsız.

`objdump` cevabı verdi:

| derleyici | `fib` gövdesi | fib(36) |
|---|---|---|
| gcc -O2 | **266 komut** | 10,3 ms |
| clang -O3 | 22 komut | 25,1 ms |
| rustc -O3 | — | 24,1 ms |
| Tulpar (önce) | — | 25,2 ms |

gcc özyinelemeyi **satır içine alıp** çağrı sayısını φ^k kat düşürüyor. LLVM'in
satır içi alıcısı bunu YAPMAZ: bir SCC kenarını kendi içine açmayı reddediyor.
clang, Rust ve biz — üçümüz de aynı tavanda takılıydık, çünkü aynı alıcıyı
kullanıyoruz.

**Çözüm satır içi alıcıya dokunmadan:** fonksiyonun K kopyasını üretip halka
kur —

    f -> f.rec1 -> f.rec2 -> f.rec3 -> f.rec4 -> f

Artık her kenar İKİ FARKLI fonksiyon arasında; sıradan alıcı onları kendi
maliyet bütçesiyle açıyor ve bütçe bitince duruyor. Yani derinliği biz değil
LLVM sınırlıyor — kod patlaması olmuyor (`.text` 2 KB'de kaldı, derleme süresi
değişmedi). (2026-12-28'de yerini `llvm_ozyineleme.cpp` aldı: [[Performance]]
"Klon zinciri KALKTI".)

Ölçüldü (fib N=36): 25,2 → **2,26 ms**. gcc'nin 4,6, Rust'ın 10,7 katı hızlı.

Yan bulgu, sezgiye aykırı: **yığın derinliği gerilemedi, arttı** — en derin
başarılı çağrı 250 968 → 641 544. Satır içine alma 4 mantıksal seviyeyi 4
katından küçük TEK kareye topluyor, yani kare başına iş artarken toplam kare
sayısı daha çok azalıyor.

### K'yı ölçmeden seçme
Derinlik sezgiyle değil ölçümle seçildi (C prototipi, N=36, en iyi/9):

| K | 0 | 2 | 4 | 6 | 8 | 12 |
|---|---|---|---|---|---|---|
| ms | 25,2 | 1,89 | **1,40** | 2,24 | 2,62 | 2,92 |

Monoton değil: K=4 taban, sonrası kötüleşiyor. "Ne kadar çok o kadar iyi"
varsayımıyla K=8 seçilseydi kazancın yarısı gidiyordu.

### Bu koruma nasıl boşa çıkardı
`build.sh`'taki denetim İKİ ayaklı, çünkü tek ayak sessizce boş çıkar:
IR'de klon tanımı aramak, klonlar üretilip HİÇ satır içi alınmadığında
(ör. yanlışlıkla `noinline`) yeşil kalırdı — kazanç sıfırken. O yüzden ikinci
ayak zincirli/zincirsiz ikilileri **göreli** ölçüyor (`TULPAR_NO_SELFREC=1`
tek değişken); gerçek fark 7 kat, eşik 2 kat.

Aynı sebeple kıyas programı N'i **ortamdan** okuyor: `fib(30)` sabit olsaydı
LLVM derleme zamanında katlar, iki ikili de 0 ms sürer, ölçüm hiçbir şey
ölçmezdi. [[Tuzaklar]] 6f-2'nin aynısı.

## 6v. "typeinfer bunu zaten uyarıyor" — UYARMIYORDU

`int` bildirilmiş bir hedefe float yazmak sessizce bozuk sonuç veriyordu:

```
float f = 2.5;  int b = f;              -> 4612811918334230528
int a = 3.7;                            -> 0
int elapsed = clock_ms() - start;       -> 4574812796478291968
```

Üçüncüsü `examples/15_feature_test.tpr`'de **aylarca basılı duruyordu**
(`sleep(10) elapsed: 4621851690620944384 ms`) ve kimse bakmadı — çünkü örnek
testi yalnız **çıkış kodunu** karşılaştırıyor, çıktıyı değil.

Kök neden tek bir kalıptı, beş yerde kopyalanmıştı:

```c
if (tv.type == INFERRED_INT || tv.type == INFERRED_BOOL) v = tv.value;
else if (tv.boxed) v = ExtractValue(tv.boxed, 2);   // double'ın BİT DESENİ
else                v = 0;                           // sessiz sıfır
```

İki dal, iki ayrı yanlış cevap. Yanındaki yorum şöyle diyordu: *"Floats/
strings/objects are left alone — typeinfer's pre-pass already warned about
those mismatches."* **Uyarmıyordu** — `tulpar typecheck` bu dosyaya "ok"
diyor. Yani boşluk, doğrulanmamış bir varsayımın yorum olarak yazılmasıyla
açılmış ve o yorum sonraki okuyucuyu da ikna etmiş.

**Kural:** "başka bir katman bunu zaten yakalıyor" diyen bir yorum yazacaksan
önce o katmanı ÇALIŞTIRIP gör. Yazılmış varsayım, denetlenmiş varsayımdan
ayırt edilemez hale geliyor. Bu [[Tuzaklar]] 6k'nın (aynı varsayım üç
katmanda) yakın akrabası.

### İki yol AYRIŞIYORDU, biri doğru göründüğü için gizlendi
Aynı ifade nereden geçtiğine göre farklı cevap veriyordu:

| | küresel (native yuva) | yerel (kutulu yuva) |
|---|---|---|
| `int y = 10; y -= 2.5;` | 7 | **7,5** |
| `int y = 10; y = 2.5;` | 2 | **2,5** |

Yani `int` bildirilen yerel değişkende float kalabiliyordu. Küresel yol doğru
davrandığı için el ile denerken kolayca "düzeldi" sanılabilirdi. Testin İKİ
yolu da sürmesi gerekiyor — paket şimdi ikisini ayrı ayrı kilitliyor.

### Doğru anlam: aritmetik geniş tipte, kırpma yazarken
`y -= 2.5` → `10 - 2,5 = 7,5` → **7**. Sağ tarafı önce kırpmak (`2,5 → 2`,
sonra `10 - 2 = 8`) başka bir cevap verir. İlk düzeltme sağ tarafı önce
kırpıyordu ve test 8 bekleyip kırmızıya döndü — beklentiyi C ile
doğrulayınca doğrusunun 7 olduğu çıktı. Bildirim yolu (`int c = f * 2.0` → 5)
zaten C anlamındaydı; tutarlılık oradan geldi.

## 6w. Tavan modelini BAŞKA BİR DİLDE kurma

Elekte i32 eleman kazancı `width.c` ile ölçüldü: tek `#define`, sadece
genişlik değişiyor, ölçüm kusursuz — **0,59 ms**. Aylarca "kalan tek kaldıraç"
olarak bu sayı taşındı.

Derleyiciye geçici bir "hep i32" hack'i konup dilin İÇİNDE ölçülünce çıkan
sayı **0,19 ms** oldu. Üçte biri.

Model kusurlu değildi; **yanlış programı** modelliyordu. `width.c` C'nin elek
döngüsünü ölçüyor: farklı erişim yolu, farklı sınır denetimi, farklı kayıt
baskısı. [[Tuzaklar]] 6f-2 "modelde tek şey değişsin" diyor; bu onun eksik
kalan yarısı: **model, optimize edeceğin programın kendisi olmalı.**

**Kural:** bir optimizasyonun tavanını başka bir dilde ölçme. Derleyiciye
doğruluğu umursamayan geçici bir hack koy, gerçek programı koştur, sonra
hack'i at. Elek hack'i üç düzenlemeydi ve yarım saat sürdü — makineyi kurmak
günler sürecekti.

### Aynı ölçümde ikinci tuzak: TBAA etiketi YÜKÜN kendisine gider
İlk i32 hack'i eleği 8,3'ten **19,9 ms**'ye çıkardı. Sebep i32 değildi:
`sext` sonucuna TBAA etiketi konmuştu, yükleme komutuna değil. Doğrulayıcı
`"This instruction shall not have a TBAA access tag!"` diyor ve modül
**hiçbir seviyede** optimize edilemiyor — 2,3 kat yavaşlama optimizasyonun
tamamen kapanmasıydı.

`TULPAR_AOT_DEBUG_O3=1` bunu tek satırda söylüyor. Bir ölçüm sezgiye aykırı
biçimde kötü çıktığında **önce onu çalıştır**; bkz. [[Tuzaklar]] 6r.

## 6x. Kod üret, sonra AYNI düğümü tekrar üret — yan etki iki kez çalışır

`codegen_typed_expr`in ikili işlem dalı şöyleydi:

```c
TypedValue L = codegen_typed_expr(node->left);    // KOD ÜRETİR
TypedValue R = codegen_typed_expr(node->right);   // KOD ÜRETİR
if (ikisi de int) { ...hızlı yol...; return; }
// geri düşüş:
result.boxed = codegen_expression(node);          // OPERANDLARI BİR DAHA ÜRETİR
```

Sonuç DEĞERİ hep doğruydu — ikinci kopya birincisinin üstüne yazıyor. Yanlış
olan tek şey **yan etkinin iki kez çalışması**:

```
func yan() { sayac = sayac + 1; return 5; }
int y = yan() + 0;      // sayac 2 oluyordu, 1 değil
int v = (yan() + 1) * (yan() + 1);   // 2 yerine 6
```

İç içe ifadede ikileme **katlanıyor**. Tipli fonksiyonda (`func yan(): int`)
görünmüyordu: orada hızlı yol tutuyor ve geri düşüş hiç çalışmıyor. Yani hata
yalnız KUTULU operandlı karışık ifadelerdeydi — dilin en sık yazılan biçimi.

**Kural:** kod üreten bir fonksiyondan "geri düşerken" düğümü baştan üretme.
Üretilmiş operandları alan bir yardımcıya çıkar (`emit_boxed_binary_op`).
Bir üretim fonksiyonunu iki kez çağırmanın bedeli "ölü IR" değil, **tekrar
eden yan etki**.

### Bu testin İLK YAZIMI hiçbir şey ölçmüyordu
Ölçüler önce test fonksiyonlarının İÇİNE kondu. Orada `int y = ...` KUTULU
yerel yoluna gidiyor ve hatalı yol hiç çalışmıyor: eski kodu geri koyan
enjeksiyon paketi **yeşil** bıraktı. Hatalı yol ÜST DÜZEY `int y = <ifade>;`
bildirimi (native int global yolu). Ölçüler en üst kapsama taşınınca
enjeksiyon 8 testin 5'ini kırmızıya çevirdi.

Ders [[Tuzaklar#1a]]'nın kardeşi: yalnız "kararı" değil, **hatanın gerçekten
geçtiği KAPSAMI** de sürmek gerekiyor. Bir dilde aynı ifade, bulunduğu
kapsama göre başka kod üretir.

## 7. Derleme / gömülü lib
- `lib/*.tpr` **yapılandırma zamanında gömülüyor**. 2026-09-27'ye kadar
  `cmake --build` bu dosyaları izlemiyordu: derleme "başarılı" bitiyor, ikili
  ESKİ stdlib'i taşıyor, düzeltme "işe yaramamış" görünüyordu (reconfigure
  şarttı). Artık her gömülü dosya `CMAKE_CONFIGURE_DEPENDS`'te — `--build`
  yeter. Kapı `tests/gomulu_stdlib_tazelik.py` bunu `suites`'in İLK adımında
  iki ayakla ölçüyor (derleme sistemi bağımlılığı + ikilide içerik), yani
  bayat bir `./tulpar` ile paket koşmuyor. Ders: "derleme yeşil" ile "ikili bu
  kaynağı taşıyor" ayrı iddialar; ikincisini ölçen yoksa birincisi yalan
  söyleyebilir.
- Kökteki bayat `.a` arşivleri taze derlemeyi gölgeler.
- Koşumları paralel çalıştırma: hepsi CWD'ye `a.out` yazar.
- `./build.sh test` + `suites` aynı anda ~18 GB RAM'e çıkabiliyor → OOM ile
  öldürülebilir; adımları AYRI komutlarda çalıştır.

## 8. Sessiz veri kaybı — eski TameEngine editöründen
Belirti hep aynı: hata yok, ekranda bir şey görünmüyor, dosya sessizce
yanlış. Dokuz ayrı örneği eski Editor notundaki tabloda (editör ve not
2026-11-30'da kaldırıldı; `git log -- docs/mindmap/Editor.md`). Ortak kök: **bir işlemin
neyi koruyup neyi atacağı belirsiz bırakılmış.**

**Alt sınıf: PARALEL DİZİ alan listesi İKİ yerde.** Bölgeyi silmek her
diziyi kaydırıyor, çoğaltmak her diziyi kopyalıyor — listeler ayrışırsa
silme kaydırır, çoğaltma düşürür ve ikisi de sessiz. Çare: testin listeyi
**kopyalamaması**; silme fonksiyonunun kaynağından okuyup çoğaltmada
aranması. Aynı aile: `trigger3d`/`spawn3` gibi kurucular yalnız birkaç alanı
alıyor, gerisi varsayılana düşüyor — kopya "aynı görünen ama hiçbir şey
yapmayan" nesne oluyor.

**Alt sınıf: ÖNİZLEME ile SONUÇ ayrı formüllerden.** Panel sürüklemesinin
bırakma önizlemesi ekranın üçte birini boyuyordu, oysa panel payına düşeni
alır — vurgulanan alan bırakınca oluşan alan DEĞİLDİ. Çare: önizlemeyi
sonucun kendi fonksiyonundan üretmek (modeli geçici kurup `_dk_rect3`'ü
okumak), yani "iki formül aynı sonucu veriyor mu" diye ummamak.

**Alt sınıf: TERS işlem simetrisi.** Geri alma ↔ yineleme, kes ↔ yapıştır,
kaydet ↔ yükle — bir çiftin iki ucu durum TAKAS eder ve ikisi de aynı
BİÇİMDE saklamalı. Yinelemenin karşı durumu tek bölüm olarak saklanınca
"CTRL+Z, CTRL+Y" sahneyi siliyordu. Test yazarken **gidiş-dönüşü kapat**:
işlemin tersi tek başına yeşil olabilir, çift ise ancak iki adım sonra
bozulur (bir bozma tam bu yüzden ilk turda kaçtı).

**Alt sınıf: BİR YÖN taşıyor, ÖTEKİ düşürüyor.** Aynı veri için üç yol var —
kaydet (JSON), yükle (JSON→sahne) ve **kod üret** (JSON→`.tpr`) — ve üçünün
alan listesi elle eşlenmiş. `scene_code3d()` bölgenin **eylemini/miktarını ve
sesini**, kuralın da **sesini** hiç yazmıyordu (2026-09-01): JSON'da var,
üretilen kodda yok. Kaydet↔yükle gidiş-dönüşü yeşil olduğu için kimse fark
etmedi; kaybeden yalnız "koda dök" yolundan geçen kullanıcıydı.

Denklik denetimi vardı ama **göremiyordu**: denetim sahnesinde (`toplayici`)
hiç bölge yok, yani bölge kod üretiminin tamamı denetimsizdi. Bu, 1d'nin
("senaryo hiç kurulmuyor") uçtan uca ölçekteki hâli — düzenek doğru şeyi
ölçüyor ama **girdisi o dalı hiç uyarmıyor**.

**Çare iki parçalı:** (1) emitter tamamlandı, (2) denetim artık İKİ sahne
koşuyor — demo + kapsamı KASTEN dolduran `tests/kod_uretimi_tam.scene.json`
(kutu+küre bölge, eylem+miktar+ses, tek atım, kapalı bölge, sesli/sessiz
kural). Üç bozmanın **ikisini yalnız yeni sahne** yakalıyor. **Kural: yeni bir
serileştirilebilir alan ekleyen, düzeneği de büyütür** — yoksa alan sessizce
üç yoldan yalnız ikisinde yaşar.

## 6y. GNU'ya özgü bağlantı bayrağını `#else` dalına koymak — macOS'u kırar, Linux CI yeşil kalır

`aot_pipeline.cpp`'deki bağlantı bayrakları `#if PLATFORM_WINDOWS / #else`
şeklinde ikiye ayrılıyordu. O `#else`, **Linux ile macOS'u birlikte**
kapsıyor. Açılış maliyetini düşüren beş bayrak (`-static-libstdc++`,
`-static-libgcc`, `-Wl,--as-needed`, `--exclude-libs,ALL`, `--gc-sections`)
oraya eklendi. Hepsi GNU ld / GCC sürücüsüne özgü; Apple clang
`-static-libgcc`'yi **sert hatayla** reddediyor, `--as-needed` /
`--exclude-libs` / `--gc-sections` ise ld64'te hiç yok.

Sonuç: o daldaki **her macOS AOT derlemesi** kırıldı — `tulpar foo.tpr`
dahil, çünkü çalıştırma da aynı bağlantı satırından geçiyor. Yani macOS'ta
dil tamamen kullanılamaz haldeydi.

**Neden geç fark edildi.** Yerel geliştirme Linux; suites, örnekler ve
typeinfer'in üçü de Linux'ta koşuyor ve **hepsi yeşildi**. CI'da macOS işi
var ama o gün testleri koşmuyordu — tek işlevsel adımı
`AOT end-to-end smoke` idi. Hatayı yakalayan tek şey o adım oldu (PR #310).
O gün **macOS'un tüm güvencesi tek bir smoke adımıydı**; onu zayıflatmak, bu
sınıf hataların doğrudan main'e girmesi demekti. *(Güncel: macOS işi artık
`build.sh suites`'i de koşuyor — "Language suites (arm64)", bkz. §6p.)*.

**Kural.** Yeni bir bağlantı bayrağı eklerken önce şunu sor: *bu GNU'ya mı
özgü?* Öyleyse `#elif PLATFORM_LINUX` dalına koy. Taşıyıcı `#else` dalı
(macOS + diğer Unix'ler) muhafazakâr kalmalı. macOS'a aynı kazancı
getirmek isteyen, ld64 karşılığını (`-dead_strip`) **gerçek bir macOS
makinesinde ölçmeli** — burada tahminle bayrak eklemek, Linux yeşilken
macOS'u kırmanın kestirme yolu.

**Genel biçim:** *bir platformun test kapsamı diğerinden dar olduğunda,
ortak koda konan platforma özgü varsayım, dar kapsamlı platformda sessizce
patlar.* Aynı biçim `#ifdef _WIN32` yerine shim başlıklarını kullanma
kuralının da (CLAUDE.md) arkasındaki sebep.

## 6z. Duvar saati ORANI koruması — sabit ek yük oranı platforma bağlı yapar

Özyineleme zinciri koruması "zincirsiz süre ≥ 2 × zincirli süre" diyordu.
Linux'ta oran ~7 kat, rahat geçiyordu. macOS arm64'te **1,52 kat** çıkıp CI'ı
kırdı — zincir kusursuz çalışırken.

Sebep: ölçülen şey `fork+exec+dyld+fib`, yani **süreç açılışı da içinde**.
Açılış Linux'ta ~0,2 ms, macOS arm64'te ~10 ms. Aynı sabit **her iki tarafa
da** eklenince oran 1,0'a doğru eziliyor:

| | zincirsiz | zincirli | oran |
|---|---|---|---|
| Linux (açılış 0,2 ms) | 4,9 ms | 0,7 ms | ~7× |
| macOS (açılış ~10 ms) | 18,5 ms | 12,2 ms | **1,52×** |

İş payının gerçek oranı macOS'ta da ~4 kattı; eşiğin altına düşüren tek şey
paydaya ve paya eklenen ortak sabitti.

**Yanlış cevap:** eşiği 1,3'e düşürmek. Ölçüm hatasını gizler ve gerçek bir
gerilemeyi de kaçırır.
**Doğru cevap:** sabiti ÖLÇ ve ÇIKAR. Açılış, **aynı ikiliden** N=1 ile
ölçülüyor (aynı binary, aynı kod yerleşimi, tek değişen iş miktarı); kalan
yalnızca fib işi. Eşik böylece makineden bağımsız. Linux'ta iş payı oranı
%881'e çıktı, enjeksiyon (iki tarafı da zincirsiz yap) hâlâ yakalıyor.

**Bu ikinci kez ısırdı.** İlk seferinde N=30 ile başlanmıştı ve açılış oranı
2,7 kata indiriyordu; o zaman iş yükünü büyüterek çözülmüştü — ama bu, sabiti
*görece* küçültmekti, *yok etmek* değil. Daha büyük ek yükü olan bir platform
gelince aynı hata geri döndü.

**Kural:** bir denetim iki süreyi oranlıyorsa, önce sor: *ikisinde de ortak
olan ne var?* Varsa çıkar — yoksa oran, ölçtüğünü sandığın şeyi değil,
platformun ek yükünü ölçer. Aynı disiplin `benchmarks/fair`'de zaten var
(boş program taban çizgisi ayrı raporlanıyor).

## 7a. Kendi testin yanlışsa, güvenle yanlış sonuç yayınlarsın

Sekiz thread paylaşılan bir `int[]`'i "yalnız okurken" program çöktü. Teşhis
hazırdı ve inandırıcıydı: `ObjArray` genel yoldan ilk erişimde tembel olarak
kutuluya çevriliyor, o çevrim başlığa *yazıyor*, iki okuyucu çakışıyor. Bulgu
yazıldı, belgelendi, yayınlandı.

**Test yanlıştı.** Kurulum şöyleydi:

```tulpar
while (i < 100000) { shared = push(shared, i); i = i + 1; }
```

`push` diziyi **yerinde değiştirir**; dönüş değeri dizi değildir. Atama diziyi
her turda eziyordu. Dizi **tek thread'de bile** boştu (`len=0`) ve çöküşün
thread'lerle hiçbir ilgisi yoktu. Doğru yazımla (`push(shared, i);`) test üç
koşuda da temiz geçiyor.

Hatayı yakalayan şey, işçinin ne gördüğünü sormak için konan tek satırdı — ve o
satır **ana thread'in de `len=0` gördüğünü** bastı. Eşzamanlılık hipotezi o anda
öldü.

**Kurallar:**
- **Tek thread'li kontrol koş.** Eşzamanlılık hatası bildirmeden önce aynı
  düzeneği tek thread'de koştur. Orada da patlıyorsa hata eşzamanlılıkta değil.
- **Düzeneğin kendi ön koşullarını bastır.** `len(shared)`, checksum, kurulum
  değerleri — "test doğru şeyi kurdu mu" sorusu, "test ne buldu"dan önce gelir.
- **Hazır bir mekanizma açıklamasının varlığı, kanıt değildir.** `arr_debox`
  gerçekten okuma yolundan yazıyor; hipotez doğruydu, gözlem yanlıştı. Doğru
  mekanizma + yanlış gözlem = kendinden emin yanlış bulgu.
- API'nin dönüş sözleşmesini varsayma: `push` yerinde değiştirir,
  `shared = push(...)` sessizce yıkıcıdır.

İlgili: [[Concurrency]] · aynı sınıfın eski üyeleri için
[[Tuzaklar#injection-harness-empty-output]].

## 7b. HEP başarısız olan kod, BAZEN başarılı olandan daha az tehlikelidir

Eşzamanlılık testinde iki paylaşılan sayaç vardı. 8 thread × 100 000 artırma:

```
done=7 counter=800000 beklenen=800000
```

`done` **her koşuda** yanlıştı — bakılır bakılmaz görüldü, teşhis edildi,
yazıldı. `counter` ise çoğu koşuda **tam** çıktı. Cazip okuma: "counter yolu
sağlam."

Yanlış. İkisi de aynı korumasız oku-değiştir-yaz. `counter`'ın tam çıkması
kazara tutarlı bir spill/load-store desenine işaret ediyor — derleyici bu
turda öyle kod ürettiği için. Bir sonraki kayıt tahsisi değişikliği, farklı
bir `-O` seviyesi ya da başka bir CPU o deseni bozar ve aynı kod sessizce
kaybetmeye başlar.

**Kural:** bir yarışın *gözlemlenmemesi*, yokluğunun kanıtı değildir.
Tehlikeyi mekanizmadan çıkar, çıktıdan değil: kod korumasız RMW yapıyorsa
yarış vardır — bugün tetiklenip tetiklenmediği yalnız kod üretimiyle ilgilidir.
Aynı sebeple, **hep patlayan bir hata bir hediyedir**; asıl korkulacak olan
bazen patlayandır, çünkü test edilir, geçer, üretime gider.

Kardeş bulgu ve ölçüm ayrıntısı: [[Concurrency]] · [[Tuzaklar#7a]].

## 7c. Doğru kod + yanlış dil = kodu suçlarsın

`scene3d_engine` 654/654 geçerken 9 tane "Dizi indeksi sinir disinda" tanısı
yutuyordu. İzole edilip daraltıldı: kaynak, bir insertion sort'un iç döngüsü —

```tulpar
while (j > 0 && o[j - 1] > v) { o[j] = o[j - 1]; j = j - 1; }
```

Kod okununca **kusursuz**: `j > 0` koruması `o[j-1]`i tam olarak korumak için
var. İlk refleks "sıralama yanlış yazılmış" demekti. Değildi — **dil `&&`'i
kısa devre yapmıyor**, sağ operand koşulsuz değerlendiriliyor ve `j=0` iken
`o[-1]` okunuyor.

**Kural:** bir tanı, doğruluğuna ikna olduğun bir kodun içinden çıkıyorsa
suçlamayı bir katman aşağı taşı. "Kod doğru görünüyor ama hata var" bir
çelişki değil, **katman ipucudur** — dil/runtime/derleyici sırasıyla sorgula.
Burada doğrulama iki satırdı: `(1==2) && yan()` çağırıyor mu?

İkinci ders, dedektör hakkında: bu bulgu bir test yazılarak değil, **var olan
bir suite'in yuttuğu tanıları görünür kılan bir anahtarla** bulundu
(`TULPAR_STRICT_RUNTIME=1`). Yeşil bir suite, yutulmuş tanıların üstünde
oturuyor olabilir; onları görünür kılan her mekanizma bedava bulgu üretir.

İlgili: [[Testing]] · FINDINGS L1.

## 7d. Ayırıcının içinde patlayan çökme, ayırıcıyı suçlamana yol açar

`while (i < 200000) { array j = [1,2,3]; }` **SIGSEGV** veriyordu. `gdb` şunu
gösterdi:

```
#2  vm_array_push_aot_wrapper (...) at runtime_bindings.cpp:2864
2864    array->items_ = realloc(array->items_, sizeof(VMValue) * new_cap);
```

`realloc`'un içinde ölmek "heap bozulması" gibi okunur ve saatlerce orada
aranır. Üç ayrı sinyal de o yöne itiyordu:

1. **Çerçeve `realloc`'taydı** → "bir yerde tampon taşırıyoruz".
2. **RSS masumdu** → `arena_drop` kolu **11 MB** ile çöküyordu; "bellek
   sorunu yok, demek ki bozulma".
3. **Sistem sınırı yoktu** → `ulimit -v` sınırsız, 24 GB boş; tükenme de
   elenmişti.

Üçü de yanlış yöndü. ASAN tek satırda söyledi: **`stack-overflow`.**

Gerçek sebep `AST_ARRAY_LITERAL` codegen'inde tek satırdı — `LLVMBuildAlloca`
builder'ın **o anki bloğuna** yazıyordu, literal döngü içindeyse alloca döngü
gövdesine düşüyordu. `alloca` ancak fonksiyon dönünce çözülür, yani her
yineleme eleman sayısı × 16 bayt yığın yiyordu. Aritmetik birebir: 8 MB / 48
bayt = 174 762, ölçülen çöküş 175 000.

O 11 MB'lık "masum" RSS'in 8 MB'ı **dolan yığının kendisiydi**. Yani ikinci
sinyal yalnız yanlış değildi, tam tersini söylüyordu.

**Dersler:**
- Bir çökme ayırıcının içindeyse, ayırıcıya **giren** şeyi değil, sürecin
  **kaynak profilini** de sor. Yığın da bir kaynaktır ve RSS'te heap'ten
  ayırt edilmez.
- `TULPAR_RUNTIME_DIR=$PWD/build-asan TULPAR_AOT_LINK_FLAGS="-fsanitize=address"`
  ile **herhangi bir Tulpar programı** ASAN altında koşturulabiliyor. Bu yol
  `tests/run_asan.sh`'ın C paketiyle sınırlı olduğu sanılıyordu; değil.
- Kardeş yola bak: `AST_OBJECT_LITERAL` aynı işi `llvm_build_alloca_at_entry`
  ile **doğru** yapıyordu. Doğru desen zaten depodaydı; hata tek siteydi.
  İki benzer yoldan biri bozuksa, öbürü genelde düzeltmenin kendisidir.

Nöbetçi: `tests/stack_growth_smoke.py` — 13 codegen şekli × 2M yineleme, her
şekil beklenen toplamı **basıyor** (ilk yazılışında basmıyordu ve LLVM ölü
kodu atınca şekiller hiçbir şey ölçmeden "TEMİZ" diyordu), artı yığını
tüketMESİ gereken bir kontrol şekli.

İlgili: [[Testing]] · FINDINGS R11.

## 7e. Modülde bildirilen tip ana programdakiyle AYNI yoldan geçmiyordu

`struct` yalnız **ana programda** kayda giriyordu (`register_struct_type`,
Pass 0.0). `import` edilen modülün `struct`ı hiçbir geçide girmiyordu; hata
vermedi, **sessizce kutulu yola** düştü. Ölçülen (RTX 5080 / Ryzen 9800X3D,
2026-09-25): kitaplıktaki `func v3(...): Vec3` her çağrıda serbest
bırakılmayan bir VM_OBJECT döndürüyordu — 10M tur **~1000 ms / 4,58 GiB
VmHWM**, aynı struct ana programda **38 ms / 2,5 MiB**. Motor kitaplığı
(`engine.tpr`) yorumunda "Vec3 kutusuz" diyordu; değildi. Modülde `D[] ds`
ise hiç derlenmiyordu. Belirti "yavaş" ve "bellek büyüyor"du, hata değil.

**Kural:** ana program için yazılmış her ön geçit (tip kaydı, global ileri
bildirimi) import yolunda da var mı, sor. İki kopya vardı ve yalnız ana
programınki güncelleniyordu (P0.3/P1.1 tipli struct global'i ve struct
dizisi global'i ana programa eklendi, modüle hiç eklenmedi). Artık tek
yardımcı (`predeclare_top_level_global`) ikisine de hizmet ediyor; modül
tipleri ana programın globallerinden ÖNCE kaydediliyor
(`prescan_import_types`), aynı ad farklı yerleşimle gelirse derleme hatası.

**İkinci ders — düzeltme gizli bir hatayı açığa çıkardı:** tipli struct yerelini
**genel değer bağlamında** kullanmak (tipsiz parametre, `var`) belleği 16
baytlık VMValue diye okuyordu — ana programda da (ölçüldü). Kimse görmemişti
çünkü tipli struct kullanan kod hep tipli parametre yazıyordu. Modül tipleri
kutusuz olunca `lib/scene3d.tpr`'nin `_bh_is_path3(b)`'si bu yola girdi ve
654 testlik (CI'dan 2026-09-22'de çıkarılmış) paket çöktü. Paket bu yüzden
elle, eski ve yeni derleyiciyle koşturuldu; **CI'da olmayan kütüphaneyi
değiştiren bir derleyici düzeltmesi, o kütüphanenin eski paketini elle koşmadan
bitmiş sayılmaz.**

Nöbetçi: `tests/struct_import.test.tpr` + `tests/struct_import_hatalari.sh`.

## 7f. Bariyer TEK yolda yazılıydı — aynı global'e yazan öbür yollar onu hiç görmedi

Checkpoint (`arena_save` … `arena_drop`) içinde global'e yazılan değer,
geri sarma onu serbest bırakmadan önce **kalıcılaştırılmalı**. Derleyici bunu
düz atamada (`g = v`) satır içi yapıyordu. Aynı global'e yazan **dört yol
daha** vardı ve hiçbiri bariyerden geçmiyordu (motor sondası, 2026-09-25,
TulparLang 3eee948):

| yol | belirti (yaz → geri sar → çöpla → oku) |
|---|---|
| `g += "COP"` (`AST_COMPOUND_ASSIGN`) | `"COPCOPCOP"` yerine `"0"`; ikinci karede `aot_string_concat_fast` içinde SEGV — dizginin `chars` işaretçisi çöpün baytları (`0x…504f4350` = "COP") |
| `D[] g; g = [];` (struct dizisi yeniden kurma) | `g[0].x` 0 / -1; ASan: `heap-use-after-free`, serbest bırakan `aot_arena_rewind_to` |
| `D[] g` global'ine düz atama | `is_global_var` onu **yerel** sayıyordu: Pass 0.1 struct dizisi global'ini küresel kapsama da kaydediyor, fonksiyon "kapsamda bulundu → yerel gölgeliyor" diyordu |
| üst düzey `str g = "a" + b;` checkpoint içinde | çöp (`"COPCOPCOPCOPCOP-0"`) |

Ve bir runtime deliği: `aot_persist` `OBJ_STRUCT_ARRAY`'i **olduğu gibi**
döndürüyordu, oysa `aot_sarr_new` başlığı bölgeye kaydediyor. Yani barrier
çalışsa bile (`push(kalici, yerel_dizi)` → `wb_persist_escape` →
`aot_persist`) "kalıcı" kopya aynı ölü tutamaçtı.

**Neden kimse görmedi:** `tests/autopersist.test.tpr` yazdıktan sonra
arenayı **çöplemeden** okuyordu. Serbest bırakılan bellek henüz ezilmemişse
sarkan işaretçi doğru veriyi okur — test yeşil, hiçbir şey ölçmüyor (1.
sınıf). Yeni kalıp: yaz → geri sar → **arena + malloc parçalarını yeniden
kullandıracak kadar ayır** → oku.

**Kural:** bir değişmezi (burada "global'e giden değer kalıcıdır") bir
çağrı sitesine satır içi yazma. Aynı hedefe yazan her yolu say
(`AST_ASSIGNMENT`, `AST_COMPOUND_ASSIGN`, `++/--`, eleman yazması, üst düzey
`VAR_DECL`, struct dizisi yeniden kurma) ve hepsini tek yardımcıdan geçir.
Artık `emit_global_store_barrier` o yardımcı; `build.sh suites`'in
`ap.isobj` IR bekçisi de onu ölçüyor.

**Kalıcılaştırma kuralı (bilinçli, iki giriş):**
- `aot_persist_global` (düz/bileşik atama): dizgi ve struct dizisi **yalnız
  geçiciyse** kopyalanır; dizi/json **her zaman** derin kopya (tarihsel anlam:
  `g = h; push(h, 1)` g'yi değiştirmez — yerellerde değiştirir; bu tutarsızlık
  bilinçli olarak korunuyor, değişecekse karar olarak).
- `aot_persist_escape` (üst düzey bildirim): yalnız geçiciyse kopya;
  bildirim eskiden de paylaşıyordu (`json b = a;`).

**Sızıntı — neden eski değer serbest bırakılamıyor (LEAK 3):** AOT yolu
okumada/saklamada referans saymıyor (`arc_release` hiç çağrılmıyor, bkz.
[[Concurrency]]). Kalıcılaştırılmış eski değere başka canlı referanslar
kalabiliyor: `str onceki = g;` (yerel), `push(gecmis, g)` (yazma bariyeri
kalıcı değeri kopyalamaz, **paylaştırır**), `h = g` (struct dizisi tutamacı),
fonksiyon argümanı/dönüşü. Üzerine yazarken eskisini `free` etmek bunların
hepsini sarkıtır. Ölçülen (Ryzen 7 9800X3D, Linux 7.2.7, 2026-09-25; 1M
atama, her biri kendi checkpoint'inde, VmHWM farkı 200k→1M / 800k):

| yük (kare başına) | önce | sonra |
|---|---:|---:|
| `g = "menu"` (kalıcı literal) | 79,9 B | **0** |
| `g = "skor: " + toString(i)` | 80,1 B | 80,1 B (kalan) |
| `g = {"a": i, "b": "x"}` (json) | 384,1 B | 384,2 B (kalan) |
| `g = []` + 2 push (`P[]` global'i) | 143,9 B **ve yanlış sonuç** (`len(g)` 0) | 240,1 B (kalan; başlık 96 + 8 kapasiteli veri 144) |
| kare-yerel `P[] y = []` + 2 push | 144,1 B | **0** (`region_free_one` artık `data`'yı da bırakıyor) |

Kalan sızıntıdan kaçınmanın yolu oyun kodunda: kare başına yeniden atamak
yerine init'te bir kez kurup yerinde güncellemek (alan yazması, `d[i].x = …`).

**Kapanış — KAPANDI (K129, 2026-09-27):** `aot_persist` `OBJ_CLOSURE`'u
olduğu gibi döndürüyordu. Başlık kalıcı malloc ama `env` dizisi checkpoint
içinde kurulduysa bölgede: kare içinde global'e konan lambda geri sarmadan
sonra yakaladığı değeri kaybediyordu (ölçüldü: `"yakalandi-71"` yerine
`"<object>"`; çöple doldurulunca "Dizi indeksi sınır dışında"). Çözüm
**kopya değil, yerinde kalıcılaştırma**: ortam bölge kümesinden çıkarılıyor
(geri sarma döngüsü `g_region_set.erase`'in dönüşüne bakıp onu atlıyor),
geçici yuva değerleri kalıcılaşıyor, üst ortam zinciri (yuva 0) yürünüyor.
Paylaşılan yakalama korunuyor (aynı çerçevenin kapanışları ve çerçevenin
kendisi aynı diziye bakmaya devam ediyor) ve döngü ziyaret kümesi
istemeden kırılıyor (ortam kümeden işlenmeden ÖNCE çıkıyor; ikinci ziyarette
`erase` 0). Kalıcı kaba konan kapanış için bariyer de değişti: bir DEĞER
olarak kapanış, ortamı geçiciyse geçicidir (`value_is_transient`).

Aynı turun yan dersi: bu kolu önce `obj_is_transient`'in içine koydum. O
fonksiyon her push/set'in KAP denetimi; GCC onu satır içi açmayı bıraktı ve
geçici diziye push 5.2 → 7.5 ns, kare ölçüsü 182 → 285 ns oldu. Değer
denetimi ayrı fonksiyonda (yalnız kalıcı kaba yazarken koşuyor), kap denetimi
eskisi gibi — ölçü tabana döndü. **Sıcak yardımcıya "küçük bir kol" eklemek
satır içi açma kararını değiştirebilir: önce/sonra ölçmeden birleştirme.**

Ayrı ve AÇIK: lambda içinden yakalanan bir kapanışı ÇAĞIRMAK (`u = (k) =>
t(k)`, `t` yakalanmış) checkpoint olmadan da "Hatalı parametre sayısı.
Beklenen: <çöp>" fırlatıyor (2026-09-27; codegen, `tests/` kapsamıyor).

**Tasarım gereği güvensiz:** kareler arasında yaşayan YEREL değişken (ör.
kare döngüsünün dışındaki bir `str son = …` ya da döngü taşıyan yerel)
bariyer görmez — yereller kalıcılaştırılmıyor. Kareyi aşacak değer global'e
ya da kalıcı bir kaba konmalı.

Nöbetçi: `tests/arena_kalicilik.test.tpr` (11 HATA + 4 NÖBET; düzeltmeden
önceki derleyiciyle 11 HATA'nın 11'i kırmızı; K129 ile +6 kapanış HATA'sı, eski runtime'la 6'sı da kırmızı).

## 7g. `call()` tümü-int fonksiyonu yanlış ABI ile çağırır — sessizce `null`

Tümü-int imzalı `func f(int x): int` yerel (i64) ABI'li hızlı yola giriyor:
kutulu `t_f` **üretilmiyor**, dışa açılan sembol çıplak `f` (ölçüldü 2026-09-25,
`nm`: `T tipli`, `T t_tipli2` …). `call("f", 7)` önce önbelleğe (kayıtlı değil),
sonra `dlsym("t_f")`'ye (yok), en son `dlsym("f")`'ye bakıyor ve **o bulunuyor**:
`i64 f(i64)` bir `void(VMValue*, VMValue*)` gibi çağrılıyor. Sonuç yuvası hiç
yazılmıyor, dönüş `null`; tanı yok, çıkış kodu 0:

```tulpar
func tipli(int x): int { return x * 3; }
print(tipli(7));          // 21
print(call("tipli", 7));  // null  — sessiz
```

`func f(int x)` (dönüş tipsiz) kutulu kalıyor ve `call()` ile doğru çalışıyor.
**Durum: açık** (düzeltilmedi). `aot_func_lookup` (gömen için C yüzü) bu yüzden
çıplak ada hiç düşmüyor — `tests/fonksiyon_arama.sh` çıplak sembolün var
olduğunu ve aramanın onu DÖNDÜRMEDİĞİNİ birlikte ölçüyor. Kalıcı çözüm ya
tümü-int fonksiyona da kutulu sarmalayıcı üretmek ya da `call()`'ın çıplak
ad yedeğini kaldırmak — ikincisinden önce o yedeğe bilerek dayanan bir
kullanım var mı ölçülmeli (bu turda bakılmadı).

## 7h. Windows'ta fiber içinde İLK dokunulan yıkıcılı `thread_local` — çökme başka yerde görünür

Async hata izi (K156, 2026-09-28) red kökenlerini `thread_local
std::vector<ObjPromise*>`'de tutuyordu. İlk `push_back` bir coroutine'in —
Windows'ta bir **fiber**'ın — `catch` yolunda oluyordu. Linux (ucontext / el
yazımı geçiş) ve macOS yeşil; Windows CI'da async paketi **3 koşumda 3 kez**
çöktü, her seferinde FARKLI yerde (bir koşumda `unutulan.tpr`, ötekilerde
"reject re-raises on await"). Yerleştirilen VEH izi (vectored exception
handler: kod, adres, son işaretçi, geri izleme): `c0000005` okuma yığının
TABANININ ötesinde + `c00000fd` yığın taşması, `longjmp`'ın SEH geri
sarımında (ntdll); `g_current` ana yığındayken dolu — yani durum bozuk.

Kaplar `thread_local` **işaretçinin** arkasına (yığında, trivially
destructible) alınınca Windows yeşil (iki bağımsız koşum). Mekanizma
**çıkarım, ölçülmedi**: MinGW'de yıkıcılı bir `thread_local`'ın yıkıcı kaydı
ilk erişimin olduğu fiber'a bağlanıyor ve `DeleteFiber`'da koşuyor — kap,
thread hâlâ kullanırken yıkılıyor, sonraki yazma serbest belleğe gidiyor.

**Neden sinsi:** hata ilk erişimde değil, fiber silindikten SONRA ve alakasız
bir yolda (longjmp geri sarımı) patlıyor; bisect'te (#389/#390 taslakları) K112
ve K233 dalları temiz, K156 kirliydi — yani kusurlu satır "koken listesine
push" gibi masum görünüyordu.

**Kural:** `runtime/tulpar_async.cpp`'de coroutine içinden dokunulabilen
yıkıcılı `thread_local` NESNE yok; thread başına durum `SchedState`'te,
`thread_local SchedState *` arkasında. Coroutine içinde ilk kez dokunulabilecek
her yeni kap oraya girer. (Tek istisna `StackPool`: yalnız zamanlayıcı
bağlamında — `resume()` — dokunuluyor ve Windows fiber yolunda hiç derlenmiyor.)

## 7i. `try` gövdesinde değişip fırlatılan YEREL eski değerine döner (setjmp)

**DÜZELTİLDİ 2026-10-01** (bulundu aynı gün, üst düzey main-yereli işinde).
`try` → `setjmp`, `throw` → `longjmp`. C'deki gibi: `setjmp` ile `longjmp`
arasında değişen volatile OLMAYAN yerel `longjmp`'tan sonra **belirsiz**;
pratikte `setjmp` anındaki değer:

```tulpar
func f(): int {
    int k = 0;
    try { k = 5; throw "x"; } catch (e) { }
    return k;          // 0 döndürüyordu, 5 değil (eski ve yeni derleyici)
}
```

Döngüdeki sayaç da aynıydı (`for` içinde `k = k + 1; if (...) throw` → 0).
**Mekanizma (IR'da görüldü):** `setjmp` bildirimi `returns_twice` taşıyor —
ama bu yalnız birkaç makine düzeyi geçişi frenliyor. SROA/mem2reg alloca'yı
yine yazmaca alıyor; `throw`dan önceki saklamanın yolu `unreachable`a çıktığı
için ölü saklama sayılıp siliniyor, `catch` tarafı `setjmp` anındaki değeri
görüyor. Fonksiyonun tamamı sabite katlanabiliyor (`f` → `ret 0`).

**Sinsi tarafı:** derleme uyarısı yok, sonuç "makul" bir sayı (başlangıç
değeri). `catch` içinde YAZILAN yerel doğruydu (longjmp'tan sonra yazılıyor).
Global'de (bellekte) sorun yoktu — o yüzden #431'in main-yereli terfisi üst
düzey `try` adlarını global bırakıyordu (kısıt düzeltmeyle kalktı).

**Düzeltme** (`llvm_backend.cpp`, `try_volatile_finalize`): clang'ın C
programcısından istediği şeyin aynısı, derleyici tarafından. Try gövdesi
blokları kodlama anında kaydediliyor; modül bitince gövdede YAZILIP gövdenin
DIŞINDA da kullanılan alloca'ların bütün yükleme/saklamaları `volatile`,
mem* özleri volatile bayraklı, alloca'yı alan çağrı `noinline` (satır içi
açılan çağrının saklaması volatile olmazdı — struct sonuç yuvası). Gövdede
doğup gövdede ölen yerel (try içindeki `for` sayacı) etkilenmiyor.
Değerlendirilen alternatif — alloca'yı bir kez kaçırmak (adresini bir
global'e yazmak; bütün çağrılar bariyer olur, çağrısız döngüde yazmaç serbest)
— ölçüldü ve daha yavaştı (try mikro ölçümleri 207/272 ms yerine 244/311 ms).

**Kapılar:** `tests/try_yerel.test.tpr` (13 anlam testi: iç içe, döngüde
try, int/float/str/bool/struct/dizi, finally, çağrılan fonksiyonda throw,
tümü-int imza, öz-yineleme, lambda; eski derleyiciyle 0/13) ve
`tests/try_yerel.sh` (IR: yalnız gerekli yerel volatile; pozitif kontrol
`TULPAR_NO_TRY_VOLATILE=1` → hata geri geliyor). `tests/main_yerel.sh` üst
düzey yolu sınıyor.

## 6ş. Döngü sınırı `n` mi `len(a)` mı — aynı iş, 3,5 kat fark

40M elemanlık lineer okuma:

```tulpar
for (int j = 0; j < len(a); j = j + 1) { t = t + a[j]; }   //  5 ms
for (int j = 0; j < n;      j = j + 1) { t = t + a[j]; }   // 18 ms
```

Aynı çıktı, aynı eleman sayısı, **3,5 kat**. Sınır diziye bağlandığında
derleyici indeksin sınır içinde olduğunu kanıtlıyor ve eleman başına sınır
denetimini düşürüyor ("kanıtlı erişim"; `./build.sh suites` bunu *"dizi
elemani 32-bit (kanitli erisim i32)"* satırıyla kilitliyor). `n` yazıldığında
kanıt kurulamıyor — `n` çalışma zamanında değişmiş olabilir.

**Ölçüm tuzağı:** `n` ile yazılmış bir kıyas, dili değil **yazım şeklini**
ölçer ve Tulpar'ı 3,5 kat yavaş gösterir. 2026-09-11 denetiminde dört
erişim şekli önce böyle ölçüldü ve `FINDINGS` tablosuyla uyuşmadı; düzenek
suçluydu, iddia değil. Deponun kendi kıyası doğru deyimi kullanıyor
(`benchmarks/fair/arrayiter.tpr`).

**Dil tarafı:** bu bir kusur değil, kanıt yolunun sınırı. Ama kullanıcıya
görünmez — `n` yazmak doğal. Hızlı yol tutulmadığında uyarmak
([[#6i. Hızlı yol ile yavaş yol AYNI şeyi yapmalı — yoksa dil kendiyle
çelişir]]) açık bir iş kalemi.

Nöbetçi: `benchmarks/fair/shapes.py` — dört erişim şekli, C tabanıyla,
çıktı mutabakatlı; "en pahalı şekil oku-yaz" sıralamasını kilitliyor
(S11 kararının dayanağı).

## 7i. Sıcak döngü bayt bayt aynı, program %2 yavaş — hizalama, kod değil

> **Not:** bu, iki ayrı "7i"nin İKİNCİSİ (ilki yukarıda: `try` gövdesinde
> değişen yerel, setjmp). Numara değiştirilmedi — commit ve kaynak
> yorumlarındaki "Tuzaklar 7i" atıfları kırılmasın. Atıfta hangisi
> kastedildiği başlıktan anlaşılır: "hizalama" ya da "setjmp".

Float dizi PR'ı (2026-10-01) elekte (`sieve`, 5M) tutarlı bir gerileme
gösterdi: 40 tur dönüşümlü A/B, taban **7,56** → yeni **7,69** ms (en iyi),
ortanca 7,69 → 7,86. Değişiklik eleğin döngüsüne dokunmuyordu; `objdump` iki
ikilinin iç ve dış döngüsünü **komut komut aynı** gösterdi, yalnız adresler
16 bayt kaymıştı (soğuk yazma yolundaki yeni dal). Ayrıştırma:

| ikili | iç döngü adresi (mod 64) | ms (en iyi) |
|---|---|---|
| taban | 0x10 | 7,54–7,61 |
| taban + 2 satır önek | 0x00 | 7,48 |
| yeni | **0x20** | 7,69–7,76 |
| yeni + 2 satır önek | **0x20** | 7,65 |
| yeni + 1 satır önek | 0x30 | 7,57 (taban 7,60) |
| yeni + farklı önek | 0x10 | 7,53 (taban 7,56) |
| taban derleyici + YENİ runtime arşivi | 0x10 | 7,58 (taban 7,54) |

Yani "gerileme" iç döngünün 64 baytlık çizgide 0x20'ye düşmesi; aynı derleyici
kaynağın önüne bir satır eklenince farkı sıfırlıyor, runtime değişikliği
tek başına etkisiz. **Kural:** %1–3'lük bir farkı "gerileme" diye yazmadan önce
(1) sıcak döngünün makine kodunu iki ikilide karşılaştır, (2) aynı derleyiciyle
kaynağa zararsız bir önek koyup hizalamayı kaydır. Kod aynı ve fark hizalamayla
gelip gidiyorsa ölçülen şey derleyici değil yerleşimdir — ve ters yönde de
geçerli: hizalama şansıyla gelen %2 "kazanç" da kazanç değildir.

## 7j. `assert_eq_str(dizi, dizi)` hiçbir şey ölçmüyordu — `toString(<dizi>)` hep `<object>`

> **Düzeltildi (2026-10-02).** `toString`, `print` ve `"..." + x`
> birleştirmesi artık TEK bir biçimleyiciden geçiyor
> (`runtime_bindings.cpp`, `aot_value_repr`) ve kabın İÇERİĞİNİ yazıyor:
> dizi `[1, 2.5, "a", true, null]` (kap içindeki dizgi tırnaklı ve kaçışlı,
> sayı `print(<sayı>)` ile aynı), json nesnesi `{"k": [1, 2]}`, struct
> dizisi `[P { x: 1, y: 2.5 }]` (`print(<struct>)` biçimi), tuple
> `(3, 1.5)`, kendini içeren kap `[1, [...]]`. Yani `assert_eq_str(a, b)`
> iki diziyi artık gerçekten karşılaştırıyor. Kırmızıya dönen eski test
> çıkmadı: `assert_eq_str`e kap giren çağrılar sayıldı (2026-10-02, bütün
> paketler, geçici sayaçla) ve yeni testler dışında hepsi `toJson` dizgisiydi
> — kör karşılaştırmalar (`int_golge`, `float_dizi`) zaten eleman eleman
> karşılaştırmaya çevrilmişti. Kapılar: `tests/deger_metni.test.tpr` (toString,
> taban derleyicide 10/10 kırmızı) ve `tests/deger_metni.sh` (print, süreç
> dışından; taban derleyicide 17 maddenin 15'i kırmızı). Aşağıdaki kural
> yine geçerli: bir eşitlik yardımcısını bir kez bilerek FARKLI girdiyle
> kırmızıya çevir.
>
> **İkinci tur (2026-10-02): TEK KURAL.** Bir değerin metni, onu nerede
> görürsen gör, `print(<o değer>)`in metni. Struct ALANI, tuple elemanı,
> kap elemanı dahil: float en kısa geri dönen gösterim
> (`aot_format_float`), bool `true/false`, int ondalık. İlk turda struct
> alanı eski biçimde kalmıştı — float `%g` (6 anlamlı hane), bool `0/1` —
> ve `print(p)` "y: 0.3" derken `print(p.y)` `0.30000000000000004`
> basıyordu; struct, tuttuğundan BAŞKA bir sayı gösteriyordu (tekil float'ın
> 2026-09-05'te düzeltilen hatasının aynısı). Kuralın ayrıntıları:
> - **f32 alan okunduğu double ile** yazılır: `f32 a = 0.1` →
>   `0.10000000149011612`. Tulpar'da f32 skaler yok; `q.a` okununca zaten
>   bu double ve `q.a == 0.1` false. Struct metni "0.1" deseydi program
>   gördüğünden başka bir şey gösterirdi.
> - **Üç struct metin yolu tek fonksiyona indi** (`repr_struct_slots`):
>   `print(p)` (eskiden codegen alan başına `printf` üretiyordu —
>   `aot_struct_print`), `toString(p)` (`aot_struct_format`), struct dizisi
>   elemanı. `"..." + p`, `t"{p}"` ve `sb_append(sb, p)` struct'ı
>   kutulayıp json nesnesi gibi `{"x": 1, ...}` yazıyordu — artık
>   `toString(p)` metni.
> - **NaN / sonsuz platformdan bağımsız:** `nan` (işaretsiz), `inf`,
>   `-inf`. Eskiden `printf`e kalıyordu: x86_64'te çalışma anında `0.0/0.0`
>   İŞARET BİTLİ NaN üretir (glibc `-nan`), AArch64'te işaretsiz (`nan`),
>   MSVCRT `-nan(ind)` / `1.#INF` — aynı program Linux'ta `-nan`, macOS'ta
>   `nan` basıyordu. `-0.0` `-0` kalır (işaret bir bilgi).
> - **JSON ayrı sözleşme:** `toJson` NaN/sonsuzu `null` yazar (RFC 8259'da
>   yoklar; JS'nin `JSON.stringify`ı gibi). Eskiden `[-nan,inf]` — geçersiz
>   JSON. Bool zaten `true/false`, float aynı en kısa gösterim.
> - **Kutulu struct (dinamik dizideki `[p]`, `str` alanlı struct) de
>   `P { x: 1 }` yazılır** (2026-10-02, üçüncü tur; ilk iki turda `{"x": 1}`
>   idi — kutulanınca tip adı taşınmıyordu). Ad, `Obj` başlığının
>   kullanılmayan dolgu baytında (`Obj::struct_tag`, 1..255 → runtime
>   tablosu): nesne başına **0 bayt**. Ölçülen alternatif (ObjObject'e
>   `const char *` alan): 2M kutulu struct'ta RSS 707 → 739 MB (+%4,4;
>   malloc 48 → 64 B'lik parça), bu yüzden seçilmedi. Etiket yalnız TAZE
>   nesneye yazılır (kutulama, `S s = {...}`, `S s;`, `return {...}`) —
>   `S t = j;` paylaşılan json'u yeniden adlandırmaz. JSON (`toJson`) adı
>   taşımaz. **Tuzak:** o bayt eskiden hiç yazılmıyordu ve arena geri
>   sarmadan sonra SIFIR DEĞİL — ObjObject kuran her yol onu sıfırlamalı
>   (kopyalayan taşır). `tests/kutulu_struct_adi.test.tpr` "arena artığı"
>   testi arenayı 0x01 ile doldurup `fromJson` ile nesne kurduruyor;
>   `parse_json_object`'teki sıfırlama silinince `{"b": P { c: 2 }}` basıp
>   kırmızı (ölçüldü).
> - Hata ayıklayıcı (`tools/gdb/tulpar_printers.py`, DAP) aynı kuralı Python'da
>   tekrarlıyor (`fmt_float`, `aot_format_float`'ın birebir kopyası): eskiden
>   `f = 1.0` (program `1`), `null` için `void`, kutusuz `float[]` için bit
>   deseni int gösteriyordu.
> Yan bulgu (aynı turda): parser float literalini `std::stod` ile okuyordu;
> stod ERANGE'de atıyor, yakalayıcı 0.0 yazıyordu — `1e400` ve `5e-324`
> SIFIR'dı. Artık `strtod` (`inf` / alt normal). Kapılar genişledi:
> `tests/deger_metni.sh` 37 madde (6d0dc633 derleyicisinde 17'si kırmızı,
> Linux x86_64'te `-nan` dahil), `tests/deger_metni.test.tpr` 14 test (6'sı
> kırmızı). Bu turda değişen eski testler: `f32_alan`, `repr_c`,
> `struct_native`, `deger_metni` (bool alan `0/1` → `true/false`).

`lib/test.tpr`'deki `assert_eq_str` iki tarafı `toString` ile dizgiye çevirip
karşılaştırıyor. Dizide bu çeviri İÇERİK üretmiyordu: `int[]`, `float[]`,
`array` ve `json` dizisi için `toString` **`<object>`** döndürüyordu (`print`
de `<array>` basıyordu; ölçüldü 2026-10-01). Yani iki dizi — içerikleri ne
olursa olsun — her zaman "eşit"ti.

Nasıl görüldü: int dizi döngü sürümünün testi (`tests/int_golge.test.tpr`)
matmul'ü bir ikizle `assert_eq_str(c, kc)` ile karşılaştırıyordu. Deopt
(i32'ye sığmayan yazmada genel sürüme geçiş) **sabote edilmiş** derleyiciyle
paket YEŞİL kaldı; aynı programın çıktısını süreç dışından karşılaştıran
`tests/int_golge.sh` ise kırmızıydı. `print(c[80])` ile `print(kc[80])`
farklı, `toString(c) == toString(kc)` `true`.

Etki: dizi karşılaştırması bu yardımcıyla yapılan her test bir şey ölçmüyor
— `tests/float_dizi.test.tpr` dahil (matmul, push/remove_at, nbody biçimi,
takma ad senaryolarının dizi karşılaştırmaları). **Kural:** diziyi eleman
eleman karşılaştır (`int_golge.test.tpr`'deki `ayni_dizi`); bir eşitlik
yardımcısı yazınca bir kez bilerek FARKLI iki girdiyle kırmızıya döndüğünü
gör (Tuzaklar 7a'nın aynısı: testin kendisi yanlışsa güvenle yanlış sonuç).

## 7k. Yakalama analizi yalnız TANIMLAYICIYA bakıyordu — çağrı adı yakalanmadı, kodgen başka fonksiyonun alloca'sını okudu

`func t() { var f = yap(10); var g = (y) => f(y) * 2; print(g(1)); }` →
SIGSEGV ya da `Hatali parametre sayisi. Beklenen: <çöp>` (ölçüldü
2026-10-02). `collect_free_variables` (`llvm_backend.cpp`) serbest adları
yalnız `AST_IDENTIFIER` düğümlerinden topluyordu; `f(y)` ise adı
`AST_FUNCTION_CALL.name`'de taşıyan bir **çağrı**. `f` yakalanmadı, ama
çağrı kodgeni `get_local_var("f")` ile yereli aradı — ve lambdanın kapsam
zinciri dış fonksiyonun kapsamına **uzandığı** için bulduğu şey dış
fonksiyonun alloca'sıydı. Başka bir LLVM fonksiyonunun yığın yuvası, lambda
koşarken çoktan çöp.

Üst düzeyde sorun yoktu (`f` gerçek bir global, yakalama gerekmiyor); bu
yüzden mevcut kapanış testlerinin hepsi yeşildi — hepsi ya tanımlayıcı
okuyordu ya üst düzeydeydi. **Kural:** ad toplayan bir AST gezgini yazarken
adın taşındığı **bütün** düğüm türlerini say (`AST_IDENTIFIER`,
çağrı adı, …); ve kapsam zinciri fonksiyon sınırını aşıyorsa "bulundu"
"bu fonksiyonda geçerli" demek değil. Kapı:
`tests/kapanis_cagri_yakalama.test.tpr` (eski derleyicide süreç çöküyor).

## 7l. macOS: çalıştırılmış ikilinin YERİNDE üzerine yazılması — belirlenimsiz `Killed: 9`

macOS CI "Package TameEngine" adımında `./tulpar build` 3 ms içinde `Killed: 9`
ile düştü; aynı ağaç yeniden koşturulunca yeşil (2026-10-02). Adım
`cp build/tulpar tulpar` yapıyordu — hedef vardı, çünkü bir önceki adım
("Language suites") aynı dosyayı koymuş ve **yüzlerce kez çalıştırmıştı**.
`cp` var olan hedefi `O_TRUNC` ile açar: **aynı inode**, yeni içerik. macOS
çekirdeği çalıştırılmış bir Mach-O'nun kod imzası durumunu vnode'da önbellekler;
içerik değişince imza geçersiz sayılır ve bir sonraki `exec` SIGKILL alır
(Go #42684 ile aynı sınıf — Go'nun linker'ı da bu yüzden geçici ada yazıp
`rename` eder). Belirlenimsizliğin kaynağı vnode'un önbellekte kalıp
kalmaması (bellek basıncı): bir koşumda ölür, ötekinde geçer. Linux'ta aynı
`cp` zararsızdır, o yüzden Linux'ta geliştirip macOS'ta görmek kolay.

**Kural:** çalıştırılmış/çalıştırılabilecek bir ikiliyi kopyalarken hedefi önce
sil (`rm -f h && cp k h`) ya da geçici ada yazıp `mv` et — ikisi de yeni inode.
`build.yml`deki her kopya ve `build.sh`in `cp tulpar ../tulpar`ı böyle.
macOS işindeki "Yerinde kopya olcumu" adımı mekanizmayı `stat -f %i` ile
kanıtlar (yerinde `cp` inode'u korur, `mv` değiştirir; yeni inode'lu kopya
kesin koşar) ve yerinde kopyanın koşum sonucunu özete yazar — iddia etmez.
İlk ölçüm (PR #463, 2026-10-05): yerinde `cp` inode 2972936 → 2972936 (aynı),
o koşumda sonraki exec rc=0 (öldürülmedi — belirlenimsiz olduğu için beklenen);
`mv` ile 2972936 → 2972938, rc=0.
`tulpar update`in `atomic_replace`i zaten `rename` kullanıyor; sorun yalnız
betiklerdeki elle `cp`lerdeydi.

## 7m. "Sürücü taşınabilir" ≠ "sürücünün ÜRETTİĞİ taşınabilir"

#462 `tulpar-macos-universal`ı Homebrew'suz açılır yaptı ve
`tools/dinamik_bag_denetle.sh` ile kilitledi. Ama `tulpar build`in link satırı
`-L/opt/homebrew/opt/openssl@3/lib -lssl -lcrypto` taşıyordu ve ld64 aynı
dizinde `.dylib`i `.a`ya **tercih eder**: üretilen her kullanıcı ikilisi
`libssl.3.dylib`e bağlıydı; openssl@3 olmayan Mac'te ise `-L` eklenmiyor ve
link `ld: library 'ssl' not found` ile düşüyordu. Sürücü kapısı yeşilken
kullanıcıya görünen ürün bozuktu, çünkü kapı yalnız sürücüye bakıyordu.

**Kural:** bir derleyicinin taşınabilirliğini ölçerken **çıktısını** da ölç —
derle, linkle, çalıştır, çıktının bağımlılıklarını denetle; bağımlılık
sağlayıcısı (Homebrew) **görünürken** de ölç, çünkü tuzak orada (dylib
tercihi). `tests/kullanici_ikili_bag.sh` bunu yapar; pozitif kontrolü geçici
dizindeki bir kitaplığa bağlanan ikilinin kırmızı görülmesi. Düzeltme: OpenSSL
statik arşivleri `libtulpar_runtime.a`nın içinde (`libtool -static`,
`TULPAR_TLS_IN_RUNTIME`) — link satırında `-lssl` hiç yok, tercih edilecek
dylib de yok.

Aynı ölçüm İKİNCİ bir bağ gösterdi, kapı yazılmadan kimsenin aklında değildi:
CI'da `brew link llvm@18` yapıldığı için PATH'teki `clang++` Homebrew'unkiydi
ve ürettiği ikili `/opt/homebrew/opt/llvm@18/lib/libunwind.1.dylib`e de
bağlanıyordu. Bağımlılık yalnız kitaplıktan değil **link sürücüsünden** de
gelir. macOS'ta varsayılan sürücü artık `/usr/bin/clang++` (Apple);
`TULPAR_CC` ezer.

## 7n. Önbellek anahtarı bir girdiyi görmüyorsa ölçüm yalan söyler

`tulpar build`in önbelleği mtime'a bakıyordu: çıktı kaynaktan, yerel
import'lardan, eklenti dosyalarından ve sürücüden yeniyse "Cache hit". Bir
ajan bir sabotajı ölçerken `TULPAR_NO_FVER=1` açtı, önbellek ESKİ ikiliyi
döndürdü ve sabotaj "yakalanmadı" yerine **yeşil** göründü (2026-10-05).
Tekrarlandı: aynı çıktıya `TULPAR_NO_FVER=1` ile ikinci `build` "Cache hit"
dedi, ikili özeti `fc76f8ac…` iki kipte de; taze `TULPAR_NO_FVER=1` derlemesi
`24dabaa2…` (IR'de `fv.el` 4 → 0). Paket-yerel kardeş import
(`tulpar_modules/paket/ic.tpr`) değişince de "Cache hit" ve eski çıktı (100,
doğrusu 200). Depodaki ~20 A/B kapısı (`tests/*.sh`) bu yüzden
`TULPAR_AOT_NOCACHE=1`i **hatırlamak zorundaydı**; unutan kapı ölçtüğü
anahtarın iki kolunda aynı ikiliyi koştururdu — [[Tuzaklar#1]] sınıfı,
ama kaynağı test değil araç.

Belirti sinsi: bayat isabet hiçbir uyarı basmaz, yeni kod "işe yaramamış"
görünür ve hata yanlış yerde aranır. Mtime "girdi değişti mi?" sorusunun
yalnız bir kısmını cevaplar: ortam değişkenini, runtime arşivini, araç
zincirini, `touch -r` ile geri alınmış içeriği ve çözüm kuralının seçtiği
dosyanın KENDİSİNİ (hangi aday kazandı) görmez.

**Kural:** önbellek anahtarı çıktıyı belirleyen HER girdinin içerik özeti
olmalı ve şüphede **güvenli yöne** yanılmalı: fazladan girdi gereksiz ıska
(ucuz), eksik girdi bayat ikili (pahalı, sessiz). Somut olarak
(`src/aot/aot_cache.hpp`): derleyicinin görebileceği her `TULPAR_*` anahtarda;
dışarıda kalan yalnız açıkça listelenmiş sınıflar (`aot_cache_env.inc`) ve
onlar için bir kapı (`tests/onbellek_anahtari_kapisi.py`: listedeki bir ad
derleyici tarafında okunursa kırmızı). Çözüm kuralı iki yerde yaşıyorsa
(kodgen + önbellek tarayıcısı) ikinciye güvenme: kodgen okuduğu her dosyayı
bildirsin (`note_input`), anahtarda olmayan bir okuma sonucu önbelleğe
YAZDIRMASIN — kural ayrışırsa bedel bayat ikili değil ıska olur. Ve
mekanizmanın pozitif kontrolü: tarama kasıtlı atlanınca
(`TULPAR_CACHE_SINAMA=tarama-yok`) öz denetim gerçekten devreye giriyor mu
(`tests/onbellek.sh`).

## 7o. Aynı IR, FARKLI makine kodu — kod üretimini bölmek "zararsız" değil

Bölümlü (paralel) nesne üretimi (`src/aot/llvm_bolum.cpp`, 2026-10-05) "IR'a
dokunmuyoruz, yalnız nesneyi parçalara ayırıyoruz" fikriyle başladı ve testlerin
hepsi her adımda YEŞİLDİ. Yine de üç ayrı mekanizma makine kodunu sessizce
değiştiriyordu; üçünü de yalnız **tek nesne ile bölümlü ikiliyi karşılaştıran**
kapı (`tests/bolumlu_emit.sh`) gösterdi:

1. **Kullanım listesi (use-list) sırası.** Bitcode'a yazıp okumak IR'ı korur ama
   değerlerin kullanım SIRASINI korumaz; kod üretiminin bazı kararları o sıraya
   bakıyor. `ShouldPreserveUseListOrder` olmadan `tests/loop_versioning.test.tpr`
   ikilisinin `.text`'i 64 bayt kısa çıktı (kayma yüzünden ~52 bin komut satırı
   farklı); korununca bayt bayt aynı. Bedeli ~4 ms.
2. **`dso_local`: tanım ile bildirim aynı sınıflandırılmaz** (TargetMachine::
   shouldAssumeDSOLocal). ELF'te yalnız açık bayrak sayılır — bildirimi elle
   `dso_local` yapmak erişimi GOTPCREL'den mutlak adrese çevirir (nbody `.text`
   428 komut KISALDI: "daha hızlı" görünen ama tek nesneyle aynı olmayan kod).
   Mach-O ve COFF'ta tersi: güçlü tanım yerel, bildirim değil — işaretlenmezse
   öbür bölümlerden erişim GOT (`adrp+ldr`) / `.refptr` dolaylılığına döner
   (arm64'te +127, MinGW'de +125 komut). Kural nesne biçimine göre.
3. **Ölü sabit kullanıcıları.** `setInitializer(nullptr)` eski ilklendirici
   sabiti yok etmez; sabit bağlamda yaşar ve gösterdiği globali "kullanılıyor"
   tutar (motor örneği: `@sarr.names` → `@sarr.fn`). `removeDeadConstantUsers()`.
   Buna yakın: kullanılmayan GİZLİ bildirim bile nesneye `.hidden` yazdırır ve
   tipsiz (NOTYPE) bir tanımsız sembol bırakır — değişken TLS ise ld.bfd "TLS
   reference mismatches non-TLS reference" der.

**Kural:** "çalışma hızını değiştirmez" diyen bir derleyici dönüşümü, testlerin
yeşil olmasıyla değil **son makine kodunun karşılaştırılmasıyla** kanıtlanır:
her fonksiyon aynı adreste mi, komut akışı aynı mı, veri aynı mı. Yerelde
kurulamayan hedefler (Mach-O, COFF) için de nesne düzeyinde ölç: aynı `.ll`'i
`TargetMachine` ile o hedefe tek nesne ve bölümlü yaz, fonksiyon fonksiyon
karşılaştır (2026-10-05 böyle yapıldı; madde 2'nin Mach-O/COFF yarısını yalnız
bu ölçüm gösterdi). Kalan tek fark fonksiyonlar arası hizalama DOLGUSU: bölüm
sınırında NOP'u birleştirici değil linker yazıyor — adresler aynı, yürütülmeyen
baytlar farklı (Tuzaklar 7i'nin tersi: burada yerleşim aynı, dolgu baytı değil).

## 7p. MSYS2'de `kill` yerel `.exe`'nin "ağacını" bayat ebeveyn PID'iyle kuruyor

Windows CI "Ornekler" adımı bir kez `Process completed with exit code 3840` ile
kesildi (PR #470, iş 111891244750; yeniden koşunca geçti). İki bilgi parçası:

1. **3840'ı çöz.** Cygwin/MSYS2 süreci normal çıkınca Cygwin-dışı ebeveyn kodun
   kendisini görür; **sinyalle ölünce `sinyal << 8`** (msys2-runtime
   `pinfo::exit` durum baytlarını çeviriyor). 0x0F00 → sinyal 15: adımın dış
   kabuğu SIGTERM ile öldü — test başarısızlığı değil. `tools/win_sinyal_kodu.ps1`
   bunu her koşumda ölçüyor (`exit 3` → 3, `kill -TERM $$` → 3840).
2. **Göndereni bul.** Adımda SIGTERM gönderen tek yer `build.sh`'in sunucu
   smoke'unu durduran `kill -TERM`. Yerel (Cygwin olmayan) bir `.exe`'ye giden
   sinyal onu başlatan saplamada `exit_process_tree()`'ye düşer
   (`winsup/cygwin/include/cygwin/exit_process.h`): "çocuklar" Windows'un
   `th32ParentProcessID` alanından toplanır, MSYS2 süreci olan ve kendi grubunun
   lideri olan çocuğa `kill(pid, sig)` gider. Alan sürecin YARATILDIĞI andaki
   ebeveyn PID'idir; ebeveyn ölünce PID yeniden kullanılabilir ve kod yaratılma
   zamanını karşılaştırmıyor. Ebeveyni ölmüş HERHANGİ bir süreç o PID'i yeniden
   almış smoke ikilisinin "çocuğu" sayılır ve yürüyüş onun altına iner: yoldaki
   MSYS2 grup lideri SIGTERM, yerel süreç `TerminateProcess` yer. Yetim kalan
   süreçlerden biri tam o anda smoke'ta olan `wings_features_api` idi.
3. **Önkoşulu ölç.** `tools/win_ebeveyn_izi.sh` (Ornekler adımında her koşum):
   dış kabuğun kendi ebeveyni canlı (`cmd.exe`), ama zincir `Runner.Worker ←
   Runner.Listener ← … ← wininit.exe ← 724 ÖLÜ, PID başka bir süreçte` diye
   bitiyor — PID 724'ü alan bir smoke ikilisine `kill` bütün runner ağacını
   "çocuk" sayar. `timeout` süreçleri de grup lideri ve ebeveynleri ölü
   (PR #473 CI, 2026-10-06). İlk tahmin "dış kabuğun ebeveyni bayat" idi;
   ölçüm onu yalanladı, zincirin üst ucu doğruladı.

**Kural:** MSYS2'de yerel bir Windows sürecini durdururken `kill` yerine Windows
PID'iyle (`/proc/<pid>/winpid`) `taskkill /F` — `/T` YOK, ağaç yürüyüşü yok
(`build.sh` `smoke_durdur`; görüntü adı eşleşmezse eski yola dönüp `[tani]`
basar). Belirlenimsiz bir CI kesintisinde önce çıkış kodunu platformun
kodlamasıyla çöz: "3840" bir test kodu değil, bir sinyaldi.

## 7q. "Değilse 64-bit" dalı — yeni bir depo işareti eski kodda tamsayı okunur

Kutusuz dizinin `idata`'sı önce yalnız tamsayıydı; `ARR_ELEM_F64` (2026-10-01)
ve `ARR_ELEM_STR` (2026-10-06, `split`'in `ObjString *` tablosu) eklendi. Kod
tabanındaki okuyucuların çoğu şu kalıptaydı:

```c
if (eb == 32) i32 ... else if (eb == ARR_ELEM_F64) double ... else i64
```

ve tamsayı sınavı `eb != ARR_ELEM_F64` idi. Dördüncü bir işaret bu kalıbın
SON dalına düşer: dizgi işaretçisi tamsayı olarak okunur, yazılır, döndürülür
— hiçbir şey çökmez, değerler `140566780551184` olur. Ölçüldü: dizgi deposunda
`push(<int>)`, codegen'in bekçili yazması, şekil doldurma (döngü sürümü) ve
`pop` dört ayrı yerden bunu yapıyordu (`tests/dizgi_dizisi_deposu.test.tpr`
sabotajları).

**Kural:** (1) Kutusuz okuma TEK yerde (`arr_unboxed_get`, vm.hpp) — yeni bir
işaret oraya ve `arr_debox`'a eklenir; yerinde `?:` zinciri yazma. (2)
"Tamsayı mı" sınavı NEGATİF olarak yazılmaz (`!= F64`); işaretler tamsayı
için POZİTİF (32/64), geri kalan her şey negatif: `eb > 0`. (3) Yeni depo
türü eklenince `elem_bits`/`idata` geçen HER satırı oku (runtime + codegen
GEP'leri `objp, 5/6`) ve "son dal" varsayanı say — sayı küçük çıkar, ama
birini atlamak sessizdir.

İlgili A/B tuzağı: taban derleyiciyi depo içinden koşmak eski codegen'i yeni
`./build-linux/libtulpar_runtime.a` ile bağlar (arşiv exe dizinindekinden
yeniyse önce aranıyor) — eski codegen yeni depoyu okuyamaz ve "taban
derleyicide de kırmızı" görünür. Taban ölçümü repo dışında, kendi arşiviyle.

## 7r. Hızlı yol 64-bit karşılaştırır, yavaş yol `(int)` keser — `a[2^32 + 1]` sessizce `a[1]`

Bulunuşu (2026-10-06): şekil önbelleği işinde okuma yavaş yolunun anlamına
bakılırken. Satır içi dizi erişimi indeksi `i <u count` ile **64 bitte**
sınıyor; tutmazsa `vm_get_element`e düşüyor. O da `vm_array_get(arr,
(int)AS_INT(index))` yazıyordu: 4294967297 → 1. Sonuç: sınır dışı hatası
YERİNE başka bir elemana erişim — okuma `a[1]`i döndürüyor, YAZMA `a[1]`i
değiştiriyordu (ölçüldü: `int[] a = [7, 8, 9]; a[4294967297] = 5;` →
`a[1] == 5`, hata yok). Aynı kesme dizgi indeksinde (`s[2^32]` → `s[0]`),
`ord`, `substring` ve `arena_restore/drop` tutamacında vardı. Hiçbir test
yakalamıyordu: sınır dışı testleri hep KÜÇÜK indeksle (`a[5]`, `a[-1]`)
yazılmıştı ve onlar kesmeden zarar görmüyor.

**Kural:** (1) İki yollu bir işlemde (satır içi hızlı + runtime yavaş) iki yol
aynı TİP genişliğinde karar vermeli — biri 64, öteki 32 bitte karar veriyorsa
fark tam sınırın ötesinde, testlerin bakmadığı yerde. (2) 64-bit değeri
indekse indirmek KESMEYLE değil DOYURMAYLA (`idx_doyur`, runtime_bindings.cpp):
uzunluklar ≤ INT32_MAX olduğu için doyurulmuş değer her sınır sınavında gerçek
değerle aynı sonucu verir. (3) Sınır dışı testine 2^32 + k ve −2^32 + k
ekle — `tests/dizi_indeksi_64.test.tpr`; eski derleyicide "expected 8 got 99"
(sessiz yazma) ile kırmızı.

## 7s. Yorum satırı öneki yerleşimi DEĞİŞTİRMEZ — "8 yerleşimde ölçtüm" tekrar ölçümüdür

Yerleşim duyarlılığını (Tuzaklar 7i) ayırmak için kaynağın başına önek satırı
eklenip her düzeyde ölçülüyor. Önek **yorum** (`// onek 3`) ise derleyici aynı
ikiliyi üretir — debug bilgisi yokken satır numarası hiçbir yere girmiyor.
Ölçüldü 2026-10-06: `parse` ve `callfn`'in 0/1/3 yorum önekli ikilileri `cmp`
ile bayt bayt aynı. O "dağılım" aynı programın tekrarıydı; düzeyler arasındaki
fark (callfn aynı ikilide 75,0 / 81,6) makinenin gürültüsü — yerleşim değil.

**Kural:** önek KOD olmalı ve ikililerin farklı olduğu `cmp` ile gösterilmeli:
`int onek_i = toInt(env("ONEK_YOK")) + i;` `main`'i büyütür, sonraki her şey
kayar (callfn'de gerçekten 4 ayrı düzey: 64 / 77 / 100 / 120 ms). Ölçümü
yazarken "önek yorum mu kod mu" ve "ikililer farklı mı" birlikte yazılır.

## 7t. Tanı bağlamını tek katmanda düzeltmek — öbür katman kök dosyanın adını basmaya devam eder

K056 (2026-09-27) içe aktarılan modülün AYRIŞTIRMA hatasını modülün adıyla
bastırdı ve madde "düzeltildi" sayıldı. Aynı modülün KODGEN hatası
(tanımsız çağrı, en sık hata) on gün daha kök dosyanın adıyla ve kök
dosyanın o numaralı satırının metniyle basıldı; sözcükleyici hatası hiç dosya
adı taşımıyordu. İlk gerçek çok dosyalı oyun bunu hemen buldu
(`savas.tpr`'deki hata `oyun.tpr:311` + oyun.tpr'nin 311. satırı — satır
numarası doğru olduğu için alıntı "makul" görünüyor ve göz masum satırda
hata arıyor). LSP'de de aynısı: tanı kök belgenin aynı numaralı satırına
düşüyordu.

Kök neden yapısal: tanı bağlamı her katmanda AYRI bir global (ayrıştırıcının
`g_parser_source_*`, kodgenin `backend->source_*`, sözcükleyicide hiç yok,
LSP kaydında dosya alanı yok). Birini düzeltmek ötekileri düzeltmiyor ve
testi yalnız düzeltilen katmanı sürüyordu.

**Kural:** "X'in konumu yanlış" türü bir hatayı kapatırken aynı girdinin
BÜTÜN tanı üreticilerini (sözcükleyici, ayrıştırıcı, typeinfer, kodgen, LSP)
aynı test dosyasında sür; satır numarası iki dosyada aynı olmayan bir düzen
kur (modülün 6. satırı hatalı, kök dosyanın 6. satırı farklı metinli) ki
alıntı yanlış dosyadan gelirse ele versin. Kapı: `tests/modul_tani_konumu.sh`.

## 7u. Bir kural dört yerde elle yazılmış — kopyalar ayrışır, en sessizi önbellek

`import` çözüm sırası kodgende (`import_load_module`), önbellek anahtarının
tarayıcısında (`resolve_import`), typeinfer'de (`load_import_source`) ve
ayrıştırıcının ön tarama yükleyicisinde ayrı ayrı yazılıydı. 2026-10-08'de
ayrışmıştı bile: typeinfer'in kopyasında "içe aktaranın dizini" adımı hiç
yoktu (iç içe modülün imzaları çalışma dizinindeki AYNI ADLI başka bir
dosyadan okunabilirdi). Kural değişince (oyun geri bildirimi #6: önce içe
aktaranın dizini) en tehlikeli kopya önbelleğinki: kodgen yeni dosyayı derler,
anahtar eski kuralın seçtiği dosyanın özetini taşır, ana dosyanın yanındaki
modül değişince ISABET — bayat ikili. Öz denetim (`note_input`) bunu
belirsizlik anında yakalıyor ama yakalamadığı an ölçüldü: yanındaki dosya
silinip (eski kuralla aynı dosya, öz denetim geçer, yayımlanır) geri
gelince isabet ve eski çıktı (98, doğrusu 3).

**Kural:** aynı kararı veren iki kod yolu varsa ikisi de AYNI fonksiyonu
çağırsın (`src/common/import_resolve.hpp`); "aynı sırayı izler" diyen bir yorum
kopyayı korumaz. Önbellek kapısı (`tests/onbellek.sh`) kuralın her dalında
(yeni kazanır / geri dönüş / geri gelir / gölgelenen silinir) iska-isabet
bekler; anahtar tarayıcısına eski kuralı veren sabotajda kırmızı.

## 7v. Test açığı SABİTLİYORDU — ve SIGPIPE ancak bir sabotajda göründü (2026-11-25)

hamza.tr taşıma işinde (`TULPAR_ISLERI.md`) aynı günde dört ders:

1. **Test, açığı "doğru davranış" diye kilitlemişti.** `wings_features`'ın
   "rate limit buckets" testi farklı `X-Forwarded-For` değerinin AYRI kova
   açmasını bekliyordu — yani istemcinin kendi yazdığı başlıkla sınırı
   aşabilmesini. Düzeltme (`client_ip`: TCP eşi, `X-Real-IP` yalnız özel eşten)
   bu testi kırdı. Kırılan test her zaman "düzeltmeyi geri al" demek değildir;
   önce testin NEYİ sabitlediğini oku.
2. **SIGPIPE hiç ele alınmıyordu.** Kapanmış sokete ikinci yazma POSIX'te süreci
   öldürür; Wings tek `send` yaptığı için yıllarca görünmedi. SMTP kapısının
   bir sabotaj koşusunda istemci çıkış kodu 141 ile öldü — kapının asıl
   ölçtüğü şeyle ilgisiz bir yerden. `tulpar_net_ignore_sigpipe()` her
   soket/TLS açılışında; ağsız programlarda `| head` davranışı aynı.
   Kapı: `tests/sigpipe_kapisi.sh`.
3. **Eksik json anahtarı `typeof` ile `int` okunur.** `typeof(claims["exp"])`
   yoksa `"int"` (değer 0) — "exp zorunlu" denetimi "süresi dolmuş" diye
   reddediyordu: doğru sonuç, yanlış neden; bir sonraki değişiklikte yanlış
   sonuca döner. Varlık için `_wings_has_key`.
4. **Paylaşılan diziyi C'den okumak onu DEĞİŞTİRİR.** `arr_items()` kutusuz
   depoyu kutuya açıyor (`arr_debox`) — `listen_pool`'un N işçisinin aynı
   anda okuduğu bir yapılandırma dizisini runtime'a geçirmek yarış. Gövde
   sınırı tablosu bu yüzden değişmez bir DİZGİ (`"1048576;/api/upload=…"`).

Ayrıca: istek başına başlık (CORS izinli liste) + `cached_get`'in sabitlenmiş
baytları = ilk istekçinin origin'i herkese gider; sabotajla ölçüldü, liste
kipinde önbellek kapalı. Ve SMTP'de base64 gövde nokta doldurmayı hiç
sınamıyordu (gövdede `.` ile başlayan satır olmuyor) — sabotaj yeşil kaldı,
ham ileti senaryosu eklendi.

## 7x. fork→exec penceresinde `/proc/<pid>` ÇOCUĞU değil, ebeveynin KOPYASINI gösterir (2026-11-26)
`tests/arena_contract_smoke.py` çocuğun zirve RSS'ini `/proc/<pid>/status` VmHWM'i 5 ms'de bir
yoklayarak ölçüyordu. `Popen` önce **fork** eder: exec tamamlanana kadar o pid'in belleği
fork edilmiş **python**'un kopyası (~15 MB). Tek başına koşunca pencere mikrosaniye, yoklama onu
hiç görmüyor; `build.sh suites` yükü altında pencere uzuyor ve ilk okuma python'un 15 MB'ını
yakalıyor — VmHWM'in maksimumu alındığı için de değer orada kalıyordu. Sonuç: drop/restore kolları
"15 MB", oran 3.8x < 4.0 eşik, kapı kırmızı — kodda hiçbir değişiklik yokken. (`getrusage`'ın
`ru_maxrss`'i de aynı sebeple yanıltır: fork öncesi kopyayı sayar.) Düzeltme: yalnız
`/proc/<pid>/exe` ikilinin kendisi olduktan sonraki okumalar sayılır.

**Ders:** "yük altında bazen düşüyor" bir ölçüm hatasının imzası olabilir; HEAD'de ve eski
sürümde aynı ölçümü yap (ikisi de aynı çıktı), sonra ölçeni ölç.

## 7w. ARC sayacı arenayı DURDURMAZ — "retain ettim" ≠ "yaşıyor" (2026-11-26)
`tulpar_async.cpp` görevin argümanlarını ve promise değerini `arc_retain_vmvalue`
ile tutuyordu ve bu "görev bitene kadar yaşar" gibi okunuyordu. Değil: AOT yolu
`arc_release` hiç çağırmıyor, checkpoint geri sarması (`aot_arena_rewind_to`) sayaca
**hiç bakmıyor** — bölge kabı `free`, arena dizgisi geri sarılır. Checkpoint içinde
başlatılıp `arena_drop`'tan sonra çalışan (ya da bitip sonra beklenen) görev serbest
belleği okudu: normal kipte **sessizce `0`**, çökme yok. Testler yeşildi çünkü hiçbiri
async'i bir checkpoint sınırından geçirmiyordu. Bulan: `TULPAR_ARENA_ZEHIR=1` ile
`tests/sarkan_isaretci.sh`. Düzeltme: görev kurmak ve promise'i yerine getirmek
checkpoint'ten **kaçış** — yazma bariyeriyle aynı `aot_persist_escape` (yalnız geçiciyse
kopya; checkpoint yokken no-op).

**Ders:** bir yaşam süresi mekanizmasının (refcount) başka bir mekanizmanın (arena
geri sarma) serbest bırakmasını engellediğini varsayma — ikisinin kesiştiği yeri ölç.
Sarkan okuma geri sarılmış bellekte üzerine yazılana kadar **doğru** döner; görünür
kılmak için belleği zehirle.

## 7y. İkili "geçici/kalıcı" ayrımı üç ömrü taşımaz — işçi arenasını bırakmanın iki yanlış yolu (2026-11-27)
Bariyer bir kabın geçici mi kalıcı mı olduğunu **bölge kümesine üyelikle** anlar
(`obj_is_transient`); kontrol noktası yokken kurulan kap bölgeye girmez → kalıcı. Ana
thread'de bu doğru. İşçi thread'in arenasını thread bitince bırakmak için iki deneme:
1. **"İşçide dizgi yerleşmiş sayılmaz" bayrağı.** İşçide kurulan `{"ic": "ic-" + ...}`
   kalıcı sayıldı, global'e **paylaşılarak** gitti, içindeki dizgi işçinin arenasındaydı:
   12 elemandan 4'ü bozuk, normal kipte SIGSEGV.
2. **İşçinin ömrünü örtük bir noktaya sarmak** (her şey geçici, her kaçış kopya). Global
   yazmaları düzeldi, **suitlerin hepsi yeşildi** — ama noktanın dışında kurulup iç
   noktalarda doldurulan işçi kabı (istekler arası önbellek) artık "geçici"ydi; iç noktanın
   değerleri ona kopyalanmadan yazıldı, drop'ta sarktı: `0 0 <closure>`. Hiçbir paket bu
   deseni işçide koşmuyordu.
Doğrusu üç ömür (süreç > thread > nokta) ve "değer kabından kısa yaşıyorsa kopyala" — sıcak
yolda tasarım değişikliği. Ara çözüm (2026-11-27): yalnız **kesin ölü** blokları bırak.
**Uygulandı (2026-11-30, "THREAD YASAM KATMANI"):** işçinin nokta dışı kapları ayrı bir
thread bölgesinde; bariyer kap ile değerin ömrünü karşılaştırıyor (1. denemenin kabı artık
"thread", global'e kopya gidiyor; 2. denemenin önbelleği "thread kabı", iç noktanın değeri
ona kopyalanıyor). Thread bitince her şey bırakılıyor. Gözden kaçması kolay üç kaçış yolu
sabotajla doğrulandı: süreç kabına **anahtar** (`obj_key_alloc` top==0'da arenaya
yazıyordu), global'e **atama** (`aot_persist_escape` "yerleşmiş" dizgiyi kopyalamıyordu),
**kapanış ortamı** (yerinde terfi thread kümesinden de çıkmalı). Async zamanlayıcısının
kaçışları ayrı bir giriş istedi: süreç ömrüne kaçırmak her promise'i ölümsüz yapıyordu.
Desen kapısı: `tests/thread_bellek.test.tpr` (`run_isci_onbellegi`,
`run_isci_kacislari_sag`).

**Ders:** bir belleği serbest bırakmadan önce "ona kim bakıyor olabilir" sorusunu
bariyerin kendi tanımıyla sor; ve yeşil suite'e değil, değiştirdiğin semantiğin
**sınanmayan** desenlerine bak.

## 7z. Kontrol koşusu yeni arşivle bağlanınca boş yere yeşil (2026-11-27)
İki sabotaj bu oturumda ilk denemede **yeşil** çıktı, ikisi de ölçümün değil kurgunun hatası:
- **O3 kritik bölgeyi siler.** Kilitsiz `g = g + 1` döngüsü `g += n`'e iner; 8 thread
  kilitsiz de 400 000 "sayıyor", muteks testi hiçbir şey ölçmüyordu. Kritik bölgeye saydam
  olmayan bir runtime çağrısı (`len(g_bos)`) konunca kilitsiz sürüm ~70 000'de kaldı.
- **Bağlayıcı çalışma dizinindeki arşivi alır.** Eski derleyici + eski
  `libtulpar_runtime.a`'yı ayrı dizine koyup kontrolü **depo kökünden** koşunca program
  kökteki YENİ `./libtulpar_runtime.a` ile bağlandı; "eski runtime" kontrolü yeşil verdi.
  Kontrolü arşivle aynı dizinden koş.

**Ders:** sabotaj yeşilse önce sabotajın gerçekten uygulandığını kanıtla (çıktı farkı,
hangi arşiv), sonra kapıya güven. [[Testing]]

## 7aa. Dönüş tipini yazmak ABI'yi değiştirir — `: int` ekleyince `await` beklemez (2026-11-30)
`func f(int x): int { var p = ikiye(x); int a = await p; return a; }` promise'in adresini
döndürüyordu; `: int` silinince 6. Sebep `native_abi_eligible`: `: int` + int parametreler
fonksiyonu native (i64) yola sokar, orada **her yerel çıplak i64** — `var` bile. Promise'in
yükü saklanır, etiketi kaybolur; `await` bir INT görür ve kimlik kuralıyla (await 7 → 7)
hemen döner. Kapı ifade *şekline* bakıyordu (subscript/lambda/literal), değerin *türüne*
değil; `var p = <async çağrı>` "int gibi" görünüyordu. Düzeltme: gövdede `await` varsa
kutulu yol. Aynı sınıf açık kalıyor (ölçüldü): await'siz `var p = uzun(x); bool c =
cancel(p);` native fonksiyonda `false` döner (kutulu yolda `true`) — promise yine i64'e
iner. Kapatmak için gövdedeki async çağrıyı görmek gerek, ama `backend->functions[].is_async`
imza ön bildiriminde (Geçiş 1a) yalnız *önceden* bildirilmiş fonksiyonlar için dolu:
sonradan bildirilen async'i gören bir kapı imzayı native, gövdeyi kutulu üretir. Önce
programı async adları için tara. Ayrıca ilk rapor "`var a = await p`
doğru" diyordu — ölçünce o da yanlıştı; doğru olan, dönüş tipinin yazılmadığı sürümdü.
**Ders:** "X çalışıyor, Y çalışmıyor" raporunda iki sürümün *yalnız* o farkla ayrıldığını
ölç. [[Concurrency]]

## İlgili
[[Testing]] · [[Build System]] · [[Decisions]]

## 7ab. "Geçici kaba geçici değer: kopya gerekmez" iç içe noktada yanlış — ve sabotajın yeşil kalması (2026-11-30)
Bariyer, kap geçiciyse (bölgede ya da arenada) hiç bakmıyordu: "ikisi birlikte ölür". İç içe
noktada ölmezler — dış noktanın kabına iç noktada yazılan değer iç drop'ta gider. Ölçülen
(normal kipte bile): çöp dizgi, `[0, 0]`, `keys()` sonucu `<object>`, bir desen SIGSEGV. Aynı
varsayımın iki gizli kolu daha vardı: **anahtar** (geçici kaba anahtar arenada, o anki
derinlikte) ve **arena kabının tamponu** (büyürken yeni tampon o anki derinlikte ayrılıyor —
kabın kendisi sağ ama içi boşluğa bakıyor). Nokta **dışında** kurulmuş arena kabı (`fromJson`)
tek nokta içinden yazılınca da aynı sınıf. Düzeltme: [[Memory Model]] "D3 derinlik katmanı".

İki ölçüm dersi: (1) kapanış testi değeri kopyalıyordu, ortamı terfi ettirmiyordu — terfi
yolunu bozan sabotaj **yeşil** kaldı; ortamı iç noktada kurulan (fonksiyonu iç noktada
çağrılan) kapanış eklenince kırmızı. Sabotaj yeşilse test o yolu koşmuyor demektir. (2) Sabotaj
döngüsü kaynağı geri alıp arşivi yeniden derlemeyince sonraki "sağlam" koşu bozuk arşivle
koştu ve yeni testi yanlışlıkla kırmızı gösterdi; ve arka planda derlenen web/Android arşivleri
sabotaj penceresine denk gelebilir — sabotajdan sonra arşivleri sağlam kaynaktan yeniden
derle, `cmp` ile kaynak = yedek doğrula.

## 7ac. Lint'in önerdiği "çözüm" hatanın kendisi kadar pahalıydı — ve ASan arena sarkmasını görmez (2026-11-30)
K131 lint'i (2026-09-28) noktayı aşan yerele (`acc = acc + x`) "çöp okur, `persist()` yaz"
diyordu. Ölçünce: `persist()` her atamada kalıcı kopya — 100 000 turda +4,6 MB, global atamayla
aynı sınıf. Derleyici atamayı yerelin derinliğine kopyalamaya başlayınca (D3 yerel, [[Memory
Model]]) uyarı yanlış bilgiye döndü ve kaldırıldı; fail fikstürü pass'e taşındı ve sonucu
kendisi doğruluyor (yanlışsa `exit(1)`). **Ders:** bir lint "elle şunu yaz" diyorsa önerinin
maliyetini de ölç; derleyici o işi üstlenince lint'i sil, yoksa doğru kodu uyarır.

İkinci ders: bariyeri kapatınca P7 deseni ASan'lı runtime'da **temiz** geçti. Arena geri
sarması belleği serbest bırakmıyor, yalnız işaretçiyi geri alıyor — ASan arena dizgisinin
sarkmasını göremez; onu zehir kipi (`TULPAR_ARENA_ZEHIR=1`) ya da çöp dolduran test görür.
ASan yalnız bölgedeki malloc kaplarında (bırakılan) yakalıyor (aynı kontrol, `fromJson`
kabıyla: SEGV). Bellek testinin pozitif kontrolünü hangi aracın neyi gördüğüne göre seç.

## 7ad. Host ≠ hedef — `#if PLATFORM_WINDOWS` codegen'de HEDEF kararı veriyordu (2026-12-12)
Windows'ta kurulu `tulpar.exe` `--target=android` derleyemiyordu (tulpar-engine A8). Görünen
sebep NDK yolunun `prebuilt/linux-x86_64`'e sabit olmasıydı — ama o yalnız ilk kapıydı. Asıl
sınıf: kod üretimi Win64 kararlarını (VMValue `sret` dönüşü, try/catch'te 2 argümanlı
`_setjmpex`) `#if PLATFORM_WINDOWS` ile, yani **derleyicinin çalıştığı makineye** göre
veriyordu. Host = hedef iken bu doğru; çapraz derlemede AArch64/x86_64 bionic objesine Win64
ABI'si girer. Belirti programa göre değişir (Linux'ta sabotajla ölçüldü): try'li programda link
`_setjmpex` tanımsız diye düşer; try'siz programda sret uyuşmazlığı **linkten geçer** ve uygulama
cihazda bozulur. Düzeltme: tek yüklem `codegen_hedef_windows(backend)` (host Windows **ve**
hedef Android değil); optimizasyon da Windows host'ta Android için ELF/SysV triple'ıyla koşar.
Kapı `tests/android_host_kapisi.sh`: `.so`'nun e_machine'i + IR'de Win64 izi yok; pozitif kontrol
aynı programın *yerel* Windows IR'inde izler **var** (yoksa grep kör). İkinci ders: kapının ilk
hali "android/dist arşivleri gerekir" mesajını görünce atlıyordu — sürücü o ipucunu **her**
Android link hatasında basıyor, yani sabotajlı ikili "atlandı" dedi. Ön koşulu mesajdan değil
dosyanın varlığından anla. Aynı sınıfın kardeşi: NDK host etiketi iki yerde (`ndk_usable` +
link satırı) ayrı yazılıydı — artık yalnız `ndk_host_tag()`. [[Build System]]

## 7ae. "En yeni araç zinciri" yayın derlemesi kullanıcının araç zincirine linklenmez (2026-12-12)
Android runtime arşivleri (kullanıcının `tulpar update --android` kiti) CI'da
`${ANDROID_NDK_LATEST_HOME}` ile derleniyordu. Koşucu NDK 30'a geçince v3.48.1/v3.49.0 kitleri clang
21 ile çıktı ve NDK 30'un libc++'ında olup 27/28/29'da **olmayan** `std::__ndk1::__hash_memory`'yi
istedi. `.so` linki `-static-libstdc++` ile **kullanıcının** NDK'sının libc++_static.a'sını
kullandığı için NDK 27/29 kurulu Windows PC'de link düştü. Hiçbir kapı görmedi, çünkü her ölçüm
(CI, geliştiricinin Linux makinesi) arşivi derleyen NDK'yla — en yenisiyle — linkliyordu: üretici ve
tüketici aynı sürümdeyken uyumsuzluk tanım gereği görünmez ([[repeated-assumption-hides-itself]]
sınıfı). Eski NDK'yla üretilen arşiv yeni NDK'larla linklenir, tersi linklenmez; o yüzden yayın
derlemesi **desteklenen en eski** sürümle yapılır (taban NDK 27.0.12077973, motor kiti de öyle) ve
kapı (`tests/android_ndk_taban.sh`) tabanla ölçer — sembol karşılaştırması + gerçek link, pozitif
kontrol olarak NDK 30'la derlenmiş v3.49.0 kiti KIRMIZI olmalı. Kardeş kusur: kendi derlediği
arşivleri `TULPAR_ANDROID_LIB_DIR` ile gösteren kullanıcı yine kurulu kiti aldı, çünkü değişken `-L`
sırasında en sondaydı (ilk bulan kazanır) — "açık ezme" en önde olmalı. [[Build System]]

## 7af. Tek süreçte iki kodlama: ANSI `argv`/`getenv`, UTF-8 `filesystem` (2026-12-24)
tulpar-engine editörü F5'te `TULPAR_EXT_PATH=C:\Çağrı\…` verince `tulpar.exe` düşüyordu. libstdc++'ın Windows
`std::filesystem`'i dar dizgiyi UTF-8 sayar, `setlocale(LC_ALL, ".UTF8")` UCRT'nin `fopen`'ını da UTF-8'e çevirir; ama `argv`,
`getenv` ve `GetModuleFileNameA` süreç başlarken **ANSI** sayfasından gelir. ASCII yolda ikisi aynı bayttır, o yüzden hiçbir test
görmedi. Wine'da ölçüldü (v3.49.1): 1254'te `Cannot convert character sequence`, 1252'de `extension not found: C:/�agri/…`; aynı
ikiliye UTF-8 `activeCodePage` manifesti eklenince ikisi de bağlama adımına vardı. Düzeltme çağrı çağrı çeviri değil süreç
ayarı: manifest `tulpar.exe`'de (dil 0x409, GCC'nin dil 0 varsayılanını ezer) ve `libtulpar_runtime.a` içinde (dil 0 —
`runtime_bindings.cpp` sembolüne başvurur, programın kendi manifesti varsa ld onunkini tutar; bfd ve lld ile ölçüldü).
**Sıra önemli:** GNU ld 2.41, dil 0 manifestten **sonra** başka dilde bir manifest görürse SIGSEGV ile çöküyor (önce görürse doğru
birleştiriyor). O yüzden Windows'ta `-ltulpar_runtime`, `TULPAR_AOT_LINK_FLAGS`'ten sonra gelir.
**İkinci süreç: `ld.exe`.** Manifestle bile gerçek Windows'ta (CI, 1252) link düştü: `ld: cannot open output file …\�agri Isik\…\ikili g.exe`.
MSYS2'nin `ld`'si komut satırını ANSI alıyor (`ğ`→`g`), `tulpar.exe`'nin kod sayfası alt sürece geçmiyor. Çözüm
`src/aot/win_ascii_yol.hpp`: ASCII dışı yollar bağlama süresince `%ProgramData%\tulpar-<pid>-<an>\` altındaki junction'lara çevrilir.
Wine junction desteklemiyor (hata 50), yani bunu yalnız gerçek Windows ölçer.
**Kapı daha ilk Linux koşusunda ikinci bir hata buldu:** bağlama satırında nesne ve çıktı yolu tırnaksızdı, yani önbelleği boşluklu
yolda olan kullanıcı hiçbir programı derleyemiyordu. **Kural:** kapının geçici dizini `Çağrı Işık` gibi olsun — ASCII, boşluksuz
bir `mktemp` yolu iki hata sınıfını birden gizler. `tests/turkce_yol.sh`. [[Build System]]

## 7ak. İki deyim üreticisi: yeni yuva tipi yalnız birine öğretilir (2026-12-25)

`: int` dönen ve yalnız `int` alan fonksiyon ayrı bir üreticiden
(`codegen_native_func_def`) çıkıyor; o üretici her yazmayı i64 sayıyor. Global
`float` yuvası ham `double` olunca oradan yapılan `g = i` int bitlerini double
yuvaya yazdı (`3` → `1.5e-323`); öncesinde ise değer sessizce kayboluyordu.
Süitlerin hiçbiri görmedi — hepsi kutulu yoldan yazıyordu.

**Kural:** yuva gösterimini değiştirirken aynı soruyu native üreticiye de sor.
Onun yazamadığı gövde `native_abi_eligible`da reddedilir (`native_stores_ok`);
karar saklanır çünkü imza ile gövde ayrı geçişlerde üretiliyor.
Kapı: `tests/native_sayilar.test.tpr` "native abi".

## 7aj. Ad ≠ değişken: ad tabanlı çözümleme blok kapsamını görmez (2026-12-25)

`llvm_num_types.cpp` fonksiyon başına ad → tip tutuyor. `if (s) { int z = 1; }
print(z);` içinde iki ayrı `z` var; çözümleme ikisini de iç blokun `int`i
sayınca global dizgi int diye okunup çalışma hatası verdi. Süitler, 84 rastgele
program ve 66 örnek yeşildi: hiçbirinde blok yereli, farklı tipte bir globalle
aynı adı taşımıyordu.

**Kural:** ad başına bilgi tutan her çözümleme "bu ad fonksiyonun HER YERİNDE
aynı değişken mi?" sorusunu cevaplar (`local_everywhere`); değilse ve dışarıdaki
tip farklıysa bilinmiyor sayar. Kapsamın kendisi yalnız codegen'de
(`LocalVar::decl_type_p1`). Kapılar: `tests/native_sayilar.test.tpr` "ic blok",
`tests/struct_dizi_hiz_yolu.test.tpr` "golgeleme".

**Aynı sınıf, kapanışta (2026-12-26):** üst düzey bloktaki `float gi`'yi yakalayan lambda, aynı adlı global `int gi`'nin
tipini alıp 5 yerine 4 veriyordu: program kökü `func_stack`'te yok, "dışarıda yakalanmış mı" sorusu orada bakmıyordu
(`NumState::root`). Kod üretilirken ada göre soru **sorma**: kapsam zinciri adı gerçek bildirime çözmüş durumda, tip
`decl_type_p1`'den (yakalanan yerelde de) okunur; orada bulunmayan ad global'dir. Eski rastgele taramalarda kapanış hiç
yoktu, o yüzden yeşildi; beklenen değeri kendi hesaplayan üretici hatalı derleyicide 81 programın 6'sını yakaladı.
Kapı: `tests/native_sayilar.test.tpr` "ic blok".

## 8. Motor tuzakları — **ayrı depoda**

Motorun C++ çekirdeğine ait tuzaklar (8a–8ap) 2026-09-20'de motorla birlikte
[tulpar-engine](https://github.com/hamer1818/tulpar-engine) deposuna taşındı: orada `docs/TUZAKLAR.md`.
Numaralandırma korundu, yani eski "Tuzaklar 8q" / "Tuzaklar 8ap" atıfları
orada aynı adla duruyor. Bu dosya artık yalnız **dilin** tuzaklarını
(1–7. bölümler) tutuyor.

## 7ag. Ad bağlayan her düğüm kendi kapsamını açar — `catch (e)` açmıyordu (2026-12-25)
[[Tuzaklar#6i]]'deki blok kapsamı hatasının (`if`/`while` gövdesi) kardeşi. `AST_TRY_CATCH` yakalama değişkenini
`enter_scope`'suz `add_local` ediyordu; gövde bir `AST_BLOCK` olduğu için **gövdenin bildirimleri** doğru kapanıyor, yalnız
değişkenin kendisi çevreleyen kapsamda kalıyordu. Ölçülen belirtiler: dıştaki aynı adlı yerel/global/parametre try/catch'ten
sonra istisna değerini okuyor (`json gz` → `hata`), `finally` de öyle; `for (int i…)` içinde `catch (i)` toplamı bozuyor;
`e` try/catch dışında tanımlı sayılıyor (yazım hatası derleniyor). En kötüsü: `try` **hiç fırlatmadığında** okunan yuva
yazılmamıştı — `"ok" + e` çıktısı `ok140231407286152`. Düzeltme: değişken + gövde tek `enter_scope`/`exit_scope` içinde,
`finally` dışarıda; `exit_scope` derleme zamanı durumu olduğu için gövde `return`/`break`/`throw` ile bitse de koşulsuz çağrılır.
**Kural:** `add_local` çağıran bir deyim düğümü eklerken sor: bu adı kim kapatıyor? Çevreleyen blok kapatıyorsa ad sızar.
Kapı: `tests/catch_kapsam.test.tpr`, `tests/silent_failure_probe.py` (dışarıda kullanım derlenmemeli), SPEC §4.2.
Kalan parça (`catch (e) { g = () => e; }` çöküyordu, yakalama analizi `catch_var`'ı bilmiyordu) 7ai ile kapandı. [[Testing]]

## 7ah. Şeker açılımında bildirim sırası anlamdır — `for (a in a)` hiç dönmüyordu (2026-12-25)
`lower_for_in_in_place` döngü değişkenini (`var a;`) iterable'ı geçiciye almadan önce bildiriyordu; `a` yeni, boş değişkene
çözülüyor, döngü tanısız sıfır tur atıyordu (struct dizisinde `index target is not a struct array`). Sırayı çevirmek tek başına
yetmiyordu, aynı ad iki yerde daha yanlış ele alınıyordu:
- **Yakalanan döngü değişkeni:** gövde onu her turda zaten bildiriyor. Dıştaki fazladan `var a;`, aynı adlı dış değişkenin
  **ortam yuvasına** 0 yazıyordu — iterable başka bir dizi olsa bile (`for (a in [7, 8])` sonrası `len(a)` 0). Artık üretilmiyor.
- **Lambda içindeki `for (a in a)`:** yakalama analizi (o zamanki `collect_free_variables`) adı iterable'dan önce bildirilmiş sayıyor, dıştaki `a` yakalanmıyordu.
**Kural:** bir ad bağlayan her düğümde, bağlamadan önce değerlendirilen alt ifadeyi (iterable, ilk değer) adın kapsamı
**dışında** gez — hem açılımda hem ad toplayan analizlerde. Test döngüden **sonra** diziyi de ölçsün: yalnız turlara bakan
test, dış değişkenin ezilmesini görmez. `tests/forin_ayni_ad.test.tpr`. [[Testing]]

## 7ai. Kapsamlı dilde ADLA analiz: gölgeleyen bildirim kaybolur ya da dıştakini ezer (2026-12-25)
`var a = 1; for (a in [7, 8]) { push(fs, () => a); }` üst düzeyde `null null` veriyordu. Yakalama analizi değişkeni **adıyla**
tanıyordu; global'ler yakalanmasın diye bütün global adları kümeden siliniyor, onları gölgeleyen iç bildirim de siliniyordu.
Yuva almayan bildirimi kodgen kapsam zincirinde yine buluyor ve lambda gövdesine **`main`'in alloca'sını** koyuyordu
(başka fonksiyonun değeri: geçersiz IR). Sonuç şekle göre `null`, çökme ya da **doğru sayı**: `if (true) { int a = 7; ... }`
7 veriyordu, ikinci bir kardeş blok eklenince ilki `null` oldu. Fonksiyonlarda aynı kökün öteki yüzü: yuva tablosu
ad → yuva olduğu için gölge, dıştaki değişkenin yuvasına yazıyordu.
**Düzeltme:** `CaptureResolver` ağacı kodgenin kapsamlarıyla aynı sırada yürüyüp her kullanımı bir **bildirim düğümüne** çözer;
`cd->slots[sahip][düğüm]`. Global'e çözülen ad yakalanmaz, özel silme satırına gerek kalmadı. **Kural:** kodgende yeni bir
`enter_scope` ya da bağlama biçimi (`add_local`) eklenirse çözücüde de eklenmeli; ayrışırlarsa lambda yine yabancı alloca okur.
**Ders:** "şu biçim doğru çalışıyor" gözlemi geçersiz IR'de kanıt değildir; aynı biçimi iki kez yan yana koy.
Kapı `tests/golge_yakalama.test.tpr`. [[AOT Backend]]

## 7al. Ana programa koşan her analiz modül AST'sine de koşmalı — modülde kapanış hep `null` (2026-12-26)
Yakalama analizi `llvm_backend_compile`'ın başında yalnız ana programın AST'sini geziyordu. Modül AST'leri `AST_IMPORT`
kodgeninde işleniyor, `cd->slots`'ta hiç kayıtları yoktu: kapanış başka LLVM fonksiyonunun alloca'sını okuyup tanısız `null`
dönüyor, yazan kapanış çöküyordu. Kapanış testlerinin hepsi tek dosyaydı, o yüzden yeşildi (modül struct'ları ile aynı sınıf,
[[Tuzaklar#7e]]). Analizi modülde çağırmak tek başına **yetmez**: modülün üst düzey deyimleri main'in LLVM fonksiyonuna
üretilir ama yuvaları **modül düğümüyle** anahtarlıdır. `AST_IMPORT` bu yüzden modül süresince `current_function_node`'u
modüle (ve sayı yuvası kanıtının `NumState::root`'unu da) çevirir, modülün blok yerelleri için ayrı ortam dizisi kurar (`current_env_ptr`), `func_stack` ile döngü ortamlarını
boşaltır ve sonunda hepsini geri koyar. Sabotaj: düğüm ana programda bırakılınca paket SIGSEGV veriyor. Analiz imzalardan
(Pass 0.15) **önce** koşmalı, çünkü yerel giriş seçimi yuvalara bakıyor. Yan kazanç: int döngü sürümleme (`iv_try_version`)
modülün üst düzey döngüsünü artık modülün kendi gövdesine göre kanıtlıyor, ana programınkine göre değil.
**Kural:** `llvm_backend_compile`'ın başına ana program AST'si için bir ön geçiş eklerken sor: modül de aynısını istiyor mu?
Testini iki dosyayla yaz ve iki dosyada **aynı adı** kullan. Kapı: `tests/modul_kapanis.test.tpr`. [[Testing]]

## 7am. Depoyu değiştirip statik tipi düşürmek: "çökmüyor" ≠ "aynı davranıyor" (2026-12-26)
Kutusuz struct parametre, parametre döngüsünde yakalama kontrolünden **önce** `continue` ediyordu; lambda başka fonksiyonun
alloca'sını okuyup SIGSEGV veriyordu (optimize edilen biçimlerde sessiz `0`). Örnek alınacak "doğru çalışan" yakalanan **yerel** ise
string anahtarlı nesneydi: `f()` doğru, ama değişken artık struct değildi. Parametreyi de ona çevirmek çökmeyi giderip yerine
derleme hatası (`p.alan()`, `push(P[], p)`) ve sessiz yanlış (`v.a = 1; v.a / 2` → 0, `P b = a` takma ad) koyuyordu.
**Düzeltme:** depo değişir (ortamda `ObjStruct`), yerleşim ve statik tip değişmez; tek kapı `get_local`.
**Kural:** bir değişkenin deposunu taşırken statik tip kaydını da taşı. **Test:** aynı gövdeyi yakalayan ve yakalamayan iki
fonksiyonda koşup çıktıları **birbiriyle** karşılaştır; yalnız `f()`'e bakan test temsil farkını görmez.
`tests/struct_yakalama.test.tpr`. [[AOT Backend]]

## 7an. Aynı fonksiyonu çağıran her dinamik yol aynı giriş noktasını kullanmalı — async struct parametresi çöp (2026-12-26)
Kutusuz struct alan/döndüren `t_<ad>`, struct yuvasında **yerel yerleşim işaretçisi** bekler. Onu `VMValue*` dizisiyle çağıran
üç yol var: `call()`/kayıt defteri, coroutine motoru, `thread_create`. 2026-09-28'de yalnız `call()` `tc_<ad>` sarmalayıcısına
geçirilmişti; sarmalayıcı async'i **bilerek** atlıyordu. Kalan ikisi aynı çöpü okumaya devam etti (çıkış kodu 0), struct dönen
async 16 baytlık sonuç yuvasının dışına yazdı (SIGSEGV).
**Düzeltme:** `boxed_entry_of(ad, t_<ad>)` — dinamik giriş noktası tek yerden alınır. Async'in struct dönüş tipi ayrı alanda
(`async_return_struct_name`): çağrı promise verir, `return_struct_name` okuyan on yer onu struct sanıyordu.
**İkinci hata aynı belirtiyle:** `P z = <ifade>` bildirimi yalnız üç ifade türünü kutudan açıyordu; izin listesinin dışı
(`await`, ternary, `match`) üst düzeyde `VMValue`'yu struct yerleşimli global'in **üstüne** yazıyordu. `x` hep `4` (etiket)
çıkıyorsa bu sınıftır.
**Kural:** bir ABI uyuşmazlığını bir çağrı yolunda düzeltince aynı sembolü alan öbür yolları ara (`"t_%s"`).
`tests/async_struct.test.tpr`. [[AOT Backend]] [[Async Runtime]]

## 7ao. Runtime'da "bilmediğim tür" dalı sessiz bir cevap vermemeli — struct `==` hep false (2026-12-26)
`vm_binary_op`'un `==` dalı int/float/bool/dizgiyi karşılaştırıp gerisine `false` diyordu; kutusuz struct da kutulanıp aynı
dala düşüyordu. `a == a` `false`, uyarı yok, çıkış 0. Aynı kural üç yerde kopya duruyordu (`==`, `!=`, `vm_values_equal`).
**Düzeltme:** kutusuz çift codegen'de alan alan (`emit_struct_equality`), gerisi `struct_values_equal`. İç alanlar kimlikle değil
**içerikle** karşılaştırılır: global'e atama/thread/async derin kopya çıkardığı için kimlik aynı değere "farklı" derdi.
**Aynı turda iki ABI dolgusu:** eksik argümana her zaman 16 baytlık kutulu 0 veriliyordu, struct parametresi yerleşim
işaretçisi beklediğinden 3. alandan sonrası yığın çöpüydü; `thread_create` işçiyi tek argümanla çağırdığından ikinci parametre
çöp işaretçiydi (SIGSEGV). **Kural:** "eksik argümanı doldur" kodu parametrenin ABI'sine bakmalı, tek sabit yetmez.
Kapı: `tests/struct_esitlik.test.tpr`. [[AOT Backend]]
**Yarım kalmış hâli (2026-12-28):** düzeltme yalnız struct'ı açtı, düz dizi ve `json` "SPEC'te tanımsız" diye `false`
bırakıldı; `int[] a; a == a` iki gün daha sessizce yanlıştı. "Tanımsız" sessiz yanlış cevaba gerekçe değildir: ya tanımla ya
hata ver. Kapı: `tests/dizi_esitlik.test.tpr`.

## 7ap. Kutulu değerin yükünü etikete bakmadan aritmetiğe sokma — `float` dizide `a[i]++` çöp (2026-12-26)
`codegen_elem_step` okunan elemanın yükünü tamsayı sayıp bir artırıyordu: `float[] a = [1.5]; a[0]++` → `4609434218613702657`
(1.5'in bit deseni + 1), uyarı yok. `a[i] += 1` doğruydu (`vm_binary_op`'tan geçer), o yüzden kimse görmedi.
**Kural:** `llvm_extract_vm_val_int` yalnız etiket INT iken anlamlı; genel okuma sonucunda FLOAT dalı da olmalı.
**Aynı turda:** import edilen modülün üst düzey kodu import satırında değil, ana programın **ilk** deyiminden önce koşar.
"Bildirimden önce kim koşabilir?" kanıtı satır sırasına değil buna bakmalı. Kapı: `tests/sabit_dizi.sh`. [[AOT Backend]]

## 7aq. C'nin `setjmp` makrosu ile `setjmp` sembolü aynı şey değil — her `try` bir sistem çağrısı (2026-12-27)
glibc başlığında `setjmp(b)` `_setjmp(b)`'e açılır (sinyal maskesi saklanmaz). Codegen ise sembolü adıyla çağırıyordu ve
`setjmp` **sembolü** maskeyi saklar: her `try`'a bir `rt_sigprocmask`. Doğru çalıştığı için kimse görmedi; `strace -c`
istek başına tam 1 çağrı gösterince çıktı (5M `try`: 444 → 29 ms).
**Kural:** LLVM'den bir C "fonksiyonu" çağırırken başlıkta makro mu diye bak. macOS'ta yalnız `_setjmp`'e geçmek yetmez:
`longjmp` maskeyi koşulsuz geri yükler, `_longjmp` eşi gerekir (yapılmadı). [[AOT Backend]]
**Aynı turda, ölçüm:** toplam RPS aç kalan bağlantıyı gizler. `listen_pool` 50 bağlantının 4'üne bakarken yüksek sayı
verebiliyordu; `loadtest` artık `starved` basıyor.

## 7ar. "Tipli yola uymuyor → kutulu yola düş" depo tipi sabitse bellek bozar (2026-12-27)

`P p = { x: 10, zz: 5 };`: yabancı anahtar tipli yolu kapatıyor, kutulu VMValue (etiket 4 + işaretçi) struct yerleşimli
global'in **üstüne** yazılıyordu; `p.x` → 4, ikinci alan → işaretçi. Fonksiyon içinde yerel kutulu açıldığı için doğru
görünüyordu. 2026-12-26'daki `P z = await mk()` düzeltmesiyle aynı sınıf. Ders: geri düşüş dalı yazarken deponun tipini
sor; statik tipi bilinen bir yanlışta geri düşme, hata ver (`report_unknown_field`). Kapılar:
`tests/struct_dizisi_hatalari.sh`, `tests/typeinfer/fail/43_*`.

## 7as. LLVM modülünde ada göre arama kullanıcı ad alanı değildir (2026-12-27)

`printf("a")` SIGSEGV veriyordu: çağrı çözümü `t_<ad>` bulunamayınca `LLVMGetNamedFunction(<ad>)`e düşüyor, orada
çalışma zamanının kendi C bildirimi vardı ve VMValue C imzasına zorlandı. `aot_*` adlarının hepsi aynı kapıdan
geçiyordu. Artık gövdesi ve kaydı olmayan ad "fonksiyon bulunamadı". **Kural:** modül sembolü bulmak yetmez, kimin
bildirdiğini de sor. Kapı: `tests/check_json.py` (`ic_c_adi`).
**Aynı turda:** bulunamayan `import` mesaj basıp çıkış 0 dönüyordu (`had_error` kurulmamış). Tanı basan her yer
`report_codegen_error` / `report_plain_error` kullanmalı; ham `fprintf(stderr)` ne sayılır ne de JSON'a girer.

## 7at. Çekirdekten önden aldığın baytı "sonra okurum" diye bırakma — poll bir daha haber vermez (2026-12-28)

Wings toplu okuması hazır bağlantıların baytlarını `http_poll` içinde çekiyordu. Hazır döngü hepsini aynı turda
tükettiği için bütün kapılar yeşildi; turda tek bağlantıya bakan bir `http_poll` döngüsünde diğerlerinin isteği
kayboldu, istemci sonsuza dek bekledi. **Kural:** önden okuma bir tampon sahipliğidir: (1) tüketilmeyen bayt "hazır"
sayılmalı, (2) aynı fd'yi okuyan **her** yol önce o tampona bakmalı.
**Aynı turda:** art arda gelen isteğin kalanı ayrı bir ayrıştırma yolundan geçiyor, `max_body` orada denetlenmiyordu
(413 yerine 200; `main`'de 2026-11-26'dan beri). Sınır denetimi olan ayrıştırmanın ikinci kopyasını yazma.
Kapı: `tests/wings_toplu_gonderim_smoke.py`. [[Wings Serve Modes]]

## 7au. Kabuk kapısında `[ "$(wc -w …)" = 3 ]` Linux'ta yeşil, macOS'ta kırmızı (2026-12-28)

BSD `wc` sayıyı boşlukla dolduruyor (`"       3"`); metin karşılaştırması tutmaz. Aynı gün iki PR'ın macOS işini
düşürdü (`metin_gezme.sh`, `nesne_kalibi.sh`). **Kural:** sayıları `-eq` ile karşılaştır (dolguyu yutar).
Push'tan önce yerelde dene: PATH'in başına çıktıyı dolduran bir `wc` sarmalayıcısı koyup yeni kapıyı onunla koş.

## 7av. Kap dönen builtin "aynı değer"i döndürüyorsa testi kopyayı değiştirerek yaz (2026-12-29)

`clone(dizi)` aynı diziyi döndürüyordu: fonksiyon VM'in struct parametresi için yazılmış sığ kopyaydı, LSP belgesi ise
"derin kopya" diyordu. Tek test `json` nesnesinin **en dış** alanını değiştirdiği için yeşildi. **Kural:** kopya sınayan
test (1) her kap türünde (kutusuz dizi, `json`, struct dizisi), (2) iç katta yazmalı, (3) kaynağı okumalı.
**Aynı turda:** `g["n"]++` ve `var x = "a"; x++` işaretçiye 1 ekliyordu; etiketi `OBJ` olan yükü sayı sayan her
adım/negatif/karşılaştırma yolu önce etikete bakmalı (`emit_adim_denetimi`). Kapı: `tests/clone_derin.test.tpr`.

## 7aw. Runtime'a kullanıcıdan gelen her sayı bir gün `2^62` olur (2026-12-29)

Yerleşik tablosundaki imzalardan üretilen fuzz (52 uç değer, bütün ikililer) 12 yerleşikte SIGSEGV/SIGFPE/SIGABRT buldu.
Ortak kökler ve **kurallar**:
(1) Boy hesabı `int` ile yapılmaz: `length * count` sarıyor, küçük ayırmaya büyük `memcpy` gidiyordu. `int64` hesapla,
`dizgi_boyu` / `DIZGI_EN_COK` ile sına.
(2) Kullanıcıya ham işaretçi verilmez: `tutamac.hpp` (kuşak + dizin). Yeni kaynak türü = yeni `TutamacTuru`.
(3) Kullanıcının seçtiği ad sembol tablosuna çıplak çıkmaz: `t_` (kutulu), `tn_` (`ysym`, tümü-int), `tpr_g_` (global).
`dlsym`'e çıplak ad verilmez.
(4) Kullanıcı değeri üstünde özyineleme derinliği kullanıcının elindedir: iş yığını ya da sınır (`persist_kap`, `js_derin`).
(5) `longjmp` üstünden atladığı `std::string`'i sızdırır: dev sonucu önce sına, sonra kur.
**Ölçüm tuzağı:** eski derleyiciyi yeni ağacın kökünden çalıştırmak yeni `libtulpar_runtime.a`'yı bağlar, test "eskide de
yeşil" görünür. Karşılaştırmayı başka dizinden yap.
**Hız:** `persist` her iç kapta harita tutunca büyük `json`'da 2,8 kat yavaşladı; harita yalnız derin, kapanışlı ya da
bir kabı iki kez içeren değerde açılıyor. Paylaşımı ön geçişte bir adres bit kümesi saptıyor (`kap_haritali`; 300 bin
nesnede ~+%26, küçük değerde ~+%6). Ön geçişe yalnız derinlik sınırı koymak YETMEZ: 40 kat `[a, a]` sığdır ama 2^40 yol
içerir; adım bütçesi de yetmedi, bütçenin altında şişen ağaç sonraki her atamada yeniden kopyalandı. Kapılar: `tests/guvenlik.test.tpr`, `tests/libc_adlari.test.tpr`, `tests/yigin_tasmasi.sh`.

## 7ax. Veri yarışı: satır içi hızlı yol runtime kilidini görmez (2026-12-29)

Paylaşılan kaba yazan runtime işlevlerini kilitlemek yetmedi; üç ayrı yol daha vardı:
(1) Kodgenin satır içi `push` / `nesne["ad"] = v` / struct dizisi `push`'u kilitsiz `count++` yapıyor. Artık işçi
çalışırken (`aot_canli_isci`) runtime'a gider. 20 bin push'ta 4 thread 80 000 yerine ~62 000 eleman bırakıyordu.
(2) LLVM 16 baytlık değeri iki ayrı yüklemeye böler: etiket bir yazarın, yük ötekinin olur, `int` işaretçi diye izlenir
(SIGSEGV). Kaynakta tek `load` görmek yetmez, **O3'ten önce** `volatile <2 x i64>` yapmak gerekir (`llvm_paylasim.cpp`).
(3) Okuyan `tampon`u `uzunluk`tan önce okursa eski tampona yeni uzunlukla erişir. **Sıra her yerde:** yazan tampon →
uzunluk, okuyan uzunluk → tampon.
**Sonradan eklenen hızlı yol kuralı bilmez:** ham matris döngüsü satır deposunu uzunluktan önce, ayrı blokta okuyordu; yarış
programı 10 koşumda da düşmedi. Bunu zamanlamaya bağlı test değil IR denetimi yakalar: `TULPAR_PAYLASIM_DENETLE=1`
(`tests/yaris_bellek.sh` koşar). Yeni satır içi okuma: önce `count`, sonra `idata`/`items_`.
**Sayaç satırı:** `aot_canli_isci` her yazmada okunur; `aot_hata_yeri` ile aynı önbellek satırındaydı, o da her istekte
yazılıyor. Kendi satırına (`alignas(128)`) alındı; kilitler de öyle.
**Taban tuzağı:** "eski" diye saklanan derleyici tabanın kendisi değildi (#567 içinde yoktu) ve onun bedeli de bu işe
yazıldı (`strcat` +%25 göründü, gerçeği +%4). Ölçmeden önce taban ikilisini commit'inden derle.
**Ölçüm tuzağı:** yarış kapısı pozitif kontrolsüz bir şey söylemez; `tests/yaris_bellek.sh` aynı programları korumasız da
koşar ve çoğunun düşmesini ister.
**Denetim (`thread_lint.cpp`) yazarken:** iş dağıtan döngü (`thread_join(ts[i])`) en az bir kez döner saymazsan her havuz
programı yanlış alarm verir; varsayılan argüman (`serve(port, workers = 0)`) izlenmezse tek thread'li sunucular uyarı alır.

## 7ay. Bir denetimi gevşetince ona dayanan ikinci kanıtı da ara (2026-12-29)

Dizi şekli önbelleği `push` eden döngüye açıldı (hızlı `push` yuvaları ilerletir, yavaş `push` tazeler). Aynı kabulü döngü
sürümlemesi de kullanıyordu: "önbelleğe alındı = gövde şekli bozmaz" deyip 32 bitlik, denetimsiz kopya üretti;
`for (v in a) { push(a, "s"); push(b, v); }` SIGSEGV verdi. Elle yazılan on küçük deneme bulamadı, rastgele üretici on
altıncı tohumda buldu. **Kural:** kabul koşulunu genişleten değişiklik koşulun **bütün** okurlarına bakar; farklı garanti
veren kabul ayrı bayrak taşır (`emit_shape_cache_for_loop`'un `gevsek`i).
**Sözlük karması:** metin anahtarının yoluna eklenen tek satır içi "rakam mı" ayrıştırması `kelimesay`'ı %16 yavaşlattı;
ender dal satır dışına alınır, komşu kıyaslar (`kelimesay`, `hashmap`, `jsonoku`) yeniden ölçülür.
**Derleme:** `cmake --build` sürerken kaynağı düzenlemek nesneyi eski içerikle ama yeni damgayla bırakır; sonraki derleme
onu atlar. Belirti: "bozuk kip hiç yakalanmadı". `touch` edip yeniden derle.
**Bölümlü nesne kapısı:** ld.bfd birleştirilebilir sabitleri (`.rodata.cst16`) girdi nesnesine göre diziyor; bölüm sınırı kayınca
`.rodata` 16 bayt oynayabilir. Kod farkı sanma: `tests/bolumlu_emit.sh` varsayılan kipi adressiz akışla ayrıca ölçüyor.
