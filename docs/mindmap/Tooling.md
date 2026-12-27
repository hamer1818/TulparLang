---
tags: [subsystem, tooling]
---

# Tooling — fmt / pkg / update / cache

CLI dispatch `src/main.cpp`'de; `--lsp`, `fmt`, `pkg`, `version`, `--help`, `update`, `cache` run/build yolundan önce short-circuit eder.

## Derleme önbelleği — `tulpar cache`
`tulpar cache [info|clean|dir]` (`src/aot/aot_cache.cpp` `cache_cmd_main`):
`info` kök dizini, çalıştırma ikililerinin sayısını/boyutunu, tavanı, `build`
kayıtlarını ve önbelleğin açık mı (değilse neden) olduğunu yazar; `clean`
yalnız ÖNBELLEĞİN ADLANDIRDIĞI dosyaları siler (`<anahtar>[.exe]`,
`<anahtar>.diag`, `tmp-*`, kayıtlar — dizine başka bir şey konmuşsa
dokunmaz); `dir` kökü basar. Eklentiler yüklenmeden ÖNCE dağıtılır: bozuk bir
`TULPAR_EXT_PATH` temizliği engellemesin. Kapatma `TULPAR_AOT_NOCACHE=1`;
kararlar `TULPAR_CACHE_RAPOR=1` (`[onbellek] isabet/iska/kapali ...` stderr'e),
`=2` anahtarın düz metni (iki koşunun metnini karşılaştırmak ıskanın nedenini
söyler). Model, anahtar, saklama yeri ve gerekçeleri: [[Build System]].

## Formatter
`src/fmt/` — `tulpar fmt script.tpr`. Denetim: `tests/fmt_audit.sh` (`build.sh suites`) —
depodaki her `.tpr` üzerinde **idempotent** (iki kez biçimlendirmek aynı sonucu verir)
ve **hâlâ ayrışıyor** (biçimlendirilen dosya derlenebiliyor).

> ⚠️ **DERLENMEYEN kod üretiyordu** — üç ayrı bozulma, hepsi sessiz:
> `i++` → `i + +` (84 dosya `++` kullanıyor), `=>` → `= >`, ve blok yorumlarının
> içi kod sanılıp yeniden biçimlendiriliyordu. Bir biçimlendiricinin çıktısının
> derlendiğini kimse ölçmüyordu; testler yeşilken araç kırıktı. Çare: `++`/`--`
> bitişik tek belirteç, `two('=','>')`, ve blok yorumu satırlarının **aynen**
> kopyalanması (`line_opens_block_comment` / `line_closes_block_comment`).

## Package Manager
`src/pkg/` — `tulpar pkg <init|add|install|list|remove|search>`. `manifest.cpp` `tulpar.toml` okur; `pkg_cli.cpp` `path:` bağımlılıkları `tulpar_modules/<name>/`'e vendor'lar, `url:` tek dosya çeker, gerisi registry'den (`fetch_versions` + indirme — "registry TODO" notu BAYATTI). Bağımlılık sözdizimi bir DİZGİ: `mathx = "path:../dir"`; inline tablo (`{ path = ... }`) desteklenmiyor ve net hata veriyor. Denetim: `tests/pkg_audit.sh` (`build.sh suites`) — init/add/install zinciri, vendor edilenin GERÇEKTEN import edilebilmesi, ve hata yollarının sıfırdan farklı dönmesi. Registry yolu: `tests/pkg_registry_audit.py` — yerel sahte registry, her adımda İSTEK GÜNLÜĞÜ sayılıyor (aralık+lock+sha256, `.tpkg` kardeş import, önbellek, `--update`, registry kapalı, bozulan dosya, publish şekli). → [[Imports and Modules]]

> ⚠️ **Lock sürümü SABİTLEMİYORDU, `.tpkg` önbelleğe hiç girmiyordu** (2026-09-27'de
> düzeltildi). Aralık (`^1`) her install'da registry'ye karşı yeniden çözülüyordu:
> yeni sürüm yayınlanınca sessizce yükseliyor, registry kapalıyken kilitli ve diskte
> duran bağımlılık bile düşüyordu. `.tpkg`'de lock ARŞİVİN özetini tutuyor, önbellek
> denetimi açılmış `<ad>.tpr`'yi özetliyordu — hiç tutmadı, her install yeniden
> indirdi. Artık kilitli sürüm aralığı karşıladıkça kullanılıyor (`--update`
> yeniden çözer) ve arşiv `tulpar_modules/<ad>/.<ad>.tpkg` olarak saklanıyor;
> isabet için arşiv özeti + açılmış her dosyanın aynen durması gerekiyor. Açık:
> projeler arası global önbellek (`~/.cache/tulpar`) yok. **Aynalar** var (2026-09-28):
> `[registry] mirrors = [...]` okuma yedeği, lock hangi aynadan geldiğini kaydeder ve aynı
> ad@sürümün sha256'sı aynalar arasında da tutmalı; `publish` yalnız `url`'e.

### Paket imzası (2026-11-26)
`tulpar.lock`'taki sha256 "ilk indirmeyle aynı bayt" der; ilk indirmenin **yazarın**
paketi olduğunu söylemez — ele geçirilmiş bir kayıt defteri ilk kurulumda da sahte paket
verebilir. İmza bunu kapatır (`src/pkg/imza.cpp`, OpenSSL Ed25519):
```bash
tulpar pkg keygen yazar.key            # genel anahtarı basar: ed25519:<base64>
tulpar pkg sign paket.tpr --key yazar.key    # paket.tpr.sig
tulpar pkg verify paket.tpr paket.tpr.sig ed25519:...
```
Kullanıcı tarafı: `[trust] keys = ["ed25519:..."]` (+ `require_signatures = true`).
`url:`/kayıt defteri paketi için `<url>.sig` çekilir, güvenilen bir anahtarla doğrulanır;
**geçersiz imza her zaman hata**, eksik imza yalnız `require_signatures`'ta hata (değilse
uyarı). Doğrulayan anahtar kilide (`[signatures]`) yazılır; önbellek isabeti yalnız o
imzacı hâlâ güvenilirse — anahtar listeden çıkınca paket yeniden indirilip doğrulanır.
`[trust]` yoksa `.sig` hiç istenmez (eski davranış). Yayın: `tulpar pkg publish --sign
yazar.key` imzayı kayıt defterinin `.../source` olarak sunacağı baytların üzerine atar ve
`signature` alanıyla gönderir; `tulpar-be` (ayrı depo, `registry/paket-imza` dalı) onu
`.../source.sig`'de sunar. Kapılar: `tests/pkg_imza_audit.py` (yerel sunucu) ve
`tulpar-be/tests/imza_smoke.sh` (gerçek kayıt defteri + bu istemci, uçtan uca).

## Analiz — `tulpar analyze` (K157, 2026-09-29)
`src/cli/analyze_cmd.cpp`: derlemeden/linklemeden (i) dosyanın her üst düzey fonksiyonu için
`@no_alloc` kuralıyla ayırma raporu (typeinfer `typeinfer_alloc_report`, geçişli, beyaz liste —
"ayırmasız" kanıtlı, "AYIRIYOR" temkinli olabilir) ve (ii) `TULPAR_PERF_HINTS` hızlı yol ipuçları.
Kural kopyası yok. Kapı `tests/analyze_smoke.sh`: raporun her satırı `@no_alloc` + `typecheck` ile
aynı sonucu veriyor mu. Çalışma zamanında ölçülmedi. Metot çağrısı `p.f()` 2026-10-02'ye
kadar "beyaz listede olmayan yerleşik" sayılıyordu (K003 + K041); artık hedef kodgenle aynı
sırayla (`Tip.f(p)` → `m__f` → alıcının struct tipine göre `Tip.f` → serbest `f`) çözülüyor.
Alıcının tipi statik bilinmiyor ve bu adda bir yöntem varsa tanı bunu adıyla söylüyor
(`tests/typeinfer/{pass/24,fail/31}_no_alloc_yontem*.tpr`).

### Struct dizisi önerisi (2026-12-27)
Raporun üçüncü bölümü: `var` / `json` / `array ps = []` yalnız düz bir struct tutuyorsa `P[] ps` yazmayı önerir
(`src/typeinfer/struct_dizi_oneri.cpp`). Çıkış kodunu değiştirmez; derleme sırasında basılmaz, yalnız `analyze`'da.

- **Grup:** `P[]`'i tipsiz parametreye vermek sessizce anlam değiştirir (`func f(d) { d[0].k = 7; }` diziye ulaşmaz).
  Bu yüzden değişken, parametre ve dönüş yerleri tek gruptur; öneri hepsini `birlikte:` satırlarıyla sayar.
- **Kural beyaz liste:** tanınmayan her kullanım susturur. Ölçülmüş anlam farkları: `for (e in ps) { e.k = 1; }`,
  `var e = ps[0]` sonra eleman yazma, elemanı ikinci diziye koyup değiştirme, float alana int yazma (`3 / 2`),
  struct'ta olmayan alan, `var p` push etme (P[]'te derlenmez), `pop` (boş dizide var sessiz, P[] hata verir).
- **Bilerek kaçırdıkları:** `ps = kept` (iki ad aynı dizi), kapanışın yakaladığı dizi, `call("f", ps)`, modül fonksiyonuna
  geçen dizi, döngüde hiç kullanılmayan dizi, str / iç içe struct alanlı struct (`P[]` kurulamaz).
- **Kapı** `tests/struct_dizi_oneri.sh`: önerilen satırlar kaynağa makineyle uygulanır, çıktı aynı kalmalı; susulan
  durumlarda `P[]` yazmanın gerçekten başka davrandığı da ölçülür. Geliştirirken 1.900 rastgele programda 1.297 öneri
  uygulandı, çıktı farkı 0.

## Profilleyici — `tulpar --profile` (2026-11-26)
`tulpar --profile prog.tpr` (ya da `tulpar build --profile`) her Tulpar fonksiyon gövdesine
giriş/çıkış kancası koyar; program bitince stderr'e fonksiyon başına **öz %, öz ms,
kapsayıcı ms, çağrı, öz arena KB** tablosu basılır. `TULPAR_PROFILE_OUT=p.folded` ayrıca
flamegraph.pl / speedscope'un okuduğu "folded" yığınları yazar (`<ust duzey>;f;g <µs>`),
`TULPAR_PROFILE_TOP=<n>` tablo boyu. Bayrak derleyiciye `TULPAR_PROFILE=1` olarak gider —
önbellek anahtarına girer, profilli ikili profilsizle karışmaz.

Nasıl doğru sayıyor (`instrument_profile` llvm_backend.cpp, runtime_bindings.cpp sonu):
- Bir Tulpar fonksiyonu IR'de birkaç biçimde: `f` (tam tipli), `t_f.f` (tipsizin
  dağıtıcısı), `f$i`/`t_f.n` (uzmanlaşma), `f.recN` (özyineleme klonu), `t_f`/`tb_f`/`tw_f`
  (sarmalayıcı). Sarmalayıcılar atlanır, diğerleri **aynı ada** katlanır; dağıtıcının kendi
  uzmanlaşmasına geçişi tek çağrı sayılır.
- Kapsayıcı süre özyinelemede iki kez sayılmaz (yalnız en dış çerçeve).
- `throw` çıkış kancasını atlar: `aot_try_push` profil derinliğini saklar, `aot_throw`
  atlanan çerçeveleri kapatır. `exit()` açık çerçeveleri raporda kapatır.
- İplik başına çağrı ağacı, rapor birleştirir. Async gövdeler **enstrümante edilmez**
  (askıya alınan coroutine yığını bozardı) — await beklemesi çağıranın kapsayıcısında.
- Ölçüm gideri raporda yazar (~34 ns/çağrı, iki `steady_clock` okuması); çok kısa
  fonksiyonun öz süresi şişer — sayımlar ve oranlar güvenilir, mutlak ns değil.

Kapı `tests/profil_smoke.py`: kesin çağrı sayıları (fib(20) = 21891, dağıtıcı, yöntem,
throw, thread, exit), arena baytı, süre oranı, folded biçimi; kontrol: profilsiz ikilide
kanca yok.

## Bütün tanılar — `tulpar check [--json] [--strict]`
`src/cli/check_cmd.cpp` (2026-12-27) — LSP'nin tanı havuzunu (`diagnostics.hpp`) açıp `aot_check_only` + tip ön
geçişini koşar; link ve çalıştırma yok. JSON: `version, file, ok, errors, warnings, diagnostics[severity, kind
(compile|type), file, line, column, length, message, hint, source]`; stdout'ta yalnız JSON. Çıkış 0/1/2. Yapılı
olmayan bir yer hata verirse yakalanan stderr tanı olur, "ok değil ama nedeni yok" çıkmaz. Kapı: `tests/check_json.py`.
`typecheck` yalnız tipleri denetler, bilinmeyen fonksiyonu görmez.

## Type checker — `tulpar typecheck`
`src/cli/typecheck_cmd.cpp` — ön-geçişteki (`[typecheck]` uyarıları) aynı denetleyici,
**hata kipinde**. Her `tulpar`/`tulpar build` çağrısında zaten koşuyor;
`--no-typecheck` / `TULPAR_NO_TYPECHECK=1` kapatır, `--strict` uyarıları sert hataya
çevirir. → [[Type Inference]]

> ⚠️ **Bayrak KONUMA göre sessizce düşüyordu** (2026-09-27'de düzeltildi).
> `tulpar build --strict x.tpr` çıkış 0 veriyor, `tulpar build --debug x.tpr`
> DWARF'sız ikili bırakıyordu — yalnız `tulpar --strict build` biçimi
> çalışıyordu; önbellek de debug/düz derlemeyi ayırt etmiyordu. Kapı:
> `tests/build_bayraklari.sh`. Ders: bir bayrağın "var" olması, her yazımda
> ETKİ ettiği anlamına gelmez; tanınmayan bayrak artık uyarı basıyor.

> ⚠️ **Ayrıştırma hatalarına KÖR'dü.** Ayrıştırıcı hatadan kurtuluyor: tanıyı basıp
> KISMİ bir AST döndürüyor, istisna atmıyor. Yalnız `catch` ve `!ast` denetimine güvenen
> komut, sözdizimi bozuk bir dosyaya **"ok" deyip çıkış kodu 0** dönüyordu — yani onu
> kapı olarak kullanan bir CI ayrıştırma hatalarını hiç görmüyordu. Artık
> `parser_get_error_count()` okunuyor.

## Belge üretici — `tulpar doc`
`src/cli/doc_cmd.cpp` — baştaki yorum bloklarından Markdown referans üretir.

> ⚠️ **Derleme başarısı, belge ön koşulu SANILIYORDU.** Kodgen hatası belgeyi
> engelliyordu; oysa belge **bildirimlerden** çıkıyor ve indeks kodgen'den bağımsız
> kuruluyor. Ölçüldü: `router` / `middleware` / `http_utils` kardeş modüllerin
> sembollerine baktıkları için TEK BAŞLARINA derlenmiyor — birlikte import edilince
> geçerliler. Üçü de belgelenemez durumdaydı ve komut hiçbir şey basmıyordu. Artık
> ayrıştırma hatası (belge çıkmaz, `1`) ile kodgen hatası (uyarı + belge basılır)
> ayrıldı. Denetim: `tests/doc_audit.sh`.

## Hata ayıklayıcı — `tulpar debug`
`src/cli/debug_cmd.cpp` — DAP adaptörü, gdb MI3 köprüsü. Denetim: `tests/dap_audit.py`
(`build.sh suites`, penceresiz stdin/stdout JSON): breakpoint durması + stackTrace +
yerel değerler, koşullu breakpoint (koşulsuz beş durma pozitif kontrolüyle), logpoint
(çıktı + devam, durma yok), `exited`+`terminated`, ve gdb yokken `launch`'ın kurulum
ipucuyla düşmesi. gdb yoksa (macOS CI) görünür atlanır; Linux CI'da
`TULPAR_DAP_ZORUNLU=1` atlamayı kırmızıya çeviriyor.

> ⚠️ **"Bütün handler'lar tamam" diyordu, HİÇBİR durma olayı üretmiyordu**
> (2026-09-27'de düzeltildi). Okuyucu iş parçacığı MI kaydını `'*'` önekiyle
> iletiyordu; `"stopped"` karşılaştırması depo geçmişinin başından beri hiç
> tutmadı. stackTrace/variables istekleri çalıştığı için elle sonda "çalışıyor"
> diyordu — ama VS Code'da breakpoint'te duraklama görünmüyor, oturum program
> bitince kapanmıyor, logpoint sessiz bir duraklamaya dönüşüyordu. Ders: istek
> ↔ cevap çalışıyor diye OLAY yolu çalışıyor sayılmaz; kapı olayları bekliyor.
> Ölçülmeyen: data/instruction breakpoint.

**Değerler okunur (2026-09-27).** Her Tulpar yereli DWARF'ta 128 bitlik opak `VMValue`
temel tipi; gdb/DAP `str ad = "Hamza"` için `130514698818214998946349060` basıyordu.
`tools/gdb/tulpar_printers.py` etiketi + yükü çözüyor (`"Hamza"`, `2.5`, `[1, 2, 3]`,
`{"k": 7}`, `true`); bağdaştırıcı onu ikiliye gömülü taşıyor ve gdb'yi başlatınca
yüklüyor, düz gdb kullanıcısı için `tulpar debug --gdb-script > t.py` + `source t.py`.
Nesne düzeni (`ObjString`/`ObjArray`/`ObjObject` ofsetleri) runtime DWARF'sız
linklendiği için betikte YAZILI — `vm.hpp`'de düzen değişirse `dap_audit.py`'nin
"okunur değerler" senaryosu kızarır.

**Struct'lar `print` ile aynı metin (2026-10-06).** Tipli struct dizisi
(`P[] pa`, `OBJ_STRUCT_ARRAY`) `<struct_array @0x…>` yerine `[P { x: 1, y: 2.5,
ok: true }]` — eleman alanları runtime'ın `sarr_field_value`'sunun Python kopyasıyla
(eski 8 B yuva düzeni + f32/i32/C bool C yerleşimi). Kutulu struct (ad etiketli json,
`Obj::struct_tag`) `{"x": 1}` yerine `P { x: 1 }`: ad tablosu runtime'da
`static g_struct_tag_names[256]`; runtime DWARF'sız ama sembol tablosunda, betik
adresini `&'g_struct_tag_names'` ile bir kez çözüyor (bulunamazsa — soyulmuş ikili —
json biçimine düşer). Kapı `dap_audit.py` (`pa`/`ta`/`bx`/`s`, DAP ve düz gdb);
eski yazıcıyla dördü de kırmızı.

## Self-update
`src/cli/update_cmd.cpp` — `tulpar update [--check] [--force]`, GitHub Releases'ten;
SHA-256 listesi indirilip her varlık doğrulanıyor, sonra kurulum dizinine yerleştiriliyor.

**En kırılgan adım indirme değil, YERLEŞTİRME.** Hazırlık dizini `$TMPDIR`
(varsayılan `/tmp`), hedef ise kurulum dizini — ve ikisi ayrı dosya
sistemlerinde olabiliyor. `rename(2)` o sınırı geçemez, `EXDEV` döner.
Ölçüldü 2026-09-22: `/tmp` tmpfs olan bir makinede komut, 68 MB'lık indirmeyi
ve doğrulamayı **başarıyla bitirdikten sonra** son adımda düşüyordu. Artık
sınır aşılırsa hedefin yanına kopyalanıp aynı dizin içinde yeniden
adlandırılıyor (atomik ve çalışan ikili üzerinde güvenli).

Kapısı: `tests/update_yerlestirme.sh`. Gerçek bir güncelleme ağ istediği için
yol **ağdan bağımsız** ölçülüyor — `tulpar update --test-install=<dizin>` yalnız
yerleştirmeyi koşturuyor ve hangi aygıtlar üzerinde çalıştığını basıyor, yani
deneme sınırı hiç geçmediyse bunu söylüyor.

## Denetim durumu
`./build.sh suites` fmt · doc · pkg · LSP · DAP · dist arşiv · builtin · argüman geçişi ·
güncelleme yerleştirmesi denetimlerini koşuyor. (`tulpar debug` 2026-09-27'ye kadar
denetimsizdi — ve kırıktı.)

Yayınlanan araçların sessizce çürüdüğü bir tur yaşandı — fmt derlenmeyen kod üretiyordu,
doc üç stdlib modülünü belgeleyemiyordu, ikisi de bütün testler yeşilken.
Aynı sınıftan ikinci vaka 2026-09-22'de çıktı: `tulpar update` bu satır
"denetimsiz" derken Linux'ta hiç çalışmaz halde yayınlanmıştı (`EXDEV`).
Denetimsiz bir yayınlanan araç, çalışmayan bir yayınlanan araçtır.
→ [[Tuzaklar]] §6c

## İlgili
[[LSP]] · [[Imports and Modules]] · [[Build System]] · [[Type Inference]] · [[Testing]] · [[Tuzaklar]]
