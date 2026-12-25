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
- **Yerel değişken GLOBAL'i gölgeliyor** (açık codegen hatası) → probe/test
  yazarken benzersiz ad kullan.
- **Aynı adlı iki fonksiyon**: derleyici uyarmıyor, biri sessizce ölüyor.
  `bolum_git3d` iki kez tanımlıydı; sonra `_ed_capture3` (0 argümanlı eski
  hâli + yeni 1 argümanlı) aynı tuzağa düştü — belirtisi "düzeltmem hiç
  çalışmıyor" oldu. Koruma çalışıyor: `t_no_duplicate_function_names`
  kaynağı okuyup ADI VEREREK kırmızıya dönüyor. **Yeni yardımcıya ad
  verirken önce `grep "func <ad>("`.**
- **`%` yok** → `mod()`/`fmod()`. **`/` bir operand float ise float bölme.**
- **Çoklu dönüş yok** → sonuç global ile döner (`_dk_rect3`, `_ed_ray3`).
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
  `wasm/build_tame_web.sh` (ve NDK varsa `android/build_tame_android.sh`)
  çalıştır, yoksa o hedefi kırmış olursun.

**Derleme YOLU da denetlenmiyordu.** Arşiv sembolleri tamam olsa bile
manifest yazımı / PIC reloc / link bayrakları / NDK bulma kırık olabilir.
Android hedefi "Temmuz'da emülatörde doğrulandı" diye duruyordu ve o günden
bugüne İKİ ayrı kırık sessizce birikti — masaüstü build'i, 59 süit ve tüm
örnekler bu süre boyunca yeşildi, çünkü hiçbiri o hedefi derlemiyordu.
`build.sh suites` artık NDK varsa bir scene3d oyununu Android'e derleyip iki
ABI + manifest üretildiğini denetliyor (~36 sn; scene3d seçildi çünkü tame'i
de içeriyor, tek derleme iki arşivi birden sınıyor). NDK yoksa atlanıyor.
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
(`build_tame_android.sh`, arşivleri üreten). İkisi de yalnız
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
bu sınıfı kapatırdı. Şu an yok.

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
eklerken onu ayrı bir TU'ya koy. Aynı sorun SQLite için hâlâ duruyor —
her ikili 636 KB SQLite taşıyor (boyut; hız değil, statik).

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
değişmedi). `llvm_backend.cpp` içinde `selfrec_*`.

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
- `lib/*.tpr` **derleme zamanında gömülüyor** → değişikliği görmek için
  `cmake -S . -B build-linux` **RECONFIGURE** şart; yalnız `--build` yetmez.
- Kökteki bayat `.a` arşivleri taze derlemeyi gölgeler.
- Koşumları paralel çalıştırma: hepsi CWD'ye `a.out` yazar.
- `./build.sh test` + `suites` aynı anda ~18 GB RAM'e çıkabiliyor → OOM ile
  öldürülebilir; adımları AYRI komutlarda çalıştır.

## 8. Sessiz veri kaybı — [[Editor]]'de tam liste
Belirti hep aynı: hata yok, ekranda bir şey görünmüyor, dosya sessizce
yanlış. Dokuz ayrı örneği [[Editor]]'de tabloda. Ortak kök: **bir işlemin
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
var ama testleri koşmuyor (bkz. CLAUDE.md) — tek işlevsel adımı
`AOT end-to-end smoke`. Hatayı yakalayan tek şey o adım oldu (PR #310).
Yani **macOS'un tüm güvencesi tek bir smoke adımı**; onu zayıflatmak, bu
sınıf hataların doğrudan main'e girmesi demek.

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

## İlgili
[[Testing]] · [[Editor]] · [[Scene3D]] · [[Build System]] · [[Decisions]]

## 8. Engine (Faz 0, `engine/`) — C++ çekirdek tuzakları

### 8a. Park etmiş fiber'lar havuzu tüketince sistem KİLİTLENİR
8 fiber, 32 ebeveyn iş; her ebeveyn 32 çocuk üretip bekliyor. İlk 8 ebeveyn fiber'ları
alıp park etti; çocuklara fiber kalmadı; çocuklar koşmadan ebeveynler uyanamıyor. Sonuç:
16 thread %1548 CPU, 33 dakika, çıktı yok (stdout tam tamponluydu; hangi testin
asılı kaldığı da görünmüyordu — `setvbuf(_IOLBF)` + her testten önce `RUN` satırı).
**Kural:** fiber yoksa iş worker'ın kendi yığınında **satır içi** koşar ve onun `wait()`i
park edemediği için kuyruğa **yardım eder** (iç içe). Havuz boyutu yine init'te (A2),
açlık **sayılır** (`fiber_starved`, `jobs_inline`). Test: `jobs_fiber_pool_starvation_recovers`.

### 8b. `new`/`delete` çifti ELENİR — ayırma kapısı yanlış geçer
C++14 allocation elision: GCC/Clang -O2+ gözlemlenmeyen `new`/`delete` çiftini siler.
`int *p = new int(1); delete p;` sayaçta görünmedi ve **A2 kapısının pozitif kontrolü**
"ayırma yakalandı" yerine "0" dedi — yani kapı çalışıyor sanılırken hiçbir şey ölçmüyordu
([[#1k. Nöbetçi KEŞFETTİĞİNİ sayıyor, ÖLÇTÜĞÜNÜ değil — 50 dedi, 49 ölçtü]] ailesi).
**Kural:** ayırma sayan testte işaretçi **kaçmalı**: `test::escape(p)` (`asm volatile`
engeli). Enjeksiyonun kendisi de bu engeli kullanır.

### 8c. GCC sabit null dereference'ı SİLER — çökme kobayı çökmez
`volatile int *p = nullptr; *p = 42;` -O3'te çökmeden döndü (çıkış kodu 4). Derleyici sabit
null dereference'ı UB sayıp yazmayı kaldırdı; `volatile` pointee'yi korumadı. Crash reporter
testi "rapor yok" diye düştü ve ilk teşhis işleyiciye gitti — suçlu kobaydı.
**Kural:** çökme kobayı adresi derleyicinin **göremediği** yerden okur (`volatile` global).
Yan bulgu: fiber içindeki çökme testinde `js.shutdown()` çağrılmayınca çıkışta worker'lar
serbest bırakılmış arenaya dokunup **başka** bir SIGSEGV üretti; rapor "çıkışta `_dl_fini`"
gösterdi — testin kendi kurulumu ikinci bir çökme üretmişti ([[#7a. Kendi testin yanlışsa, güvenle yanlış sonuç yayınlarsın]]).

### 8d. İkinci mimari, birinci mimarinin göremediğini bulur (libm ulp, FMA)
`math_quat` testi 180°'lik quaternion'a `slerp` uyguluyordu. 180°'nin **iki eşit-kısa yolu**
var; hangisinin seçileceğine `dot(a,b)`'nin işareti karar veriyor ve `dot = c² − s²`,
`sin(π/4)` ile `cos(π/4)`'ün float'ta **son ulp'ta** eşit olup olmamasına bağlı. x86_64
glibc: eşit, dot = 0, yol A, yerelde 10/10 yeşil. macOS arm64 (Apple libm + FMA
birleştirme): dot < 0, yol B, 90° ters, CI kırmızı. Hata `slerp`'te değil, **belirsiz
girdiyi sınayan testte**; 90°/45°'ye alındı.

**Kural:** matematik testinde girdi tekil/belirsiz noktada olmasın (antipodal quaternion,
dejenere üçgen, tam 0 determinant); sonuç tanımlı ama seçim platformun libm'ine kalıyorsa
test "bazen düşen" sınıfına girer ([[#1p. "Bazen düşen" kapı gürültü değil MAKİNE SINIFI olabilir — [makine] satırıyla eşle]]).
Ve simülasyon determinizmi için aynı ders (PLAN.md REV 8): aynı mimari + aynı libm + aynı
FP bayrakları dışında bit eşitliği yok. macOS arm64 CI'ı bu yüzden **ikinci mimari** olarak
değerli: fiber geçişini de, libm farkını da o buldu.

### 8e. Kapsama beklentisi kağıt üstünde hesaplanırken NDC genişliği 1 sanıldı
İlk piksel testi "üçgen ekranın %36'sı" bekliyordu; ölçüm %17.6 dedi. NDC −1..1 arası 2
birim: taban 1.2 → %60, yükseklik 1.2 → %60, alan ½·0.6·0.6 = **%18**. Beklenti yanlıştı,
renderer doğruydu. **Kural:** ölçüm iddiaya uymadığında önce iddiayı hesapla; sayı test
koduna yorumla birlikte girer ki bir sonraki okuyan aynı hatayı yapmasın.

### 8f. "Kare içinde 0 ayırma" kapısı SÜRÜCÜYÜ de sayar
Global `operator new` sayacı süreçteki herkesi sayar: NVIDIA 0/kare, **MoltenVK 28/kare**
(Metal nesneleri), lavapipe kurulumda (LLVM JIT). İlk yazım tek adımlı çizime `== 0` dedi;
lavapipe'ta düştü, MoltenVK'da düştü, NVIDIA'da geçti — yani yerelde yeşil, iki CI
sürücüsünde kırmızı ([[#1p. "Bazen düşen" kapı gürültü değil MAKİNE SINIFI olabilir — [makine] satırıyla eşle]]
ailesi, bu kez sürücü sınıfı). **Kural:** iddiayı ikiye ayır. (a) *bizim kod* kare içinde
ayırmaz → sürücüsüz harness'ta 0 (Faz 0 kapısı, kesin). (b) *sürücünün* kare ayırması cihaz
verisidir → ölçülür, basılır, **iddia edilmez** — ilk yazım "kararlı" (büyüme yok) diyordu, lavapipe
`[425 113 113 112 114]` verdi ve 114 > 113 ile düştü: LLVM JIT arka plan thread'leri bir-iki ayırma
oynatıyor. Sızıntı testi sürücüsüz yolda yapılır. Kurulum (pipeline, image, JIT) kareden ayrılır; kurulum
ayırması serbest ve bilgi.

### 8g. GCC'nin geçirdiği şablon başlığını Clang reddeder — push'tan önce clang sözdizimi
`ecs.hpp`'de `World::each` şablonu, sınıftan **sonra** tanımlanan `Archetype`'ı kullanıyordu.
GCC bağımlı olmayan adları örnekleme anına erteledi ve geçti (yerel 41/41); macOS CI (clang)
tanım anında çözdü: `subscript of pointer to incomplete type 'Archetype'`. Bir CI turu gitti.
**Kural:** yapılar şablonu kullanan sınıftan önce tanımlanır; push'tan önce
`engine/tools/clang_syntax_check.sh` (clang++ varsa tüm engine kaynaklarını `-fsyntax-only`
ile geçirir, third_party hariç). İkinci mimari/ikinci derleyici CI'ı burada da işini yaptı
([[#8d. İkinci mimari, birinci mimarinin göremediğini bulur (libm ulp, FMA)]]).

### 8h. Üçüncü parti job'lar fiber yığınını taşırır — bekçi sayfa yakaladı
Jolt'un çarpışma job'ları (`PhysicsSystem::ProcessBodyPair`) büyük yerel yapılarla çalışır;
64 KB fiber yığınında **bekçi sayfaya** çarptı ve SIGSEGV verdi (gdb: 4 thread aynı fonksiyonda).
Ölçüm: 64 KB çöker, 128 KB geçer; varsayılan 256 KB. Bekçi sayfa olmasaydı komşu fiber'ın
yığını sessizce ezilir, "bazen" bozulan fizik olurdu. **Kural:** üçüncü parti kodu fiber'da
koşturmadan önce yığın ihtiyacını **ölç** (env ile boyut tara), bekçi sayfayı asla kaldırma;
ağır işler için ayrı "büyük yığın" havuzu adayı. Sızma değil, sınır: Tuzaklar 8a'nın kardeşi.

### 8i. Auto-merge ilk yeşilde birleştirir — sonraki push KAPALI PR'a gider ve kaybolur
#319 için bir düzeltme daha push'landı (MoltenVK doğrudan yükleme + CI ICD yolları). Bir önceki
commit'in koşumu o sırada yeşile dönmüştü; auto-merge PR'ı **hemen** birleştirdi. Sonraki push
kapalı PR'ın dalına indi, hiçbir yere girmedi, hiçbir uyarı yoktu. Fark edilmesi: sonraki PR'da
macOS "Vulkan cihazı yok" dedi; main'de `moltenvk_direct` yoktu, dalda vardı.
**Kural:** PR yeşile döndükten sonra o dala push yapma; yeni değişiklik = yeni dal, yeni PR.
Birleşme sonrası `git diff origin/main origin/<dal> --stat` **boş** olmalı (#318'de yapıldı, #319'da
atlandı). Squash merge'te `git log main..dal` her zaman dolu görünür, kanıt **dosya farkı**dır.

### 8j. "Cross-platform deterministic" define'ı tek başına yetmez — FMA birleştirmesi derleyicinin
Jolt `JPH_CROSS_PLATFORM_DETERMINISTIC` ile x86 ↔ ARM bit eşitliği vaat eder; bizim vendored derlemede
arm64 CI farklı özet verdi (`5dc4…` vs `4087…`). İki sebep, ikisi de bizim: (1) sahne kurulumunda
`axis_angle` → `sinf/cosf` → libm (8d'nin aynısı, fizik sahnesinde); (2) AArch64'te GCC/Clang
`a*b+c`'yi varsayılan olarak FMA'ya **birleştirir**, x86_64'te `-mfma` olmadığı için birleştirmez —
aynı kaynak, farklı yuvarlama. Jolt'un resmi `Build/CMakeLists.txt`'i `-ffp-contract=off` koyuyor;
upstream cmake'i atıp glob ile derleyince bayrak da gitti. **Kural:** üçüncü parti kütüphaneyi kendi
CMake'inle derliyorsan upstream'in bayraklarını **oku ve taşı** (özellikle FP); belirlenimlilik
iddiası ikinci mimaride altın özetle sınanmadan kabul edilmez; giriş verisi libm'den geçmemeli.

### 8k. Vulkan'da y ters çevrilmiş projeksiyon + GL alışkanlığı `CLOCKWISE` = zemin kaybolur
`Mat4::perspective` Vulkan NDC için y'yi ters çevirir. GL tarzı (çevirmeyen) projeksiyonda
dünya-CCW üçgen framebuffer'da CW görünür ve `VK_FRONT_FACE_CLOCKWISE` doğrudur; y'yi ters
çevirince sarım **geri** CCW olur. "Y'yi çevirdim, sarım da dönmüştür" diye CW koyunca tek yüzlü
zemin kayboldu, küpler iç yüzleriyle karanlık çizildi (normal ışığa ters → yalnız ambient) —
sahne "çalışıyor ama karanlık" göründü. **Sarım testi:** headless karede tek yüzlü zemin var mı.
Kural: ters çevrilmiş projeksiyon + `COUNTER_CLOCKWISE`; ikisini aynı yerde belgele.

### 8l. Swapchain kare yuvası ile renderer kare yuvası ayrı sayılırsa GPU'nun okuduğu UBO'ya yazılır
Renderer `begin_frame(frame_i % 2)` ile UBO yuvasını, swapchain kendi `frame_` sayacıyla fence
yuvasını seçiyordu. Acquire başarısız olunca (OUT_OF_DATE, yeniden boyutlandırma) swapchain
sayacı durur, uygulama sayacı ilerler → iki yuva ayrışır, fence beklenen yuva ile yazılan yuva
farklı olur. **Kural:** kare yuvası tek kaynaktan gelir (`FrameContext::frame_index`), renderer
onu alır. Ayrıca fence'i **gönderimden hemen önce** sıfırla: acquire'da sıfırlayıp gönderemeyen
kod bir sonraki `vkWaitForFences`'i sonsuza kadar takar.

### 8m. SUBOPTIMAL'i "yeniden yarat" saymak Android'de kareyi 3 katina cikarir
Telefonda demo 20 fps kosuyordu; alt zamanlayicilar toplami 6 ms iken kare 51 ms'ti — yani sure
**olculmeyen** yerdeydi. Sebep: `vkQueuePresentKHR` her kare `VK_SUBOPTIMAL_KHR` donuyordu ve kod
onu `needs_recreate` sayip **her karede swapchain'i yeniden kuruyordu** (~45 ms). Android'de
SUBOPTIMAL kalicidir: swapchain'in `preTransform`'u yuzeyin `currentTransform`'undan farkliysa
(biz IDENTITY istiyorduk, panel dikey oldugu icin yuzey ROTATE_90 istiyordu) her kare boyle doner ve
**yeniden yaratmak bunu duzeltmez**. Kurallar: (1) yalniz `OUT_OF_DATE` yeniden yaratma sebebidir,
SUBOPTIMAL **sayilir ve raporlanir**; (2) dogru cozum **on-dondurme**: `preTransform = currentTransform`,
90/270'te goruntu olcusu devrik, projeksiyon clip uzayinda dondurulur (kompozitorun tam ekran
dondurme gecisi de kalkar); (3) genel ders: **alt zamanlarin toplami ust zamani tutmuyorsa olculmeyen
bir is vardir** — once o bosluga zamanlayici koy, tahmin etme. Olculdu: 20 fps -> 59.9 fps.

### 8n. `adb shell`den kosan ikili GPU'yu GORMEZ — olcum APK surecinde yapilir
Telefona `adb push` edilen `engine_tests`/`engine_demo` calisti ama `vkEnumeratePhysicalDevices`
**0 cihaz** dondurdu (`vkCreateInstance` basariliydi, loader 1.1, `VK_KHR_android_surface` vardi).
`/dev/mali0` shell kullanicisina rw gorunuyor; engel SELinux/HAL tarafinda, uygulama surec baglami
gerekiyor. Yani "telefonda kostu, GPU yok" sonucu **cihaz hakkinda degil, kosum baglami hakkindadir**.
Cozum: NativeActivity host (`engine/app/android_main.cpp`, `libtulparengine.so`) — testler de demo da
APK **surecinde** kosar (`debug.tulpar.mode` ozelligi secer), stdout boruyla logcat'e ve
`files/engine_log.txt`'ye gider. Ek tuzaklar: Huawei'de `run-as` calismiyor ("/data has wrong owner")
→ cikti **harici** dizine (`/sdcard/Android/data/<pkg>/files`) yazilir ve `adb pull` ile alinir;
logcat halkasi dakikalar icinde tasar, **dosya asil kaynak, logcat yedek**.

### 8o. Plan "zorunlu" dediyse bile gercek cihaz vermeyebilir — kapiyi rapora cevir
Plan L2 "zorunlu feature" listesi (`descriptorIndexing`, `timelineSemaphore`, `bufferDeviceAddress`)
ilk gercek cihazda (Mali-G72, Vulkan **1.1**, 2018 surucusu) **ucu de yoktu** ve `Device::init`
cihazi reddediyordu: motor telefonda hic acilmiyordu. Bunlar Vulkan 1.2 cekirdegi; 1.1 cihazda
uzanti bicimleri de yok. Duzeltme: `require_mandatory` varsayilan **false**, eksikler
`DeviceCaps::missing_mandatory` ile **raporlanir** ve test `[bilgi]` satiri basar (kapi degil, cihaz
verisi). Ders: "baseline sartimiz" cumlesi de bir hipotezdir; ilk cihaz onu curutebilir. Kapiyi
silme — rapora cevir ve eksik yol yedegini yaz.

### 8p. Bump ayirici + pencere omurlu kaynak = her yeniden boyutlandirmada sizinti
`Device::allocate` blok ayiricidir (64 MB blok, bump, **geri vermez**) — sahne omurlu kaynaklar icin
dogru, ucuz ve belirlenimli. Ama swapchain derinlik goruntusunun omru **pencereye** baglidir: her
yeniden boyutlandirma/dondurme yeni bir derinlik ayirir ve eskisi blokta gomulu kalir. 2159x1080 D32
= ~9 MB; birkac dondurme bir bloku, birkac blok yuz MB'lari yer. Kural: **omru farkli olan kaynak,
ayirma stratejisi de farkli olmali** — pencereye bagli olanlar `allocate_dedicated`/`free_dedicated`
ile. Testin pozitif kontrolu sart: ayni donguyu blok ayiriciyla kosup **buyudugunu** gosteremiyorsan
test bir sey olcmuyor olabilir.

### 8q. Boru hattinin `depthBias` birimi SURUCUYE baglidir — Mali'de golgeyi tamamen sildi
Golge haritasi akne'sine karsi standart recete `VkPipelineRasterizationStateCreateInfo::depthBias`
(constant 1.25 / slope 2.0). NVIDIA'da dogru gorundu; **Mali-G72'de golge hic cikmadi**. Sebep:
`depthBiasConstantFactor` "en kucuk cozulebilir derinlik farki r" cinsindendir ve **r
implementation-defined**'dir (D16 gibi sabit noktali formatlarda surucuye gore degisir). Mali'de r
buyuk cikinca tum golge yuzeyi isik tarafina itildi (asiri peter-panning) ve sahne golgesiz kaldi —
hicbir hata, hicbir uyari, yalniz "golge yok". **Kural:** egilim cihazdan bagimsiz birimde olsun —
golge aramasini DUNYA uzayinda normal boyunca kaydir (`shadow_params.w` metre) + derinlik uzayinda
kucuk sabit. `depthBias` kullanma. Genel ders: bir gorsel ozelligin "calistigi" yalniz gelistiricinin
GPU'sunda dogrulanmissa **dogrulanmamistir**; ikinci saticinin GPU'su sart.
**Kapi:** `renderer_shadow_map_actually_darkens` — golge ACIK/KAPALI iki kareyi karsilastirir ve
koyulasan piksel sayar; kendi **negatif kontrolu** var (6 m kaydirma → golge kacar, koyulasan 0),
yani ariza moduna duyarli oldugu gosteriliyor. Masaustu ve telefon ayni sayiyi verdi (2433 piksel).

### 8r. 2B arayuz framebuffer uzayinda cizilirse on-dondurmede 90 derece yatar; atlas tasarsa "font yok"
Iki cihaz-ozel tuzak, ikisi de yalniz telefonda gorundu. (1) HUD framebuffer piksel uzayinda
ciziliyordu; Android on-dondurmede framebuffer dikeydir (1080x2159), gorunen ekran yatay — metin
ekranin sol kenarinda 90 derece yatik cikti. Kural: UI **mantiksal** (gorunen) uzayda cizilir ve 3B
projeksiyonla **ayni aci** kadar dondurulur (`ui.vert` push sabiti); dokunmatik koordinatlar da o
uzaydadir. (2) Font atlasi 28 px x 2x oversample x 213 glif 512x512'ye sigmadi; `stbtt_PackFontRanges`
0 dondurdu, `Font::load` false dondu ve demo "font yok" dedi — masaustunde 14 px'te siginca gorulmedi.
Kural: sigmazsa atlasi buyut (2048'e kadar) ve sebebi bas; "yukleme basarisiz"i dosya yoklugu sanma.

### 8s. Dogrulama katmani "ETKIN" ama mesaj kanali yok = sahte yesil; Mali linter iki gercek ihlal buldu
Telefonda (Huawei P20 Pro, Android 10) Khronos dogrulama katmani APK'nin lib dizininden yuklendi,
`caps.validation_layer=true` yazdi, "0 hata" dedi — ama hicbir mesaj gelmiyordu: `VK_EXT_debug_utils`'i
ICD/yukleyici `vkEnumerateInstanceExtensionProperties(nullptr)` listesinde vermiyor, uzantiyi **katman**
saglar ve o liste yalniz katman adiyla sorgulaninca gorunur. Messenger yaratilmadi, "0 hata" olcum degildi.
Yakalayan sey pozitif kontroldu: LOD kirpan sampler Arm uyarisi vermeliydi, 0 -> 0 kaldi. Kural: (1) katman
varsa uzantiyi katmanin kendi listesinden de ara; (2) `caps.debug_messenger` yoksa dogrulama testleri
GECMEZ (0 hata iddiasi yok); (3) her "0 uyari" kapisinin yaninda uyariyi kasten tetikleyen kontrol olsun.
Ayrica linterin ilk kosumu iki gercek Mali ihlali buldu: her iki sampler `maxLod`'u kirpiyordu
(`BestPractices-Arm-vkCreateSampler-lod-clamping`; kural `maxLod = VK_LOD_CLAMP_NONE`, mip araligini
image view sinirlar). PerfDoc arsivlenmis; ardili bu katmanin `validate_best_practices_arm` ayari
(`rhi/device.cpp`, `VK_EXT_layer_settings` pNext ile). Masaustunde katman `~/.local/share/vulkan/explicit_layer.d`
altinda (LunarG SDK'dan yalniz katman); telefona `engine/tools/fetch_vvl_android.sh` + `android_run.sh tests`.
Ayni turda iki ek bulgu: (a) `compositeAlpha=OPAQUE` Huawei yuzeyinde desteklenmiyor (yalniz INHERIT) — yillarca
tanimsiz davranisla calisirdi; yuzeyin `supportedCompositeAlpha`'sindan sec. (b) Katmanin
`sparse-index-buffer` taramasi alt-ayirmali tamponun **blok basini** okur (offset yok, VVL issue 45): "%0.00"
sahte pozitif. Kural: katmanin dogru olcemedigi seyi kendin olc (`Renderer::sparse_mesh_count`) ve dususu
kimlik adiyla, gerekcesiyle yap; "Arm uyarilarini yok say" gibi genel filtre asla.

### 8t. Tracy: bos iz dort ayri sebepten gelir — port kacirma, dinamik srcloc, kesik baglam, NO_EXIT
Tracy istemcisi motora baglaninca (ENGINE_TRACY) yakalama uc saat boyunca "0 bolge" verdi; her seferinde sebep
farkliydi. (1) Onceki telefon kosumundan kalan `adb forward tcp:8086` masaustunde 8086'yi tutuyordu:
`tracy-capture 127.0.0.1` sessizce telefona (kapali uygulamaya) baglandi, iz 400 bayt. Kural: yakalamadan once
`ss -ltnp | grep 8086` — kim dinliyor? Betik denetler ve forward'i sonda kaldirir. (2) Dinamik kaynak konumu
(`___tracy_alloc_srcloc_name`) ile acilan bolgeler yakalanir (5994) ama `tracy-csvexport` istatistiginde
gorunmez; ad basina statik `___tracy_source_location_data` tablosu kullan. (3) `TracyCZoneCtx` yalniz `id` +
`active` olarak saklanip `zone_end`'de yeniden kurulunca `TRACY_ON_DEMAND` altindaki `connectionId` alani
kaybolur ve `___tracy_emit_zone_end` sessizce doner: bolgeler acilir, hicbiri kapanmaz. Baglami ham bayt olarak
butunuyle sakla (`memcpy`, sizeof static_assert). (4) `TRACY_NO_EXIT` sunucu yoksa cikista SONSUZA dek bekler
(engine_tests asili kaldi); kullanma, yakalama penceresini kosumun icinde tut. Ayrica: `pkill -f <ad>` kendi
kabuk komut satirini da eslestirir ve tool cagrisini oldurur (cikis 144); `pkill -x` kullan.

### 8u. `alloc_array_zeroed<T>` kurucu calistirmaz: `-1` varsayilani sessizce 0 olur
`ModelMesh::skin = -1` (yok) varsayilaniyla eklendi; `out->meshes = arena.alloc_array_zeroed<ModelMesh>(n)` bellegi
sifirlar, kurucuyu CAGIRMAZ — her mesh "skin 0" oldu, dama kupu icin `cgltf_accessor_read_uint(nullptr)` cokme.
Testler 67/67'den "COKME testi: content_gltf_loads_checker_cube" a dustu; yeni test gecerken eski test cokuyordu.
Kural: zeroed dizilerde "yok" anlami 0 olsun (indeks+1 sakla) ya da alani acikca yaz; `alloc_array_zeroed` ile
"varsayilan uye degeri" birlikte kullanilmaz. Ayni sinif: `ModelClip::skin = -1`, `ModelMaterial::image = -1`.

### 8v. AGDK Swappy ilk sunumda asilir: sebep `SwappyVk_setQueueFamilyIndex` eksikligi, sinif yukleyici hatasi DEGIL
Ilk teshis (emulator, 2026-09-14) logcat'teki `SwappyDisplayManager ... InMemoryDexClassLoader ... couldn't find
"libtulparengine.so"` satirina takildi ve "API >= 30 Java simi" diye yazildi; telefon (Android 10) ayni sekilde asilinca
varsayim coktu. A/B (2026-09-15): gomulu dex'i APK'ya koyup (`classes.dex`, hasCode=true) hata susturuldu ama asilma
surdu; dex'siz + `SwappyVk_setQueueFamilyIndex(dev, queue, aile)` init'ten once → 59.8 fps. Aile bildirilmeyince 3
sunum "tamamlanir" (SwappyVk_queuePresent doner), sonra ana thread `binder_ioctl_write_read` beklemesinde kalir —
goruntu hic ekrana ulasmaz, acquire donmez, ekran siyah. Kural: (1) Swappy'de kuyruk ailesi ZORUNLU (basliktaki
"needs to know" ciddiye alinir), (2) "init basarili" hicbir sey demek degil — kare sayaci ilerlemeli, (3) logcat'teki
ilk kirmizi satir kok neden olmayabilir; A/B ile ayir. Bekci: 15 s ilerleme yoksa host /proc durumunu basar ve cikar
(siyah ekranda 300 s bekleme yok). Swappy acikken sunum yolunda kare basina 7 `operator new` var (olculdu).

### 8w. CI macOS'un GPU'su sanal ("Apple Paravirtual device"): piksel kapilari orada olculmez
PR #321'in ilk tam macOS kosumunda (daha once engine_tests fizikten sonra cokuyordu; bu kosumda cokme yok,
sebebi bilinmiyor) 6 renderer/content testi dustu: golge koyulasmadi, nokta isik kirmizi piksel vermedi, dama
dokusu keskin gecis vermedi, LOD silueti, iskeletli boru hic cizilmedi, sRGB yedek yolu farkli — hepsi piksel
sonucu. Ayni testler RTX (Linux), lavapipe (CI Linux), Mali (telefon) ve gfxstream (emulator) ile gecer. Karar:
`test::gpu_is_virtual` ile bu cihazda piksel kapilari GORUNUR ATLANDI; CPU tarafi (analitik skinning, meshopt
istatistigi, KTX2 cozumu) kosmaya devam eder. Gercek bir Mac'te MoltenVK sonucu ayri konu (olculmedi).


### 8x. Bilesen bitleri kapaliyken alanlar veri degildir: esitlik/no-op tespiti bilesene gore
`SceneEntity` tum bilesenlerin alanlarini tasir (model, animasyon, isik, govde); dosyaya yalniz biti acik olanlar
yazilir. Ilk `scene_entity_equal` her alani karsilastirdi: testin kopyalanan `e`'sinde kalan `phase`/`asset`
(bileseni kapali) yaz→oku sonrasi varsayilana dondu, gidis-donus kapisi 3 varlikta dustu — metin baytlari ise
AYNIYDI. Ayni hata gunlukte no-op tespitini de bozar (bilesen kapali alan degisince "islem" kaydedilir). Kural:
esitlik = dosyaya giden alanlar; bit kapaliysa alan yok sayilir. Kapi: `scene_text_roundtrip_is_deterministic`.

### 8y. fish kabugunda `set -- $x` bash degil: deney degiskenleri bos kalir, A/B ikisi de varsayilanla kosar
Bash tool bu makinede fish acar. `for exp in "A VAR=0" "B VAR2=0"; do set -- $exp; kv=$2` fish'te bolme yapmaz:
`$kv` bos, iki "farkli" kosum da ayni yapilandirmayla gecti ve sonuc "ikisi de calisiyor" gibi gorundu (2026-09-15,
Swappy A/B). Kural: cok adimli/degiskenli deneyler `bash betik.sh` dosyasiyla kosulur; kosumun basinda etkin
degiskenler loga basilir (`[android] swappy DENEY: ...` satiri gibi) — cikti tarafinda dogrulanmayan deney yok sayilir.

### 8z. Huawei'de `abort()`/tombstone logcat crash tamponuna dusmez; takilan thread'i surec icinden teshis et
Bekci `abort()` etti, surec oldu ama `logcat -b crash` 0 satir, "F DEBUG" yok; boru uzerinden yazilan son satirlar da
surecle birlikte kayboldu (stdout okuyucu thread'i olur). Sonraki kosumun `logcat -c`'si onceki kaniti da sildi.
Kural: (1) teshis surec icinden: `/proc/self/task/<tid>/{stat,wchan,syscall}` + SIGUSR1 ile `crash_capture_frames`
(kesilemez beklemede yanit vermez, wchan yine konusur), sonra `usleep` + `_exit` (boru bosalsin), (2) kosum betigi
surec olunce beklemeyi keser (`pidof`), (3) kanit iceren logcat'i bir sonraki kosumdan ONCE dosyaya cek.

### 8aa. Renderer istatistiği kayıtta sayılır: `record`tan önce okunan `draws` önceki karenindir
`Renderer::draw()` kuyruğa ekler, `stats_.draws` ancak `record()`ta atanır. Blob runtime testi `rt.draw()`un hemen
ardından `ren.stats().draws == 6` bekledi, 0 gördü — "runtime hiç çizmiyor" sanıldı; çizim kuyruktaydı, sayaç henüz
güncellenmemişti (2026-09-15). Kural: istatistik kayıt/submit **sonrasında** okunur; "0 çizim" görünce önce sayacın
ne zaman güncellendiğine bak, kuyruğun boş olduğuna değil. Kapı: `scene_runtime_draws_blob_entities_offscreen`
(kayıt sonrası sayı + piksel farkı; boş-boş 0 kontrolü).

### 8ab. Ön-döndürme unutulunca 3B yan yatar ama HUD DÜZGÜN görünür — ekran görüntüsü yanıltır
Tulpar köprüsünün ilk emülatör koşumunda zemin neredeyse dikeydi, küre elipse dönmüştü; **HUD yazısı ise
tertemiz ve düz** duruyordu. Sebep: projeksiyon fiziksel (döndürülmüş) framebuffer oranıyla kuruldu ve
`swap.rotation_radians()` clip uzayında uygulanmadı — oysa `ui_begin` dönüşü zaten parametre olarak alıyor,
o yüzden arayüz doğru çıktı. Kural: Android'de en-boy oranı **logical_extent**'ten, projeksiyon
`Mat4::rotate({0,0,1}, rotation)` ile çarpılır (demo_app bunu yapıyordu, köprüye taşınmadı). "Arayüz düzgünse
render de düzgündür" çıkarımı YANLIŞ; iki yol dönüşü ayrı alıyor. Tuzaklar 8k/8r'nin köprüdeki tekrarı.

### 8ac. Tulpar'da bit kaydırma ve onaltılık literal yok; `log` doğal logaritmadır
Köprü sarmalayıcısı ilk sürümde `(r << 24) | ...` ve `0xE63946FF` yazdı: **ikisi de lexer'da yok**, gömülü
kütüphane sessizce ayrıştırılamadı ve hata "senin dosyanda 44. satır" diye değil, `(stdin):44` diye çıktı
(gömülü kaynak). Ayrıca `log("...")` yazınca "fonksiyon bulunamadı" değil, **matematik `log`una** çakışma
alınır — sarmalayıcı `logla()` oldu. Kural: yeni bir `lib/*.tpr` yazarken renk paketlemeyi `tame`'in
`rgb()`'sinden (çarpma), ad seçimini ise typeinfer builtin tablosundan doğrula.

### 8ad. Girdi cihazı yokken erken dönen doğrulayıcı, yanlış tuş adını SESSİZ yutar
`teng_key_down` önce `if (!g->in) return 0;` yapıyordu: headless'ta (ve Android'de klavye yokken) yanlış
yazılmış `"SPCAE"` hiç şikâyet etmeden hep false döndü — "tuş çalışmıyor" hatası saatlerce sürebilirdi.
Kural: **ad/arg doğrulaması önce, cihaz kontrolü sonra**; doğrulama hatası her kipte loglanır. Kapı:
`bridge_runs_a_scripted_game_headless` geçerli adın sayaç artırmadığını (kontrol) ve geçersizin artırdığını ölçer.

### 8ae. `install_run.sh` paket adını sabit tutuyordu — her yeni oyunda "Activity does not exist"
`tulpar build --target=android` paket adını **çıktı adından** türetiyor (`dev.tulparlang.<ad>`), oysa koşum
betiği `dev.tulparlang.game` diye başlatmayı deniyordu; APK kuruluyor, `am start` "Error type 3" veriyordu.
Betik artık paketi APK'nın yanındaki staging manifest'inden (ya da `TULPAR_ANDROID_PKG` / aapt2) okuyor ve
başlarken basıyor. Kural: kurulum ile başlatma arasındaki kimlik **tek yerden** gelmeli.

### 8af. Profiler çalışma tamponu kare kapasitesinin İKİ KATI olmalı; azı 300. karede süreci abort eder
`Profiler::frame_stats(scratch, count)` tamponun ilk yarısını örnek, ikinci yarısını sıralama alanı olarak
kullanır ve `scratch.size() >= count*2` assert'ler. Köprü 600 kapasiteyle 600'lük tampon verdi: 300 kareye
kadar sorunsuz, sonrasında **kapanışta** `ENGINE_ASSERT` → SIGABRT. Sinsi tarafı: masaüstü koşumlarım 120–200
kareydi, hiç düşmedi; emülatörde 1984 kare koşan oyun **kapanışta çöktü ve ben fark etmedim**, çünkü logda
"kapanis" satırının yokluğuna değil, hata satırının varlığına bakmıştım. Aynı hata `editor_app.cpp`'de de
duruyordu (3 karelik headless koşum yüzünden hiç patlamamıştı). Kural: tampon = 2 × `frame_capacity`; ve
"bitiş satırı YOK" da bir hata işaretidir, sessiz başarı sayılmaz. Kapı: köprü testi 365 kare koşar.

### 8ag. Android varlıkları ALT DİZİNE montaj edilir ama `AAssetManager_openDir` alt dizin adı vermez
`tulpar build --target=android` varlık dizinini kaynak yoluyla montaj ediyor
(`TULPAR_ANDROID_ASSETS=examples/assets` → APK'da `assets/examples/assets/...`), böylece masaüstündeki göreli
yol cihazda da tutuyor. Ama native `AAssetManager_openDir(mgr, "")` yalnız **o dizindeki dosyaları** listeler,
alt dizin adlarını vermez — kök taraması hiçbir şey bulamaz ve oyun "varlık yok" der. Dizin adlarını yalnız
Java tarafındaki `AssetManager.list()` veriyor. Köprü host'u JNI ile özyinelemeli geziyor (dizin = list()
boş değil), `mkdir` + çıkarma yapıyor ve sayıyı logluyor (`varlik 21 dosya, 7 dizin`).

### 8ah. Gölge atlasında iki tuzak: komşu kademeye taşan PCF ve kenetlenmemiş kutunun "yürüyen" gölgesi
Kademeler tek dokuda yan yana durunca 3x3 PCF tile sınırında **komşu kademenin** derinliğini okur ve orada
ince bir yanlış gölge şeridi çıkar; çözüm örneklemeyi tile'ın bir texel içinde tutmak (`inset`). İkincisi:
kademe kutusunun merkezi odakla (kamera) birlikte sürekli kayarsa gölge kenarları her karede yarım texel
oynar ve statik sahnede bile "yürür"; çözüm merkezi **ışık uzayında texel katına yuvarlamak**
(`cascade_matrix`). İkisi de açılışta görünmez, hareket edince ortaya çıkar — bu yüzden tek kare ekran
görüntüsü bu sınıfı doğrulamaz.

### 8ai. Son işlem yolu kendi temizleme rengini kullanır: bloom'u açınca gökyüzü siyaha döner
Post açıkken sahne artık çağıranın hedefine değil **iç HDR hedefine** çiziliyor ve o hedef `post_clear` ile
temizleniyor (varsayılan siyah). Bloom A/B ölçümünde 112 bin piksel fark çıktı; bakınca farkın çoğu hale değil
**arka plandı** — post kapalıyken mavi-gri olan gökyüzü açıkken simsiyahtı. İç hedefin temizleme rengi, post
kapalıyken kullanılan hedefin rengiyle eşitlenince fark 26 bine indi ve geriye yalnız gerçek hale kaldı.
Kural: yeni bir geçiş zinciri eklerken **temizleme/clear değerleri de sözleşmenin parçasıdır**; A/B ölçümünde
"fark var" yetmez, farkın NEREDE olduğuna bak.

### 8aj. Bayat arşiv denetimi TEK sembol ailesine bakıyordu: "temiz" derken web hedefi tamamen kırıktı
`tests/dist_archive_audit.py` tam olarak "arşiv bayat mı" sorusunu eyleme çevirmek için yazılmıştı, ama yalnız
`aot_tm_*` (tame) tablosuna bakıyordu. Ölçüldü (2026-09-15): denetim **"dist arsiv denetimi temiz"** dedi, aynı
anda `tulpar build --target=web` **her** oyunda `undefined symbol: aot_intern_string` ile düşüyordu — çekirdek
runtime sembolü tablonun dışındaydı. Aynı kör nokta Android'de de vardı: `aot_http_request` yoktu, yani skor
tablosu kullanan her Android derlemesi link'te ölecekti. Kural: denetim, **codegen'in adıyla bildirdiği** sembol
kümesini (LLVMAddFunction literalleri + tablolar) hedefin arşiv kümesine karşı denetlemeli; `nm` çıktısında
**tür harfi U olan satır TANIMSIZ demektir**, onu "var" saymak denetimi sahte yeşile çevirir. Hedefte bilerek
olmayan aileler (async, TLS) sebebiyle listelenir, sessizce yok sayılmaz.

### 8ak. wasm32'de işaretçi 4 bayt: codegen'in sabitlediği nesne başlığı 32 değil 20 bayt
AOT, dizi erişiminin hızlı yolunu satır içi GEP ile yapıyor ve `ObjArray` düzenini kendi kuruyordu —
başlık dolgusu **sabit 28 bayt** yazılmıştı, yani 64-bit varsayımı. wasm32'de `Obj` 20 bayt (işaretçi 4), bu
yüzden runtime'ın `static_assert`'leri web derlemesini kırıyor, `wasm/dist` tazelenemiyor ve hedef sessizce
çürüyordu. Üstelik `backend->target_web` **`llvm_init_types`'tan SONRA** atanıyordu: tip gövdesi kurulurken
bayrak hep 0 görünüyordu. Kural: hedefe bağlı her düzen kararı, bayrağın **kurulduğundan emin olunan** noktadan
sonra alınır; runtime'daki düzen kilidi de iki işaretçi boyutunu ayrı ayrı sabitler, tek bir 64-bit iddiası
yazmak 32-bit hedefi kapatır.

### 8al. Her GPU kapısı kendi `VkInstance`'ını açarsa, SONRAKİ kapılar sessizce ATLANDI'ya düşer
Ölçüldü (2026-09-15, bu makine): her `vkCreateInstance` NVIDIA ICD'sini `dlopen`'lıyor, `libnvidia-tls.so`
initial-exec TLS istiyor ve glibc'nin "static TLS surplus" alanı dlopen/dlclose döngülerinde **geri
verilmiyor**. Süreçte belli sayıda instance'tan sonra yükleyici `cannot allocate memory in static TLS block`
→ `Found no drivers!` diyor ve `vkCreateInstance` `VK_ERROR_INCOMPATIBLE_DRIVER` dönüyor. Sonuç sinsi: yeni
bir GPU kapısı EKLEMEK, kendisi geçerken **sonradan koşan başkalarının** kapılarını (editör ImGui, ışık
gizmosu, köprü) görünür `skip`'e düşürüyor — takım yeşil kalıyor ama kapı sayısı sessizce eriyor. Kural: yeni
GPU kapıları **cihazı/instance'ı paylaşsın**; ayrı instance yalnız doğrulama sayaçlarını kirletmemek gibi
gerçek bir sebep varsa açılsın. Belirti: "geçen test sayısı aynı ama ATLANDI arttı".

**Mekanizma ölçüldü (2026-09-16):** sebep Vulkan değil, **glibc'nin statik-TLS fazlası**. NVIDIA ICD'si
`dlopen` edildiğinde aldığı statik-TLS bloğunu kapanışta geri vermiyor; her yeni `VkInstance` bir tur daha
tüketiyor ve süreç sınıra dayandığında sonraki `dlopen` başarısız oluyor — üst katmana "Vulkan cihazı yok"
diye görünüyor. Yani hata, onu tetikleyen kapıda değil **ondan sonrakilerde** patlıyor; yeni bir kapı
eklemek, kendisi geçerken başkalarının kapısını eritiyor. Somut vaka: beş yeni PBR kapısı kendi
instance'ını açtı ve **25 kapı** sessizce ATLANDI'ya düştü (149/149/0 → 159/1/25). Düzeltme: beş kapı tek
bir paylaşılan cihazı kullanıyor ve cihaz süreç boyunca yaşıyor. 8an yüzünden paylaşılan cihaz **kendi
`VkApi` tablosunu** kullanmalı — aynı dosyadaki başka kapılar kendi cihazlarını açıp kapatıyorsa ortak
tabloyu ezerler.

Denetlenebilir kural: `engine_tests` özeti **atlanan sayısını da basıyor**; GPU'su olan bir makinede o sayı
**0 olmalı**. "X passed" tek başına yeşil sayılmaz.

### 8am. Türetilmiş ama DİSKTE DURAN dosya bayatlayınca kapı sessizce "atlandı"ya düşer
`examples/assets/arena.sahneb` türetilmiş (gitignore'lu) bir dosya; sahne blob formatı **sürüm 2**'ye
çıkınca diskteki kopya v1 kaldı. Motor onu doğru biçimde reddediyordu, ama `tests/engine_bridge.test.tpr`'nin
sahne kapısı "dosya açılamadı → görünür atlama" yoluna düşüyor ve suite **yeşil** kalıyordu: kapı vardı, bir
şey ölçmüyordu. Kural: türetilmiş girdi kullanan kapı, dosyayı **kendisi üretmeli** (test derleme adımını
çağırmalı) ya da bulamadığında ATLAMAK yerine KIRMIZI olmalı. Aynı sınıf: `wasm/dist` ve `android/dist`
arşivleri (Tuzaklar 8aj). Genel kural: "atlandı" sayısı sessizce artıyorsa, kapılar erimiş demektir.

### 8an. Aynı `VkApi` tablosuyla ikinci cihaz açmak, paylaşılan cihazın giriş noktalarını EZER
`VkApi` cihaz düzeyindeki fonksiyon işaretçilerini tek tabloda tutuyor. İki testin aynı tabloyla iki ayrı
`VkDevice` açması, ikinci `init` sırasında tablodaki adresleri ikinci cihazınkilerle **değiştiriyor**; ikinci
cihaz kapanınca ilk cihaz üstünden yapılan sonraki çağrı geçersiz adrese atlıyor (ölçüldü: `offscreen_create`
içinde SIGSEGV). Kural: paylaşılan cihaz varken ayrı bir cihaz açman gerekiyorsa **ayrı bir `VkApi` tablosu**
kullan. Bu, 8al'in (her kapının kendi instance'ını açması) ikizi: biri sessiz atlama, bu ise çökme üretir.

### 8ao. Tazelik denetimi yanlış BİRİMİ karşılaştırınca her şeyi "bayat" ilan eder — ve inandırıcı görünür
`tests/paket_boyut_audit.py`'ye SPIR-V tazelik denetimi eklerken üretilmiş `*_spv.h` başlıklarını **bayt**
dizisi sanıp `0x[0-9a-f]{1,2}` ile taradım; başlıklar aslında 32-bit **kelime** tutuyor (`0x%08x`). Regex hiç
eşleşme bulmadı, denetim 21 shader'ın 21'ini birden "BAYAT — GPU eski shader'i kosturur" diye bildirdi. Çıktı
tamamen ikna edici: her satır gerçek bir bayt sayısı veriyordu (`0 != 1640 bayt`). Tuzağın asıl yüzü sessiz
yeşilin **aynadaki hali**: yeni bir kapının ilk koşusu KIRMIZI olduğunda, refleks "demek ki gerçekten bozuk"
olur ve insan kaynağı düzeltmeye girişir — oysa bozuk olan ölçüm. Kural: yeni bir kapının ilk sonucu
**makullük sınavından** geçmeli. "Hepsi bozuk" (21/21) ile "hiçbiri bozuk değil" aynı şüpheyi hak eder;
ikisi de tipik olarak ölçümün hiçbir şeye bakmadığı anlamına gelir. Somut kontrol: denetimin gördüğü ham
veriyi bir kez yazdır (kaç kelime okundu?) — sıfır okuyorsan karşılaştırma değil ayrıştırma bozuktur.

### 8ap. Aynı `LLVMModule`'ü İKİ hedef için emit etmek — ikinci hedef sessizce bozuk kod alır
Android hedefi tek modülden iki ABI üretiyor: önce `arm64-v8a`, sonra `x86_64`. `LLVMTargetMachineEmitToFile`
**saf bir okuma değildir**: CodeGen boru hattı modülü YERİNDE değiştiren IR geçişleri içerir
(`PreISelIntrinsicLowering`, `AtomicExpand`, `ExpandLargeFpConvert`, `SelectOptimize`, …) ve `LLVMSetModuleDataLayout`
veri yerleşimini de hedefe göre damgalar. Yani ilk emit'ten sonra elde kalan şey ön-uç IR'i değil, **o hedefe
göre alçaltılmış IR**'dir; ikinci emit onun üstüne biner.

**Ölçülen sonuç (2026-09-15, emülatör):** `examples/engine_aksiyon.tpr` ilk karede SIGSEGV veriyordu. Motorun
kendi çökme raporu faili tam yerinden söyledi: `t_menu_ciz.f+576`. Disassembly: 16 bayt hizalı `movapd`,
8 mod 16 olan `0x48(%rsp)` yuvasına yazıyordu. Masaüstü ikilisinde aynı fonksiyon `0x40(%rsp)` (hizalı)
kullanıyor. Kanıt tek komutla kapandı: aynı optimize IR `llc -mtriple=x86_64-linux-android34
-relocation-model=pic` ile **tek başına** derlendiğinde doğru yuvayı (`0x40`) üretti — fark yalnızca
"bu modül daha önce başka bir hedef için emit edildi mi" idi. Düzeltme: her ABI kendi `LLVMCloneModule`
kopyasından üretiliyor (`emit_object_with_triple(..., clone_module)`).

**Neden bu kadar sinsi — üç ayrı maskeleme birden:**
1. **İLK ABI doğru üretilir.** arm64 (gerçek telefon) kusursuz çalışır; yalnız ikinci sırada üretilen x86_64
   (emülatör) bozulur. İnsanın refleksi "emülatör işte" olur ve hata emülatörde aranır.
2. **`fault_addr: 0x0` null gibi görünür.** Hizalama hatası (GP fault) SIGSEGV'yi `si_addr = 0` ile verir;
   yığın izi olmayan bir null dereference avına çıkılır. Ayırt edici işaret: faulting komut `rsp`-göreli
   bir `movapd`/`movaps` ise sorun eksik bellek değil, YANLIŞ HİZADIR.
3. **Link ve derleme yeşildir.** `-Wl,--no-undefined` dahil her şey geçer; hata yalnız o kod yolu ilk kez
   çalıştığında görünür — burada ana menünün ilk çizimi, yani kurulumun tamamı loglandıktan SONRA.

**Kural:** bir `LLVMModule`'den birden fazla hedef için nesne üretiyorsan **her hedef için klonla**. Aynı
kural başka bir yerde daha geçerli: `llvm_backend_optimize` zaten bu yüzden `LLVMCloneModule` üstünde
deneme yapıyor. Genel biçimi: *"aynı IR'i iki kez tüketmek" bir varsayımdır, ve LLVM'de yanlıştır.*

### 8aq. Var olan bir sembolün İMZA değişikliği, "sembol var mı" denetiminden YEŞİL geçer
`aot_input()` sıfır argümanlıydı; `input("You: ")` istemi sessizce düşüyordu. Düzeltme sembolü
`aot_input(VMValue)` yapmak — **yeni sembol değil, var olanın imzası**. `wasm/dist` ve `android/dist`
altındaki ön derlenmiş arşivler eski imzayı taşır ve `tests/dist_archive_audit.py` sembolün **varlığını**
sınar: sembol hâlâ "var" göründüğü için denetim temiz der. Ölçüldü: bayat arşivle web derlemesi
`wasm-ld: warning: function signature mismatch: aot_input — defined as (i32,i32)->void in <obj>, as
(i32)->void in libtulpar_runtime_web.a` diyor ama **link yine de tutuyor** ve `.html` üretiliyor; hata
ancak tarayıcıda, o çağrıya gelindiğinde ortaya çıkıyor.

Kural: yeni builtin **eklemek** ile var olanın imzasını **değiştirmek** ayrı risk sınıflarıdır. İkincisi
arşiv yenilemesiyle **aynı turda** yapılır; ayrı turda yapılırsa ortada hiçbir kırmızı olmadan bozuk bir
ağaç kalır. Denetim tarafındaki karşılığı `check_archive_freshness()`: sembol denetimi "ne **eksik**"
der, tazelik denetimi "ne **bayat**" der — bu sınıfı yalnız ikincisi görür. Kaynak listesi elle yazılmaz,
sürücünün kendi `warn_if_prebuilt_archive_stale` listesinden okunur ki sürücüyle denetim ayrışamasın;
desen tutmazsa denetim "temiz" demek yerine **kapsamını kaybettiğini** söyleyip kırmızı olur.

### 8ar. `rm -rf <ortak dizin>` komşunun türetilmiş çıktısını da siler — ve bunu kimse görmez
`android/build_tame_android.sh` her koşumda `rm -rf "dist/$abi"` yapıyordu. O dizin yalnız kendisinin
değil: `engine/tools/build_bridge_android.sh`'ın ürettiği **11 motor arşivi** de orada yaşıyor. Betiği
koşturmak motorun bütün arşivlerini siliyor, `import "engine"` eden her Android derlemesi link'te ölüyor
ve **masaüstünde hiçbir şey kızarmıyor** — çünkü masaüstü o arşivlere hiç bakmıyor. Betik artık yalnız
kendi çıktılarını siliyor (`rm -rf "$OBJ"` + kendi iki `.a`'sı).

Genel biçim: bir dizin **paylaşılıyorsa** temizlik `rm -rf <dizin>` değil, **ürettiğin dosyaların adıyla**
yapılır. Belirtisi sinsi çünkü hasar, betiği koşturan kişinin ilgilenmediği bir hedefte ortaya çıkıyor:
tame'i yeniden kuran kişi motorun bozulduğunu göremez. `tests/dist_archive_audit.py` bunu "arşiv YOK"
diye yakalar — ama ancak koşturulursa; `build.sh suites` içinde olmasının değeri tam olarak budur.

### 8as. `vkGetDeviceProcAddr`'in verdiği yordam CİHAZA ÖZGÜDÜR — tek global "gerçek işaretçi" çökertir
PSO önbelleğini bütün pipeline kurulumlarına bağlamak için `VkApi` tablosuna bir ara yordam (thunk)
takıldı. İlk yazımı **tek global** bir "gerçek `vkCreateGraphicsPipelines`" işaretçisi tutuyordu. Oysa
`vkGetDeviceProcAddr`'in döndürdüğü adres o **cihaza** aittir: kendi cihazını açıp kapatan bir test, globali
kendi (artık ölü) cihazının yordamıyla değiştiriyor, ardından paylaşılan cihaz üstündeki ilk pipeline
kurulumu **SIGSEGV** veriyordu (ölçüldü: `render_graph_gpu_cull_indirect_matches_cpu_path`).

Çözüm: her kanca yuvası **kendi** gerçek işaretçisini tutar, thunk gelen `VkDevice`'a göre seçer; hiçbir
yuvaya uymayan bir çağrı **çökmez** — hata döner ve sayılır (`pso_unrouted_calls()`, kapı 0 bekler). O
sayaç olmasaydı yanlış yönlendirme sessiz kalırdı.

Bu, 8an'in (aynı `VkApi` tablosuyla ikinci cihaz açmak giriş noktalarını ezer) aynı ailesi ve genel biçimi
şu: **Vulkan'da cihaz düzeyindeki hiçbir fonksiyon işaretçisi süreç genelinde geçerli değildir.** Bir
işaretçiyi global tutuyorsan, onu hangi cihazdan aldığını da tutmak zorundasın.

### 8at. Aralanmamış A/B süreç ölçümü makine yükü kaymasını "kazanç" gibi gösterir
PSO önbelleğinin uçtan uca kazancı önce SOĞUK→SICAK sırasıyla ölçüldü ve **21 ms kazanç** çıktı. Ölçüm
A/B/**C** olarak aralanınca (soğuk / sıcak / bozuk-önbellek, üçü dönüşümlü) fark **sıfırlandı**: 203.3 /
201.0 / 200.2 ms medyan. Yani 21 ms, önbelleğin değil makinenin o sırada boşalmasının eseriydi. Aynı
ölçümün mutlak değeri yüke aşırı duyarlı: derleme CPU'yu doldururken pipeline kurulumu 98–120 ms, boş
makinede ~11 ms.

Kural: bir iyileştirmenin A/B'si **dönüşümlü** koşulur ve mümkünse **zamanlamadan bağımsız** bir kanıtla
desteklenir. Burada asıl kanıt süre değil, **önbellek büyümesi** oldu: soğuk koşumda dosya 0 → 203 249 B
büyüyor, sıcak koşumda **+0 B** — yani 15 varyantın hepsi diskten isabet ediyor. Bu sayı makine yükünden
etkilenmez. Ölçemediğin şeyi iddia etme: süreçler arası uçtan uca kazanç bu masaüstünde **ölçülemedi** ve
öyle kaydedildi.

### 8au. Android'de `shutdown` çoğu zaman HİÇ koşmaz — kapanışta yazılan şey hiç yazılmaz
Kalıcı PSO önbelleği `Device::shutdown()` içinde diske yazılıyordu; masaüstünde kusursuz çalışıyor.
Emülatörde ölçüldü: uygulama iki kez açılıp kapandıktan sonra bile log hâlâ **"dosya yok (ilk çalıştırma)"**
diyordu. Sebep: Android'de uygulamalar temiz kapanmaz — sistem (ya da `am force-stop`, ya da kullanıcının
uygulamayı kapatması) **süreci öldürür**, `shutdown` hiç çağrılmaz. Yani önbellek, tam da en çok ihtiyaç
duyduğu platformda **asla oluşmuyordu** ve bunu hiçbir şey kızartmıyordu: oyun her açılışta çalışıyor,
sadece bütün boru hatlarını yeniden kuruyor.

Düzeltme: kurulum biter bitmez yaz (o noktada ön ısınma bitmiş, bilinen bütün varyantlar kurulu), kapanıştaki
yazma masaüstü için yedek kalsın. Ölçülen sonuç (emülatör, temiz kurulum → öldür → yeniden aç):
soğuk **6.5 ms** / 168 495 B yazıldı, sıcak **1.1 ms** — 5.9x, ve bu kazanç süreçler arası, yani gerçek.
(Aynı kazanç masaüstünde **ölçülemedi**; bkz. 8at. Ölçümün doğru platformda yapılması gerekiyordu.)

Genel biçim: **mobilde "çıkışta yap" diye bir kanca yoktur.** Kalıcı olması gereken her şey (kayıt dosyası,
önbellek, telemetri) üretildiği anda ya da bir yaşam döngüsü duraklamasında yazılır. Bir masaüstü kapanış
yolunun çalıştığını görmek, mobilde çalıştığına dair hiçbir kanıt değildir.

### 8av. Ölçülen değerden türetilen eşik, mevcut yanlışı KUTSAR
`tests/paket_boyut_audit.py`'ye eşikleri koyarken kural şuydu: "ölçülenin ~2 katı — amaç bir gün büyüdü
demek değil, bir anda ZIPLADI demek". APK için ölçülen 71 MB'dı, eşik 96 MB kondu ve denetim **yeşil**
verdi. Eşik doğru çalışıyordu; yanlış olan **71 MB'ın kendisiydi**: linkten çıkan `.so` hiç
striplenmiyordu (arm64 36.3 MB, x86_64 33.8 MB — tamamı sembol ve hata ayıklama bilgisi). Strip'ten sonra
5.4 / 5.7 MB, APK **71 MB → 11.6 MB** (6.1x).

Tuzağın biçimi: bir eşiği "bugünkü ölçüm + pay" diye koymak, bugünkü değeri **normal ilan eder**. Denetim
o andan sonra yalnızca *değişimi* görür, *yanlışlığı* değil — ve sayı ne kadar büyükse, ona eklenen pay da
o kadar büyük olur, yani hata büyüdükçe denetim gevşer. Kural: bir eşik koyarken "bu sayı **olması
gereken** sayı mı?" diye ayrıca sor. Cevabı bilmiyorsan eşiği koy ama **yanına sorusunu da yaz**; yoksa
altı ay sonra kimse o 96'nın nereden geldiğini sorgulamaz.

İkinci yarısı da kayda değer: çıplak strip **teşhis yeteneğini öldürür**. Bu depoda `t_menu_ciz.f+576`
satırı Android x86_64 kod üretimindeki hizalama hatasını tam yerinden gösterdi (8ap); stripli bir `.so`'da
o ad yoktur. Doğru çözüm ikisinden birini seçmek değil: striplenmemiş kopya `<stage>/symbols/<abi>/`
altında saklanıyor, `android/symbolize.sh` adresi geri çözüyor, ve denetim **her ikisini birden** şart
koşuyor — stripsiz `.so` da kırmızı, sembol kopyası olmayan stripli `.so` da kırmızı. İkinci kontrol
olmasaydı "strip et, sembolleri at" yolu paketi küçültüp denetimi yeşil bırakır, kaybı ancak bir sahada
çökme anında fark ederdik.

### 8aw. `static_assert(sizeof(...))` yerleşimin yalnız YARISINI görür — alan sırası değişimi ondan geçer
CPU-GPU arayüzünde bir shader bloğunun std140/std430 yerleşimi ile C++ struct'ının bayt yerleşimi
**sessizce ayrışabilir**: ne derleyici, ne linker, ne Vulkan doğrulama katmanı bunu söyler. GPU başka bir
ofsetten okur, görüntü "biraz yanlış" olur. Bu depoda tam bu sınıfın bir örneği yaşandı (Frame UBO'su için
elle yazılan `static_assert` 80 bekliyordu, gerçek 96'ydı — 6 vec4).

Asıl bulgu: `static_assert(sizeof(X) == N)` bu sınıfın **yarısını** yakalar. Ölçüldü (2026-09-16):
`MaterialUbo`'nun iki alanı yer değiştirildi — boyut aynı kaldı, depodaki `static_assert(sizeof(...) == 64)`
**hâlâ geçti**, ama GPU'nun okuduğu `pbr` alanı artık `emissive`'in baytlarını okuyordu. İddia edilmedi,
**derleyiciye sorduruldu**: bozuk tanım + depodaki assert ayrı bir TU'da derlendi ve geçti.

`tests/layout_audit.py` + `engine/tools/spirv_reflect.py` bunu alan alan denetliyor (ofset / boyut / dizi
adımı / matris adımı). Üç tasarım kararı, hepsi bir kör noktayı kapatıyor:
1. **Yerleşim SPIR-V'den okunuyor, GLSL metninden değil.** GLSL'den std140 kurallarını yeniden
   hesaplasaydık denetim, denetlediği şeyin *aynı varsayımını tekrarlardı* — bu deponun
   "tekrarlanan varsayım kendini gizler" sınıfı. `OpMemberDecorate Offset` glslc'nin gerçekten ürettiği
   sayıdır.
2. **C++ yerleşimi derleyiciye sorduruluyor** (struct başlıktan olduğu gibi alınıp geçici bir TU'ya
   konuyor, `&üye - &nesne` / `sizeof` / `alignof` ölçülüyor) — elle hesaplanan tek bir sayı yok.
3. **Kapsam sessizce daralamaz:** eşleşmeyen her blok ya gerekçesiyle `KAPSAM_DISI` sözlüğünde kayıtlı,
   ya KIRMIZI. Aksi halde "eşleştiremedim, o hâlde temiz" yolu açık kalırdı.

Operasyonel not: **`glslc -O` `OpName`/`OpMemberName`'i siler** — depodaki SPIR-V'de üye adı yoktur
(`m0, m1, …`). SPIR-V üzerinden iş yapacak her araç bunu bilmeli; adlar GLSL kaynağından gelmek zorunda,
ve GLSL üye sayısı SPIR-V üye sayısıyla tutmazsa ad eşlemesi sessizce kaymasın diye KIRMIZI olmalı.

### 8ax. Vendor kütüphanesinde de 8u var: cgltf `texture_view.scale` malzeme düzeyinde varsayılansız
`cgltf_parse_json_texture_view` `scale` alanını **yalnız o JSON nesnesi varsa** 1'e kuruyor; malzeme
düzeyinde bir varsayılan yok. Yani bir glTF malzemesinde `normalTexture` yazılı DEĞİLSE
`material.normal_texture.scale` **sıfır** kalır. Koşulsuz okuyan bir içe aktarıcı bütün normal haritalarını
sıfır ölçekle uygular — yani **hepsini düzleştirir**, ve hiçbir şey kızarmaz: görüntü "biraz yanlış" olur.

Bu, `alloc_array_zeroed` yapıcı çalıştırmaz (8u) kuralının **başkasının kodundaki** hâli: sıfırdan farklı
her varsayılan, onu yazan katman tarafından açıkça atanmalı ve **sen o katman değilsen kontrol etmelisin**.
Doğru kalıp: alanı okumadan önce ilgili bloğun varlığını (`has_*` / işaretçi) sor. Aynı sınıf bizim
tarafımızda da vardı: `ModelImage::srgb = true` varsayılanı `alloc_array_zeroed` sonrası uygulanmıyordu
(sıfır = doğrusal), güvenli varsayılan açıkça sRGB'ye kuruldu.

Genel kural: **bir vendor struct'ını memset'lenmiş/zeroed bellekten okuyorsan, onun varsayılanları senin
varsayılanların değildir.**

### 8ay. Türetilmiş çıktı önbelleğinin anahtarı, çıktıyı belirleyen HER girdiyi içermeli
`engine_texpack`'e `--tur albedo|orm|normal` eklendi (renk uzayı ve ASTC kipi buna göre değişiyor). Önbellek
anahtarı önce yalnız kaynak PNG'nin özetiydi: aynı PNG'yi **önce albedo sonra normal** paketlemek **aynı
anahtarı** üretiyor ve ikinci çağrı birincinin ürününü geri veriyordu — yani normal haritası istediğin yerde
sRGB kodlanmış bir albedo alıyordun. Derleme yeşil, dosya yerinde, içerik yanlış.

`--tur` anahtara eklendi ve `kTexpackVersion` 1→2'ye çıkarıldı (eski girdiler geçersiz sayılsın diye).
Kural: bir önbellek anahtarı "girdi dosyası"nı değil, **çıktıyı belirleyen bütün parametre kümesini**
özetlemeli — bayraklar, sürüm, profil, hedef. Eksik bir parametre, önbelleği sessiz bir yanlış-sonuç
üreticisine çevirir. İlgili: [[8am]] (türetilmiş dosya bayatlayınca kapı sessizce atlanır).

### 8az. Ölçüm, ölçtüğü şeyin temsil ettiği durumda yapılmalı — ASTC MAP_NORMAL örneği
ASTC'nin normal-harita kipini (`ASTCENC_FLG_MAP_NORMAL`) değerlendirmek için üretilen ilk test kaynağında
tümsek kenarlarında z ≈ 0.199 vardı ve ölçüm MAP_NORMAL'in **kaybettiğini** söylüyordu (açısal hata 1.460
vs düz kodlamada 1.363). Sebep kipin kötülüğü değil: iki kanaldan z'yi yeniden kurmak z küçükken **kötü
koşullu** bir işlem, yani hata z→0'da patlıyor. Kenar gerçekçi bir eğime (z = 0.436) çekilince MAP_NORMAL
her blok boyunda kazanıyor.

Ders: bir kodlama/sıkıştırma kararını, **üretimde karşılaşacağın veri dağılımında** ölç. Uç bir örnekte
yapılan ölçüm doğru sayıyı verir ama **yanlış kararı** destekler. Kararın kapsamını da yaz: bu karar "çok
sıyırtma açılı" normal haritaları için geçerli değildir.

### 8ba. Token enum'unu ORTADAN genişletmek, önceden derlenmiş arşivlere sızar
Bit işleçleri eklenirken yeni token'lar enum'un **sonuna** kondu, ortasına değil. Sebep somut:
`vm_binary_op` (`src/vm/runtime_bindings.cpp`) işleci **ham `int` enum değeri** olarak alıyor ve o fonksiyon
`wasm/dist/` + `android/dist/` altındaki **önceden derlenmiş** arşivlerde de duruyor. Ortadan bir değer
eklemek bütün sonraki değerleri kaydırır: masaüstü (kaynaktan derlenen) yeşil kalır, web ve Android ise
**sessizce yanlış işlemi** yapar — `+` yerine `-`, `<` yerine `<=` gibi. Hiçbir sembol eksilmediği için
sembol denetimi de görmez (bu, 8aq'nun kardeşi: ABI yalnız isimlerden ibaret değildir).

Kural: **arşiv sınırını geçen hiçbir sayısal sabit ortadan genişletilmez.** Enum'a ekleme sona yapılır; bir
sıralamayı gerçekten değiştirmen gerekiyorsa arşivler aynı değişiklikte yeniden üretilir.

### 8bb. Yeni anahtar kelime, çalışan bir kodda geçen bir ADI çalar
`const` eklenirken Türkçe eşi olarak `sabit` de denendi ve paket **anında** düştü:
`tests/engine_bridge.test.tpr` içinde `int sabit = -1;` diye bir değişken vardı. Aynı sınıf daha önce
`move` ve `don` (=`return`) ile yaşandı — `bool don = ...` yazan bir modül sessizce kırılıyordu.

Kural: yeni bir anahtar kelime eklemeden önce **depoyu tara**:
`grep -rn --include='*.tpr' '\bKELIME\b' .` — `examples/`, `lib/`, `tests/`, `packages/` dahil. Türkçe
sözcükler burada özellikle riskli, çünkü değişken adları da Türkçe. `sabit` bu yüzden alınmadı; dilde
yalnız `const` var.

### 8bc. Biçimlendiricinin çıktısı DERLENMEYİ bırakabiliyordu ve hiçbir şey sormuyordu
`tulpar fmt` bilinmeyen bir işleci karakter karakter boşluklayınca geçerli kaynağı bozuyor. Ölçülen iki
vaka: yeni bit işleçleri olmadan `a << 2` → `a < < 2` ve `a <<= 1` → `a < <= 1`; ve **önceden var olan**
bir hata, `1.5e-8` → `1.5e - 8` (üs işareti ikili işleç sanılıyordu). İkincisi uzun süredir oradaydı:
`tests/scientific_notation.test.tpr` biçimlendirildiğinde **20 ayrıştırma hatası** veriyordu ve kimse
sormuyordu — çünkü biçimlendirici yalnız *idempotans* için denetleniyordu, "çıktısı hâlâ derleniyor mu"
diye değil. İdempotans, bozuk bir çıktı için de sağlanabilir: bozuk metni ikinci kez biçimlendirmek aynı
bozuk metni verir.

Kapı `tests/fmt_audit.py`: her `.tpr` biçimlendirilir, sonuç **typecheck'ten geçirilir** ve hata sayısı
biçimlendirme öncesine göre ARTMAMALIDIR; ayrıca idempotans denetlenir. Kendi pozitif kontrolü var.

### 8bd. Pozitif kontrolün kendisi boş olabilir — ölçütü, hedeflediği hatanın BOZDUĞUNDAN emin seç
Navmesh ajan kapısında "yolların ajan başına kopyalandığını" şu ölçütle kanıtladığımı sanıyordum: karşılıklı
iki ajan bırakılır, **birbirlerine yaklaşmalılar**. Kopyalamayı kasten bozdum (bütün ajanlar aynı yuvayı
paylaşsın) — **kapı yine geçti**. Sebep: bozuk hâlde iki ajan da yolu bulamayıp (0,0,0)'a doğru yürüyordu,
yani yine yaklaşıyorlardı. "Yaklaştılar" ölçütü, doğru davranış dışında en az bir yanlış dünya tarafından
da sağlanıyordu.

Düzeltme ölçütü sertleştirmekti: **her ajan KENDİ hedefine varmalı** (ikisi yer değiştirmeli). Bu, paylaşılan
yuvayla sağlanamaz. Kontrol enjekte edilince kapı kırmızıya döndü (`expected 10 got -0.27`).

Kural: bir kontrol yazarken "bu ölçüt, hedeflediğim hata dışında hangi yanlış dünyalarda da sağlanır?"
diye sor. Cevap "hiçbiri" değilse ölçüt zayıftır. İlgili: 8ao (bir kapının ilk sonucu makullük ister).

### 8be. Kontrol "ateşlemedi" demeden önce ikiliye ULAŞTIĞINI doğrula (`lib/*.tpr` yeniden yapılandırma ister)
Yukarıdaki kontrolü ilk denediğimde kapı geçti ve "ölçüt zayıf" sonucuna atladım — **yanlış teşhis**.
Gerçek sebep: kontrolü `lib/engine.tpr` içine yazmıştım ve yalnız `cmake --build --target tulpar`
koşturmuştum. Gömülü stdlib `configure_file()` ile üretiliyor, yani **yeniden yapılandırma olmadan
`src/embedded_libs.h` tazelenmiyor**: ikili hâlâ ESKİ kütüphaneyi taşıyordu. Kontrol koda hiç girmemişti.

Teşhis tek komut: `grep -c "<kontrol metni>" src/embedded_libs.h`. 0 ise ölçtüğün şey eski kopyadır.
Doğru sıra: `cmake -S . -B build-linux && cmake --build build-linux --target tulpar`.

Genel kural: bir pozitif kontrol beklendiği gibi kırmızıya dönmüyorsa **önce kontrolün derlenmiş ürüne
girdiğini kanıtla**, sonra ölçütü sorgula. İki farklı arıza aynı belirtiyi veriyor.

### 8bf. Şeker açılan yol denetleniyor diye DÜĞÜM yolu da denetleniyor sanma
`x &= 2.5` ayrıştırıcıda `x = x & 2.5` olarak şeker açılıyor, BinaryOp yolundan geçiyor ve `[typecheck]`
uyarısı alıyor. `a[0] &= 2.5` ise şeker açılmıyor — `CompoundAssign` düğümü olarak kalıyor ve typeinfer o
düğümü **hiç ziyaret etmiyordu**: sessizce geçiyordu (ölçüldü 2026-09-16). Aynı dilde aynı işlecin iki
yazımı farklı şey söylüyordu.

Bir özelliğin hem "şeker" hem "düğüm" yolu varsa denetim İKİSİNE de bağlanmalı; şeker yolundaki denetim
düğüm yolunu kapsamaz. Kapı: `tests/gramer_bosluklari.test.tpr` içinde her iki yazım için ret kontrolü.

### 8bg. Bozuk bir değerden okunan 0, geçerli boş durum gibi görünebilir
`int[] a;` (başlatıcısız) dizi DEĞİL bir değer üretiyordu. `len(a)` **0 dönüyordu** — yani "boş dizi" gibi
görünüyordu — ama `a[0] = 1` ve `push(a, 1)` çalışma zamanında "geçersiz hedef" ile düşüyordu. Derleyici
kabul ediyor, typecheck susuyor, hata en geç noktada ve en anlamsız mesajla çıkıyordu.

`len()`'in 0 dönmesi buradaki asıl tuzak: sağlıklı bir "boş dizi" ile bozuk bir değeri AYIRT EDİLEMEZ
kılıyordu. Bir sondanın 0 dönmesi "geçerli ve boş" demek zorunda değil; "okunamadı" da 0 döndürebilir.
Düzeltme (2026-09-16): başlatıcısız dizi bildirimi artık başlatıcı sentezliyor — `int[] a;` → `[]`,
`int[4] a;` → `[0,0,0,0]`. Böylece `T[N]`'deki N ilk kez bir şey ifade ediyor.

### 8bh. Normal haritasının mip'i BLIT ile üretilemez — ortalama normalin boyu 1 değildir
Donanım blit'i doğrusal süzüyor, yani dört komşu normalin **bileşenlerini** ortalıyor. İki komşu normal
birbirine ters eğimliyse ortalama vektörün boyu 1 değil ~0 olur; encode edilince (0.5, 0.5, ~1) yani
**düz yüzey** çıkar. Görünen sonuç: uzaktaki yüzey sessizce düzleşir, ışık "yassılaşır". Hiçbir şey
kızarmaz, hiçbir doğrulama katmanı konuşmaz — yalnızca görüntü yanlıştır.

Ölçüldü (2026-09-16): birbirine ters eğimli (±0.8) dama deseninde normalleştirmeyen ortalamanın boyu
**0.60**; küçültmeden sonra yeniden normalleştirince **1.0000**. Çözüm normal haritalarını CPU'da
mip'leyip hazır seviye olarak yüklemek (`content::build_normal_mips` → `create_texture_levels`).

İki ayrı tuzak daha var: (1) **ORM bu işlemi ALMAMALI** — pürüzlülük/metaliklik birer skalerdir,
normalleştirmek onları bozar; bayrak renk uzayından ayrı tutuluyor. (2) Fonksiyonu doğrudan ölçen bir kapı
YETMEZ: yükleme yolu onu hiç çağırmazsa görüntü eski davranışta kalır ve kapı yine yeşil olur. O yüzden
`UploadedModel::normal_mip_textures` sayılıyor ve GPU kapısı `== 1` diye bakıyor.

### 8bi. Doğru bir optimizasyon ölçülebilir hiçbir kazanç vermeyebilir — sayıyı yaz, iddiayı yazma
`expr_is_int` bit işleçlerini tanımıyordu, yani `a[i] = x & maske` kutusuz dizi yolunu kaybediyordu.
Tanıtmak doğruydu (kanıt kuralının kendisinde boşluktu) ama **hız kazancı ölçülmedi**: 4096 elemanlı
dizide 20 000 tur, eski ikili 30 ms, yeni ikili 30 ms. LLVM her iki yolu da aynı şekilde indirgiyor.

İlk ölçümüm daha da yanıltıcıydı: ifadede döngü değişkeni olmayan bir ad (`n`) kullanmıştım, o yüzden
`expr_is_int` iki sürümde de false dönüyordu — yani kıyas hiçbir şeyi ayırt etmiyordu. Kıyas kurarken
"bu iki yol gerçekten farklı kodu mu çalıştırıyor?" sorusu, sonucu okumaktan önce gelir.

Değişiklik tutarlılık için durdu, hız için değil, ve kaynak yorumu bunu böyle söylüyor. Ölçmeden
"hızlandırdık" yazmak, bu depoda ölçmeden "düzelttik" yazmakla aynı sınıf.

### 8bj. "Bit bit aynı" bir kapı ölçütü olamaz — sürücünün optimize edicisi bizim sözleşmemiz değil
`renderer_normal_map_tilts_lighting` şunu istiyordu: normal ölçeği 0'ken kare, normal dokusu hiç
olmayan referansa **bit bit** dönmeli (`md == 0 && ad == 0.0`). NVIDIA'da dönüyordu, lavapipe'ta (CI Linux)
dönmüyordu ve kapı orada kırmızıydı.

Sebep şu: iki kare **iki farklı shader dalından** geliyor — biri "normal dokusu yok", öteki "normal dokusu
var, ölçek 0". Aritmetik olarak aynı sonucu verirler ama **metin olarak farklıdırlar**. İkisini aynı koda
indirgemek sürücü derleyicisinin işidir; yaptığı da garanti değildir, yapmaya devam edeceği de. Yani kapı
bizim renderer'ımızı değil sürücünün optimize edicisini sınıyordu.

Yerine geçen ölçüt ayrımı koruyor ve sürücüden bağımsız: ölçek 0'ın artığı düz haritanınkinden **büyük
olamaz** ve ürün sinyalinden en az 20 kat küçük olmalı. Ayırt etme gücü ölçüldü — ölçek okunmuyormuş gibi
enjekte edince artık 0'dan **18 501 piksele** (ortalama 5.53) fırladı ve kapı kırmızıya döndü. Bit eşitlik
hâlâ **raporlanıyor** ("bit bit eşit: EVET/hayır") ama hüküm değil: sayı var, iddia yok.

Genel kural: bir kapı yalnızca **bizim ürettiğimiz** şeyi ölçmeli. Sürücünün/derleyicinin iki eşdeğer
ifadeyi aynı koda indirgeyip indirgemediği bizim ürünümüz değil. İlgili: 8be (kopyalanan kontrol, korumasız).

### 8bk. Aynı sınıf kontrol üç yere kopyalanınca koruması geride kalır
CI Linux'ta dört Mali kapısı birden kırmızı döndü. Üçü yeniydi ve pozitif kontrolü
(`renderer_mali_best_practices_gate`'teki "LOD kırpan sampler Arm uyarısı vermeli") **kopyalamıştı** — ama
orijinaldeki **korumayı** kopyalamamıştı: katman Arm kurallarını tanımıyorsa kapı ölçemez ve görünür
atlanır. CI'daki apt katmanı (Ubuntu 24.04, VVL 1.3.275) tam olarak bu durumda.

İki ders. (1) Kopyalanan kontrol, korumasıyla birlikte kopyalanmalı — yoksa "aynı kontrol" değil, yarısıdır.
(2) Bu sınıfın kalıcı çözümü kopya değil **ortak fonksiyon**: sonda artık `test::arm_rules_missing()`
(gövdesi `test_main.cpp`), dördü de onu çağırıyor, bir daha ayrışamaz.

Ayrıca dikkat: o kapılardaki ÜRÜN iddiası (`bp_arm_effective == 0`) katman kuralları tanımıyorken **boşa
geçer** — 0 uyarı her zaman 0'dır. Kapıyı ayakta tutan tek şey kontroldür; o yüzden kontrolün sonucu
`CHECK` değil **atlama** olmalı.

### 8bl. "Son render'ın tepesi" + gerçek zamandan hızlı çeken cihaz = bazen düşen ses kapısı
`audio_default_device_opens` 0,3 s'lik bir klip çalıp 200 ms sonra `MixerStats::peak`'e bakıyordu.
`peak` **son render çağrısının** tepesidir, kümülatif değil. Yani "ölçüm anında klip hâlâ çalıyor mu"
sorusu, cihazın ne kadar önden tampon doldurduğuna bağlanıyordu.

CI macOS'un sanal ses cihazı gerçek zamandan hızlı çekiyor: 200 ms uykuda **33 callback × 480 = 15 840
kare** (= 330 ms ses) render etti, 0,3 s'lik klip bitti, son render sessizdi → tepe **0,00000**, kapı
kırmızı. Bir önceki koşumda aynı kapı 22 callback (220 ms) ile tepe 0,00050 verip geçmişti — klasik
"bazen düşen", ama sebebi gürültü değil **yarış**.

Yerelde birebir üretildi: klibi 0,01 s yapıp döngüsüz çalınca tepe 0,00000 ve kapı kırmızı; aynı klip
**döngülü** çalınca tepe 0,00050 ve yeşil. Düzeltme döngülü çalmak — son render her zaman sinyal taşır,
cihazın hızı ölçümü etkilemez.

Ders: bir kapı "şu an" okunan bir değere bakıyorsa, o değerin **ne kadar süre geçerli kaldığını** sor.
"Bazen düşüyor" demeden önce yarışı yerelde üretmeye çalış — burada üç dakika sürdü.

### 8bm. Zamanlama eşiğini ÖLÇÜLEN birime bağlamak, kapıyı yük altında SERTLEŞTİRİR
`gather` eşzamanlılık kapısı üç kez yanlış yazıldı, üçü de macOS/arm64 CI'da düştü. Üçüncüsü
(`esz < birim * 2`) şu modeldeydi: birim = uyku + bir çağrı ek yükü, gather ≈ 1 birim. **Yanlış**:
gather **üç** çağrı ek yükü öder (+ kendi kurulumu). 20 ms uykuda ek yük 11 ms olunca — sinyalin yarısı
kadar — model kırıldı (birim=31 gather=82 eşik=62).

İki ayrı hata vardı. (1) Ölçülen süre ek yükle **aynı büyüklük mertebesindeydi**; çözüm eşikle oynamak
değil uykuyu 20 ms'den 120 ms'ye çıkarmak — ek yük sinyalin %55'inden %9'una düştü. (2) Eşik `birim`e
bağlıydı; gerçek tasarruf (2 uyku) yükle **değişmez** ama `birim` yükle **büyür**, yani eşiği birime
bağlamak kapıyı yük altında sertleştiriyordu — tam ters yön. Eşik artık nominal uykuya bağlı.

Ayrıca seri kol artık **varsayılmıyor, ölçülüyor**: bir daha düştüğünde "gather gerçekten seri miydi"
sorusu tahminle değil sayıyla cevaplanır. O koşumda gather aslında seriden hızlıydı (82 < ~93) — yani
eşzamanlılık çalışıyordu, ölçüt bozuktu; seri kol ölçülseydi bu ilk bakışta görülürdü.

### 8bn. İş sistemi EN SONDA kapanırsa, alt sistemler yıkılırken worker'lar hâlâ çalışıyordur
Üç giriş noktasında da (`teng_shutdown`, `demo_app`, `editor_app`) `jobs.shutdown()` **en sonda**ydı:
fizik, renderer ve Vulkan cihazı yok edilirken worker thread'leri hâlâ canlıydı. Jolt'un iş uyarlayıcısı
(`FiberJoltJobs`) bizim kuyruğa **çıplak `Job*`** itiyor ve o işaretçiler `FiberJoltJobs::jobs_` havuzunu
gösteriyor; `Physics::shutdown()` ise `delete impl_->jobs` ile o havuzu yok ediyor. Bir worker o sırada
kuyrukta kalmış bir girdiyi çekerse çöp bir işaretçiyi çağırır.

Ölçüldü (CI macOS/arm64, 2026-09-16): `thread: tulpar-job`, SIGSEGV, `fault_addr 0x8bc94512aa864210` —
**null değil, çöp**; null olsaydı sıradan bir deref hatası derdik. Dört koşumun ikisinde düştü, ikisinde
geçti: yarış. Yığın izi **iki çerçeveydi**, çünkü fiber yığını çözücüyü kesiyor — yani bu sınıfın izi
doğal olarak fakir, teşhis buna hazır olmalı.

Düzeltme sıra: `jobs.shutdown()` artık `vkDeviceWaitIdle`'dan hemen sonra, fizikten **önce**. O çağrı
worker'ları JOIN eder ve hiçbir fiber'in park halinde kalmadığını `ENGINE_ASSERT` ile doğrular, yani
sonrası tek thread'lidir. Kapanış yolunda iş ÜRETEN kimse yok (yıkım yalnız nesne serbest bırakıyor).

Üstüne nöbetçi: `~FiberJoltJobs` kuyrukta/çalışmakta iş varsa `ENGINE_ASSERT_MSG` ile **abort** eder.
Sessiz UAF yerine tam yerinde, adıyla patlar. Ateşlediği doğrulandı (sayacı elle bozunca çıkış 134 ve
"1 is hala kuyrukta/calisiyor"). `ENGINE_ASSERT` bu depoda Release'te de AÇIK — o yüzden sahada da geçerli.

**Genel kural:** bir alt sistem başka bir alt sisteme ham işaretçi veriyorsa, alan taraf VERENDEN önce
susturulmalı. "En sonda kapat" sezgisi burada tam tersi.

**Devamı — sözleşmeyi önce fazla dar yazdım (2026-09-17).** Yıkımda "hiç iş kalmamalı" diye assert koydum;
CI macOS onu **276 iş** ile düşürdü. Ama birikinti başlı başına hata değil: Jolt'un bariyeri beklerken
işleri kendi thread'inde de koşuyor, bizim kuyruk girdileri bayat ama refli kalıyor. Tehlike o girdilerin
**varlığı** değil, havuz öldükten sonra bir worker'ın onları **çekmesi**.

Doğru sözleşme ikili: iş sistemi **koşuyorsa** birikinti tükenene kadar bekle (worker'lar boşaltır);
**durmuşsa** girdiler atıldır ve beklemek kilitlenme olurdu. İkisi de yıkıcının içinde, yani doğruluk artık
çağıranın kapanış **sırasına bağlı değil** — sıra düzeltmesi ikinci hat olarak duruyor. Bekleme sınırlı:
sonsuz sessiz bekleme CI'da en kötü sonuç, sınıra dayanırsak adıyla patlıyoruz.

Bir de ölçü notu: birikinti **yerelde hiç üremedi** — 15 worker'da 0, zorla 2 worker'da bile 0. macOS/arm64
koşucusunda 276. "Yerelde üretemedim" bir düzeltmeyi geçersiz kılmaz ama sözleşmeyi ölçüyle değil
**muhakemeyle** yazdığını bilerek yazmayı gerektirir.

### 8bp. Pencereli ve headless yol AYRI kod ise, düzeltme yalnız birine uygulanır
Editörde 3B'yi kendi viewport geçişine taşıdıktan sonra ana geçişte ImGui tek başına kaldı. Ana geçiş —
swapchain ve offscreen, **ikisi de** — iki subpass tanımlıyor ve ImGui'nin boru hattı subpass 1 için kurulu;
ilerletmeyi eskiden `Renderer::record` yapıyordu. Renderer çıkınca `vkCmdNextSubpass`'i elle eklemek gerekti.

Headless yol `record_cb` üzerinden gidiyordu ve düzeltme oraya girdi: doğrulama katmanı 0 VUID, kapılar
yeşil, çıktı PPM'inde 6800 renk. **Pencereli yol ise `ui.record()`'u DOĞRUDAN çağırıyordu** ve düzeltmeyi
hiç görmedi: kullanıcı editörü açtığında ekran **simsiyah** geldi.

Hata tekti, ama iki kopyası vardı; ben yalnız koşturabildiğim kopyayı düzeltip yeşil gördüm ve "tamam"
dedim. Headless doğrulama, pencereli yol ayrı kod olduğu sürece o yolu **temsil etmiyor** — 8bo'nun aynısı
(yerel clang'ın macOS'u temsil etmemesi), bu sefer platform yerine kod yolu.

Düzeltme yalnız çağrıyı eklemek değil, **iki yolu tek kaynağa bağlamak**: her ikisi de artık aynı
`before_cb` + `record_cb` çiftini çağırıyor, yani bir daha ayrışamazlar.

Genel kural: aynı işi yapan iki kod yolundan yalnız birini koşturabiliyorsan, onları **tek fonksiyona
indirge**; yoksa koşturamadığın yol sessizce geride kalır ve farkı kullanıcı bulur.

### 8bq. Testler arasında paylaşılan statik arena geri sarılmazsa, N. testte "taştı" ile çöker — tek başına koşan test bunu görmez

`tests/editor_probe.cpp` sondası cihaz/offscreen/renderer için `static SystemArena sys` (64 MB)
ayırıp bir daha geri sarmıyordu (2026-09-17). Her sonda ≈ 2×W×H×4 B + cihaz tüketir; ajanlar
kendi 7–9 kapılık filtrelerini koşturunca yeşildi, `engine_tests editor` (40 sonda) 30. sondada
`arena 'editor_probe' TASTI` + SIGABRT verdi. Ders: bir test yardımcısının kaynak sahipliği **çağrı
başına** olmalı (`release()` + `reserve()` ya da `mark/reset_to`) — ve doğrulama, yardımcının
**gerçek çağrı sayısıyla** (tam suite) koşmalı; filtreli koşu kapasite hatalarını gizler
([[8af]] ile aynı sınıf: kapasite kare/oturum sayısıyla ölçeklenir).

### 8br. ImGui `###` etiketi: kimlik ### SONRASIDIR — düzen/ayar dosyasına etiketi değil kimliği yaz

Sekme başlıklarını Türkçeleştirmek için `ImGui::Begin("Görünüm###Gorunum")` kullanıldı (2026-09-17).
`DockBuilderDockWindow("Gorunum", …)` ve `FindWindowByName("Gorunum")` `ImHashStr`'ın ### kuralıyla
aynı pencereyi bulur, ama `ImGuiWindow::Name` **tam** etikettir: düzen kaydı `layout_is_panel(w->Name)`
ile karşılaştırınca beş paneli de "tabloda yok" diye atlıyordu (sessizce, `layout_skipped()` sayacına
gidiyor). Kayıt döngüsü artık `###` sonrasını alıyor. Kural: dosyaya giden her pencere adı için
`###` kesimi yap; etiket dil/sürümle değişebilir, kimlik değişmez.

### 8bs. Fontta glif VAR sanmak: ⏸ ⏹ ⤢ ⤡ ＋ ⌕ DejaVuSans'ta yok — cmap'e bak, boş kutuya değil

Ajan görevine "DejaVuSans ▶ ■ ⏸ … glifleri var" yazılmıştı; ⏸/⏹ (U+23F8/23F9), ⤢/⤡, ＋ (tam
genişlik), ⌕ (U+2315) fontta **yok** — ImGui eksik glifi `?`/boş kutu çizer, headless sonda buna
"vertex var" der. İki ajan da fontTools/cmap ile ölçüp ■ ✥ ⇲ ✚ ve çizilmiş büyüteçle değiştirdi.
Kural: bir glif kullanmadan önce `python3 -c "from fontTools.ttLib import TTFont; …getBestCmap()"`
ile var mı diye bak; sondanın PNG'sine de bak. (ImGui 1.92 dinamik atlası glif ARALIĞI istemez —
Türkçe ğüşiöç kendiliğinden gelir — ama fontta olmayan glifi yaratmaz.)

### 8bt. C++ hex kaçışı AÇGÖZLÜDÜR: `"\xC4\x9Falt"` Türkçe dizgiyi sessizce bozar

`"\xC4\x9F" + "alt"` diye okunmaz: `\x9Fa` tek kaçıştır ve derleyici 0x9FA'yı `char`a sığdırır
(uyarı verse de çoğu yerde susar), sonra `lt` gelir. Sonuç ekranda `Ço?lt` (ölçüldü 2026-09-17,
editör ağaç menüsündeki "Çoğalt"). Kural: `\x` kaçışından sonra **hex harfle** (a–f, A–F, 0–9)
başlayan ASCII geliyorsa dizgiyi böl — `"\xC4\x9F" "alt"`. Bu sınıf yalnız **çıktıya bakınca**
görülür; sonda PNG'sine bakmak (bkz. `tests/editor_probe.hpp`) tam da bunun içindir.

### 8bu. ImGui'de "üzerine gelince beliren düğme" kendi kendini kaçırır

Bir satırda göz/kilit düğmelerini *yalnız hover'da yerleştirmek* (koşullu YERLEŞİM) iki hata
üretir: imleç satıra girince sütunlar açılır, ad daralır ve imlecin altındaki düğme kayar
(titreme, tıklanamama); ayrıca alt düğme `IsItemHovered()`'ı satırdan çalar, satırın kendisi
hover görünmez olur. Doğrusu: **yerleşim sabit, ÇİZİM koşullu** ve hover satırın kendi
dikdörtgeninden (`IsMouseHoveringRect`) okunur (2026-09-17, hiyerarşi satırı).

### 8bv. Kaplamada "sığmayanı düşür" kuralı, metni haplamak ölçüyü BÜYÜTÜR

Viewport kaplamasındaki ipucu çıplak metinken sığıyordu; okunabilirlik için kamera hapıyla aynı
zemine alınınca genişliği hap dolgusu kadar arttı ve düşürme kuralı onu **tamamen** düşürdü —
ipucu ekrandan kayboldu (ölçüldü 937 px panelde, 2026-09-17). Ders: bir kaplama ögesinin görsel
zeminini değiştirmek onun **yerleşim bütçesini** de değiştirir; değişiklikten sonra kareyi
yeniden çıkarıp BAK (düşen öge sessizdir, hata vermez).


### 8bw. "OUT_OF_DATE gelince yeniden kur" Wayland'de HİÇ ateşlemez — tam ekran gerilmiş görünür

Swapchain yeniden kurma tek bir sinyale bağlıydı: `acquire`/`present` `VK_ERROR_OUT_OF_DATE_KHR`
dediğinde. X11'de bu gelir, yani masaüstünde yıllarca doğru göründü. **Wayland'de gelmez**:
yüzey ölçüsünü süren taraf uygulamadır ve sürücü `currentExtent`i `0xFFFFFFFF` (tanımsız) döner.
Ölçüldü (2026-09-18, KDE Wayland, GLFW 3.5.1 Wayland arka ucu, görünmez pencere sondası):
pencere 640x360 → 1600x900 yapıldı, `glfwGetFramebufferSize` yeni ölçüyü verdi, `currentExtent`
**iki ölçümde de** `0xFFFFFFFF` kaldı. Yani hiçbir Vulkan dönüş kodu "boyut değişti" demiyor.

Sonuç kullanıcıya şöyle görünür: editörü/oyunu **tam ekran yapınca tam ekran olmuyor** — swapchain
1280x720'de kalır, kompozitör o küçük görüntüyü pencereye **gerer**, bütün arayüz aynı oranda
büyür ve bulanıklaşır. Hiçbir hata, hiçbir doğrulama uyarısı yok; headless kapıların tamamı yeşil
(hiçbiri pencere açmıyor).

Doğrusu: **karar pencere ölçüsünden verilir**, `rhi/swapchain.hpp::swapchain_resize_action` —
istenen ölçü ≠ pencerenin bildirdiği framebuffer ölçüsü ise yeniden kur; OUT_OF_DATE *ek* sebep;
0 ölçü (küçültülmüş) hiçbir şey. İki incelik: (1) karşılaştırma **istenen** ölçüyle yapılır,
sürücünün dayattığı `currentExtent` ile değil — yoksa X11'de her kare yeniden kurulur (Tuzaklar
8m: 45 ms/kare); (2) yeniden kurma **kayıttan ÖNCE**, karenin başında olmalı — sonda yapılınca
ImGui `DisplaySize`'ı yeni ölçüye, hedef eskisine göre çizilmiş bir kare hep kalır.
Kapı: `rhi_resize_follows_window_size_not_only_out_of_date` (senaryo tablosu + pozitif kontrol
olarak ESKİ kural, tam ekran senaryosunu kaçırdığı ölçülür).

## 9. Windows (çapraz derleme + Wine) — 3.13.0'da bırakılan hedefin geri getirilmesi

### 9a. `if(NOT MSVC)` Windows'un yalnız YARISINI kapatır

CMake'te bir hedefi "Windows'ta atla" diye kapatmak için yazılan `if(NOT MSVC)` **MinGW'yi
kapsamaz**: MinGW `WIN32`'dir ama `MSVC` değildir. Depoda `engine/` ve `tulpar_engine` tam bu
koşulla korunuyordu; natif Windows MSVC ile derlendiği sürece doğru göründü, çapraz derleme
(MinGW) denenince ilk hata motordan geldi. Doğrusu `if(NOT WIN32)`. Aynı şüpheyle bakılacak
ikizler: `if(MSVC)` ile yazılan *derleyici bayrağı* blokları doğrudur (gerçekten MSVC'ye özgü),
ama *platform* kapıları WIN32 ile yazılmalıdır.

### 9b. `target_link_options` kütüphaneyi link satırının BAŞINA koyar — GNU ld sırayı umursar

`-lwinpthread` `target_link_options` ile verilince nesnelerden ve libstdc++'tan **önce** geliyor.
GNU ld/lld bir arşivden yalnız **o ana kadar istenmiş** sembolleri alır; libstdc++ winpthread'i
daha sonra istediği için sonuç `undefined reference to pthread_create / pthread_cond_wait /
clock_gettime64` duvarıydı — kütüphane link satırında **vardı** ve yine de çözülmedi. Kütüphaneler
`target_link_libraries` ile verilir (nesnelerden sonra gelirler); `target_link_options` yalnız
gerçek *bayraklar* içindir (`-static-libgcc`, `-Wl,-Bstatic`). Bu, MSYS2'de g++ ile fark edilmiyordu
çünkü sürücü winpthread'i kendi spec'inden en sona ekliyor.

### 9c. AOT'lanan programın davranışı `tulpar.exe`'de değil, RUNTIME ARŞİVİNDE yaşar

TLS düzeltmesi (`http_fetch.cpp`) yapıldı, `cmake --build --target tulpar` koşuldu, davranış
değişmedi. Sebep: `http_get` çağrısını yapan kod kullanıcının derlenmiş programına
`libtulpar_runtime.a`'dan giriyor; derleyici ikilisini tazelemek hiçbir şeyi değiştirmez. Kural:
runtime'da görünen bir dosyaya dokundunsa (`src/vm/`, `runtime/`, `src/common/http_fetch.cpp`, ...)
**iki hedefi de** derle — bu, 8am/8aq'nın (bayat arşiv) doğrudan akrabası.

### 9d. Windows'ta OpenSSL'in varsayılan güven deposu YOKTUR — https sessizce `status 0` döner

`SSL_CTX_set_default_verify_paths()` Linux'ta dağıtımın CA paketini bulur, Windows'ta **boş bir
depo** bulur: zincir doğrulaması düşer ve `http_get("https://…")` hata metni olmadan `status 0`
döner (düz http aynı anda 200 döndüğü için "ağ çalışıyor" sanılır). Ölçüm üçlüsü teşhisi tek başına
veriyor: Linux+https 307, Windows+http 200, Windows+https 0; `TULPAR_CA_BUNDLE=<pem>` verilince
Windows+https 307. Kalıcı çözüm bir PEM paketlemek DEĞİL, **Windows sistem sertifika deposunu**
kullanmak: OpenSSL 3.2+ `SSL_CTX_load_verify_store(ctx, "org.openssl.winstore://")`. Doğrulaması da
tuzaklı: `X509_STORE` nesne sayısı bu sağlayıcıda **0 kalır** (tembel yükleme), yani "0 sertifika"
başarısızlık kanıtı değildir — kanıt gerçek bir https isteğidir.

### 9e. Aynı dizinde iki `tulpar <dosya>.tpr` aynı geçici dosyaya yazar

Doğrudan çalıştırma yolu (`aot_compile_and_run_silent`) çıktı adını SABİT tutuyor:
`tulpar_temp.o` / `tulpar_temp.exe`, üstelik **çalışma dizininde**. Aynı dizinde paralel iki koşum
birbirinin nesnesini/ikilisini eziyor ve hata "AOT derleme/bağlama başarısız: clang ve
libtulpar_runtime.a mevcut mu?" gibi **tamamen alakasız** görünüyor. Test paketi arka planda
koşarken elle sonda çalıştırmak tam olarak bunu üretti (2026-09-18). Sonda çalıştıracaksan ayrı bir
dizinde çalıştır; uzun vadeli çözüm geçici ada süreç kimliği eklemek.

### 9f. Aynı hedefte İKİ mingw dağıtımı karıştırmak — üç ayrı kılıkta aynı hata

Çapraz derlemede elde iki tam mingw-w64 takımı vardı: Arch'ın çapraz GCC'si (sürücü, Linux'ta koşar)
ve MSYS2 sysroot'u (LLVM/OpenSSL + CRT + libstdc++, Windows). Üretilen `.exe`'nin **AOT link adımı
Wine altında MSYS2'nin `g++`'ı** ile yapıldığı için çalışma zamanı ağacı MSYS2'nindir; derlemenin de
o ağaca göre yapılması gerekir. Karıştıran her kombinasyon ayrı bir kılıkta patladı:

| Karışım | Hata |
|---|---|
| MSYS2 `include/` + Arch CRT başlıkları | `stdlib.h: redefinition of 'wcstod'`, `'at_quick_exit' has not been declared` |
| MSYS2 `lib/` önce + Arch `crt2.o` | `undefined reference to '_gnu_exception_handler'` |
| Arch libstdc++ ile derlenmiş arşiv + MSYS2 g++ linki | `undefined reference to std::__codecvt_utf8_utf16_base<wchar_t>::do_in` |

En sinsisi bu üçü değil, **dördüncüsüydü**: host **clang** ile derlenen sürüm sorunsuz derlendi,
linklendi ve çalıştı — ama `catch` içinden atılan bir hata `call()` sınırını geçerken süreç
**çıkış kodu 0 ile sessizce** öldü (`errors.test.tpr` üçüncü testte duruyordu). Wine `+seh` izi
gerçeği söyledi: tekrar eden `EXCEPTION_ACCESS_VIOLATION` → yığın taşması. Link sırasındaki tek
ipucu `libstdc++.a(...): duplicate section ... has different size` uyarılarıydı — clang'ın typeinfo
bölümleri GCC'ninkilerle aynı boyda değil. Aynı program GCC ile derlenmiş ikilide (hem Haziran'daki
MSYS2 yapısı hem yeni çapraz GCC yapısı) **doğru** çalışıyor.

Kural: bir hedef için **tek ağaç**. Sürücü başka bir paketten gelebilir (Arch GCC 16.2.0 = MSYS2 GCC
16.2.0), ama başlıklar, CRT, libstdc++ ve startfile'lar **aynı ağaçtan** gelmeli:
`-nostdinc -nostdinc++` + MSYS2 başlıkları, `-B<sysroot>/lib/` (startfile için; `-L` yetmez) ve
`-L<sysroot>/lib`. Ders daha genel: "derleniyor + linkleniyor + basit test geçiyor" ABI uyumunun
kanıtı değildir; ABI uyumsuzluğu en önce **istisna/unwind** yollarında görünür ve orada da sessizdir.

### 9g. Win64 fiber geçişi SysV'nin kopyası değildir — üç ayrı fark, üçü de sessiz

Motorun iş sistemi kendi fiber geçişini asm'de yazıyor. Aynı dosya Windows'ta **derlenir** (mingw
`__x86_64__` tanımlar) ama SysV sürümü Win64'te YANLIŞ ÇALIŞIR ve hata "bazen bozuk veri" olarak
çıkar — derleyici hiçbir şey söylemez:

1. **Argümanlar:** SysV rdi/rsi, Win64 **rcx/rdx**.
2. **Callee-saved kümesi daha geniş:** rbx rbp r12-r15'e ek olarak **rdi, rsi ve XMM6–XMM15**.
   XMM'leri saklamayan bir geçiş, float ağırlıklı bir işi (fizik, renderer) sessizce bozar.
3. **TEB:** Windows yığının sınırlarını thread ortamı bloğunda tutar —
   `gs:0x08` StackBase, `gs:0x10` StackLimit, `gs:0x1478` DeallocationStack. Fiber'a geçerken
   bunlar güncellenmezse yığın taşma denetimi ve SEH çözümü **başka bir yığını** doğru sanar.

Ayrıca hizalama: 8 push'tan sonra `sub rsp,160` yapmak `movaps`'ı **hizasız** adrese düşürür
(giriş rsp%16==8). 168 çıkarmak gerekir. `fiber_prepare` de aynı düzeni birebir kurmalı —
264 baytlık çerçeve: 24 (TEB) + 168 (XMM+dolgu) + 64 (8 GPR) + 8 (dönüş).
Doğrulama: `engine_tests` fiber/iş testleri ve `physics_runs_on_fiber_job_system_same_hash`.

### 9h. Windows'ta eşlenmiş dosya KİLİTLİDİR; POSIX'te değildir

`mmap`/`MapViewOfFile` ile açık bir pack dosyasının üzerine yazmak Windows'ta
`ERROR_USER_MAPPED_FILE` ile düşer; POSIX'te serbesttir (eski eşleme eski içeriği görmeye devam
eder). `test_pack.cpp` tam bu yüzden Windows'ta düşüyordu: yamayı üretip aynı yola yeniden
yazıyordu. Kural: bir pack'i **yerinde güncellemeden önce `pack_close`**. Aynı sınıf hot-reload
için de geçerli — dosyayı yazan taraf ile eşleyen taraf aynı süreçteyse Windows'ta çakışır.

### 9i. `far`/`near` hâlâ Windows makrosu; `/tmp` yok; `st_mtim` yok

Üç küçük ama tekrar eden fark, üçü de derleme ya da davranış hatası olarak çıktı:
* `windows.h` **`far` ve `near`'ı boş makro** olarak tanımlar (16-bit mirası). `EditorCamera far;`
  satırı MinGW'de "bildirim hiçbir şey bildirmiyor" hatası verir. Değişkene başka ad ver.
* `/tmp` YOKTUR: `TMPDIR` → `TMP` → `TEMP` sırası izlenmeli (hem C++ tarafında `tmp_dir()` hem
  Tulpar testlerinde `gecici_yol()`).
* `struct stat` **nanosaniye alanı taşımaz** (`st_mtim`/`st_mtimespec` yok). Saniye çözünürlüğü
  sıcak yeniden yükleme için yetmez (aynı saniyede aynı boyutta yazılan içerik "değişmemiş"
  görünür); `GetFileAttributesExA` + `ftLastWriteTime` 100 ns verir.

### 9j. Windows'ta çöken süreç, rapor yazıldıktan sonra KENDİSİ ölmeli

POSIX tarafında çökme raporcusu sinyali varsayılana bırakıp yeniden yükseltir (core dump + kesin
ölüm). Windows'ta aynı yerde `EXCEPTION_CONTINUE_SEARCH` demek, işletim sisteminin hata kutusuna /
WER'e / `winedbg`'ye düşmek demektir: ölçüldü (Wine, 2026-09-18) — çökme testinin çocuk süreci
**asılı kaldı**, paket 10 dakikada zaman aşımına uğradı. Doğrusu: `SetErrorMode(SEM_NOGPFAULTERRORBOX)`
+ rapor yazıldıktan sonra `TerminateProcess(..., exception_code)`; hata ayıklayıcı varsa
(`IsDebuggerPresent`) dokunma. Bir başka incelik: MinGW CRT'si SEH'i **C sinyallerine çevirir**, bu
yüzden yakalama noktası `SetUnhandledExceptionFilter` değil **`AddVectoredExceptionHandler(1, ...)`**
olmalı — yoksa testin kendi SIGSEGV işleyicisi önce koşar ve rapor hiç yazılmaz.

### 9k. Windows'ta `rename` hedefin ÜZERİNE YAZMAZ — "atomik kaydet" ikinci çağrıda bozulur

"Geçici dosyaya yaz, sonra `rename` ile yerine koy" deseni POSIX'te atomiktir ve hedefi sessizce
ezer. Windows'ta `rename`/`MoveFile` **hedef varsa başarısız olur**. Sonuç sinsi: ilk kayıt
çalışır (dosya yoktur), **ikincisi düşer**. Motorun kalıcı kaydı ve PSO önbelleği tam bu yüzden
Windows'ta tek kullanımlıktı (ölçüldü 2026-09-18: `engine_bridge.test.tpr` ilk koşuda 19/19,
ikinci koşuda 18/19 — "kayit yerine konamadi"). Testin iki kez koşulması hatayı ortaya çıkardı;
tek koşu yeşil görünüyordu.

Doğrusu `platform/fs.hpp::fs_replace_file`: Windows'ta
`MoveFileExA(..., MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)`, POSIX'te `rename`.
Ders iki katmanlı: (1) `rename` taşınabilir değildir; (2) **durum bırakan bir testi iki kez
koş** — ilk koşu temiz dizinde yeşil olabilir.

### 9l. Ölçüt, hedeflediği hatanın çıktısında BULUNMAMALI — "varliklar" tuzağı

Windows dağıtım paketinde varlıklar (glTF, yazı tipi, `editor.sahne`) yanlış yerleşmişti: kaynak
ağacındaki `tests/assets/` + `assets/fonts/` yapısı kopyalanmıştı, oysa `TULPAR_ENGINE_ASSETS`
verildiğinde motor her şeyi o dizinin **kökünde** arıyor (`%s/editor.sahne`, `%s/checker_cube.gltf`,
`%s/DejaVuSans.ttf`). Sonuç: editör açılmıyor, demo ise **sessizce** düz kutulara ve yazı tipsiz
HUD'a düşüyor — yine de kare üretiyor.

İki ders var ve ikincisi daha pahalı:

1. **"Kare üretti" bir varlık kapısı değildir.** Paket doğrulayıcısı `goruntu` satırını arıyordu ve
   varlıkların hiçbiri bulunmazken YEŞİL veriyordu. Hatayı kullanıcı gördü. Kapı artık yüklenme
   kanıtı arıyor: `glTF: `, `font: `, editörde sahne özeti.
2. **Ölçüt seçimi.** Editör kapısının ölçütü `varlik` idi; başarısızlık mesajı yolu içerdiği için
   (`...\motor\varliklar/editor.sahne`) o kelime **başarısızlıkta da** geçiyordu — kapı, sahne
   silinmişken bile yeşil verdi. Pozitif kontrol (varlıkları kasten sil) bunu yakaladı.
   Kural: ölçüt, hedeflenen hatanın çıktısında bulunmamalı; **çıkış kodu bedava bir ikinci
   tanıktır** ve her kontrolde birlikte istenmeli. (8bd'nin kardeşi: orada pozitif kontrolün
   kendisi boştu, burada ölçüt çift anlamlıydı.)

### 9m. `imgui_demo.cpp`'den kesilmiş örnek kod "yeni özellik" kılığında gelir

PR #331 depo köküne 28 dosya bıraktı ve bunların önemli bir bölümü Dear ImGui'nin
**`imgui_demo.cpp` örneklerinin birebir kopyasıydı**. Beş ajanlı bir birleştirme
turunda ölçüldü (2026-09-19):

* `app/editor_browser.hpp` — ilk satırı `// [SECTION] Example App: Assets Browser /
  AssetBrowserPanel()`. İçinde `ExampleAsset`, kurucuda `AddItems(10000)` ile **10000
  sentetik sahte öğe**, pencere başlığı `"Example: Assets Browser"`. Dosya sistemine
  erişimi **sıfır** (`grep -c 'dirent|opendir|fopen|\.gltf'` → 0), yani hiçbir varlık
  göstermiyor. Üstelik `imgui_demo.cpp`'nin kuyruğuyla birlikte kesildiği için
  `#else/#endif` dengesiz ve **tek başına derlenmiyor**.
* `app/editor_console.hpp` — `ShowExampleAppConsole` kopyası: `"Welcome to Dear ImGui!"`,
  `"CLASSIFY"` test komutu, `console.Draw("Example: Console", p_open)`. Motorun günlüğüne
  hiç bağlı değil; satır başına heap ayırıyor (motor sözleşmesi: statik halka tamponu,
  ayırma yok); kırpma/clipper yok; `#pragma once` bile yok.

Her ikisinin de motorda **zaten daha iyisi vardı**: `assets_panel()` gerçek `*.gltf/*.glb`
taramasından (dirent, ada göre sıralı = belirlenimli) besleniyor ve sahneye geri
alınabilir biçimde varlık ekliyor; `editor_console` POSIX `pipe`+`dup2` ile fd 1/2
yakalıyor, VUID sınıflandırıyor, ardışık satırları topluyor ve taşmayı `console_dropped()`
ile **sesli** bildiriyor.

**İmza — bunlardan biri varsa dosya örnek koddur, özellik değildir:**
İngilizce demo metni, `Example:` ile başlayan pencere başlığı, `Example*` önekli tipler,
sentetik/sayılı sahte veri, `imgui_demo.cpp`'nin `// [SECTION]` banner'ı.

**Kural:** bir PR mevcut bir panelin "yenisini" getiriyorsa, önce motordaki sürümle
karşılaştır. Satır sayısı büyüklük değil; demo kodu uzundur çünkü her şeyi gösterir.
Aynı turda kökün `io.IniFilename = nullptr` → `"tulpar_layout.ini"` değişikliği de aynı
sınıftaydı: motorun belirlenimli düzen kalıcılığını ImGui'nin sırasız ini dosyasıyla
değiştiriyordu — `editor_layout.hpp` o satırı yorumunda **isim vererek** sözleşmeye
bağlamış olmasaydı gerileme fark edilmeden geçerdi.

İlgili: 8bd ve 9l (kapı ölçmediği halde yeşil verir); buradaki fark, **kodun kendisinin**
ölçülmemiş olması — hiç derlenmemişti.

### 9n. Üreteç depo sınırını geçince "tek kaynak" garantisi ADRESLE birlikte kaybolur

`engine/` ayrı bir depoya taşındı (2026-09-19, submodule). `eng_*` ailesinin
SPEC tablosu artık **motor deposunda** (`engine/tools/gen_engine_bindings.py`),
onun ürettiği **dört dosya** ise derleyici deposunda:

```
runtime/engine_bindings.cpp
src/aot/engine_builtins_table.inc
src/typeinfer/engine_builtins_sigs.inc
src/lsp/engine_builtins.inc
```

Tek ağaçken üreteci çalıştırmamak zaten derlemeyi kırıyordu — imza ile kullanım
aynı commit'te yaşıyordu. Submodule olunca ikisi **bağımsız hareket ediyor**:
motor tarafında imza değişir, üretilmiş dosyalar tazelenmez, ve **her şey yeşil
kalır** — derleyici eski ABI ile derler. Bu 8aq'nın kardeşi; tek farkı sınırın
prebuilt arşiv değil **depo** olması.

**Kural:** bir üreteç depo sınırını geçiyorsa, ürettiği dosyalar için
"üretilenle depodaki AYNI mı" kapısı **zorunludur**.

**Ad + arite denetimi YETMEZ.** `tests/dist_archive_audit.py`'nin
`check_engine_generated_fresh()`'i tabloda ad+arite, diğer üç dosyada yalnız
"ad metinde geçiyor mu" bakıyor. Bugün sessizce geçen sınıflar:

* **ariteyi değiştirmeyen parametre tipi değişimi** — `num`→`int`: typeinfer
  `TYPE_UNKNOWN`→`TYPE_INT`, C++ tarafı `tm_num`→`tm_int`. Yanlış unpack,
  sessiz yanlış sonuç.
* **dönüş tipi değişimi**
* **üretecin emisyon mantığının değişmesi** — SPEC'e hiç dokunulmadan çıktı
  biçimi değişirse ad/arite denetimleri yeşil kalır.

`tests/engine_bindings_freshness.py` bunları görüyor çünkü **bayt eşitliği**
ölçüyor. Pozitif kontrolü gerçek hata sınıfını taklit ediyor: sahte bir motor
ağacında `eng_screenshot(path)` → `eng_screenshot(path, kalite)` yapılınca kapı
dört dosyada birden kırmızı veriyor.

**İki alt not, ikisi de ölçüldü:**

1. Kapı üreteci **geçici bir köke** koşturmalı ve kökü **açıkça** vermeli.
   `gen_engine_bindings.py` çıktı kökünü `argv[1]`'den alır; verilmezse
   `__file__`'dan **üç** dizin yukarısını kök sayar. O varsayılan yalnız motor
   `<depo>/engine` altındayken doğru — motor tek başına klonlanırsa script
   `~/runtime/`, `~/src/aot/` dizinlerini **sessizce yaratıp** oraya yazar.
2. Karşılaştırma **satır sonu duyarsız** olmalı. Üretecin `write()`'ı metin
   kipinde yazdığı için Windows'ta CRLF üretiyor; `core.autocrlf` farkı aksi
   halde %100 sahte kırmızı verir.

**Aynı sınırın diğer yüzü:** üst deponun `.gitattributes` ve `.gitignore`
kuralları submodule'ün çalışma ağacına **uygulanmaz**. Ölçüldü: ana depodaki
`*.sahne text eol=lf` kuralı geçerliliğini yitirdi, `tests/assets/editor.sahne`
CRLF olarak çıkarıldı (1054 vs 994 bayt) ve `scene_file_editor_sahne_is_canonical`
düştü — yani 9m'de açtığımız yara aynı gün submodule sınırından geri girdi.
Motor deposuna kendi `.gitattributes`'ı yazılarak kapatıldı. Kural ekleyince de
**çalışma kopyası kendiliğinden düzelmez**: dosyayı silip yeniden çıkarmak gerekir.

### 9o. Native (tümü-int) yolda "tanımadığım şeyi atla" beş ayrı sessiz hata üretti

`codegen_native_func_def` elle yazılmış bir alt küme. Aynı kalıptan çıkanlar
(2026-12-24, hepsi `tests/object_index.test.tpr`'de):

* `m["k"] = i` derleyiciyi **çökertiyordu**: uygunluk kapısı önce `stmt->name`e
  bakıyordu, oysa karmaşık hedefte `name` null değil **boş dizge** (`dup_cstr("")`).
* global `json`/`float`'a atama **düşüyordu**: `get_local_native` null dönünce
  üretici sessizce geçiyordu. Artık `native_assign_targets_ok` kapıda eliyor.
* `float` global okumak **bit deseni** veriyordu: ham `ExtractValue(…, 2)`.
  Kutulu değerden int almanın tek doğru yolu `typed_to_int_payload`.
* `for` başlangıcı/artımı `INFERRED_INT` değilse 0 yazılıyor / hiç yazılmıyordu.
* eksik argüman doldurulmuyordu (kutulu yol dolduruyordu): iki ABI ayrışmıştı.

**Kural:** native üreticide `if (tip == INFERRED_INT) {...}` yazıyorsan `else`
kolu ya değeri dönüştürür ya da kapı o şekli baştan reddeder. Boş `else` =
sessiz yanlış sonuç.

### 9p. `codegen_typed_expr` boş sonuç dönerse tanımsız ad 0 olur

Tipli yol tanımsız tanımlayıcıda `{null, UNKNOWN, null}` dönüyor, kutulama da
bunu 0 yapıyordu: `5 + yok` → `0`, çıkış 0; `print(yok)` ise doğru hata
veriyordu. Bilinmeyen ad kararı TEK yerde (`codegen_expression`) verilmeli.

### 9r. Yeni `ObjObject` ayıran her yer `index = nullptr` yazmak zorunda

Arena belleği sıfırlanmış gelmiyor; atlanırsa okuma yolu çöp işaretçiyi izler.
Denetim: `grep -rn "sizeof(ObjObject)" src runtime` (bugün 8 yer).

### 9s. `try` içinde yazılan yerel `volatile` olmalı

`setjmp/longjmp` yazmaçları geri alır. Yerel SSA'ya çıkarsa `catch` **eski**
değeri görür (`x = 1; try { x = 2; throw … } catch { x }` → 1). C'deki "volatile
olmayan yerel belirsizdir" kuralının aynısı. `num_pin_try_slots` yalnız `try`
içinde yazılan adların yuvalarını `volatile` işaretliyor. Yeni bir yerel yuva
türü eklenirse `add_local*` üzerinden kaydedilmeli, yoksa bu hata geri gelir.

### 9t. Kutusuz depoya takma ad üzerinden yazmak onu kutular

`float[] a; var b = a; b[i] = 1` (int) runtime'da diziyi kutuya çevirir;
döngüdeki kanıtlı `a[i]` ise eski tampondan okumaya devam ederdi. Bu yüzden
`float[]` içeren sürümlenmiş döngüde **her** eleman yazması önbellekteki bir ada
olmalı ve hepsinin türü sürüm koşulunda sınanıyor (`TulparShapeWrites`).
Salt okuyan runtime kodu `arr_items(a)[i]` değil `arr_at(a, i)` kullanmalı:
ilki bütün diziyi kutular.

### 9u. `fptosi` aralık dışında POISON üretir

`toInt(1e300)` sabit katlanınca her şey olabilir. `emit_double_to_i64` aralığı
sınayıp INT64_MIN veriyor (runtime'ın x86 cevabı). Çıplak `LLVMBuildFPToSI`
ekleme.
