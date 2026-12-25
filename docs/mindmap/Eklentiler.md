---
tags: [component, ffi, tooling]
---

# Yerel eklentiler (`--ext`, K303)

Bir C kitaplığını **derleyiciyi yeniden derlemeden** Tulpar'a bağlamanın yolu
(2026-10-02). Kurulu/yayınlanmış `tulpar` bir **eklenti dizinini** okur:
bildirim (`tulpar-ext.json`), isteğe bağlı Tulpar modülleri, link arşivleri.
Derleyici hiçbir eklentiyi adıyla tanımaz — `src/` altında eklentiye özgü
tek bir ad yok. İlk tüketici Tulpar Engine (`import "engine"`), ama mekanizma
genel: motor da herhangi bir dış kitaplık gibi bir eklenti paketi sunuyor.

Neden: 2026-09-20'de motor derleyiciden çıkarıldı (#333, kullanıcı kararı:
"dilde yalnız dilin kendi özellikleri"). Motor o günden beri köprüyü
13 dosyaya **ters yama** ile geri takan ayrı bir derleyiciyle çalışıyordu
(motor deposu `tools/motor_derleyici.sh`) ve iki günde iki kez kırıldı.

## Bildirim

```json
{
  "tulpar_ext": 1,
  "name": "ornek",
  "modules": {"ornek": "ornek.tpr"},
  "functions": [
    {"name": "ornek_topla", "params": ["a: i64", "b: i64"], "returns": "i64", "doc": "..."},
    {"name": "ornek_geri", "symbol": "ornek_geri_cagir", "params": ["fn: str", "x: f64"], "returns": "f64"}
  ],
  "link": {
    "linux":   {"lib_dirs": ["lib"], "libs": ["ornek"], "group": false, "flags": []},
    "macos":   {"lib_dirs": ["lib"], "libs": ["ornek"]},
    "windows": {"lib_dirs": ["lib"], "libs": ["ornek"]},
    "android": {"lib_dirs": ["android/{abi}"], "libs": ["ornek_android"]}
  }
}
```

| tip | C | Tulpar (typeinfer) | not |
|---|---|---|---|
| `i32` | `int32_t` | int | `int` → i64 kısaltması |
| `i64` / `int` | `int64_t` | int | |
| `f32` | `float` | float (int de kabul) | |
| `f64` / `float` | `double` | float (int de kabul) | |
| `bool` | `int` (0/1) | int + bool | dönüşte ≠0 → true |
| `str` | `const char *` | str | parametre: kopyasız, çağrı süresince; dönüş: hemen kopyalanır, NULL → "" |
| `void` | — | — | yalnız dönüş |
| `ptr` | `void *` | int (adres; NULL = 0) | **opak** — C'de yaşayan nesneyi tutup geri vermek için; aritmetik anlamsız. wasm32'de 32 bit (`inttoptr` hedef genişliğini izler) |
| `cbool` | C `bool` / `_Bool` | bool | **i8 ABI** — `bool` (C `int`) ile karıştırma: `_Bool` dönüşünün üst bitleri tanımsız; `zeroext i1` (clang ile aynı). SDL3 her yerde bunu kullanır |
| `struct Ad` | C struct **değer** olarak (K304) | kutusuz Tulpar struct'ı (`@repr(C)`) | parametre + dönüş; aşağıda "Struct değer geçişi" |
| `fn(<tipler>): <tip>` | C fonksiyon işaretçisi | fonksiyon **adı** ya da `0` | yalnız parametre; aşağıda "Geri çağrı" |

### Struct değer geçişi (`struct Ad`, K304, 2026-11-26)

`"p: struct Nokta"` / `"returns": "struct Nokta"` — `Nokta` programda ya da eklentinin
modülünde tanımlı **kutusuz** bir struct (int/float/bool/f32/i32 alanlı); C ile aynı yerleşim
için `@repr(C)`. LLVM C ABI sınıflandırması yapmaz (o clang'ın işi), bu yüzden
`ext_struct_abi` (llvm_backend.cpp) hedef kuralını elle uygular:

| hedef | ≤ 16 bayt | > 16 bayt |
|---|---|---|
| x86-64 SysV (Linux/macOS) | 8 baytlık parçalar: hepsi float/double → SSE (`double`, `<2 x float>`), değilse INTEGER (`iN`); her parça ayrı argüman | `byval` argüman / `sret` dönüş |
| AArch64 (AAPCS64, Apple) | HFA (1–4 aynı float tipi) → `[N x T]`; değilse `i64` / `[2 x i64]` | kopyanın işaretçisi / `sret` |
| Windows x64 | boy 1/2/4/8 → `iN`; değilse kopyanın işaretçisi | kopya / `sret` |

Dönen struct kutulu nesne olarak gelir; `Nokta n = f()` mevcut kutudan-açma yolundan geçer.
Dolaylı geçişte C'ye **kopya** verilir — C değiştirse de Tulpar değeri bozulmaz. Android'de
(tek IR'den iki ABI) ve web'de derleme hatası. Kapı `tests/yerel_eklenti.sh`: her ABI
sınıfından bir struct (8 bayt INTEGER, SSE+SSE, 4×f32, karışık, 24 bayt byval/sret, bool
alanlı, tek double, karışık uzun liste); sabotaj (SSE'yi INTEGER saymak) kapıyı kırmızı yapar.
`tulpar bindgen` değerle geçen struct'ları ayrıştırır, `@repr(C)` tanımlarını `<ad>.tpr`
modülüne yazar (`"modules"`), temsil edilemeyen alanı (char/short, dizi, bit alanı, işaretçi,
iç içe struct) gerekçesiyle raporlar — gerçek libc `div`/`ldiv`/`lldiv` ile ölçüldü.
Geri çağrıda struct yok.

### Geri çağrı (`fn(...)`, 2026-11-26)

`"cmp: fn(ptr, ptr): i32"` bildirilmiş bir parametreye Tulpar fonksiyonunun **adı**
(tanımlayıcı ya da dizgi sabiti) verilir; `0` NULL'dur. Derleyici o (ad, imza) çifti için
bir **C-ABI trampolini** üretir (`ext_callback_ptr`, `llvm_backend.cpp`): C argümanlarını
VMValue'ya çevirir, hedefi `tulpar_ext_cb_call` ile çağırır, sonucu bildirilen C tipine
çevirip döner. C kodu Tulpar'a özgü hiçbir şey bilmez — kapı **gerçek libc `qsort`**'u
Tulpar karşılaştırıcısıyla çalıştırıyor. Geri çağrı parametreleri `i32 i64 f32 f64 bool
ptr str`, dönüşü `void i32 i64 f32 f64 bool ptr`, en çok 8 parametre.

- Hedef **adıyla** çözülür, işaretçi trampolin başına bir genel yuvada önbelleklenir (ilk
  çağrıda `tulpar_ext_func_lookup`) — kutulu ve tam tipli fonksiyonlar aynı yoldan.
- Argüman/sonuç VMValue olarak taşınır, `double` değil: 64-bit işaretçi 2^53'e sığmaz
  (arm64 etiketli işaretçiler) ve `str` geçebilmeli.
- Throw RFC C2 sınırından geçer: dışarıda `try` varsa sınırda yakalanır, C dönüş tipinin
  sıfırını görür ve temizliğini yapar, istisna dış ext çağrısı dönünce fırlar.
- Derleme hataları (adıyla): olmayan fonksiyon, arite uyuşmazlığı, `async` hedef, ifade
  (değişkende tutulan fonksiyon değeri desteklenmiyor — ad derleme zamanında bilinmeli).
- Yabancı bir thread'den (ör. ses aygıtı thread'i) çağrı: fonksiyon o thread'in arenasında
  koşar; paylaşılan global'e erişim yine mutex/atomic ister.

`symbol` verilmezse `name`. En çok 16 parametre. `lib_dirs` ve `modules`
yolları bildirimin dizinine göre; `{abi}` Android'de `arm64-v8a`/`x86_64`.
`group: true` GNU ld'de `--start-group/--end-group` (macOS ld64'te yok sayılır).

## Bulunma — sıra ve gerekçe

1. `--ext <yol>` (tekrarlanabilir; her komutta, betikten önce)
2. `TULPAR_EXT_PATH` (POSIX `:`, Windows `;` ayrılmış liste)
3. `tulpar.toml` `[ext] paths = ["..."]` — çalışma dizinindeki proje dosyası
   (göreli yollar ona göre); LSP belgenin dizininden **yukarı** arar.

`<yol>` ya içinde `tulpar-ext.json` olan dizin ya da doğrudan bildirim.
Aynı `name` ikinci kez gelirse **ilki kazanır** (komut satırı, ortamdaki eski
kopyayı ezer). İki farklı eklenti aynı fonksiyon/modül adını verirse hata.
**Verilen bir yol bulunamaz/bozuksa sessiz atlama yok** — derleme başlamaz;
ama `tulpar version`/`fmt`/`pkg` eklentiyi hiç yüklemez (bozuk bir
`TULPAR_EXT_PATH` derlemeyen komutu durdurmasın).

Üçünün birden olma sebebi kullanıcılar: editör/araç (motorun F5'i)
alt süreç ortamıyla verir, CLI kullanıcısı bayrakla, proje bir kez
`tulpar.toml`'a yazar ve `tulpar oyun.tpr` doğrudan çalışır.

## Çalışma anında eklenti dizini (`TULPAR_EXT_PATH` çocuk süreçte)

Bir eklentinin C tarafı kendi kaynaklarını (font, doku, veri) **çalışma
anında** bulmalıysa bakacağı yer `TULPAR_EXT_PATH`'tir (örnek: motor köprüsü
HUD fontunu oradaki girdilerde arar — tulpar-engine Tuzaklar 8cp).

- **`tulpar <dosya>` / `tulpar debug`:** sürücü programı başlatmadan önce
  çözülmüş yolları çocuk sürecin `TULPAR_EXT_PATH`'ine yazar
  (`ext::export_child_env`). Sıra yükleme önceliğiyle aynı: `--ext`
  girdileri, kullanıcının mevcut `TULPAR_EXT_PATH`'i (ham, aynen), sonra
  `tulpar.toml [ext]` girdileri; tekrarlar atılır, ayırıcı platformunki.
  Girdiler **mutlak** (program dizin değiştirse de geçerli); dizin verildiyse
  dizin, adı `tulpar-ext.json` olmayan bir bildirim verildiyse bildirimin
  kendisi (iç içe bir `tulpar` girdiyi yine yükleyebilsin). Eklenti yoksa
  ortama dokunulmaz. v3.38.0'a kadar yalnız ortamla verilen yol görünüyordu:
  `tulpar --ext <dizin> oyun.tpr` ile font bulunamıyordu.
- **`tulpar build` ile üretilen bağımsız ikili:** derleyici o an yok, kimse
  bir şey yazmaz — ikili `TULPAR_EXT_PATH`'i **yalnız kullanıcının
  ortamından** görür (boş olabilir). Dağıtılan bir oyun kaynaklarını ya
  ikilinin yanına koyup oradan (ya da çalışma dizininden) okumalı ya da
  başlatıcısı `TULPAR_EXT_PATH`'i kendisi kurmalı; eklenti C tarafı bunu
  bir **ilk tercih**, yedekli bir arama yolu olarak kullanmalı. Yolları
  ikiliye gömmek bilinçli olarak yapılmıyor: derleme makinesinin yolları
  kullanıcının makinesinde anlamsız.

## Derleyicide nerede

- `src/ext/extensions.{hpp,cpp}` — bulma, bildirim ayrıştırma (cJSON),
  kayıt, link bayrakları. Tek durum: hangi eklenti bu derlemede **kullanıldı**.
- `src/main.cpp` — `take_cli_args` (`--ext`'i argv'den her şeyden önce ayıklar;
  betikten sonraki argümanlar programa aittir), `ensure_extensions_loaded`
  (yerleşik adını taşıyan eklenti fonksiyonu reddedilir:
  `typeinfer_is_builtin_name`). `tulpar build` önbelleği eklentinin bildirim/
  modül/arşiv mtime'ını da girdi sayar.
- `src/aot/llvm_backend.cpp` — `emit_ext_call`: sembol tembel bildirilir,
  argümanlar **tipli yolla** üretilir (`float x` ham double gider), tipi
  belirsiz (kutulu) argüman satır içi çevrilir (int↔float, bool, dizgi
  karakterleri nesnenin içinde: `TULPAR_OBJSTRING_CHARS_OFFSET`). Sonuç ham
  tipli `TypedValue` (kutulama yok). Kullanıcının aynı adlı fonksiyonu kazanır.
  Float→int **doyurarak** (`llvm.fptosi.sat`: NaN/taşma poison değil).
  Modüller `import_load_module`'da gömülüden sonra, diskten önce.
- `src/aot/aot_pipeline.cpp` — yalnız **kullanılan** eklentinin bayrakları,
  `-ltulpar_runtime`dan önce (native, sessiz, web, Android). Android'de eklenti
  kullanılınca `libtulpar_android_kabuk.a` linklenmez: NativeActivity kabuğunu eklenti getirir.
  Kullanılan eklentinin o hedef için `link` bölümü yoksa adıyla durur. Sessiz
  (çalıştır) yolda eklenti kullanıldıysa linker çıktısı atılmaz: düşen linkte
  tanımsız sembolün **adı** basılır.
- `src/typeinfer/typeinfer.cpp` — imzalar yerleşiklerden sonra, kullanıcı
  tanımlarından önce; modüller aynı sırayla çözülür.
- `src/lsp/` — hover (`*(yerel eklenti: ad)*`), tamamlama, imza yardımı;
  eklentiler `--lsp --ext`, ortam ve belgeden yukarı `tulpar.toml`'dan.
- `src/vm/runtime_bindings.cpp` — eklentinin Tulpar'ı **geri** çağırması için
  düz C yüzü (VMValue görmeden):
  `void *tulpar_ext_func_lookup(const char *ad, int *arite)`,
  `int tulpar_ext_call_f64(void *fn, int arite, const double *a, int n)`,
  `double tulpar_ext_eval_f64(...)` (sonuçlu). `call_f64`'ün imzası bilerek
  bir olay-kancası tablosunun alanına birebir uyar (araya katman girmesin —
  ölçüm aşağıda).

## İstisna sınırı (RFC C2, 2026-11-26)

C'nin geri çağırdığı Tulpar fonksiyonu `throw` ederse istisna **C yığın
çerçevelerinin üzerinden atlamaz**. Eskiden dışarıda bir Tulpar `try`'ı varsa
`aot_throw` oraya `longjmp` yapıyordu: aradaki C çerçevesi hiç bitmiyordu
(kilit takılı kalıyor, dönüş kodu hiç yazılmıyordu — `tests/yerel_eklenti.sh`
ile ölçüldü: kilit 1, kod 99). Şimdi:

| durum | davranış |
|---|---|
| dışarıda `try` **yok** (try derinliği 0) | değişmedi: `Uncaught Exception` + çıkış 1, longjmp yok |
| dışarıda `try` **var** | sınırda yakalanır, istisna kalıcıya kopyalanır; `tulpar_ext_call_f64` **-1**, `tulpar_ext_eval_f64` **0.0** + `tulpar_ext_threw() == 1`; C temizliğini yapıp döner; C fonksiyonu Tulpar'a döndüğü anda istisna **yeniden fırlar** |
| aynı C çağrısında iki kanca atar | ilk istisna kazanır; C ikisinin de kodunu görür |

Yeniden fırlatma codegen'de: her eklenti çağrısından sonra süreç geneli
`tulpar_ext_pending_any` sayacı okunur (tek monotonic yükleme + dallanma),
sıfır değilse `aot_ext_rethrow_pending()` kendi ipliğine bakar. Geri çağrının
içinde kapatılmadan kalan checkpoint yuvaları sınırda bırakılır.

Maliyet (2026-11-26, Ryzen 7 9800X3D, `taskset -c 10`, boş kanca, 10M çağrı):
`try` dışında **2.15 → 2.4–2.6 ns** (yalnız try derinliği okuması), `try`
içinde **~5.3 ns** (`setjmp`, ayrı `noinline` yavaş yolda — tek fonksiyonda
yazılınca try dışı da 3.70 ns oluyordu, setjmp'li yardımcı satır içi
açılamıyor). Tulpar → C çağrısı değişmedi (0.78 ns). `eh_cur` sabitle
ilklenir (`nullptr` = `eh_main`): `= &eh_main` her erişime TLS init bekçisi
koyuyordu.

Kapı: `tests/yerel_eklenti.sh` — `kullan.tpr`'de call/eval/iki kanca/ iç
yakalama/`@frame` yolları, ayrıca try yokken eski davranış. Pozitif kontrol:
koruma devre dışı bırakılınca kapı kırmızı (kod 99, kilit 1).

**`"on_throw": "exit"` (RFC açık soru 3, kapandı 2026-11-27).** Hata kodunu
işleyemeyen bir C kütüphanesi (qsort karşılaştırıcısı, -1'i yok sayan olay
döngüsü) için: bildirimin kökünde (eklenti geneli) ya da tek fonksiyonda
`"on_throw": "exit"`; fonksiyondaki değer kökü ezer, varsayılan `"rethrow"`.
İşaretli fonksiyon çalışırken geri çağrıdan kaçan istisna C çerçevesini
**aşmaz**: dışarıda `try` olsa bile süreç yakalanmayan istisna gibi mesajla
1'le biter (ikinci satır fonksiyonun adını ve bayrağı söyler), C'ye -1 hiç
dönülmez.

Mekanizma bir **istisna tabanı**: codegen yalnız işaretli çağrının çevresine
`aot_ext_floor_enter(&yuva, ad)` / `aot_ext_floor_leave(&yuva)` koyar (16
baytlık yığın yuvası önceki tabanı saklar — iç içe çağrı sınırsız, yığın yok).
Taban = çağrı anındaki try derinliği; `aot_throw` tabana inen throw'u
"yakalanmayan" sayar, `aot_eh_depth()` tabanın üstünü döndürür. Sonuç:
geri çağrının **içinde** kurulan try'lar ve iç içe işaretsiz bir sınır
(rethrow) normal çalışır, çağrı bitince dış try yine görünür. İşaretsiz
çağrılar hiçbir şey ödemez (sıcak yol değişmedi). Kapı: `tests/yerel_eklenti.sh`
6c — dış try, `fn(...)` trampolini, iç yollar, geçersiz değer; pozitif kontrol:
aynı program bayraksız eklentiyle dış catch'e varmalı.

## ABI uyumu kimde

Derleyici statik arşivde tip göremez: bildirim `i32` derken C `double`
alıyorsa hata yok, çöp var. Uyum **eklentinin kendi derlemesinde** kilitlenir:
her imzayı tipli bir işlev işaretçisine atayan bir derleme birimi (C++'ta
farklı işlev işaretçisi tipleri arasında örtük çevrim yok; C'de
`-Werror=incompatible-pointer-types`). Örnek eklenti (`ornek_eklenti.c`
ABI_KILIDI) ve motor (`bridge/tulpar_abi.cpp`, SPEC'ten üretilen satırlar)
bunu yapıyor; ikisinin de pozitif kontrolü var (kasıtlı kayma derlemede düşer).

## Kapılar

`tests/yerel_eklenti.sh` (`build.sh suites`, üç CI ayağı): örnek eklenti
statik arşive derlenir, her tip ailesi (10 parametre, NULL dizgi, statik
tampon kopyası, Tulpar'ı geri çağırma, eklentinin modülü/struct'ı) üç bulunma
yolunun her biriyle çalıştırılır, çıktı `kullan.beklenen` ile bayt bayt.
Pozitif kontroller: eklentisiz `import "ornek"` (hata + `--ext` ipucu),
bildirimde bozuk sembol (link o adla düşer; çalıştır ve build), bozuk
parametre tipi (typecheck yakalar), ABI kilidi, bozuk JSON (satırıyla),
olmayan dizin, yerleşik ad, eksik link bölümü, fazla argüman. Ek: eklentiyi
kullanmayan program ona bağlanmaz; `--ext` ortamdakini ezer; kullanıcı
fonksiyonu gölgeler; LSP (python3 varsa) hover/tamamlama/imza yardımı.
Çalışan programın `TULPAR_EXT_PATH`'i (`ornek_ext_yolu()` = C `getenv`): üç
kanalın her biriyle eklenti dizinini görür, `--ext` + ortamda `--ext` önde ve
mevcut değer korunur; build ikilisi yalnız kullanıcı ortamını görür. Pozitif
kontrol: düzeltmeden önceki sürücüyle `--ext`, toml ve sıra ayakları kırmızı
(ölçüldü 2026-10-02).

Motor tarafı uçtan uca: tulpar-engine `tools/tulpar_dogrula.sh --tam`
(dalga/aksiyon kapı satırları bayt bayt, köprü testi, 6 örnek, 4 dil sondası).

## Ölçüm (2026-10-02, Ryzen 7 9800X3D + RTX 5080, Linux, LLVM 22)

Motor örneği `engine_cagri_olcumu.tpr`, 20M çağrı, eski köprü (ters yamalı
derleyici, `aot_eng_*_ptr` VMValue sarmalayıcısı) → eklenti:

| çağrı | eski | eklenti |
|---|---|---|
| `eng_frame()` → int | 2.32 ns | 0.77–0.97 ns |
| `eng_camera_x()` → float (sonuç karşılaştırmada) | 1.53 ns | 0.77 ns |
| `eng_camera(6 float)` tipli | 3.5–3.8 ns | 1.35 ns |
| `kamera(...)` (tipsiz sarmalayıcı, kutulu arg) | 3.5–3.7 ns | 1.34 ns |
| `eng_key_down("W")` (dizgi arg) | 2.9–3.1 ns | 1.92 ns |
| `f = f + eng_camera_x()` (float birikimci) | 2.30 ns | **4.02 ns** |

Son satır köprü değil, **LLVM'in yazmaç ayırıcısı** (yeniden üretildi ve
kök nedeni ölçüldü 2026-10-02, aynı makine, LLVM 23.1, `taskset -c 10,11`):

- Motor gerekmeden yeniden üretildi: `teng_camera_x`'in aynısı
  (`g ? g->x : 0`) dönen minik bir eklenti, 20M çağrı: `kam_frame()` 0,77 ns,
  `kam_x() > 1.0` 0,77 ns, `f = f + kam_x()` **4,02 ns**. Eski ters yamalı
  derleyicinin ikilisi (gerçek `teng_camera_x`) aynı oturumda 1,92 ns.
- IR'da döngü yalnız `call double @kam_x()` + `fadd` + sayaç — köprüye ait
  hiçbir şey yok. Fark üretilen asm'de: `f` çağrıyı aşıyor (SysV'de hiçbir
  xmm yazmacı çağrıda korunmaz) ve LLVM'in greedy ayırıcısı her turda
  **iki** yığın gidiş-dönüşü üretiyor:
  ```
  movsd %xmm0,-0x30(%rbp)   ; dökme
  call  kam_x
  movsd -0x30(%rbp),%xmm1   ; geri yükle
  addsd %xmm0,%xmm1
  movsd %xmm1,-0x30(%rbp)   ; GEREKSIZ dökme
  movsd -0x30(%rbp),%xmm0   ; GEREKSIZ geri yükleme (phi xmm0'da)
  ```
  Döngü taşıyan bağımlılık iki kez depodan-yüke iletimden geçiyor.
- Aynı `kamera.o` ile üç yerleşim elle yazılmış asm'de (yalnız yazmaç
  yerleşimi farklı): bu çift dökme **4,09 ns**; tek dökme (gcc -O2'nin
  ürettiği: dök, çağır, yükle, topla) **2,30 ns**; birikimci çağrıdan
  korunan bir GPR'de (eski köprünün yerleşimi) **2,30 ns**. Yani gerilemenin
  tamamı ikinci gidiş-dönüş.
- **Eski yol neden hızlıydı:** `f` orada kutulu bir VMValue'ydu (dinamik tür
  dalı); yükünün phi'si `i64` olduğu için LLVM onu çağrıdan korunan `r14`'te
  tuttu ve her turda `movq r14→xmm, addsd, movq xmm→r14` yaptı — bellekten
  hiç geçmedi. "Dönüş `{i64,i64}` tamsayı yazmaçlarındaydı" açıklaması
  yetmiyor: aynı döngüde yalnız dönüşü `{i64,i64}` yapan IR (`bitcast` ile
  fadd) LLVM 23'te AYNI çift dökmeyi üretiyor (ölçüldü).
- **Bizim kodgen'imizin dışında:** eşdeğer C (`for (...) f += kam_x();`)
  clang 23 -O2 ile birebir aynı çift dökmeyi üretiyor; gcc -O2 tek dökme.
  `fadd` işlenen sırasını çevirmek (LLVM kanonikleştiriyor),
  `-regalloc=pbqp`/`basic`, `-split-spill-mode`, `-enable-misched=false`,
  `-exhaustive-register-search`, blok yerleşimi kapatmak: hiçbiri değiştirmedi
  (llc 23.1 ile denendi). Çağrı öznitelikleri (`nounwind`, `willreturn`,
  `memory(...)`) çağrının yazmaç bozduğunu değiştirmez; bildirime `pure`
  alanı eklemek yalnız çağrıyı döngüden DIŞARI çıkarabilirdi (argümansız,
  yazmasız döngüde) — bu ölçüyü sıfırlar ama gerçek bir düzeltme değildir ve
  yanlış bildirilince yanlış kod üretir; bu yüzden eklenmedi.
- Windows x64'te xmm6–15 çağrıdan korunur: bu kalıp orada beklenmez
  (ölçülmedi).

Sonuç: düzeltilmedi; kapsamı dar (çağrı sonucunu sıcak döngüde float
birikimciye toplamak) ve öteki bütün çağrı kalıpları 2–3× hızlandı.

Olay kancası (motor → Tulpar, `tools/kanca_olcumu.py`, 200 boş kanca, 2000
kare, aynı oturumda sırayla): eklenti yolu 5.5–6.0 ns, eski üretilmiş VMValue
bağlaması 5.6–6.2 ns; kalıcı bellek büyümesi ikisinde de kontrolle aynı. İlk
yazımda (yapıştırıcı sarmalayıcı + runtime'da dışarı alınmış 33 kollu dağıtım)
6.4–7.7 ns ölçüldü; `tulpar_ext_call_f64` tek fonksiyonda 0..4 arite satır içi
kollarla düzeltildi.

## `tulpar bindgen` — başlıktan bildirim (2026-11-26)

```bash
tulpar bindgen /usr/include/zlib.h --name zlib --lib z -o zlib/tulpar-ext.json
tulpar bindgen /usr/include/SDL3/SDL_timer.h --prefix SDL_ --lib SDL3 -o sdl/tulpar-ext.json
```

libclang'sız, küçük bir C **bildirim** ayrıştırıcısı (`src/cli/bindgen_cmd.cpp`). Makro açmaz,
`#if` değerlendirmez; bunun yerine:
- `#include` dosyalarını **yalnız tipleri için** izler (basliğin dizini, `-I`, `/usr/include`);
  içerilen başlığın fonksiyonları bağlanmaz.
- Gövdesi yalnız tanımlayıcı olan nesne-biçimli `#define`'ları yerine koyar (`z_off_t`, boş
  `ZEXPORT`); `-D AD=TIP` elle ekler. **Yerleşik tip kelimeleri makroyla ezilmez** —
  `#if` dalları birleştiği için SDL_stdinc.h'in `#define bool unsigned char` yedeği
  `bool`'u sessizce yanlış ABI'ye çeviriyordu (ölçüldü, düzeltildi).
- Tanımsız BÜYÜK_HARF tanımlayıcılar gürültü makrosu sayılır (`SDL_DECLSPEC`, `SDLCALL`,
  `ZEXTERN`) ve raporda listelenir.
- Desteklenmeyen her bildirim **gerekçesiyle** `atlandi` satırı olur: variadic, `va_list`,
  struct değer geçişi (K304), `long double`, fonksiyon işaretçisi döndüren fonksiyon.

Ölçüm (2026-11-26, CachyOS): zlib.h 80/82, sqlite3.h 356/367, SDL_video.h 112/114,
SDL_timer.h 10/10 — atlananların hepsi gerçekten desteklenmeyen biçimler. Kapı
`tests/bindgen.sh`: fikstür başlığından bildirim bayt bayt, üretilen bildirimle çağrılar,
gerçek zlib (sürüm Python'unkiyle aynı) ve gerçek SDL3 (SDL'in **kendi zamanlayıcı
thread'i** Tulpar geri çağrısını çağırıyor).

Varsayımlar (raporda da basılır): `long` LP64 → i64 (Windows'ta 32 bit); işaretsiz 32 bit
dönüş i32 (2^31 üstü negatif görünür); `const char *` → `str`, yazılabilir `char *` → `ptr`.

## Sınırlar

- Struct değer geçişi (K304) Android ve web'de yok; geri çağrı parametresinde yok. Alanı
  temsil edilemeyen (char/short/dizi) struct'lar `ptr` ile.
- Geri çağrı (K305) yalnız **adlandırılmış** fonksiyonla: değişkende tutulan kapanış
  (yakalanan ortamıyla) C işaretçisine çevrilemez.
- Windows: mekanizma derlenir ve kapı CI'da koşar; motorun bildiriminde
  Windows bölümü yok (ölçülmedi).
- Web: `link.web` verilirse em++ satırına eklenir; ölçülmedi.

## İlgili
[[Imports and Modules]] · [[AOT Backend]] · [[Type Inference]] · [[LSP]] · [[Runtime]] · [[Tooling]]
