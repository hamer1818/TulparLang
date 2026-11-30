---
tags: [moc, adr, decisions]
---

# Decisions (ADR) — Mimari Kararlar

## AOT-only — VM yok (2026-06-15)
Tulpar C/Rust/Go modeli: **tek AOT/LLVM yürütme yolu**. Bytecode VM interpreter + REPL **kaldırıldı, geri getirme**. `tulpar foo.tpr` AOT derler+çalıştırır, fallback yok (AOT hatası = hard error). `--vm`/`--run` yok sayılır (uyarı); `--repl`/`-i` kaldırma notu basıp çıkar. Yeni özellik yalnız AOT yolunda. Kaldırılan: `compiler.cpp`, `vm_run`, `run_repl`. → [[Runtime]] · [[Architecture]]

## main dal koruması — üç ayar, üçü de BİLİNÇLİ (2026-09-02)
Denetlenirken "boşluk" gibi görünen iki şey var; ikisi de tercih:

| Ayar | Durum | Gerekçe |
|---|---|---|
| `required_status_checks.strict` | **AÇIK** | Zorunlu. Kapalıyken PR *eski* main'e karşı yeşile dönüyordu ve main-push'taki artefakt yeniden kullanımı birleşmiş sonucu hiç sınamıyordu → main'in gerçek hâli test edilmemiş kalıyordu. Açıkken squash sonrası main'in ağacı PR'ın ağacına eşit olur, yani reuse *geçerli* hâle gelir. |
| `required_pull_request_reviews` | **YOK** | Tek bakımcılı depo; kendi kendini onaylatmanın bilgi değeri yok, yalnız sürtünme katar. Kapı denetimler: iki derleme işi + 59 paket + 129 örnek + denetimler. |
| `enforce_admins` | **KAPALI** | Bakımcı gerektiğinde koruma dışına çıkabilsin (acil düzeltme, yanlış giden bir sürüm). Bilinçli ayrıcalık. |

**Yabancı biri bunlardan yararlanamıyor** — ölçüldü: auto-merge yalnız depo
İÇİNDEKİ dallara çalışıyor (`head.repo.full_name == github.repository`), fork
PR'ları atlanıyor; GitHub zaten fork tetiklemeli akışlardan sırları siliyor;
yazma yetkisi tek kişide; ve hiçbir akış `pull_request_target` kullanmıyor
(fork'tan gelen kodu ayrıcalıklı bağlamda koşturan klasik sızıntı vektörü).

**Yani gevşeklik yalnız BAKIMCININ kendisine karşı, ve bu istenen şey.** Bunu
"eksik" sanıp kapatma; kapatılacaksa sebebi bu tablonun değişmesi olmalı.
→ [[Build System]]

## Varsayılan port 8484
`serve()` portsuz → **8484**. Hikaye: ASCII 'T' = 84 = binary `01010100` ("tulpar"ın T'si). Doluysa otomatik +1; açık port doluysa kullanıcı bilgilendirilir. Reklam/marka değeri. → [[Wings]]

## Arena bellek modeli + checkpoint disiplini
GC yok; arena + per-request region + write barrier. `arena_restore` checkpoint korur, **`arena_drop` serbest bırakır** — kalıcı thread'lerde drop şart. → [[Memory Model]] · [[Memory Leak Fixes]]

## DB varsayılanları (2026-06-18)
`db_open` → WAL + busy_timeout varsayılan (write 2.3×). → [[SQLite and DB]]

## Dil tuzakları (C-benzeri DEĞİL)
- **`%` operatörü yok** → `mod()`/`fmod()`.
- **`/` herhangi bir operand float ise float bölme** yapar (declared `int` bile coerce etmez) → `toInt()` ile gerçek int bölme.
→ [[Wings Access Log]]

## Editör ASIL uygulama, oyun ÖNİZLEME (2026-08-27)
`./TameEngine` bir editör; OYNAT sahnenin KOPYASINI koşturur, DUR kopyayı
atar. Bunun sonucu: oyun-bitti ekranında "Çıkış" **programı kapatmaz**,
düzenlemeye döner (`_s3_quit_or_stop3`). Düğmenin etiketi de editörde
"Duzenle" olur — yalan söylemesin. → [[Editor]]

## Panel dock modeli — üç yuva, docking DEĞİL (2026-08-28)
Üç panel × dört yuva (sol/sağ/alt/kapalı). Panel başlığından sürüklenip
bırakılıyor, yuvanın sınırı çekiliyor, kapatılıyor; yerleşim kalıcı.
**Yapılmadı ve bilerek:** yuva içinde sıralama, SEKME, YÜZEN pencere — üçü de
ayrı bir pencere yöneticisi demek. → [[Editor]]

## Konsol kaydırması DİPTEN sayılıyor (2026-08-28)
`_ed_cons_scroll3` = dipten kaç satır yukarıda; 0 = takip. Tepeden saysaydık
yeni satır geldikçe aynı sayı başka bir yeri gösterirdi ve takip eden konsol
kendi kendine kayardı. Tek kural iki davranışı veriyor: dipteyken yeni satır
görünür, yukarıdayken aynı satırda kalırsın. Sayaçlar süzgeçten bağımsız
(gizlenen hata da görünür), İZ ile BİLGİ tek süzgeçte. → [[Editor]]

## Döndürme tutamağı TEK HALKA (2026-08-28)
Motorun tek dönme ekseni Y olduğu için tutamak da tek halka; üç halka çizmek
ikisi hiçbir şey yapmayan tutamak demekti. Izgara açıkken 15°'ye oturuyor (ok
tuşunun adımıyla aynı), kapalıyken serbest. Çoklu seçim **grup merkezi**
etrafında dönüyor — yalnız yaw'ı döndürmek dizilişi bırakırdı. → [[Editor]]

## Menü şeridi AÇILIR MENÜ, düz düğme sırası değil (2026-08-28)
Şerit düz bir düğme sırasıydı ve dolmuştu: sığmayan düğme hiç çizilmiyordu,
yani komut dar pencerede **erişilemez** oluyordu. Kısayollar da hiçbir yerde
yazmıyordu. Dört başlık (Dosya/Duzen/Gorunum/Yardim) + açılır listeler; başlık
sayısı sabit, komut eklemek şeridi büyütmüyor.
- Öğeler **konumla değil KODLA** anılıyor (`MNA_*`) — duruma göre gizlenen bir
  öğe ötekilerin ne yaptığını kaydırmasın diye.
- **Soluk ≠ gizli:** geçici olarak iş görmeyen komut duruyor ve soluk
  çiziliyor; var oluşu duruma bağlı olan (web'in "Indir"i) hiç konmuyor.
- **KURTAR menüde değil**, şeritte: duran bir komut değil geçici bir teklif.
- Menüde yazan kısayolun bağlı olduğunu bir test **tuş işleyicisinin
  kaynağından** doğruluyor. → [[Editor]]

## Yuva içi paylaşım PAY (oran), piksel değil (2026-08-28)
Aynı yuvadaki paneller yuvayı sabit eşit bölüşüyordu ve aralarındaki sınır
çekilemiyordu. Artık her panelin bir **payı** var (tam sayı, varsayılan 1000).
- **Oran, piksel değil:** pencere büyüyünce paneller birlikte büyüyor.
- **Tam sayı,** çünkü kayıt biçimi metin ve `toString(1.0)` = `"1e+00"` —
  ondalık pay her kaydet/aç turunda okunamaz hâle gelirdi.
- **Sınır yalnız ÇİFTİ etkiliyor;** üçüncü panel yerinde kalıyor.
- **Yuvaya yeni gelen panel ORTALAMA pay alıyor** (`_dk_set_slot3` içinde,
  tek çoktan geçilen nokta): kendi payını taşısaydı bir yuvada kıymık olan
  panel yeni yuvasına da kıymık düşerdi. → [[Editor]]

## Bölgede DÖNDÜRME tutamağı YOK (2026-08-31)
Bölge, biçimde de içerik testinde de **eksen hizalı** bir kutu; yaw'ı yok.
Halka çizmek hiçbir şey yapmayan bir tutamak olurdu — motorun tek dönme
ekseni için tek halka çizme kararının aynı gerekçesi. Bölgeye yaw eklemek
biçim + içerik testi + serileştirici üçlüsünü değiştirmek demek; talep
gelirse ayrı bir iş.

## Kürede her ok YARIÇAPI sürüyor (2026-08-31)
Küre bölgenin tek ölçüsü var. Eksene göre `sx/sy/sz` yazmak, kürenin ne
çizimini ne içerik testini etkilemeyen üç sayıyı oynatırdı: tutamak
çalışıyor görünür, bölge kıpırdamazdı. Unity'nin SphereCollider tutamağı da
her eksende yarıçapı sürüyor.

## Kutu seçimi BOŞLUKTAN başlıyor, MERKEZE bakıyor (2026-08-31)
İki karar, iki gerekçe:
- **Boşluktan**: bir cismin üstünde başlayan sürükleme onu TAŞIMAK demek ve
  o jest kutu seçiminden çok daha sık. Boşluğa basmak zaten seçimi
  bırakıyordu; kutu o jestin devamı. Eşiğin altı hâlâ sade tıklama.
- **Merkez**: kutuya DEĞEN her şeyi almak (sınır kutusu kesişimi) kocaman
  bir zemini ya da duvarı her seçime katardı. "Merkezi kutuda olan" hem
  öngörülebilir hem anlatılabilir.
Karar **bırakma** anında uygulanıyor: sürüklerken uygulamak, kutuyu büyütüp
küçültürken seçimi durmadan değiştirir. Çizim önizleme, karar bırakma.

## Bırakma önizlemesi SONUCUN KENDİ fonksiyonundan (2026-08-31)
Panel sürüklerken vurgulanan alan ekranın kabaca üçte biriydi ve bu bir
yalandı: yuvada zaten panel varsa gelen panel üçte biri değil **payına**
düşeni alır, üstelik yuva genişliği kullanıcının çektiği sınıra bağlı.
Önizleme artık modeli geçici olarak hedefe kurup `_dk_rect3`'ü okuyor ve
geri alıyor — "iki formül aynı sonucu veriyor mu" diye ummuyoruz, TEK
formül var. Bedeli: çizim sırasında model mutasyonu, ki geri koyma
(yuva **ve** pay) testle korunuyor.

## Kaydedilmemiş iş: soramıyorsak KAYBETMEYELİM (2026-08-27)
raylib'de kapanışı iptal edecek bağlama yok → "emin misin?" **sorulamıyor**.
Onun yerine çıkarken `<dosya>.kurtarma.json` yazılıyor ve açılışta KURTAR
düğmesi çıkıyor. Sessizce geri yüklemek yanlış olurdu (kullanıcı kaydetmemeyi
bilerek seçmiş olabilir); kurtarma geri alınabilir ve kurtarılan iş hâlâ
"kaydedilmemiş" sayılıyor. → [[Editor]]

## Bölge eylemleri kural eylemlerinden AYRI (2026-08-27)
`ZACT_*` ≠ `ACT_*`. Kural eylemleri bir ÇİFT üzerinden konuşuyor ("ötekini
öldür"); bölgede öteki yok, giren gövde var. Ortak liste kullanmak yarısı
sessiz boş işlem olan bir menü üretirdi. → [[Scene3D]] · [[Editor]]

## Pencere boyutlandırma OPT-IN (2026-08-27)
`window_resizable(on)` **`window()`'dan ÖNCE** çağrılmalı (raylib sözleşmesi).
Varsayılan KAPALI: sabit pencere çoğu oyunun istediği şey (arcade mantıksal
bir çözünürlük varsayıyor). scene3d açıyor. → [[Tame]] · [[Editor]]

## Yeni motor çekirdeği: plan kabul, sıra düzeltildi, L0/L1 C++ (2026-09-14)
Hedef "gelişmiş mekanikli, Godot kadar hızlı, Unity kadar çok cihaza ulaşan mobil oyun".
raylib/GLES2 hattı bu hedefe **eklenerek** varmaz (fizik, animasyon, UI, platform servisi
yok; anlık-kip API); ayrı bir çekirdek `engine/` başladı, arcade/TameEngine dondurulup
gönderilmeye devam eder. Dışarıdan gelen plan ([PLAN.md](https://github.com/hamer1818/tulpar-engine/blob/main/docs/PLAN.md)) yargılandı:
aksiyomlar ve katman modeli doğru; **yanlışlar düzeltildi** (vis buffer önceliği, hacim
başına LOD bake, streaming↔VT çelişkisi, Nanite yoğunluk hedefi, faz sırası, Tulpar'ı hazır
sayma). **Dil:** L0/L1 C++17, çünkü Tulpar bugün kutusuz struct/işaretçi/atomik vermiyor;
alt küme gelince L1 taşınır, L2+ dili o zaman kararlaştırılır — "üstü C++ kalır" varsayılan
değil. Web hedef değil; masaüstü ürün değil, geliştirme platformu. Motor 2026-09-20'de ayrı depoya taşındı: [tulpar-engine](https://github.com/hamer1818/tulpar-engine).

## Modül, içe aktaranın fonksiyonunu görür; sonraki kardeşi görmez (2026-10-08)
İlk gerçek çok dosyalı oyunda bir modül ana dosyanın globalini görüyor ama
fonksiyonunu göremiyordu (oyun geri bildirimi #5). İki tutarlı seçenek
vardı: ikisi de görünsün ya da ikisi de görünmesin. "Görünmesin" kırıcıydı
(globali okuyan programlar, oyunun kendisi); seçilen: **ikisi de görünür**,
ama yalnız içe aktarma ZİNCİRİ yukarı doğru (kendisini doğrudan/dolaylı içe
aktaran dosyalar) + kendi import'ları. Daha sonra içe aktarılan kardeş
görünmez, ipuçlu hata verir. Gerekçe: (1) iç içe modüller zaten bu kurala
uyuyordu, ana dosya istisnaydı; (2) tek dosyada fonksiyon tanımdan önce
çağrılabiliyor, içe aktaranın fonksiyonu için de aynısı en az şaşırtıcı;
(3) kardeşi görünür yapmak globalinde başlatılmamış değer okumaya izin
verirdi (sessiz); (4) "kullandığını içe aktar" modülü tek başına da
derlenebilir kılar (LSP). → [[Imports and Modules]]

## Döngü kapanışları iterasyon başına bağlama alır — JS `let` (2026-11-26, RFC C1)
Döngüde üretilen kapanışlar eskiden çerçevenin TEK yuvasını paylaşıyordu
(JS `var`/Python gibi, üçü de son değeri görüyordu: `30 30 30`) ve
`tests/closure_edges.test.tpr` bunu bilerek doğruluyordu. Karar: **her
iterasyon kendi bağlamasını alır.** Döngünün kendi bildirdiği ve döngüdeki
bir lambdanın yakaladığı adlar (`for` init'i, `for-in` değişkeni, gövde
bildirimleri) her iterasyonda ayrı bir ortam dizisinde yaşar; `for` artımdan
önce değerleri yeni ortama kopyalar. **Döngüden önce bildirilen yakalanan
değişken PAYLAŞILIR** (eskisi gibi). Gerekçe: (1) paylaşılan yuvanın kasıtlı
kullanıldığı bir örnek bilinmiyordu — tersine her olay/kanca kaydı döngüsü
bunun yüzünden yanlıştı; (2) yeni dillerde beklenen anlam bu (JS `let`, Go
1.22, C#'ın `foreach`'i); (3) maliyet yalnız yakalanan döngü bildirimi olan
döngüde (iterasyon başına bir küçük dizi + kopya), başka hiçbir döngü
değişmiyor. Aynı turda iki eski hata kapandı: `for-in` değişkeni hiç
yakalanmıyordu (`null`) ve yakalanan değişkende `++`/`--` derlenmiyordu.
Kapı `tests/dongu_kapanis.test.tpr` (12 test + üst düzey). → [[AOT Backend]]

## Jenerikler: tip silme, monomorfizasyon değil (2026-11-26)
**Karar:** `func f<T>` / `struct Kutu<T>` **tip silme** ile (Java gibi): kodgen `T`'yi
tipsiz (kutulu VMValue), `T[]`'yi `array` görür; tek gövde, tek ABI. Tip güvenliği
typeinfer'da: `T` çağrı yerinde bağlanır, çelişki hata, dönüş tipi bağlanan `T`.
**Neden:** dilin zaten bir kutulu yolu var ve her tipi taşıyor — silme ilk günden doğru
çalışıyor, sıfır kodgen değişikliğiyle (ölçüldü: ayrıştırıcı `T`'yi `var` yapınca bütün
örnekler geçti). Monomorfizasyon tipli native hızlı yolu verirdi ama her örnek için ayrı
gövde, kod şişmesi ve derleme süresi demek; ihtiyaç ölçülünce (jenerik sıcak döngü
profilde görünürse) eklenir — silinmiş imza o zaman da geçerli kalır.
**Bedel:** jenerik gövde kutulu yoldan koşar (açık tip argümanı `f<int>(x)` yalnız
typeinfer'a bilgi verir, kodgen'e değil);
`Kutu<int>` alanının okunan tipi typeinfer'da bilinmeyen.

## Result: json kutu + `?` ayrıştırıcı şekeri (2026-11-26)
**Karar:** `Result` dilin yerleşik tipi değil, `lib/sonuc.tpr` (`{"tamam","deger","hata"}`
json kutusu); `?` ayrıştırıcıda `var __sonucN = e; if (!__sonucN["tamam"]) return __sonucN;`
olarak açılır, yalnız **deyim sonunda** (bildirim/atama/return/ifade). **Neden:** `match`
nesne deseni bu temsili zaten açıyor; ifade ortasında `?` (Rust) değerlendirme sırasını
değiştirmeden ancak yeni bir AST düğümü ve kodgen ister — deyim sonu biçimi kullanımın
çoğunu kapsıyor ve hiç kodgen istemiyor. İstisnayla (throw) yayma denendi ve REDDEDİLDİ:
kullanıcının kendi `try`'ı yayma işaretini yakalardı.

## Eski oyun hattı kaldırıldı: tame/arcade/scene3d + TameEngine (2026-11-30)
**Karar (kullanıcı):** `lib/{tame,arcade,scene3d}.tpr`, vendored raylib, `tulpar_tame`
hedefi ve 114 `tm_*`/`tm3_*` yerleşiği, TameEngine editörü ve sürüm paketi, 68 oyun/sahne
örneği (+ `examples/en/` ikizleri, varlıklar), `web_demo/` ve CI'daki paketleme/X11 adımları
depodan **silindi**. **Neden:** oyun motoru 2026-09-20'den beri ayrı depoda (tulpar-engine)
ve bu hattı kullanmıyor — motorun Tulpar'dan aldığı yalnız derleyici, `--ext`,
`--target=android`, runtime arşivi ve paketleme betikleri (kontrol edildi). Hat 2026-09-22'den
beri CI'da ölçülmüyordu; derlenen ama sınanmayan bir kütüphane ve pencere açan örnekler
yalnız bakım yüküydü. **Taşınan:** tablo güdümlü yerleşik deseni (`TabloBuiltin`,
`k_std_builtins`), düz konsol web kabuğu (`<pre>`), Android NativeActivity kabuğu
(`runtime/android_kabuk.c` → `libtulpar_android_kabuk.a`, yalnız eklentisiz programa).
Betikler `wasm/build_runtime_web.sh` / `android/build_runtime_android.sh` adını aldı.
**Geri getirilmez:** grafik bir eklentiden gelir. Eski sürümler varlıklarını korur.

## Sunset (geri getirme)
Tree-walk interpreter (`src/interpreter/`) + x64 JIT (`src/jit/`) — 2026-05-05 kaldırıldı.
tame/arcade/scene3d + TameEngine editörü — 2026-11-30 kaldırıldı (yukarıdaki ADR).
Bu dosyadaki eski [[Editor]] / [[Tame]] / [[Scene3D]] bağlantıları o notlarla birlikte
silindi; geçmiş için `git log -- docs/mindmap/Editor.md`.

## İlgili
[[Architecture]] · [[Memory Model]] · [[Eklentiler]] · [[Tuzaklar]] · [[Roadmap]]
