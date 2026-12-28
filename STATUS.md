# TulparLang — Durum ve Yol Haritası

> **Motto:** Python kadar kolay, C kadar hızlı — Genel amaçlı dil.

Bu dosya, projenin tek "ne durumda?" referansıdır. Eski `EKSIKLER.md`
(60 madde, hepsi RESOLVED) ve `OZET.md` (faz-bazlı tarihçe) bu dosyada
toplandı. Yeni eksiklikler buradaki **Açık eksikler** bölümüne eklenir;
çözülen iş **Yapılanlar** altına özet bir satırla taşınır.

---

## 📊 Mevcut durum (özet)

> **Eski oyun hattı kaldırıldı (2026-11-30).** Tame / arcade / scene3d (`lib/{tame,arcade,scene3d}.tpr`,
> vendored raylib, `tulpar_tame` hedefi ve 114 `tm_*`/`tm3_*` builtin), TameEngine sahne editörü ve
> sürüm paketi, 68 oyun/sahne örneği (+ `examples/en/` ikizleri, varlıklar), `web_demo/` ve CI'daki
> paketleme/X11 adımları depodan **silindi**. tulpar-engine bu hattı kullanmıyordu (yalnız derleyici,
> `--ext`, `--target=android`, runtime arşivi, paketleme betikleri). Web hedefi yalnız runtime
> (`<pre>` konsol kabuğu); Android'de eklentisiz programın `android_main`'i artık
> `runtime/android_kabuk.c` (`libtulpar_android_kabuk.a`). Betikler: `wasm/build_runtime_web.sh`,
> `android/build_runtime_android.sh`. Aşağıdaki tame/arcade/scene3d satırları tarihsel kayıttır.
> ADR: `docs/mindmap/Decisions.md`.

> **Motor ayrı depoya taşındı (2026-09-20).** `import "engine"` köprüsü ve arkasındaki
> C++ oyun motoru (Vulkan + Jolt, eski `engine/` ağacı) artık bu depoda **değil**:
> <https://github.com/hamer1818/tulpar-engine> (geçmiş `git subtree split` ile korundu).
> Bu ağaçtan birlikte çıkanlar: `engine/`, `runtime/engine_bindings.cpp`, üretilmiş üç
> `engine_builtins*.inc`, `lib/engine.tpr`, **175 `eng_*` builtin** + `uses_engine` /
> `engine_link_flags()`, `examples/engine_*.tpr`, `tests/engine_bridge.test.tpr`,
> `engine_tests` paket koşucusu, `docs/engine/`, CI'daki Vulkan/MoltenVK bağımlılıkları.
> **`tulpar` artık yalnız dili derliyor.** Motorun durumu, faz raporları ve köprü
> sözleşmesi o deponun `docs/` dizininde (`DURUM.md`, `FAZ3.md`, `KOPRU.md`, `MIMARI.md`,
> `TUZAKLAR.md`); köprünün Tulpar tarafı orada `tulpar/` altında.
>
> Tame / arcade / scene3d (`tm_*`, raylib, TameEngine) **ayrı bir hattı**; 2026-11-30'da kaldırıldı (yukarıda).
>
> **Yan etki — web hedefi onarıldı.** Köprü çalışırken `tulpar build --target=web` **her** oyunda
> `undefined symbol: aot_intern_string` ile düşüyordu ve `tests/dist_archive_audit.py` buna
> "temiz" diyordu: denetim yalnız `aot_tm_*` ailesine bakıyor, codegen wasm32'de `ObjArray`
> başlığını 20 yerine 28 bayt sanıyor ve `target_web` bayrağı tip kurulumundan **sonra**
> atanıyordu; web runtime'ında `runtime_net.cpp` de yoktu (`aot_http_request`). Dördü de
> düzeltildi; denetim artık codegen'in adıyla bildirdiği **çekirdek** sembolleri de sınıyor.
> Yeni `tests/paket_boyut_audit.py` paket boyutu + açılış süresi + **SPIR-V tazeliği**
> (21 shader) için eşik koyuyor; iki denetim de `build.sh suites` içinde koşuyor ve
> kırmızıysa suite düşüyor (`build.sh:276` ve `:292`).
>
> **Yan etki 2 — Android x86_64 kod üretimi düzeltildi.** Motor oyunu emülatörde ilk
> karede SIGSEGV veriyordu. Sebep hedefe özgü değil, **derleyicideydi**: Android yolu
> aynı `LLVMModule`'den iki ABI üretiyor ve `LLVMTargetMachineEmitToFile` modülü
> yerinde değiştirdiği için ikinci emisyon (x86_64) birincinin (arm64) alçaltılmış
> IR'i üstüne biniyordu — 16 bayt hizalı bir `movapd` 8 mod 16 yuvaya düşüyordu.
> Emit artık her hedef için `LLVMCloneModule` üstünde; `aot_pipeline.cpp` ABI
> döngüsünün iki ucunda IR özetini karşılaştıran bir kapı klonlamanın kaldırılmasını
> derleme anında yakalıyor. **İlk ABI (arm64) her zaman doğruydu**, yani telefon
> doğrulamaları geçerli; emülatör için daha önce üretilmiş çıktılar yenilenmeli.
> Düzeltmeden sonra hem o günün motor örneği (`engine_aksiyon.tpr`, artık
> tulpar-engine deposunda) hem `examples/arcade_zipla.tpr` emülatörde koşuyor
> (Tuzaklar 8ap — o da motor deposunun `docs/TUZAKLAR.md`'inde).

> **Geliştirme dalı (yayınlanmadı): ÜÇÜNCÜ mobil dalga** — app kabuğu + juice +
> 3 yeni oyun + full-stack global skor tablosu; hepsi Android emülatöründe
> canlı doğrulandı. (0) **Per-game efekt**: 10 oyunun tamamı çarpışma/skor/ölüm
> noktalarında `patlama()` parçacığı; **ses/haptik merkezî** (motorda tek yer:
> puan/oyun-bitti/bölüm/rekor tonları + ölüm titreşimi), `ses_ac()/titresim_ac()`
> ile kapılı. (1) **App kabuğu**: in-app **Ayarlar** (Ses/Titreşim/Dil TR↔EN,
> kalıcı, canlı yeniden çeviri), **Duraklat** menüsü (Android GERİ tuşu →
> Devam/Yeniden/Menü). (2) **Juice**: uçan `+N` skor, görsel combo/seri,
> menü↔oyun fade. (3) **3 yeni oyun (launcher 13)**: **2048** (kaydırma), **Pong**
> (AI'ya karşı), **Vur** (refleks). (4) **Global skor tablosu (full-stack Tulpar)**:
> `examples/arcade_app/skor_sunucu.tpr` Wings sunucusu (POST /skor, /tablo→top-10)
> + oyunlar `skor_tablosu_url()` ile oyun-bitişinde skoru gönderip top-5'i
> game-over ekranında gösterir (emülatör→sunucu uçtan uca kanıtlı; varsayılan
> KAPALI, `TULPAR_LB_URL` ile açılır — global için sunucu deploy'u gerekir).
> Ayrıca EV↔dişli aynı-konum dokunma-kaskad bug'ı düzeltildi. (5) **Sonradan
> eklenenler**: **FPS sayacı** (Ayarlar'dan aç-kapa, kalıcı `arcade_fps.txt`,
> oyun-içi üst-orta `tm_fps()`); **Rekorları Sıfırla** (Ayarlar'da 5. satır, tüm
> oyunların en iyi skorunu iki-dokunuş onayıyla `Sil→Emin?` siler); **Pong** artık
> dikey ▲▼ dokunma şeması (4-buton dpad yerine); **2048** kaydırma-only (ekranda
> buton yok). Ayarlar ekranı 5 satıra göre yeniden ölçeklendi; Ayarlar'da yalnız
> sağdaki değer kutusu toggle eder (sol etikete basmak değiştirmez). (6)
> **Profesyonel oyun-bitti ekranı**: oyun bitince tam-ekran örtü + büyük skor +
> rekor + **Tekrar Oyna** / **Ana Menu** butonları (standalone'da "Cikis");
> ekrana gelişigüzel dokunma artık oyunu BAŞLATMAZ (yalnız butonlar), biten oyun
> duraklatılamaz, menüye-dönüş yolları tek `_lx_goto_menu()`'de birleşti. (7)
> **Sabit joystick**: dokunmatik joystick tabanı artık parmağın altında doğup
> gezmiyor; sol-altta sabit çıpada (`_ar_dpad_cx/cy`) duruyor (bazı telefonlarda
> ortaya kayıp eli görüşü kapatıyordu) — yön sabit merkezden sapmayla okunuyor.
> Aktivasyon alanı da sabit tabanın çevresindeki KÜÇÜK daireye daraltıldı (eskiden
> tüm sol-alt çeyrekti) → ekranın ortasına / joystick dışına basınca artık oluşmuyor.
> (8) **Daha fazla bölüm — bölümlü 10 oyun artık 6 bölüm** (3→6; 2048/Pong/Vur
> sonsuz kalır): parametre oyunları tempo/hız/hedef artışı, düzen oyunları yeni
> elle-kurulu tahtalar. Labirent M4–M6 üreteçle kurulup **flood-fill ile çözülebilir
> doğrulandı** (her anahtar ulaşılabilir, her devriye yatay koridorda); zipla
> zıplama-yayı sınırlarına (≤80px dikey/≤140px yatay) uyuyor. (9) **Config-güdümlü
> build hedefi**: `tulpar.toml`'a `[build] target/entry/output` eklendi; bayraksız
> `tulpar build` hedefi/kaynağı/çıktıyı manifest'ten okur (CLI ezer). Mobil
> güncelleme artık sadece `cd examples/arcade_app && tulpar build` → doğru
> dev.tulparlang.arcade / "Tulpar Arcade" imzalı APK (out_apk kazası biter).
> manifest.cpp'ye [build] bölümü + main.cpp'ye çözüm mantığı (desktop|web|android|apk|aab). Teslim APK: `Downloads\tulpar-arcade.apk`. (10)
> **Prosedürel arka plan müziği (dosyasız chiptune)**: yeni ses-seviyeli sentez
> builtin'i `tm_tone(freq, ms, vol)` (`tm_beep`'in kardeşi; 5-nokta bağlandı —
> tame_impl.c/tame_bindings.cpp/llvm_backend tablo satırı/typeinfer/lsp) arcade'de
> bir müzik sekanslayıcısını sürer: menü/ayarlar/duraklat'ta sakin A-minör arpej,
> aktif oyunda hareketli pentatonik döngü; `elapsed()` mutlak saatiyle tempo
> kare-hızından bağımsız. Notalar SFX'in ALTINDA (~0.26 seviye) çalar → efektler
> duyulur; ses dosyası yok → **APK boyutu artmaz**. Ayarlar'a 6. satır **Muzik**
> (kalıcı `arcade_mus.txt`, SFX'ten bağımsız; public `music_on()/muzik_ac()`);
> Ayarlar 6 satıra (Ses/Muzik/Titresim/Dil/FPS/Rekorlar) yeniden ölçeklendi.
> Android arşivleri (android/dist) tm_tone için yeniden derlendi. (11)
> **İlerleme sistemi — BÖLÜM BAŞINA yıldız + BÖLÜM SEÇİM ekranı + rozet (kilit YOK)**:
> bölümlü oyuna dokununca önce **bölüm seçim ekranı** gelir (her bölümün yıldızlı
> kartı; birini seç ya da Geri). **Her bölüm kendi yıldızını** geçince kazanır,
> bölüm-başına kalıcı (`arcade_lvl_<ad>_<k>.txt`); menü kartında **tamamlanan/tüm**
> (★ 4/6). Sonsuz oyunlar (2048/Pong/Vur) bölümsüz → dokununca hemen başlar, kartta
> `yildiz_hedef(a,b,c)/star_goals` eşiklerinden 0–3 yıldız. Menüde **kupa düğmesi** →
> **Rozetler** (İlk Zafer / Rekortmen / Üç Yıldız=toplam 3 / Koleksiyoncu 15 / Usta 30),
> kalıcı + yeni kazanınca toast+ses. Kilit yok → her oyun + her eski bölüm tekrar
> oynanabilir. Bölüm sayıları launcher açılışında her setup'ı (yan-etkisiz) çağırarak
> keşfedilir. Headless doğrulandı (`tests/arcade_progression.test.tpr` 4/4:
> bölüm-başı işaretleme, belirli-bölümden-başla, rozet aç+kalıcı, sonsuz eşik).
> Launcher fonksiyon tablosu eski 512-sembol AOT sınırını aştı (13 namespace'li oyun
> + arcade + tame) → `llvm_backend.{hpp,cpp}` 1024'e çıkarıldı. (12) **Çapraz-hareket
> fix + parlatma + web**: top-down çapraz hızı normalize edildi (eskiden %41 hızlı) +
> joystick ölü-bölge 0.28→0.16; **per-game müzik teması** (`music_theme(n)`: varsayılan/
> gergin/neşeli, 3 melodi); dokunma **hit-area'ları büyütüldü** (görünmez, kolay bas);
> 2048/Pong/Vur'a **EN ikizleri** yazılıp tarayıcı galerisine eklendi → **14 oyun** ×
> TR/EN = 28 wasm yeniden yayınlandı. Headless doğrulama: `arcade_movement` (çapraz +
> müzik teması), tüm suite'ler yeşil; QA `move` rezerve-kelime bug'ını yakaladı. CI
> test-adımı timeout 5→15dk (suite büyüdü). PR #286 (movement, merged), #287 (D/E/F).
> NOT: oyun **oynanış** denemesini kullanıcı yapar
> ([[user-tests-gameplay-himself]]); ben build+kur+tek statik ekranla doğrularım.
>
> **Geliştirme dalı (yayınlanmadı): ikinci mobil dalga** — "juice" + gerçek
> sensörler + mağaza paketi, hepsi Android emülatöründe canlı doğrulandı.
> **Efektler** (`arcade`, saf Tulpar): parçacık `patlama()`, ekran sarsıntısı
> `sars()`, flaş `parla()` (oyun bitince otomatik) + kalıcı **en iyi skor**
> rozeti (bitiş ekranı + launcher kartları). **F1 ivmeölçer**
> (`tm_accel_*`/`kontrol_semasi("egim")`, NDK ASensorManager, JNI'siz,
> nötr-baseline kalibrasyonlu). **F2 dosyasız ses** `tm_beep(freq,ms)` (sinüs
> sentezi + ses havuzu). **G1** ekran uyanık (`KEEP_SCREEN_ON`). **G2** arka
> planda ses sustur (`SetMasterVolume` odak callback'i) + `tm_active()`. **G3**
> splash rengi + adaptive/round ikon (`[android] splash_color`). **G4**
> `tulpar build --aab` (bundletool → Play Store bundle, validate geçti).
> **H1** Android'de senkron HTTP (INTERNET izni + status 200). **Dokunmatik
> kontroller artık GERÇEK ekran kenarına demirli** (Android kamera modeli:
> tam ekran + `Camera2D` ortalama + `tm_view_*`; oyun kodu değişmez).
>
> **Güncel yayın: v3.12.0** (2026-07-23) — Mobil paket: **Tulpar Arcade**
> resmi 10-oyunlu launcher uygulaması (+ yılan arcade motorunda), tek komut
> `tulpar build --apk` + `tulpar.toml [android]` kimliği (paket adı/ikon/yön/
> sürüm/assets) + release imzalama, APK'ya ses+sprite asset gömme, kalıcı
> kayıt (`kayit_yaz/oku`), titreşim (`titret`), donanım GERİ tuşu, kaydırma
> jestleri (`kaydirildi`), oyun başına dokunmatik **kontrol şeması**
> (joystick/dpad/yatay/dikey/auto) + dinamik analog joystick, portre oyunlar.
> Hepsi Android emülatöründe canlı doğrulandı; tulparlang.dev/oyunlar'da
> "APK indir". Önceki v3.11.0: Tame 2D + web/android hedefleri + arcade
> bölüm sistemi + codegen düzeltmeleri. GitHub Release'te 3-OS ikilileri +
> Windows installer + GPG-imzalı SHA256SUMS.
>
> **Platform politikası (2026-09-28 itibarıyla):** natif Windows 3.13.0'da
> bırakılmıştı, 2026-09-21/22'de **geri geldi** (#340, #341, #342): CI'daki
> `build-windows` işi MSYS2 UCRT64 ile derliyor (2026-11-22'ye kadar MINGW64), örnekleri ve `build.sh
> suites`i koşuyor, Inno Setup kurulumcusunu üretiyor; sürümde Windows
> varlıkları var. `build-windows` dal korumasında **zorunlu** check'tir.
> ⚠️ Buradaki eski metin "zorunlu check elle kaldırılmalı" diyordu; bu artık
> **yanlış ve tehlikeli** (Windows kırmızısı sessizce birleşirdi). Ayrıntı:
> `docs/PLATFORM_SUPPORT.md`. `build.bat`/`build.ps1` geri gelmedi; Windows'ta
> derleme MSYS2 kabuğunda `build.sh` ile.
>
> **Geliştirme (yayınlanmadı) — 3D oyun katmanı:** TulparLang artık 3D oyun
> yapabiliyor. Vendored raylib'in zaten derlenen 3D modülü **35 `tm3_*` builtin**
> ile açığa çıkarıldı (Faz 0 kamera/küp/ızgara; Faz 1 primitifler + raycast
> tıklama-seçim; Faz 2 model yükleme OBJ/GLTF/GLB + 7 `gen_*` prosedürel şekil +
> iskelet animasyonu), üzerine saf-Tulpar **`scene3d` preset motoru** kondu —
> arcade'in 3D kardeşi, modern `struct Ent3` dizisi, yerçekimi/zemin, AABB
> çarpışma + duvar itme (MTV), takip kamerası; "~40 satırda 3D toplayıcı"
> (`examples/scene3d_collector.tpr`). Motor 8/8 headless birim test + 4 sahne
> WebGL'de görsel + Android `.so` (arm64+x86_64) linki doğrulandı. Detay:
> CHANGELOG "3D oyun katmanı".
>
> **3D ışıklandırma (Faz 4)** — 3D sahneler artık ışık alıyor: gömülü
> Blinn-Phong shader (asset dosyası yok; masaüstü GLSL 330 + web/Android
> GLES 100 varyantları kaynağın içinde), en çok 4 ışık (yönlü güneş + mesafeye
> göre zayıflayan nokta ışıklar) + ortam ışığı. `scene3d`'de VARSAYILAN AÇIK —
> motoru kullanan oyun sıfır konfigürasyonla gölgeli görünür (`lights3d(false)`
> ile kapanır). Örnek: `examples/tame3d_lights.tpr`. Web'de görsel doğrulandı.
> Yol boyu bir hata da düzeldi: wasm build script'i `tame_impl.c`'yi platform
> bayrakları olmadan derliyordu (Android veriyordu, web vermiyordu) → shader
> web'de masaüstü varyantını seçip derlenmiyordu.
>
> **3D gölgeler (shadow mapping)** — yönlü ışık için gölge haritalama: nesneler
> zemine ve birbirlerine gölge düşürüyor, 3×3 PCF + eğime göre bias + ön-yüz
> ayıklama. Gölge açıkken çizimler bir listeye kaydedilip iki geçiş halinde
> (ışığın gözünden derinlik + kameradan normal) oynatılıyor; **kapalıyken eski
> anında-çizim yolu birebir korunuyor**. `tm3_shadows` / `tm3_shadow_area` /
> `tm3_shadows_active` + TR/EN sarmalayıcılar. Örnek:
> `examples/tame3d_shadows.tpr`. **`scene3d`'de ışık gibi VARSAYILAN AÇIK**
> (`golge3d(false)` ile kapanır, `golge_alani3d(a)` ile daralır).
> **Masaüstü + WebGL + Android (emülatörde
> kullanıcı tarafından) doğrulandı.** Mobilde dört ayrı hata çıktı (hepsi
> masaüstünde şans eseri gizliydi): alfa harmanlamanın paketlenmiş derinliği
> bozması, `mediump`'ın derinlik karşılaştırmasına yetmemesi, GLES2'nin
> yalnız-derinlik FBO'yu reddetmesi, paketlenmiş derinliğin bilinear örneklemeye
> gelmemesi. Detay: CHANGELOG "3D gölgeler".
>
> **3D doku / gökyüzü / materyal (Faz 5)** — sahneler artık düz renk olmak
> zorunda değil. Doku bir DURUM (`texture3d(t, tile_u, tile_v)`, sonraki
> primitifler kullanır) + döşeme; `checker()` ile **dosyasız** prosedürel karo
> dokusu (motorun asset gerektirmeme çizgisi); `material3d(shine, spec)` ile
> parlaklık (`mat3d()` / `parlak3d()` hazır uçlar); `sky(tepe, ufuk)` ile
> **kameraya duyarlı** gradyan gökyüzü (cubemap/6 resim yok — büyük bir kürenin
> rengi bakış yönünden hesaplanır); `fog_sky(yogunluk)` ile üssel-kare mesafe
> sisi — rengini gökyüzünün UFKUNDAN alır (uzaktaki cisim arkasındaki gökyüzüne
> karışmalı; zemin/gökyüzü arasındaki sert ufuk çizgisini de bu kapatır).
> `scene3d`'de `sky3d()`, `ground_texture3d()` ve `fog3d()`; gökyüzü ve sis
> ışık/gölgenin aksine **varsayılan kapalı** (sanat yönü kararı). Varsayılanlar eski davranışın aynısı, yani mevcut
> sahnelerin görüntüsü değişmiyor. Örnek: `examples/tame3d_texture.tpr`.
> Üç hedefte de (masaüstü / web GLES2 / Android GLES2) derleniyor.
> Detay: CHANGELOG "3D doku, gökyüzü ve materyal".
>
> **3D kamera: yörünge + birinci şahıs (Faz 6)** — kamera bugüne kadar hiç
> DÖNMÜYORDU (oyuncunun sabit +Z arkası), dolayısıyla W hep dünya ekseninde -Z
> demekti ve yapılabilecek tek şey tek açıdan izlenen sahnelerdi. Artık üç mod
> var: `camera_follow` (eski, sabit), `camera_orbit` (üçüncü şahıs yörünge —
> `camera_follow` ile **aynı açıdan başlar**, farkı döndürebilmen) ve
> `camera_fps` (birinci şahıs; hedef çizilmez, imleç kilitlenir). **Hareket
> artık kameraya göre** (`move3d` yönü yaw ile döndürür; sabit kamerada yaw 0
> olduğu için eski sahneler bit-bit aynı). Bakış girdisi: fare (FPS'te sürekli,
> yörüngede sağ tuş), ekranın **sağ yarısına parmakla sürükleme** (dokun-çek
> hâlâ zıplatır — zıplama parmak kalkınca ve kaymadıysa), **Q/E** klavye
> yedeği, tekerlekle zoom. 4 yeni builtin: `tm_mouse_dx` / `tm_mouse_dy` /
> `tm_cursor_lock` / `tm_cursor_locked`. Örnek: `examples/scene3d_camera.tpr`
> (1/2/3 ile mod değiştir). Motor testi 10/10 headless; tarayıcıda (WebGL,
> CDP) yörünge dönüşü + FPS görünümü + FPS'te yürüme + sabit kameraya dönüş
> ekran görüntüsüyle doğrulandı. **Yol boyu gerçek bir hata çıktı:**
> `key_down(87)` gibi **sayısal tuş kodu** verilen çağrılar her zaman false
> dönüyormuş (binding yalnız string ad açıyordu) — yani `scene3d`'nin TÜM
> klavye girdisi ölüymüş, 3B sahneler yalnız dokunmatikle sürülebiliyormuş.
> Tuş builtin'leri artık ad VEYA kod kabul ediyor. Detay: CHANGELOG "3D kamera".

- **Çekirdek sözdizimi tam:** statik tipler, fonksiyonlar (opsiyonel
  dönüş-tipi notasyonu, **eksik trailing arg → 0 ile padlenir**), kontrol akışı,
  modüller (`import "x" as alias`), **t-string interpolation** (`t"x={n}"`),
  **ternary** (`cond ? a : b` — tembel, sağ-asosiyatif, en gevşek öncelik),
  coerce-eden `+`, `let`/`var`, for-each (`for (x in coll)`), string escape
  `\e` (ESC, ANSI renkleri için) + `\0`.
- **Tek backend — AOT-only (2026-06-15):** LLVM 18 AOT tek yürütme yolu
  (C/Rust/Go modeli). Bytecode VM yorumlayıcısı (`vm_run`), bytecode
  derleyicisi (`compiler.cpp`) ve REPL **kaldırıldı**; `--vm`/`--run`
  yok sayılır (uyarı), `--repl` çıkış verir. AOT hatası = sert hata
  (VM yedeği yok). `src/vm/` artık yalnızca **paylaşılan runtime**:
  `runtime_bindings.cpp` (aot_* builtin'leri), `vm.cpp` (arena +
  allocator'lar), `vm.hpp` (VMValue/Obj tipleri). Tree-walk interpreter
  ve x64 JIT zaten 2026-05'te sunset edilmişti. **Yeni dil özelliği
  yalnızca AOT'ta yazılır — VM/bytecode paritesi aranmaz.**
- **Cross-platform:** Windows (Inno Setup installer), Linux, macOS,
  WASM, **native Android** (`tulpar build --target=android` → NativeActivity
  APK; arm64-v8a + x86_64; canlı emülatörde render+animasyon+dokunma
  doğrulandı). `libtulpar_runtime.a` AOT'a static link.
  **Derleme yolu artık otomatik denetleniyor** (2026-08-31): `build.sh suites`
  NDK varsa bir scene3d oyununu Android'e derleyip iki ABI + manifest
  üretildiğini sınıyor, ve `tests/dist_archive_audit.py` önceden derlenmiş
  arşivlerde eksik builtin'leri adıyla sayıyor. Bu iki denetim yokken hedef
  günlerce kırık kaldı (bayat arşivler + NDK aramasının Android Studio
  kurulumunu görmemesi) ve hiçbir yeşil koşum bunu söylemedi.
- **Stdlib gömülü:** wings, router, http_utils, http_client, async,
  middleware, socket, tulpar_api, orm, test, wings_tls, tame, arcade. SQLite
  ve raylib vendored.
- **Mobil paket (v3.12.0, 2026-07-23) — hepsi emülatörde canlı doğrulandı:**
  (1) **Tulpar Arcade** — 10 oyunlu resmi launcher uygulaması (`launcher()`
  menü katmanı; yılan da arcade motorunda yeniden yazıldı: entity'siz ızgara
  + `kaydirildi()` jest yönlendirme); kimlik `examples/arcade_app/`.
  (2) **Tek komut APK**: `tulpar build --apk` → aapt2+zipalign+apksigner
  otomatik; `tulpar.toml [android]` ile paket adı/uygulama adı/ikon/yön/
  version/assets — iki Tulpar oyunu artık yan yana kurulur; release imza
  `TULPAR_ANDROID_KEYSTORE` env'leriyle. (3) **Asset gömme**: `[android]
  assets` dizini APK'ya girer, raylib AAssetManager ile aynı göreceli yoldan
  okur → oyunlar cihazda **sesli + sprite'lı** (aapt2 -A KULLANILMAZ:
  Windows aapt2 ters bölü yazıp eşleşmeyi bozar; python zipfile ile eklenir).
  (4) **Mobil API'ler**: `kayit_yaz/kayit_oku` (kalıcı kayıt — internal
  storage/CWD), `titret(ms)` (JNI Vibrator + otomatik VIBRATE izni),
  `"BACK"/"GERI"` tuşu (launcher: oyunda menüye, menüde çıkış),
  `dokunuldu()/tapped` + `kaydirildi()/swiped` jestleri, portre yön.
  (5) **Kontrol şemaları**: `kontrol_semasi("joystick|dpad|yatay|dikey|yok")`
  ya da auto (oyunun okuduğu yönlerden çıkarım); dinamik sol-alt-hapsli
  analog joystick; aksiyon butonu yalnız kullanan oyunda. Site:
  tulparlang.dev/oyunlar'da "APK indir" kartı.
- **Tame — 2D oyun kütüphanesi (v3.11.0, 2026-07-12, Faz 0-5):**
  `import "tame"` ile saf Tulpar'dan pencere + şekil/yazı çizimi +
  klavye/fare/**gamepad** girdisi + **sprite/texture + TTF font + ses/müzik +
  `run(update, draw)` yönetilen döngüsü** — Pong sınıfı oyun ~40 satır.
  Native katman vendored **raylib 5.5** (`lib/raylib/`) + 106 `aot_tm_*`
  builtin'i **ayrı** `libtulpar_tame.a` arşivinde; link satırına yalnız
  tame import edilince eklenir → sıradan binary'ler GL/pencere bağımlılığı
  almaz. Gömülü `lib/tame.tpr` kısa isimler, `rgb()/rgba()` + adlı raylib
  paleti, kaynak handle'ları (`load_texture/load_sound/load_music`,
  DB-handle deseni), `screenshot()` ve oyun yardımcıları sunar; `run()`
  kare belleğini arena bracket'iyle sabitler. Headless'ta zarif hata.
  **Pencereli canlı doğrulama yapıldı** (WSLg): tüm çizim türleri + sprite
  + ölçek/döndürme ekran görüntüsüyle piksel-kanıtlı, 60 FPS pacing,
  `run()` 480 kare stabil. **Web (WASM) hedefi de tarayıcıda canlı doğrulandı
  (2026-07-14): mini/sprite/run örnekleri 60 FPS; `run()`/`call()` web'de
  bozuktu — dlsym yerine `aot_register_func` + arity'li dağıtımla düzeltildi.**
  Örnekler: `tame_hello`, `tame_sprite_demo`, `tame_run_demo`, `tame_web_mini`.
  Detay: Stdlib + tooling bölümü.
- **Arcade — "preset" üst-seviye oyun motoru (v3.11.0, 2026-07-14):**
  `import "arcade"` — tame'in üstünde, Unreal-blueprint/blok mantığıyla **çok
  kısa kodla** oyun yaptıran katman (gömülü `lib/arcade.tpr`, transitively
  `import "tame"` → tame linki otomatik). Kullanıcı döngü/çarpışma/fizik/çizim
  YAZMAZ; hazır blokları birleştirir: `oyuncu()/player`, `dusman()/enemy`,
  `esya()/item`, `duvar()/wall`, `mermi()/bullet`, `oyuncu_p()` (platformer),
  hareket presetleri (topdown/platform/velocity), `carpisinca(tagA,tagB,fn)`
  tag tabanlı 0-arg çarpışma callback'i (`me()/other()` context'i), `yercekimi()`
  + zemin/platforma iniş, `baslangicta()/her_kare()/ciz_ustune()` kancaları,
  otomatik skor HUD + oyun-bitti/R-yeniden ekranı, `oyna()/play()` yönetilen
  döngü. **Her API çift dilli (TR+EN alias).** Ekrandan çıkan velocity
  entity'leri otomatik ölür. Motor **paralel dizi** tabanlı — bu iki dil
  kısıtından doğmuştu ama **ikisi de 2026-07-20'de düzeltildi:** artık dizideki
  int/bool struct'a alan geri-yazma çalışıyor (`box_native_struct_as_object`)
  ve `call(fn, a, b, …)` N-argüman geçiyor (`aot_call_dynamic_n`), yani
  callback'ler 0-arg olmak zorunda değil. (Arcade bu düzeltmelerden önce
  yazıldığından hâlâ paralel dizi kullanıyor; yeni bir motor `struct Ent`
  dizisi + arg'lı callback kullanabilir.) Çekirdek headless doğrulandı (`step()` API'siyle: velocity
  hareket + AABB çarpışma dispatch + kill/skor + yerçekimi+zemine iniş) ve
  pencereli render ekran görüntüsüyle kanıtlandı (WSLg). Örnekler:
  `arcade_topla` (toplama+kaç), `arcade_zipla` (platformer), `arcade_nisan`
  (atış) — hepsi ~15-25 satır oyun kodu, COMPILE_ONLY.
  Fizik + duvarlar (2026-07-16): `yercekimi/gravity` + `ziplama/jump_power` +
  **katı `duvar()` çarpışması** (AABB: duvara dayanma/yan-engelleme/platforma
  iniş; çözüm aşağıdaki MTV) + dünya-zemini/sınırları — hepsi
  deterministik çalışıyor (headless kanıt: p duvar tepesine y=80, q platforma
  y=180; çoklu-entity + on_frame poison + 3/3 tekrar). `arcade_zipla` gerçek
  platformer (zemin + 2 platform + zıplayıp hedefe ulaş). Hareket döngüsü global
  index kullanır (param-index de çalışır). Çarpışma çözümü **MTV (minimum
  translation vector)**: her çakışan duvar için en sığ eksende itilir — bu,
  tam-genişlik zemin platformunda yatay hareketin cismi platform kenarına
  ışınlaması bug'ını çözer (eksen-ayrık yaklaşımın klasik hatası). Büyük ilk-kare
  dt'si `_ar_update`'te 0.05'e sınırlanır (tünelleme koruması). HUD: skorun
  altında `bilgi()/controls()` ile kontrol bilgilendirme şeridi (3 örnekte de
  var). Not: oturum içinde önce bir "codegen bug'ı" sanılıp duvarlar geri
  çekilmişti — o iddia ÖYLE DEĞİLDİ (neden: bayat WSL build'i + repro fizik
  hatası); duvarlar geri getirildi.
  **Yatay hareket düzeltmesi (2026-07-17):** Kullanıcı "zıplama tamam ama sağa
  sola gidemiyorum" dedi. Neden arcade'de değil, **derleyicideydi**:
  `_ar_apply_movement`'ta MV_TOPDOWN ve MV_PLATFORM dalları aynı adlı yerelleri
  (`float s`, `float vx`) tanımlıyor; `if` blokları scope açmadığı için ikinci
  tanımın başlatıcısı düşüyor ve `s`/`vx` **yazılmamış yığın çöpü** okuyordu
  (zıplama globalleri kullandığı için çalışıyordu — semptom tam da buydu).
  Teşhis: XTest ile pencereye tuş enjekte edilip motor stdout'a döküldü
  (`s=140730080902816`, `evx=448`, oyuncu x=612'ye yapışıyor). Derleyici
  düzeltildi (aşağıya bak); arcade kodu değişmedi. Doğrulama: tuşsuz `evx=0` +
  y=420'de duruyor, SAĞ basılıyken `evx=200` ve x düzgün ilerliyor.
  **WASM (2026-07-17): arcade web'de ÇALIŞIYOR — kod değişikliği gerekmedi.**
  `tulpar build --target=web examples/arcade_zipla.tpr out` → `.html/.js/.wasm`;
  üç örnek de (zipla/topla/nişan) tarayıcıda doğru render ediyor (headless
  Chrome + swiftshader ekran görüntüsüyle kanıtlı: HUD + kontrol şeridi +
  platformlar + entity'ler). CDP ile konsol okunup tuş enjekte edilerek
  **davranış** da doğrulandı: boştayken `evx=0` ve oyuncu y=420'de duruyor;
  ArrowRight basılıyken `R=1`, `evx=200`, x 93→326 düzgün ilerliyor (yani
  `key_down` web'de çalışıyor); çarpışma callback'i tam bir kez tetikleniyor
  (`skor=100`, `oldur(oteki())` eşyayı öldürüyor → `me()/other()` context'i
  web'de de doğru); JS hatası yok. Yani `call()` tabanlı kanca + registry
  deseninin tamamı web'de sağlam.
  **Slot geri kazanımı + handle'lar (2026-07-17, son açık madde kapandı):** ölen
  entity'nin slot'u artık boş-slot yığınına dönüp yeniden kullanılıyor —
  sürekli mermi üreten oyunda paralel diziler sonsuza dek büyümüyor (kanıt:
  600 karede ~133 entity üretilen nişan oyununda `_n` 22'de sabitleniyor; 500
  üret+öldür sonrası `_n=2`). Naif index geri-kullanımının tuzağı (ölmüş bir
  id'yi tutan kodun sessizce BAŞKA entity'yi oynatması) **generation'lı handle**
  ile kapatıldı: dışarıya verilen id = `_egen[slot] * 2^20 + slot`; öldürmede
  `_egen` artar → o slot'a ait eski handle'lar anında bayatlar. Tüm public id
  API'si `_slot_of()` ile çözer; bayat handle sessizce yok sayılır (setter no-op,
  getter nötr, `yasiyor()` dürüstçe false). Kanıt: bayat handle'la `konumla`
  yeni entity'yi bozmuyor, bayat `oldur` onu öldürmüyor. `entity_sayisi()` =
  ayrılmış slot (canlı değil); yeni `canli_sayisi()/live_count()` canlıyı verir.
  Web'de de doğrulandı (360 karede `_n=9` sabit, bayat tespiti wasm'de çalışıyor).
  **Bölüm (level) sistemi (2026-07-17):** motora çift dilli bölüm API'si eklendi —
  `bolum(n, fn)/level`, `bolum_gec()/next_level`, `bolum_no()/level_no`,
  `bolum_sayisi()/level_count`, `kazandin_mi()/is_won` + tag bazlı sayım
  `tag_sayisi(tag)/tag_count` ve hız okuma `vx_of()/vy_of()`. Semantik: her oyunda
  yeniden yazılmaz, motorda; `_ar_state` **2 = kazandın** ile genişledi (0 oynanıyor,
  1 bitti); bölüm yüklemesi `clear_entities()` → global `baslangicta` fn'i → o bölümün
  fn'i sırasıyla; **skor bölümler arası korunur**, R ise skoru sıfırlayıp bölüm 1'e
  döner (en tahmin edilebilir davranış); HUD'da sağ üstte `Bolum n/N` göstergesi +
  geçişte ~1.2 sn "Bölüm N" afişi + KAZANDIN ekranı (toplam skor). `is_over()/bitti_mi()`
  artık `state != 0` (kazanmak da bitiştir) — bölüm kaydı olmayan oyunlarda state 2 hiç
  oluşmadığı için **geriye tam uyumlu**. **Kritik tasarım:** `bolum_gec()` geçişi hemen
  YAPMAZ, `_lvl_pending` ile işaretler ve geçiş kare sonunda (`_ar_update`/`step`)
  uygulanır — çünkü tipik çağrı yeri bir çarpışma callback'idir ve `_ar_collisions()`
  o sırada paralel dizilerin üstünde döner; hemen `clear_entities()` çağırmak altındaki
  diziyi değiştirirdi. Kayıtlar `temizle()` ile silinmez (kurallar gibi, oyun tanımının
  parçası). Kanıt: `tests/arcade_levels.test.tpr` (8/8, headless `adim()` ile: kayıt,
  1→2→3 ilerleme, her bölümün kendi düzeni, skor korunumu, son bölümde KAZANDIN +
  fizik durur, R sonrası skor 0/bölüm 1, 60 yükleme sonrası slot şişmemesi `_n=4`).
  Yan düzeltme: `arcade_topla` düşman sekmesi `_evx[enemy_id]` ile **handle**'ı slot
  indeksi sanıp dizi dışını okuyordu → yeni `vx_of()/vy_of()` getter'ları ile düzeltildi.
  **4 oyunun 3'er bölümü (2026-07-17):** `arcade_zipla` (kolay → zikzak tırmanış →
  dar platform + gidip gelen ölümcül engel; düzenler zıplama payına göre ≤80px dikey /
  ≤140px yatay açıklıkla kuruldu), `arcade_topla` (3 eşya/1 düşman → 5/2 → 6/3 hızlı;
  bölüm bitişi `tag_sayisi(TAG_ITEM)==0`), `arcade_nisan` (kümülatif hedef skor 30 →
  60 → 100, tempo/hız artar), `tame_snake` (arcade DEĞİL, doğrudan tame → bölüm akışı
  elle: bölüm başına 5 yem, `MOVE_FRAMES` 8→6→4, 3. bölümde engel duvarları + KAZANDIN).
  4'ü de web'e derlendi (`web_demo/`), headless Chrome + CDP ile render + HUD doğrulandı
  (yılanda tuş enjekte edilip oyunun gerçekten başladığı/hareket ettiği görüldü).
  **4 oyun daha (2026-07-17, kullanıcı isteği) — her biri motorun farklı bir yanını sürer:**
  `arcade_tugla` (Breakout: tuğlalar `esya()`, top TAG_BULLET+MV_VELOCITY, raket MV_NONE +
  `her_kare`'de yatay sürülür — MV_TOPDOWN 4 yöne giderdi; düz duvar → piramit → boşluklu
  duvar), `arcade_uzay` (Space Invaders: filo tek parça hareket ettiği için düşmanlar
  MV_NONE + elle sürülür; 3x5 → 4x6 → 4x7 + filo geri ateş eder, düşman mermisi için özel
  tag `6`), `arcade_labirent` (harita ASCII satırlar + `ord()` ile okunur: `#/P/A/E` →
  bölüm eklemek = 15 string yazmak; oyuncu MV_TOPDOWN → motorun MTV duvar çözümünü kullanır,
  devriyeler MV_VELOCITY duvar takmadığı için koridor sınırları kurulumda harita taranarak
  hesaplanır), `arcade_karsiya` (Frogger: MV_VELOCITY şeritler ±660'ta sarılır — motorun
  "dünyanın 64px dışında otomatik öldür" kuralından ÖNCE sarmak zorunlu). Dördü de
  COMPILE_ONLY listelerinde (build.sh + run_tests.ps1), web'e derli ve tarayıcıda
  doğrulandı. **Bu turda yakalanan iki tuzak:** (1) `don` REZERVE kelime (`return`'ün
  Türkçesi) — `bool don` parse hatası verdi (`move` gibi, ama bu sessiz değil sert hata);
  (2) tam-ekran oyun alanı HUD ile çakışıyor — labirent 32px hücreyle tüm ekranı kaplayıp
  oyuncuyu bilgi şeridinin altında bırakıyordu (28px hücre + OX=40/OY=60 ile çözüldü),
  karşıya'nın altın hedef bandı skor yazısının altında kalıyordu (y=10 → y=58).
  Labirent haritaları flood-fill ile doğrulandı (P'den tüm A'lara ulaşım + devriye
  koridoru ≥3 hücre); doğrulayıcı M1'de ulaşılamayan anahtar, M2/M3'te 2 ve 1 hücrelik
  sıkışık devriye koridoru yakaladı — üçü de düzeltildi.
  **İki dillilik (2026-07-17, kullanıcı isteği — tulparlang.dev hem TR hem EN yayın yapıyor):**
  (1) **Motor HUD'u çift dilli** — `dil()/language()` ile motorun çizdiği metinler (skor öneki,
  `Bolum n/N`/`Level n/N`, afiş, OYUN BITTI/GAME OVER, KAZANDIN/YOU WIN, R ipucu) TR ya da EN
  çizilir; varsayılan sistem dili (`sys_lang()`), TR eski çıktının bit-bit aynısı → geriye tam
  uyumlu. `bilgi()/controls()` şeridi oyuna ait. (2) **8 oyunun tam İngilizce ikizi** (`examples/en/`:
  jump/collect/shooter/snake/breakout/invaders/maze/crossing) — İngilizce API alias'ları + yorum +
  başlık + `language("en")`; `examples/*.tpr` koşucusu ikizleri saymasın diye alt dizinde,
  derleme+ekran görüntüsüyle doğrulandı. (3) **`web_demo` iki dilli** — `index.html` (oyun
  kaynaklarından bir üretici betikle üretilir → senkron kalır) sayfa düzeyinde TR/EN anahtarı,
  oyun başına Oyna(TR)/Oyna(EN) (iki dil sürümü de yayınlı: `zipla.html`+`jump.html` …) ve gömülü
  gerçek kaynağı gösteren TR/EN sekmeli "Kodu gör" paneli içerir. CDP ile etkileşim doğrulandı
  (EN'e geç → kartı aç → EN sekmesi `language("en")`li İngilizce kaynağı gösteriyor). Not: lokal
  işçiye (qwen2.5-coder:14b) 3 ikizin mekanik çevirisi verildi ama çıktısı bozuktu (`bolum_gec`
  düşmüş, `oyun_biti` yazım hatası, `start/frame/collision` uydurma API, string'ler çevrilmemiş)
  → doğrulama kapısında yakalanıp 8 ikiz de elle yazıldı.
- **AOT codegen doğruluk düzeltmeleri (v3.11.0, 2026-07-17):** Arcade'in yatay
  hareket hatası iki **gerçek** derleyici bug'ını ortaya çıkardı; ikisi de
  sıradan tipli Tulpar kodunu sessizce bozuyordu:
  - **Kardeş blokta yeniden tanım başlatıcıyı kaybediyordu.** `if`/`else`
    blokları scope AÇMAZ (yalnız fonksiyon/lambda/`for`/main açar) → aynı adlı
    iki tanım aynı scope'a düşüyor; `add_local` ikinci bir kayıt EKLİYOR, arama
    ise baştan tarayıp İLK kaydı buluyordu. Sonuç: ikinci tanımın store'u
    okunmayan bir alloca'ya gidiyor; okuma ilk dalın değerini (o dal hiç
    çalışmadıysa yığın çöpünü) görüyordu. Artık tanım mevcut slot'u yeniden
    kullanıyor → **en son tanım kazanır**. `tests/scope_redecl.test.tpr`.
  - **Native (tümü-int) hızlı yolu sessizce yanlış kod üretiyordu.**
    `func f(int p): int` fonksiyonları `codegen_native_func_def`'in elle yazılmış
    i64 alt-küme emitter'ına giriyor; bu emitter **case'i olmayan deyimi hatasız
    ATIYOR**. Kapısı (`native_codegen_supports_stmt`) emitter'dan çok daha
    genişti: (a) `if/else`'in **else dalı hiç emit edilmiyordu** → else'e düşen
    her girdi **0** dönüyordu; (b) `if (c) { int a = 1; return a; }` tanımı
    atıyor, `a` kayıtsız kalıyor ve **derleyici çöküyordu**; (c) `while`/`for`
    gövdesindeki iç içe `if` atılıyordu (gövde yalnız atama/tanım emit ediyor) →
    birikim döngüleri yanlış sonuç veriyordu. Kapı artık emitter ile birebir;
    karşılanmayan biçimler tam dili işleyen kutulu (boxed) yola düşer. Korumalı
    özyineleme (`fib`'deki `if (n < 2) { return n; }`) native kalır.
    `tests/native_fastpath.test.tpr`. **Ders:** bu yolda kapıyı emitter'dan
    geniş tutmak = teşhissiz yanlış kod; şüphede 0 döndür.
  - **Native döngü gövdesinde builtin çağrısı sessizce ATILIYORDU** (2026-07-03'ten
    beri açık olan bug — nihayet kapandı). Native yerel i64'tür ama
    `codegen_typed_expr` statik-int olmayan (tipik olarak çağrı içeren) ifade
    için **kutulu** VMValue döner; while/for gövde emitter'ı yalnız
    INFERRED_INT/BOOL durumunu store edip gerisini teşhissiz atıyordu → store
    hiç olmuyordu: `toplam = toplam + mod(n,10)` birikimi **0** kalıyor;
    `while (b != 0) { b = mod(a,b); ... }` (Euclid OBEB) b'yi güncellemeyip
    **segfault**; `n = toInt(n/10)` n'i güncellemeyip **sonsuz döngü**. Artık
    gövde de payload'ı (alan 2) açıyor — döngü **koşulunun** zaten yaptığı şey.
    Bu, "fonksiyon içinde while + builtin çağrısı bozuk, `for`/özyineleme kullan"
    diye taşınan eski workaround'un ta kendisiydi; **artık gerekmiyor**.
- **Wings/ORM DX turu (v3.7.0, 2026-07-03):** [WINGS_DX.md](WINGS_DX.md)
  çalışmasının tamamı uygulandı — **ORM v2** (model handle + UFCS:
  `Note.find(1)`, `Note.where("done = ?", [0])`, `Note.save(obj)`; her SQL
  parametreli; `bool` kolon cast'i; v1'in 0/""/false-düşürme bug'ı kapandı;
  `orm_*` eski adlar sarmalayıcı), **`resource("/notes", Note)`** (5 CRUD
  route + türetilmiş 422 şeması + /docs — kalıcı CRUD API **7 satır**,
  `examples/wings_orm_resource.tpr`), **`serve(port, workers)`** tek kapı,
  **kısa isimler** (`cookies/ws_*/sse_*/metrics_prom/gzip/delete/accepts/
  returns` — eskiler kırılmadı), LSP tablosuna DX + tüm ORM sembolleri.
  `tests/orm.test.tpr` 11/11, `tests/wings_dx.test.tpr` 10/10; canlı curl
  ile uçtan uca + restart-kalıcılık doğrulandı. Cheatsheet:
  [WINGS_CHEATSHEET.md](WINGS_CHEATSHEET.md).
- **Wings tamamlık turu (v3.6.0, 2026-07-02):** HANDOFF §2'deki tüm boşluklar
  kapandı — çerez SET tarafı (`set_cookie`/`delete_cookie`), **imzalı çerezler**
  (`set_signed_cookie`/`get_signed_cookie`, HMAC name-bound), **sunucu-taraflı
  session** (`session_start/attach/get/set/destroy`), **yapılandırılabilir CORS**
  (`cors(origin, {credentials,…})` — credentialed origin artık mümkün),
  **rate-limit middleware** (`rate_limit(max, window)` → 429+Retry-After),
  **JWT guard** (`jwt_guard(secret)` + `jwt_public`, wings_jwt formatıyla
  birebir interop, claims → `req["jwt"]`), **html()/render()** template,
  **tipli path param** (`param`/`param_int`/`param_bool`), **ETag→304**
  (`cached_get` üstünde `If-None-Match`), **gzip yanıt sıkıştırma**
  (`enable_gzip` + yeni `gzip_compress` builtin'i — ağaç-içi DEFLATE,
  zlib'siz) ve **OpenAPI tamamlama** (response_model → 200 şeması,
  bearerAuth security scheme). `tests/wings_features.test.tpr` 13/13;
  `examples/wings_features_api.tpr` canlı curl ile uçtan uca doğrulandı.
- **Wings ergonomisi (FastAPI seviyesi):** fonksiyon-ref handler'lar
  (`get("/users", list_users)`, typo=derleme hatası), `req` parametresi
  (`req.params.id`, `req.json`), response helper'ları (`ok/created/not_found/…`),
  otomatik body parse, **görünmez auto-persist** (global'e yazım manuel
  `persist()`'siz kalıcı — array `push` **ve** global dict key-write dâhil,
  2026-06-23), **temiz cevap gövdesi** (envelope meta-anahtarları `_status`/
  `_raw`/… JSON gövdeye sızmaz; `created(x)`→`{"id":1}` + `201`), **şema
  doğrulama** (`body_schema({"name":"str"})` →
  geçersiz gövde handler'a girmeden otomatik 422), **otomatik /docs** (Swagger
  UI + /openapi.json, route'lardan + şemalardan üretilir) ve **markalı varsayılan
  port** — `serve()` (port'suz) → 8484 (ASCII 'T'=84, "Tulpar portu"), doluysa
  otomatik +1; `serve(8080)` açık port → doluysa kullanıcıyı bilgilendirir.
  Karşılaştırma: `tests/compare_{wings,fastapi}_users_api` +
  `benchmarks/WINGS_VS_FASTAPI.md`.
- **async/await v1 tam:** stackful coroutine + event loop, `sleep_async`
  (non-blocking timer), `gather(...)` (eşzamanlı), **gerçek async I/O** —
  non-blocking HTTP client (`http_request_async`, worker pool) — ve `reject/try`
  hata yayılımı (coroutine-aware exception context). 16 parametreye kadar async
  fn. Detay: Açık eksikler → Dil seviyesi.
- **Pkg manager:** `init/add/install/publish` + semver (`^`, `~`,
  `>=,<`) + lockfile + `.tpkg` multi-file bundle. Canlı registry
  `api.pkg.tulparlang.dev` (tulpar-be, Tulpar'da yazılmış). İlk gerçek
  paket **`wings_jwt` canlı yayınlandı (2026-07-04)** —
  `tulpar pkg add wings_jwt` ile kurulabilir.
- **Güvenlik primitifleri:** `sha256`, **`hmac_sha256`** (RFC 2104, v3.5.0),
  `password_hash`/`verify` (PBKDF2), `secure_token` (CSPRNG), parametreli SQL —
  hepsi ağaç-içi (OpenSSL'siz).
- **Tooling:** `tulpar fmt`, `tulpar --lsp`, `tulpar typecheck`,
  `tulpar update`. VS Code eklentisi (`vscode-tulpar` v0.3+) LSP
  client.
- **Performans (2026-09-28'de yeniden ölçüldü):** CPU tarafı
  `benchmarks/fair/RESULTS.md`'de (9 dil, çıktı mutabakatlı): tamsayı
  çekirdeklerinde C sınıfı (`intloop` 134,8 / C 134,6 ms, `sieve` 8,0 / 7,7),
  kayan nokta dizilerinde uzak (`matmul` 26,6×, `nbody` 11,6× C). Eski
  "loopsum C'nin 3.17×ı" satırı eski düzenektendi. **HTTP:** eski "Node.js'i
  1.7-2.1× geçiyor" iddiası yeniden ÜRETİLEMEDİ. `benchmarks/http_vs_node.sh`
  (tur eşli, aynı `loadtest.c`, keep-alive 50 bağlantı, istemci aynı makinede;
  Ryzen 7 9800X3D, node v26.10.0): `listen_evented` ↔ node tek süreç
  **1,29–1,32×** (275k / 208k RPS), `listen_pool` ↔ node cluster **0,81–0,83×**
  (1,01M / 1,23M RPS — Node önde). **Çok çekirdek, 2026-12-27** (4 vCPU Xeon,
  node v22.24.0): `evented_workers(4)` ↔ node cluster log açık **1,21–1,23×**
  (önce 0,95×), log kapalı **1,33–1,43×**. **2026-12-28, io_uring ile toplu
  okuma/gönderim:** log açık **1,78×**, log kapalı **1,85–2,36×**
  (`benchmarks/WINGS_STRESS.md`). Bench auto-refresh CI'da koşmuyor
  (`benchmarks/CI.md` bayat).

---

## ✅ Yapılanlar

### Çekirdek dil + derleme zinciri

- **Sahne kod üretimi bölge ve kural SESLERİNİ düşürüyordu (2026-09-01):**
  `scene_code3d()` bölgenin eylemini/miktarını ve sesini, kuralın de sesini
  hiç yazmıyordu — JSON'da var, üretilen `.tpr`'de yok. Yani "üretilen kod
  aynı sahneyi kuruyor" iddiası bu üç alan için yanlıştı. Denklik denetimi
  göremiyordu çünkü denetim sahnesinde (`toplayici`) **hiç bölge yok**.
  Emitter'a `bolge_eylem3d`/`bolge_ses3d`/`kural_sesi3d` eklendi (+ `ZACT_*`
  için ayrı `_sc_zact_code3` çevirici — kural eylemiyle ayrı sayı uzayı) ve
  denetim artık İKİ sahne üzerinde koşuyor: demo + kapsamı kasten dolduran
  `tests/kod_uretimi_tam.scene.json` (kutu+küre bölge, eylem+miktar+ses,
  tek atım, kapalı bölge, sesli/sessiz kural). Üç bozma da iğnelemeyle
  doğrulandı; ikisini yalnız yeni düzenek yakalıyor. → [[Scene3D]]
  *(Tarihsel: denklik kapısı ve `tests/kod_uretimi_tam.scene.json`
  2026-09-22'de (2d72fd0, #341) silindi — sahne hattı artık tulpar-engine
  deposunda; `lib/scene3d.tpr`'yi bu depoda hiçbir kapı koşmuyor.)*

- **`tulpar build` önbelleği import edilen modül değişikliklerini görmüyordu
  (2026-09-01):** önbellek denetimi yalnız ANA kaynağın ve sürücü ikilisinin
  mtime'ına bakıyordu. `import "lib/scene3d"` gibi yerel bir modülü düzeltip
  yeniden derleyen `[AOT] Cache hit` alıyor ve **sessizce eski ikiliyi**
  çalıştırıyordu — düzeltme "işe yaramamış" görünüyor, hata yanlış yerde
  aranıyor. `newest_local_import_mtime()` (`src/main.cpp`) eklendi: kaynaktaki
  `import "ad"` bildirimleri arka uçla AYNI sırayla çözülüp (düz ad, `ad.tpr`,
  `tulpar_modules/<ad>/<ad>.tpr`, `tulpar_modules/<ad>.tpr`) özyinelemeli
  taranıyor; gömülü stdlib adları diskte çözülmediği için sürücü mtime'ının
  kapsamında kalıyor. İki yönlü doğrulandı: modül değişince yeniden derliyor,
  hiçbir şey değişmeyince hâlâ önbellekten dönüyor. → [[Tuzaklar#2]]

- **Eşzamanlı `tulpar` çalıştırmaları birbirinin ikilisini koşuyordu
  (2026-09-01):** `aot_compile_and_run_silent` derlediği programı **sabit**
  `/tmp/.tulpar_run` yoluna yazıp çalıştırıp siliyordu. İki `tulpar` aynı anda
  koşunca yarış oluşuyor; ölçülen iki belirti: (a) paket boş çıktıyla FAIL
  görünüyor (tek başına yeşil), (b) daha kötüsü — enjeksiyonla doğrulandı —
  **iki farklı kaynak, iki süreç, ikisi de AYNI çıktıyı** basıyor, yani bir
  paket başka bir paketin sonucunu raporlayabiliyor. Yol sürece özgü yapıldı
  (`/tmp/.tulpar_run.<pid>`). Düzeltme iki yönlü doğrulandı: düzeltilmiş
  ikilide iki eşzamanlı koşu doğru çıktıları veriyor, sabit yola dönünce yarış
  üç turun üçünde de geri geliyor. → [[Tuzaklar#2]]

- **Cila turu — diagnostik + CLI gürültüsü (2026-06-29):** iki "bilinen ufak
  konu" kapatıldı (detay → Notlar):
  - ✅ **Parse error satır no off-by-one (EOF).** Kapanmamış ifade EOF'a
    çarpınca raporlanan satır içerik taşıyan son satıra clamp ediliyor
    (`render_parse_error_pretty` + yeni `clamp_line_to_source`); lexer'a
    dokunulmadı, LSP sink de aynı clamp'i kullanıyor.
  - ✅ **`tulpar build` artık sessiz.** Ara `[AOT]` progress satırları
    `TULPAR_AOT_VERBOSE=1` arkasına alındı; varsayılan build yalnız son
    "Successfully created" + hataları basıyor.
  - 🔍 **String `==` incelendi → gerçek bug değil** (cross-type coerce yok,
    tutarlı). Regresyon yok: örnekler + `errors/ternary/match/strings`
    suite'leri yeşil. → [[AOT Backend]]
- **AOT fonksiyon tablosu 128 → 512 + sessiz taşma yerine sert hata (v3.2.1, 2026-06-24):**
  `LLVMBackend.functions[]` 128 slotluk sabit diziydi; büyük bir stdlib modülü
  (ör. `wings`) + kullanıcının kendi handler'ları bu sınırı aşınca
  `register_function` kaydı **sessizce düşürüyor**, sonra o fonksiyona yapılan
  çağrı codegen'de null-deref ile segfault veriyordu (teşhissiz). Kapasite 512'ye
  çıkarıldı ve taşmada artık `[AOT] Fatal: function table overflow` ile yüksek
  sesle çıkılıyor (yanlış derleme yerine). Gerçek dünya tetikleyicisi: iurl
  link-kısaltıcı API'si (`wings` + ~bir düzine route handler).
  - ✅ **Tam zincir eklendi** — lexer `TOKEN_QUESTION` (`?`), AST `TernaryOp`
    (+ variant + visitor + converter → C-tarafı `AST_TERNARY`, if-node'unun
    condition/then/else slotlarını yeniden kullanır), typeinfer (iki dalı unify
    eder), AOT codegen `AST_TERNARY` (değer üreten ifade: koşul → CondBr →
    iki blok res_slot'a yazar → merge load; AST_MATCH phi kalıbıyla aynı).
  - ✅ **Tembel (lazy) semantik:** yalnızca seçilen dal değerlendirilir —
    seçilmeyen dalın yan etkisi (fonksiyon çağrısı vb.) tetiklenmez. Birim
    testle kanıtlandı (global sayaç: untaken dal sayacı 0 kalır).
  - ✅ **Öncelik + asosiyatiflik:** en gevşek operatör (binary `||`'ın da
    altında) — yalnız `precedence==0` (üst seviye) çağrıda toplanır, böylece
    binary operandlar `?`'i yutmaz. Her iki dal `parse_expression(0)` ile
    ayrıştırılır → sağ-asosiyatif iç içe (`a?b:c?d:e` = `a?b:(c?d:e)`,
    `a?b?c:d:e` = `a?(b?c:d):e`). Eksik `:` → net iki dilli parse hatası.
  - ✅ **Test + örnek:** `tests/ternary.test.tpr` **19/19** (temel, truthiness,
    tip çeşitleri, öncelik, &&/|| koşul, iç içe, fonksiyon-arg/return,
    dizi/nesne/string bağlamı, döngü, tembellik). `examples/39_ternary.tpr`
    (Türkçe yorumlu kullanıcı örneği). `tulpar fmt` ternary'i bozmadan korur
    (metin-tabanlı). Doc sitesi: `guide/control-flow` (EN+TR) Ternary bölümü.
    Tüm örnekler + 29 focused suite yeşil (regresyon yok). → [[AOT Backend]]
- **`null` literal + codegen crash sertleştirmesi (2026-06-22):**
  - ✅ **`null` artık gerçek literal** — lexer `TOKEN_NULL` → AST `NullLiteral`
    / `AST_NULL_LITERAL` → codegen `VM_VAL_VOID` (`llvm_vm_val_void`). JSON'a
    `null` serialize eder (her iki serializer da hazırdı), falsy, obje/dizi/iç
    içe her yerde çalışır. `{"cursor": null}` artık `{"cursor":null}` üretir.
    `tests/null_literal.test.tpr` (5/5). → [[AOT Backend]]
  - ✅ **Tanımsız identifier artık çökmüyor** — codegen'in `AST_IDENTIFIER`
    hata yolu `nullptr` döndürüp tüketicilerde (obje-literal değeri, atama RHS)
    null-deref → segfault'a yol açıyordu. Artık güvenli placeholder
    (`VM_VAL_VOID`) dönüyor; `had_error` zaten set olduğundan derleme temiz
    hata mesajıyla durur. Bir typo asla derleyiciyi çökertmez. Bu, daha önce
    "non-deterministic" sanılan segfault'un asıl köküydü (`null`'mış).
    → [[AOT Backend]]
- **Ergonomi turu (2026-06-16) — "Python kadar kolay" sertleştirmesi:**
  - ✅ **t-string interpolation:** `t"total: {n} adet"` — her `{expr}`
    değerlendirilip birleştirilir (Python f-string tarzı). Lexer
    `TOKEN_TSTRING_LITERAL` (nesting-aware sonlandırma: iç `{req["path"]}`
    tırnakları/parantezleri doğru atlar), parser coerce-eden `+` zincirine
    desugar eder (`src/parser/parser.cpp build_tstring`). Her zaman `str`
    üretir; `\{`/`\}` literal parantez. `examples/38_tstring.tpr`,
    `tests/tstring.test.tpr` (13/13).
  - ✅ **`str + <non-string>` artık coerce ediyor** (önceden sessizce `0`
    dönen footgun). `"n = " + 5` → `"n = 5"`; her iki taraf da çevrilir
    (`aot_string_concat_fast` + `vm_binary_op` PLUS, `runtime_bindings.cpp`).
    string+string fast-path korundu.
  - ✅ **`let` = `var` aliası** — lexer'da `TOKEN_VAR`'a eklendi; artık
    `[typecheck] Unknown type 'let'` uyarısı yok.
  - ✅ **for-each doc bug** düzeltildi — reference (EN+TR) `for (x in coll)`'in
    çalıştığını yanlış "yok" diyordu; gerçek (dizi/string/`range(n)`, object
    hariç) belgelendi.
- **Parser/codegen sertleştirmesi (2026-04 turu, EKSIKLER #1-47):**
  postfix-after-unary, recursive forward reference, `func name(...): T`
  syntax, AOT cross-platform (Windows MSYS2, MSVC `gettimeofday`,
  Winsock makro çakışması, CMake LLVM `ZLIB::ZLIB`/`LibXml2`), fn-local
  json/string codegen, hot-loop alloca, BubbleSort stack-overrun, imported
  modüllerde fn signature forward-decl, Rust-stil hata mesajları (source
  preview + caret + "did you mean?" Levenshtein).
- **Modül namespace'leri (2026-05, PR #35):** `import "x" as y` her
  top-level fn'i `y__name` olarak yeniden adlandırır; intra-module
  çağrılar lockstep rewrite edilir. `m.func(args)` postfix syntax
  rewrite ile `m__func(args)`'a inilir.
- **Real method calls on objects (Plan 01):** `obj.method(args)`
  obj modül alias değilse `method(obj, args)` formuna çözünür ve
  mevcut serbest-fn dispatch'i üzerinden çalışır. Parser
  `parse_postfix` fallback'i ile sağlanıyor.
- **try / catch / finally + throw:** dil-seviyesi exception handling
  çalışıyor. `throw "oops"` → en yakın `catch (e)` clause'a sıçrar,
  `finally` her iki yolda da çalışır.
- **VM string concat fn-local fix (PR ~#35 öncesi):**
  `OP_LOAD_ADD_STORE`'a string dalı.
- **Type inference pre-pass (PR #32):** `tulpar typecheck` standalone,
  her `build`/`run`/`--vm` çağrısında `[typecheck]` uyarıları.
  `--no-typecheck` / `TULPAR_NO_TYPECHECK=1` opt-out.
- **Sunset turu (2026-05-04, PR #30+#31):** Tree-walk interpreter
  (−6109 satır), x64 JIT (−2162 satır). REPL artık VM compiler'a
  feed eder.
- **VM/AOT builtin paritesi (2026-05-13, PR'lar #243 → #264):** Sunset
  sonrası VM, `tulpar build`'in dispatch ettiği ~40 builtin için ya
  hiç bağlı değildi ya da paralel — ama tutarsız — bir
  implementasyon taşıyordu. Tüm yol şu şekle indirildi: compiler.cpp
  `OP_CALL_BUILTIN <slot>` çıkartır, vm.cpp ilgili `case`
  doğrudan `extern "C" aot_X(...)` çağırır, AOT impl'i tek doğruluk
  kaynağı olur. Kapsam: array `pop`, JSON (`fromJson`/`toJson`
  duplicate VM serializer'ın silinmesi + escape düzeltmesi), `keys`,
  HTTP (`http_parse_request`/`http_status_text`/`http_should_keepalive`/
  `path_match`/`http_create_response` 3/4/5-arity), regex (4), math
  (`pow`/`round`/`min`/`max`/`mod`/`random` + `abs` artık int
  korur), datetime (`format`/`parse_iso8601`, `now_iso8601`,
  `weekday`, `date_add_seconds`), string (`repeat`), csv, db
  (`db_execute`/`db_error`/`db_last_insert_id`), arena, time
  (`time_ms`/`timestamp`/`cpu_count`), input (`input_int`/
  `input_float`), `string_pin`, `parse_cookies`/`parse_query`. Aynı
  turda runtime_error stack trace'lerindeki `[line -1]` placeholder'ı
  `chunk_line_at()` binary search'üyle gerçek satır numarasına
  yükseldi (PR #251); `Chunk::line_offsets[]` yan dizisi RLE'ye
  yer-offset ekledi. Etki: `--vm` altında `tests/break/errors/http/
  json/json_edges/methods/router/datetime/strings/math/stdlib_extras/
  stdlib_phase_a` paketlerinin builtin'e dayalı failure'ları
  kapandı — geriye sadece `struct_native`'in by-value param
  semantiği kaldı, o native struct desteğini VM'ye getirmeyi
  gerektirir (ayrı plan).

### HTTP runtime (Wings/Router native)

- ✅ **Wings/ORM DX turu (v3.7.0, 2026-07-03)** — [WINGS_DX.md](WINGS_DX.md)
  tasarımının dört ayağı da uygulandı, hepsi geriye-uyumlu (rename = yeni ad +
  eski ad sarmalayıcı):
  - ✅ **ORM v2 (`lib/orm.tpr` yeniden yazım):** `database(path)` +
    `model(table, schema)` → sıradan-json model handle; UFCS ile
    `Note.create/find/all/where/first/count/update/save/remove/raw`.
    Tip kısayolları `body_schema` kelime hazinesiyle ortak (`"pk"`,
    `"str!"`, `"bool"`…; tanınmayan tanım ham SQL geçer), `bool` kolonlar
    okurken true/false'a cast'lenir, üretilen her SQL 3-arg
    `db_query/db_execute` ile bağlı parametreli. **v1 bug fix:** kolon seçimi
    truthiness yerine `keys(attrs)` — `{"done": 0}` / `""` / `false` artık
    gerçekten yazılıyor (v1 sessizce düşürüyordu; `orm_*` sarmalayıcılar da
    düzeltmeyi alır). Çoklu-db: her handle kendi bağlantısını taşır.
    `where()`/`all()` opsiyonel `order`/`limit` opts'u da destekler
    (2026-07-04, detay → Açık eksikler kapatılan madde).
    `tests/orm.test.tpr` **11/11**.
  - ✅ **`resource(path, Model[, opts])` (`lib/wings.tpr`):** modelden 5 REST
    route (index/show/create/update/destroy) + modelden türetilmiş
    `body_schema` (`"str!"` → zorunlu; otomatik 422) + /docs beslemesi.
    `opts {"only"/"except"}` filtreleri. wings orm'u **import etmez** —
    `{"table","db","schema"}` sözleşmesi + `_wings_res_db_*` iç helper'ları
    (db_* builtin'leri, parametreli SQL). Kalıcı CRUD API 175 satırdan
    **7 satıra** indi (`examples/wings_orm_resource.tpr`); canlı curl ile
    201/422/204/404 zarfları + restart-sonrası kalıcılık doğrulandı.
  - ✅ **Adlandırma standardı:** `serve(port, workers)` tek kapı (workers>1 →
    listen_pool; default-arg 0-pad sayesinde `serve()`/`serve(8080)` aynen);
    kısa adlar `cookies`, `ws_upgrade/ws_send/ws_close/ws_pong`,
    `sse_headers/sse_event`, `metrics_prom`, `gzip`, `delete`, `accepts`,
    `returns`. Kural seti [WINGS_CHEATSHEET.md](WINGS_CHEATSHEET.md) sonunda.
    `tests/wings_dx.test.tpr` **10/10**.
  - ✅ **Keşfedilebilirlik:** LSP builtin tablosuna DX katmanı + eksik
    `patch/head/options`/`body_schema`/`response_model`/`param`/`query`/`form`
    + **tüm ORM v2 yüzeyi** eklendi (ORM'in LSP'de hiç kaydı yoktu).
    `wings_notes_db.tpr` modernize (yorumları v3.3.0'dan beri "parametreli
    sorgu YOK" diyordu — düzeltildi; bağlı parametre + funcref + accepts),
    `api_wings_crud.tpr` modernize (`_request` globali → `req` parametresi),
    README'ye 7-satır vitrin. → [[Wings]]
- ✅ **Wings tamamlık turu (v3.6.0, 2026-07-02)** — HANDOFF §2'nin P1/P2/P3
  listesi tek turda kapatıldı (WS-recv Windows ABI maddesi hariç; o Windows
  test erişimi bekliyor). Hepsi `lib/wings.tpr` (saf Tulpar) + bir C builtin:
  - ✅ **Çerez SET + imzalı çerez:** `_wings_cookie_str` builder
    (Path=/ + SameSite=Lax + HttpOnly varsayılan; path/domain/max_age/
    same_site/secure/http_only opsiyonları), `set_cookie`/`delete_cookie`,
    `set_signed_cookie`/`get_signed_cookie` — değer `hmac_sha256(secret,
    name+"."+value)` MAC taşır (name-bound: bir çerezin değeri diğerine
    takılamaz); MAC karşılaştırması çifte-HMAC (timing-safe). Yanıt başlığı
    dict olduğundan yanıt başına TEK Set-Cookie (son çağrı kazanır) —
    belgelendi.
  - ✅ **Sunucu-taraflı session:** `session_start(req, secret)` (geçerli
    imzalı `tsid` çerezi varsa onu, yoksa `secure_token(32)` üretir),
    `session_attach(res, sid, secret)`, `session_set/get/destroy`.
    Depo in-memory `_wings_sessions` global'i (auto-persist yazımları
    kalıcılaştırır); süreç ömürlü — kalıcı veri DB'ye.
  - ✅ **Yapılandırılabilir CORS:** `cors(origin, opts)` startup'ta
    `_default_headers`'ı değiştirir (write-once → tüm listen modlarında
    thread-safe, otomatik OPTIONS/preflight 204'ü de kapsar). Spesifik
    origin'de `Vary: Origin`; `credentials:true` →
    `Access-Control-Allow-Credentials` (registry'nin proxy workaround'ına
    neden olan boşluk buydu). methods/headers/expose/max_age opsiyonları.
  - ✅ **Rate-limit middleware:** `rate_limit(max, window_s)` (global) ve
    `rate_limit_route(method, desen, max, window_s)` (rota deseni başına) —
    fixed-window, `use()` zinciri üstünden. Handler içinden
    `limiter_allow/limiter_reset/limiter_retry_after` + `too_many_requests()`
    (giriş kilidi: 10 başarısız / 15 dk / IP, başarıda sıfırla).
    **Anahtar `client_ip(req)` (2026-11-25):** TCP eşi; `X-Real-IP` yalnız eş
    özel/loopback ise ve geçerli IP ise; `X-Forwarded-For` HİÇ okunmaz. Önceden
    XFF'nin ilk değerine koşulsuz güveniyordu (istemci sınırı atlatıyordu),
    başlık yoksa tek global kova vardı. Sayaçlar paylaşılan tabloda
    (`shared_incr`): `listen_pool` işçileri aynı sayımı görüyor — eski kilitsiz
    json tablo pool altında fazla sayıyordu (ölçüldü: 1000 sınırda 1002).
    Kapılar: `tests/wings_istemci_ip.test.tpr`, `tests/wings_rate_limit_smoke.py`.
    Bilinen boşluk: `wings_tls` dinleyicisi `remote_addr` doldurmuyor →
    orada `client_ip` "unknown" (tek kova); dinleyici zaten 127.0.0.1'e bağlı.
  - ✅ **Taşıma paketi (2026-11-25, hamza.tr API'si için):**
    `max_body(bytes)` + `max_body_prefix(önek, bytes)` — aşım Content-Length'ten
    karar verilip GÖVDE OKUNMADAN 413 (önceden bağlantı sessizce kapanıyordu;
    `http_recv_error()` nedeni söylüyor); `security_headers()`; `cors([liste])`
    tam eşleşmeli izinli liste (`Vary: Origin`, cached_get bu kipte önbelleğe
    almaz — aksi hâlde ilk origin sızıyordu, ölçüldü); `static(önek, dizin,
    başlıklar)` mount başına başlık (CSP/CORP/Cache-Control), yalnız GET/HEAD,
    jpg/gif/webp/ico/woff2/pdf/wasm MIME; `save_upload(dosya, dizin, uzantılar)`
    (uzantı beyaz listesi + `detect_content_type` imzası + üretilen ad) ve
    `make_dirs`; standart RFC 7519 `jwt_sign`/`jwt_verify` (golang-jwt ile
    bayt bayt aynı; alg HS256'ya sabit, exp zorunlu, nbf) + `jwt_required` /
    `jwt_optional` bağımlılıkları. Kapılar: `tests/wings_tasima_smoke.py`,
    `tests/wings_jwt_standart.test.tpr`.
  - ✅ **Düzgün kapanış (2026-11-25):** `graceful_shutdown(sn)` + `on_shutdown("fn")`
    — SIGTERM/SIGINT'te `listen`/`listen_pool` kabulü bırakır, süren
    istekleri (en çok `sn`) bitirir, kancaları (DB kapatma) koşar, 0 ile
    çıkar; boşta keep-alive beklenmez. Opt-in: çağrılmazsa SIGTERM eskisi
    gibi öldürür. `listen_evented`/`listen_async`/`wings_tls` kapsamda değil.
    Kapı: `tests/wings_kapanis_smoke.py` (+ set-password/backup tarifi:
    stdin'den parola, `VACUUM INTO ?`).
  - ✅ **Alpine Docker (2026-11-25):** `examples/docker/Dockerfile.alpine` —
    derleyici musl üzerinde kurulup uygulama orada AOT derleniyor (glibc'li
    ikili alpine'de açılmaz; statik glibc DNS'i bozar). 21 MB imaj; konteyner
    içinden HTTPS + SMTP TLS doğrulaması + kendinden imzalı ret ölçüldü,
    `graceful_shutdown` ile `docker stop` 0,1 sn. CI'da değil.
  - ✅ **JWT guard:** `jwt_guard(secret)` — `wings_jwt` paketiyle birebir
    wire-interop (HS256, base64url segmentler, imza=base64url(hex MAC));
    doğrulama `_wings_jwt_verify` (çifte-HMAC imza karşılaştırma + exp).
    Geçerli token → `req["jwt"]` claims; yoksa/bozuk/expired → 401.
    `jwt_public(path)` muafiyeti: tam eşleşme veya sondaki-`*` prefix
    (`/items/*`); healthz/metrics/docs/openapi.json varsayılan muaf.
  - ✅ **html()/render():** `html(body)` text/html `_raw` yanıtı;
    `render(tpl, vars)` `{{key}}` ikamesi (t-string tek-ifade, render
    "şablon+dict" durumunu kapatır).
  - ✅ **Tipli path param:** `param`/`param_int`/`param_bool` — query
    helper'larının `req["params"]` aynası.
  - ✅ **ETag → 304:** `cached_get` cache doldururken gövdeden güçlü ETag
    üretir (`"sha256[:16]"`), header'a enjekte edip wire'a pinler
    (`_wings_cache_etags` paralel dizisi); cache hit'te `If-None-Match`
    eşleşirse boş 304 döner. Canlı: doğru etag → 304, yanlış → 200.
  - ✅ **gzip yanıt sıkıştırma:** yeni runtime builtin **`gzip_compress(s)`**
    — `runtime/tulpar_gzip.cpp` **ağaç-içi DEFLATE** (sabit Huffman +
    greedy LZ77 32K pencere + CRC-32, RFC 1951/1952). Bilinçli karar:
    zlib/miniz bağımlılığı YOK — AOT kullanıcı binary'leri self-contained
    kalır (miniz vendorlaması güvenlik sınıflandırıcısına takıldı; in-tree
    yazım hem o endişeyi hem -lz link zorunluluğunu çözdü). 5 noktada
    bağlandı (runtime `aot_gzip_compress`+`_ptr`, llvm hpp/cpp, typeinfer,
    lsp). Wings tarafı `enable_gzip(min_bytes)`: Accept-Encoding: gzip +
    gövde ≥ eşik → `Content-Encoding: gzip` + `Vary`; `cached_get` hariç
    (pinli wire tüm istemcilere ortak); büyümeyen çıktıda düz gönderim.
    **Doğrulama:** Python `gzip.decompress` + `curl --compressed` (CRC
    denetimli) ile **byte-exact** — UTF-8 metin (16.4 KB → 274 B, %1.7),
    tam bayt-aralığı + rastgele + run'lı 19 KB ikili girdi.
  - ✅ **OpenAPI tamamlama:** `response_model` şeması artık 200 yanıt
    gövdesini belgeler; `jwt_guard`/`docs_security("bearer")` →
    `components.securitySchemes.bearerAuth` + global `security` (Swagger
    Authorize butonu).
  - ✅ **Yan düzeltme:** `_wings_filter_obj` artık `_headers`'ı koruyor —
    önceden response_model, Set-Cookie/Location başlıklarını düşürüyordu.
  - **Testler:** `tests/wings_features.test.tpr` **13/13**;
    `examples/wings_features_api.tpr` (COMPILE_ONLY_TESTS + $compileOnly'ye
    eklendi) canlı curl ile uçtan uca: session visits 1→2, tamper→401,
    JWT 401/200, ETag 304, gzip byte-exact, rate-limit 429. Regresyon:
    tüm örnekler + 33 focused suite yeşil. → [[Wings]]

- **Global dict key-persist + temiz cevap gövdesi + 3 örnek uygulama + Wings
  Öğreticisi (2026-06-23):**
  - ✅ **Global obje key-write artık istekler arası kalıcı (runtime fix):**
    `_tokens[token] = uid` gibi bir **global json nesnesine key yazımı**
    `arena_restore` sonrası bozuluyordu — değer (write-barrier ile codegen'de)
    kalıcılaşıyor ama **key string'i** `vm_object_set`'te per-request arena'da
    ayrılıp reclaim ediliyordu → dangling key, sonraki istekte key adı çöpe
    dönüyor (`{"k":42}` → `{"obj":42}`). `src/vm/runtime_bindings.cpp` →
    `vm_object_set`: codegen değer-barrier'ının runtime ikizi — container kalıcı
    ve key transient ise key `aot_persist_string_obj` ile malloc'a kopyalanır;
    request-scoped objeler (params/cookies/json) `obj_transient=1` olduğundan
    sıcak yol dokunulmaz/bedava. **Etki:** global dict artık gerçek bir
    in-memory session/token/cache tablosu (auth akışı bunsuz çöküyordu). Array
    `push` zaten kalıcıydı; artık dict de simetrik. Minimal izole test + 3
    örnekte canlı curl + tam `build.sh test` yeşil ile doğrulandı.
  - ✅ **Cevap gövdesinden envelope meta-anahtarları ayıklandı:** `created(x)`
    artık `{"id":1}` (`201` status satırıyla) döndürüyor — eskiden gövdeye
    `_status:201` sızıyordu. `aot_wings_build_response` zarfı (`status`/`_raw`/
    `_content_type`) yine okuyor ama JSON gövdeyi `aot_wings_strip_meta` ile
    serialize ediyor: `_status`/`_stream`/`_raw`/`_content_type` atılır. Meta
    yoksa (sıradan `ok(data)`) **sıfır kopya** — sığ kopya yalnızca meta varken,
    arena-tracked. Cookbook'un gösterdiği temiz çıktıyla artık birebir uyumlu.
  - ✅ **3 tam örnek uygulama (`examples/`, baştan sona Türkçe yorumlu, hepsi
    derlenip canlı curl ile doğrulandı):** `wings_todo_api.tpr` (REST CRUD +
    `:id` param + `req.json` + `body_schema` 422 + `query_int/bool` filtre +
    otomatik /docs), `wings_auth_api.tpr` (login→token→korumalı uçlar:
    `depends`/`dep` DI, `group("/api",…)`, `response_model` ile password gizleme,
    401/403/422 + logout token-invalidation), `wings_notes_db.tpr` (SQLite
    kalıcılık: `db_open/db_execute/db_query/db_last_insert_id`, `sql_str` ile
    tek-tırnak escape/enjeksiyon önleme, restart-sonrası veri kalıcı). Üçü de
    `COMPILE_ONLY_TESTS` (build.sh) + `$compileOnly` (run_tests.ps1) listelerine
    eklendi. → [[Wings]]
  - ✅ **Wings Öğreticisi (doc sitesi, EN+TR):** `ecosystem/wings-tutorial` —
    üç örneği ilerlemeli bir öğrenme yolu olarak işleyen rehberli walkthrough
    (REST → auth/DI → SQLite). Sidebar'a HTTP Server'dan sonra eklendi; astro
    build temiz (72 sayfa). → [[Wings]]
- **Static root-mount + cookbook doğrulaması (2026-06-22):**
  - ✅ **`static("/", "./public")` artık çalışıyor** — `_wings_static_try`'da
    dir+rel birleştirmesi tam bir `/` ayracı garantiliyor (prefix `/` iken
    `"./public" + "index.html"` → bozuk `"./publicindex.html"` oluyordu).
    Ayrıca dizin-tarzı istek (mount kökü veya sonu `/`) `index.html` sunuyor →
    SPA kökten servis edilebiliyor. `/static` prefix formu da aynen çalışıyor
    (canlı curl ile doğrulandı). → [[Wings]]
  - ✅ **Wings Cookbook (12 tarif, EN+TR)** — her tarif derlenip canlı sunucuya
    curl ile doğrulandı; özel yanıtlar `_raw`/`_content_type` envelope'u ya da
    `wings_current_fd()` + `{_stream:1}` deseni kullanıyor (handler'dan ham
    `http_create_response` döndürmek dispatcher tarafından JSON'a sarılır).
    → [[Wings]]
- **Wings ergonomi turu (2026-06-16) — "az satır" API yazımı:**
  - ✅ **Response helper'ları** (`lib/wings.tpr`): `ok()`, `created()` (201),
    `no_content()` (204), `bad_request()` (400), `unauthorized()` (401),
    `forbidden()` (403), `not_found()` (404), `conflict()` (409),
    `server_error()` (500), `text()`, `with_status()`. Handler `{"_status":N}`
    envelope'unu elle yazmak yerine niyeti ifade ediyor.
  - ✅ **Otomatik JSON body parse:** dispatcher `_request["json"]`'ı handler'dan
    önce dolduruyor (gövde JSON ise) — `fromJson(_request["body"])` boilerplate'i
    kalktı. `serve(port)` = `listen(port)` aliası.
  - ✅ **`persist(value)` builtin'i** (`aot_persist`, runtime_bindings.cpp) — bir
    değeri kalıcı (malloc, `arena_allocated=0`, ARC) belleğe **recursive derin
    kopyalar**, böylece istek-handler'ında üretilen veri uzun-ömürlü bir global'e
    güvenle konabilir: `push(_users, persist(u))`. Bu olmadan per-request
    `arena_restore` objeyi geri alıp global'i dangling pointer'a düşürüyor →
    sonraki istekte **segfault** (in-memory CRUD'un klasik footgun'u). `clone`
    builtin'i aynalanarak codegen'e bağlandı. **ASan ile kanıtlandı:** gerçek
    POST×2→GET arena-reset senaryosu altında 0 hata; `tests/persist.test.tpr`
    4/4 (derin-kopya bağımsızlığı dahil). `persist()` artık explicit araç olarak
    kalıyor; gündelik kod için aşağıdaki **auto-persist** onu gereksizleştirdi.
  - ✅ **Görünmez auto-persist (2026-06-17) — write-barrier (codegen):** istek
    verisi bir **global'e** yazıldığında (`push(_users, u)`, `_users[i]["name"]=v`,
    `_g = v`) derleyici RHS'i otomatik `aot_persist`'ler — manuel `persist()`
    gerekmez. `src/aot/llvm_backend.cpp`: yeni `is_global_var()` (scope'ta yoksa
    + `LLVMGetNamedGlobal` varsa global) + `lvalue_root_name()` (atama hedefinin
    kök identifier'ı, `_users[i]["k"]`→`_users`); push/index-set/var-assign
    codegen'ine barrier enjekte edildi. **Yalnızca global-köklü yazımlar**
    persist'lenir → response objeleri / scratch dizileri (yerel) dokunulmaz,
    sıcak yol bedava ve sızıntısız; skaler global'ler de no-op (`aot_persist`
    scalar passthrough). Bilinen boşluk: global elemanını yerele alias'layıp
    yazmak (`let x=g[i]; x[k]=v`) barrier'ı atlar — o durumda `persist()` hâlâ
    var. `examples/demo_users_api.tpr` ve `tests/compare_wings_users_api.tpr`
    artık `persist()`'siz; canlı CRUD (PUT→DELETE→sonraki-GET) bozulmasız.
    `tests/autopersist.test.tpr` 4/4 (arena_save/restore döngüsüyle barrier'ı
    doğrudan sınar). Tüm örnekler + 24 focused suite yeşil.
  - ✅ **Şema doğrulama + otomatik /docs (2026-06-17) — FastAPI paritesi
    (lib/wings.tpr):**
    - **`body_schema(schema)`** route'a JSON-gövde şeması iliştirir
      (`{"name":"str","age?":"int"}` — `?` opsiyonel; tipler str/int/float/num/
      bool/array/object/json/any). Dispatcher handler'dan ÖNCE doğrular; uymazsa
      **otomatik 422** + tüm hatalı alanları tek seferde döner
      (`{"error":"validation failed","fields":{...}}`) — geçersiz gövde user
      koduna hiç girmez. `{"name":123}` → `422 "expected str, got int"` (tam da
      kıyaslamada Wings'in tek kaybettiği nokta, artık kapandı). Saf Tulpar,
      C değişikliği yok (`typeof`+`keys`). `tests/validation.test.tpr` 5/5.
    - ✅ **Zengin obje-spec kısıtları (2026-06-22, commit 0d268c7):** alan-bazlı
      kısıtlar — str `min`/`max` + `regex`, sayı `min`/`max`, dizi `items` (öğe
      tipi) + `minItems`/`maxItems`, iç içe `{"type":"object","schema":{…}}`
      (dotted-path hata anahtarı), opsiyonel-ama-kısıtlı alanlar (`age?`; mevcutsa
      yine doğrulanır), yanlış tip kısıtları atlar. Saf Tulpar (`_wings_validate`/
      `_wings_type_ok`). `tests/validation.test.tpr` artık **12/12**.
    - ✅ **Global middleware zinciri — `use()` (2026-06-22):** framework
      paritesi turu (Express/Gin/FastAPI kıyası) ilk adımı. `use("mw_name")`
      middleware'i isimle kaydeder; `_wings_dispatch_cached` başında (tek dispatch
      noktası → `listen`/`listen_pool`/`listen_async` hepsi) sırayla çalışır.
      Middleware `func mw(req)`: `_status`'lı response dict (örn. `unauthorized()`)
      → kısa-devre; `{}` → devam; `req`'i mutate edebilir (`req["user"]=…`).
      Boş zincir = sıfır per-request maliyet. Saf Tulpar, C değişikliği yok
      (`call(name, req)` by-name dispatch'i kullanır). Canlı doğrulandı:
      token yok→401, token var→200 + `req.user` handler'a yansıyor
      (`examples/wings_middleware_test.tpr`). Kalan paritesi boşlukları: route
      grupları/prefix (🔴 sıradaki), static servis, multipart/upload, param
      tip-coercion, DI.
    - ✅ **Route grupları / prefix — `group()` (2026-06-22):** framework
      paritesi turu 2. adım (Express Router / Gin RouterGroup / FastAPI APIRouter
      karşılığı). `group("/api/v1", "register_fn")` — `register_fn`'in kaydettiği
      tüm route path'leri `prefix` ile öneklenir; çağrı sonrası prefix restore
      edilir, böylece gruplar **nest** eder. `get/post/put/del/cached_get` artık
      `_route_prefix + path` ile kayıt yapar (boş prefix = değişiklik yok). Saf
      Tulpar (`call(register_fn, 0)` by-name). Canlı doğrulandı: `/api/v1/users`
      200 + path param, grup-dışı `/health` 200, prefix'siz `/users` 404
      (`examples/wings_groups_test.tpr`). Kalan paritesi boşlukları: static servis,
      multipart/upload, param tip-coercion, DI, response-model.
    - ✅ **Static dosya servisi — `static()` (2026-06-22):** framework
      paritesi turu 3. adım (Express `static` / Gin `Static` / FastAPI
      `StaticFiles`). `static("/static", "./public")` bir dizini URL prefix'i
      altında sunar. **404-fallback** mimarisi: `_wings_build_404` başına tek
      `_wings_static_try` enjeksiyonu (3 serve modunu da kaplar) → gerçek
      route'lar her zaman önce, static catch-all. Path-traversal (`..`) reddi;
      text asset'lere (html/css/js/json/svg/txt) doğru Content-Type, gerisi
      octet-stream. Saf Tulpar (`read_file` + `http_create_response`). Canlı
      doğrulandı: css/html 200 + doğru CT, eksik dosya 404, `/static/../secret`
      404 (sızmadı), gerçek route kazanır (`examples/wings_static/`). Binary
      asset (PNG, gömülü-NUL) byte-exact round-trip eder — `read_file`/
      `http_create_response` length-tracked (strlen değil), ampirik doğrulandı.
      Kalan paritesi: multipart/upload, param tip-coercion, DI, response-model.
    - ✅ **Tipli query-param erişimi — `query`/`query_int`/`query_bool` (2026-06-22):**
      framework paritesi turu 4. adım (FastAPI tipli query parametrelerine yakın).
      `req["query"]` ham string tutar; bu helper'lar varsayılan-fallback ile coerce
      eder — `int page = query_int(req,"page",1)`, `bool desc = query_bool(req,"desc",false)`.
      Eksik-key güvenliği `_wings_has_key`, sayısal coercion `toInt` (bozuk/boşta 0).
      Saf Tulpar. Canlı doğrulandı: varsayılanlar, `?page=3&limit=50&sort=name`,
      `?desc=true`/`?desc=0`, `?page=abc`→0 (`examples/wings_query_test.tpr`).
    - ✅ **Response model / çıktı şekillendirme — `response_model` (2026-06-22):**
      framework paritesi turu 5. adım (FastAPI `response_model`). `body_schema`'nın
      simetriği: route'a şema iliştirir, BAŞARILI handler çıktısını yalnız bildirilen
      alanlara filtreler → password/`_internal` gibi sırlar serileştirmeden önce
      düşer (handler tüm satırı dönebilir, sızma yok). Yalnız bilinen kontrol
      key'leri (`_status`/`_raw`/`_content_type`/`_stream`) korunur; hatalar (>=400)
      filtreyi bypass eder (`{error:...}` sıyrılmaz). Obje + obje-dizisi destekli.
      Saf Tulpar (`typeof`/`keys`/`_wings_has_key`). Canlı doğrulandı: tekil obje
      (password+`_internal` düştü), array (eleman-bazlı), `created` 201 `_status`
      korundu, hata bypass (`examples/wings_response_model_test.tpr`). **Not:**
      ilk sürümde "tüm `_`-önekli key'leri koru" kuralı `_internal`'ı sızdırıyordu;
      doğrulama aşamasında yakalandı, kontrol-key whitelist'ine çevrildi.
    - ✅ **Multipart/form-data + dosya yükleme (2026-06-22):** framework
      paritesi turu 6. adım (Express multer / Gin `c.FormFile` / FastAPI
      `UploadFile`) — **bu oturumda C gerektiren tek özellik.** Yeni native builtin
      `parse_multipart(body, content_type)` → `{fields, files}`; C parser
      `runtime_bindings.cpp`'de (binary-safe `aot_memfind`, boundary/part/header
      ayrıştırma, length-tracked arena string'ler). AOT'a `aot_split_ptr` deseninde
      2-arg pointer-ABI builtin olarak bağlandı: `llvm_backend.hpp` field +
      `llvm_backend.cpp` decl & dispatch + `builtins.cpp` (LSP). Wings
      sarmalayıcıları (`lib/wings.tpr`): `form(req,name,fb)` text alanı,
      `uploaded_files(req)` → `[{name,filename,content_type,data,size}]` (data ham
      byte). **Her iki target** (tulpar + tulpar_runtime) + repo-kökü
      `libtulpar_runtime.a` kopyalandı. Canlı doğrulandı: text alan (UTF-8) + text
      ve PNG dosya **byte-exact** kaydedildi; 52/52 örnek + 12/12 validation temiz
      (`examples/wings_upload_test.tpr`). Kalan tek paritesi boşluğu: DI (`Depends`).
    - ✅ **Küçük cila turu (2026-06-22):** (1) **Wings banner tutarlılığı** —
      tüm serve modları ortak `_wings_print_banner(port, suffix)` helper'ını
      çağırıyor (renkli kutu + route tablosu her modda aynı, mod Server satırında,
      sürüm o gün v3.1; bugün banner `Tulpar Wings v3.6`). (2) **Wings TLS yük testi** (OpenSSL 3.5.5) — 1000 istek/50
      paralel → 0 hata ~663 req/s, keep-alive ~1.5ms, stabil. (3) **DB
      per-connection `cache_size`** — `db_apply_pragmas` her bağlantıya
      `PRAGMA cache_size=-2048` (2 MiB, `TULPAR_DB_CACHE_KB` ile tunable) → pool'da
      RSS sınırlama. (4) **DB prepared-statement cache** — `db_query` thread-local,
      bağlantı-başına bounded (64, FIFO) cache; aynı SQL `sqlite3_reset` ile yeniden
      kullanılır; `prepare_v2` şema-değişiminde auto-reprepare; `db_close` →
      `sqlite3_close_v2` + cache finalize. Hepsi canlı doğrulandı, 12/12 validation
      + tüm örnekler temiz.
    - ✅ **Dependency injection — `depends`/`dep` (2026-06-22):** framework
      paritesi turu son adımı (FastAPI `Depends`). `depends("fn")` route'a bir
      bağımlılık-fonksiyon adı iliştirir; handler'dan önce her bağımlılık `req` ile
      çağrılır, dönüş değeri enjekte edilir, handler `dep("name")` ile okur. Bir
      bağımlılık response dict (`_status`) dönerse kısa-devre (per-route auth/guard;
      sayaç/işleyiş middleware ile aynı). Çözülen değerler **thread-local**
      `_wings_deps`'te tutulur — `global_needs_tls` whitelist'ine eklendi (C, tek
      satır) → `_request` gibi listen_pool worker'ları arasında izole. Saf Tulpar
      (`call`/`typeof`). Canlı doğrulandı: token yok→dep 401 kısa-devre, token var→2
      bağımlılık (user+config) enjekte; **listen_pool 20/20 paralel istek doğru**
      (TLS izolasyonu). 53/53 örnek + 12/12 validation temiz (`examples/wings_di_test.tpr`).
      **Bununla framework paritesi turu tamamlandı** — Express/Gin/FastAPI'ye karşı
      kapatılabilir tüm boşluklar kapandı (middleware, route grupları, static,
      query-param, response-model, multipart/upload, DI).
    - ✅ **HTTP fiilleri `patch`/`head`/`options` (2026-06-25, v3.3.0):**
      `get`/`post`/`put`/`del` yanına eklendi (saf Tulpar, `lib/wings.tpr`).
      Dispatcher (`wings_find_route`) method string'ini generic memcmp ile
      eşleştirdiği için yeni fiiller doğrudan çalışır. iurl PATCH yerine PUT
      kullanmak zorunda kalmıştı — artık gerek yok. `tests/wings_verbs.test.tpr`
      4/4 (patch+param, method ayrımı, head/options eşleşme, yanlış-eşleşme yok).

- ✅ **`hmac_sha256(key, msg)` + ilk registry paketi `wings_jwt` (2026-06-29, v3.5.0) — güvenlik & ekosistem.**
  - **Yeni runtime primitifi `hmac_sha256(key: str, msg: str) -> str`** —
    anahtarlı MAC (HMAC-SHA256, RFC 2104), 64-karakter hex. Ağaç-içi SHA-256
    üstüne (OpenSSL yok); PBKDF2'yi besleyen mevcut C `hmac_sha256()` helper'ı
    .tpr koduna açıldı. İmzalı çerez / webhook imzası / JWT-tarzı token yapı taşı.
    5 noktada bağlandı (runtime `aot_hmac_sha256`+`_ptr`, llvm_backend hpp/cpp
    dispatch, typeinfer, lsp). **RFC 4231 test vektörleriyle doğrulandı**
    (Jefe/what-do-ya-want → tam eşleşme). 32 focused suite + 32 örnek regresyon temiz.
  - **İlk gerçek registry paketi: `wings_jwt`** (`packages/wings_jwt/`, saf Tulpar,
    sıfır bağımlılık) — HS256 imzalı oturum token'ları: `sign`/`sign_ttl`/`verify`/
    `decode`/`from_header`. base64url JSON segmentleri + `hmac_sha256` imza. Token
    Tulpar-native varyant (imza = base64url(hex MAC); RFC-7519 wire-interop roadmap'te,
    raw-bytes base64 yolu gerekir — README'de dürüstçe belgelendi). `wings_jwt.test.tpr`
    8/8 (round-trip, yanlış-secret, payload-tamper, malformed, exp/iat, decode,
    bearer-header), örnek wings app derleniyor, `tulpar pkg publish --dry-run`
    bundle'ı doğruluyor.
  - ✅ **Canlı yayınlandı (2026-07-04):** `POST /v1/publish` (owner
    `PUBLISH_TOKEN` ile) → `wings_jwt@0.1.0` registry'ye yüklendi (HTTP 201,
    sha256 doğrulandı), ardından `POST /v1/admin/packages/wings_jwt/approve`
    ile `approved=1` yapıldı (yeni publish'ler Faz D onay modelinde
    `approved=0` gizli geliyor — owner onayı şart). `GET /v1/packages/wings_jwt`
    artık `{"latest":"0.1.0",...}` dönüyor; `tulpar pkg add wings_jwt` ile
    kurulabilir.
  - **Docs:** `stdlib/builtins.mdx`'e Kriptografi & güvenlik bölümü (EN+TR). → [[tulpar-v330-security-apis]]

- ✅ **`secure_token(n)` — kriptografik rastgelelik (2026-06-26, v3.4.0) — güvenlik.**
  `randint`/`random` kriptografik DEĞİL (`rand()`, `srand(time())` ile tohumlanmış,
  tahmin edilebilir) — oturum token'ı/tuz gibi güvenlik değerleri için kullanılmamalı.
  `secure_token(n: int) -> str`, `std::random_device` (OS CSPRNG / `/dev/urandom`)
  ile rejection-sampling'li (modulo bias yok) n karakterlik base62 token üretir.
  5 noktada bağlandı (runtime `aot_secure_token`+`_ptr`, llvm_backend hpp/cpp,
  typeinfer, lsp). iurl `_rand_str` artık buna delege ediyor → öngörülebilir-token
  oturum-kaçırma açığı kapatıldı.

- ✅ **Parametreli SQL + şifre KDF (2026-06-25, v3.3.0) — güvenlik.** iurl gibi
  web/DB uygulamalarının ısırdığı iki gerçek boşluk kapatıldı:
  - **`db_query(db, sql, params)` / `db_execute(db, sql, params)`** — opsiyonel
    bound-params dizisi `?` yer tutucularına `sqlite3_bind_*` ile bağlanır →
    injection-safe, elle quote-escape yok. 2-arg formlar değişmedi (typeinfer'de
    3. param wildcard + "eksik arg serbest" kuralıyla). Codegen `argument_count>=3`
    dalı + yeni `aot_db_{query,execute}_params` runtime fonksiyonları (prepared-
    statement cache yeniden kullanılır, sabit SQL = tek cache girdisi).
  - **`password_hash(pw)` / `password_verify(pw, stored)`** — PBKDF2-HMAC-SHA256
    (100k iter, rastgele 16-byte salt, kendini tanımlayan `pbkdf2_sha256$iters$salt$dk`,
    sabit-zamanlı doğrulama). In-tree SHA-256 üstüne (`sha256_raw` eklendi),
    OpenSSL bağımlılığı yok. Auth'ta bare `sha256` yerine bu kullanılmalı.
  - `tests/db_params.test.tpr` 3/3, `tests/password_kdf.test.tpr` 3/3,
    `examples/40_db_params_password.tpr`; 52/52 örnek regresyon temiz.
    - ✅ **Yan-buluş: codegen verify hatası kapatıldı (2026-06-22):** karşılaştırma-
      yoğun validation, eski bir LLVM-18 O3/InstCombine miscompile'ını yüzeye
      çıkardı — `foldOpIntoPhi` karşılaştırma fast-path merge'inde geçersiz
      `phi i1` üretiyordu ("Global module verification failed"). `llvm_backend_optimize`
      artık O3 öncesi modülü `LLVMCloneModule` ile snapshot'lar; optimize sonrası
      `LLVMVerifyModule` başarısızsa temiz snapshot'a düşer → ISel'e asla geçersiz
      IR gitmez (tetiklenen modül o derleme için O3 kaybeder; nadir). 47/47 örnek
      + 12/12 validation temiz.
    - **Otomatik `/docs` + `/openapi.json`:** `listen()` artık Swagger UI'yı
      (`/docs`) ve OpenAPI 3.0 belgesini (`/openapi.json`) otomatik kaydeder
      (opt-out: `TULPAR_WINGS_NODOCS=1`). Belge route'lardan türer; `:id` path
      param'ları `{id}`'ye + parametre nesnesine, `body_schema` requestBody +
      422 yanıtına dönüşür. `docs_info(title, version)` başlığı/sürümü ayarlar.
  - ✅ **Zengin erişim logu (timestamp + latency + size) + banner (2026-06-18, UI):**
    Wings access log'u artık `  [HH:MM:SS] <method> <status> <path>  → <latency>  - <size>`
    formatında ve tamamen renkli — timestamp dim, method'a göre (GET yeşil, POST
    sarı, PUT mavi, DELETE kırmızı, PATCH magenta, HEAD cyan, OPTIONS dim) +
    **status sınıfına göre** (2xx yeşil, 3xx cyan, 4xx sarı, 5xx kırmızı), **latency
    eşiğe göre** (<50ms yeşil, <500ms sarı, ≥500ms kırmızı), size dim. Method 7
    sütuna padlenip status'ler hizalanıyor
    (`_wings_log_request(method, path, status, ms, bytes)`). Yardımcılar:
    `_wings_now_hms` (UTC ISO-8601'den `substring(...,11,19)`), `_wings_fmt_ms`
    (**adaptif**: <1ms ise mikrosaniye `34µs` — AOT sunucunun hızı 0.0ms'ye
    çökmeden görünür, üstü `12.4ms`; tenths `mod()`/`toInt(round(...))` ile, çünkü
    Tulpar'da `/` float operandla float bölme yapıyor ve `%` operatörü yok),
    `_wings_fmt_bytes` (B/KB/MB), `_wings_latency_color`, `_wings_method_color`,
    `_wings_status_color`. Latency serve loop'unda `clock_ms()` ile dispatch
    etrafında, size `length(response)` ile ölçülüyor. Status handler'dan sonra
    bilindiği için `_wings_dispatch_cached` her return'de `_wings_last_status`'u
    yazıyor, log serve loop'unda response belirlendikten SONRA basılıyor
    (matched→dispatch status, 404→404, OPTIONS→204) — 3 serve loop'unda da. Canlı
    ölçüm: GET 34µs/5µs/4µs, POST 9µs, 404 4µs, 500 18µs (sub-10µs dispatch).
    Başlangıç banner'ı
    (kutu cyan, başlık bold, route method'ları renkli + handler dim, Server URL
    bold yeşil, Ctrl+C dim). `_wings_c(code, text)` SGR sarmalayıcısı; **NO_COLOR**
    env'i renkleri kapatıyor (`_wings_color`, config'te snapshot —
    pipe/redirect'te temiz çıktı). Dil tarafı: lexer + t-string parser'a
    `\e`→ESC (27) escape'i eklendi. Not: `lib/*.tpr` (gömülü stdlib) değişince
    `./build.sh clean` gerekir — WSL'de incremental build embedded'ı stale
    bırakabiliyor.
  - ✅ **Varsayılan parametre + markalı port (2026-06-18):**
    - **Default-arg desteği (dil, codegen+typeinfer):** bir fonksiyon
      bildirdiğinden az arg ile çağrılınca eksik trailing slot'lar derleyicide
      box'lı 0 ile padlenir (`src/aot/llvm_backend.cpp` typed-call yolu); eskiden
      LLVM modül doğrulaması "Incorrect number of arguments" ile patlıyordu.
      typeinfer artık yalnızca **fazla** arg'da hata verir (eksik → izinli).
      `tests/defaultargs.test.tpr` 3/3.
    - **`serve()` markalı varsayılan port:** port'suz `serve()`/`listen()`
      (arg 0'a padleniyor) → **8484** (`_WINGS_DEFAULT_PORT`; ASCII 'T'=84,
      ikili `01010100`, "Tulpar portu"). `_wings_bind(port)`: port≤0 ise 8484'ten
      başlayıp 20 porta kadar **otomatik +1** (boştakini bağlar, banner gerçek
      port'u gösterir); port>0 ise tek dener, doluysa `_wings_bind_failed` ile
      **kullanıcıyı bilgilendirir** (sessizce kaydırmaz). Tüm 4 listen varyantı
      ortak yardımcı mesajı kullanıyor.
    - **`socket_server`'dan `SO_REUSEPORT` kaldırıldı** (`runtime_bindings.cpp`):
      varlığında iki bağımsız süreç aynı portu paylaşıp bind "fail" etmiyordu →
      fallback/bilgilendirme tetiklenmiyordu. `listen_pool` tek fd'yi worker'lara
      `accept()` ettirdiği için re-bind yok, REUSEPORT'a ihtiyaç yok;
      `SO_REUSEADDR` (hızlı restart) kalıyor.
    - Doğrulandı: `serve()`→8484; 8484 doluyken `serve()`→8485; `serve(8484)`
      doluyken bilgilendirir; `serve(8080)` (Windows Express dolu) bilgilendirir.
      `examples/demo_users_api.tpr` + `tests/compare_wings_users_api.tpr` artık
      `serve()` kullanıyor (port çakışması olmadan çalışır).
  - 📊 **Benchmark — Wings vs FastAPI (2026-06-17, `benchmarks/`):** aynı CRUD;
    `wings_vs_fastapi.py` (dep'siz çoklu-proses load client — native wrk/hey
    yokluğunda RPS yumuşak tavan, latency gerçek sinyal). Sonuç: Wings p50
    **0.33 ms** vs FastAPI **28 ms** (~85× düşük; Wings işlem ~10 µs, gerisi
    serial kuyruk); idle RSS **6.7 MB** vs 51 MB; binary **2.1 MB** tek dosya vs
    Python runtime. RPS ~3000 (Wings serial `serve()` tavanı) vs ~2250 — ikisi de
    client-bound. Benchmark **istek-başına ~2.6 KB bellek sızıntısı** ortaya
    çıkardı (RSS sınırsız büyüyordu) — aynı gün **per-request malloc region +
    runtime write-barrier ile çözüldü** (RSS artık düz; ASan temiz). Detay →
    Açık eksikler / Runtime + codegen.
  - 📊 **Stres testi — maksimum yük & latency (2026-06-18, `benchmarks/`):**
    çok-thread'li C load generator (`loadtest.c`, 1µs histogram, keep-alive +
    Connection:close modları) + `run_stress.sh`. 14 CPU'da tepe değerler:
    `serve` (varsayılan, tek bağlantı) **4.2k RPS** / p50 230µs;
    `listen_pool` (14 worker) çekirdek sayısına **lineer** ölçekleniyor → tepe
    **~39.8k RPS** / p50 360µs (CPU-bound handler'larda en iyi, en sıkı p99);
    `listen_evented` (tek thread, poll-multiplexed) hafif handler'da **57.8k
    RPS** (en yüksek ham RPS). Tüm modlar 200+ eşzamanlı bağlantı ve 500k+ istek
    altında **6.9–8.4 MB RSS'te düz**, `err=0`. **Kritik bulgu+düzeltme:** close
    modu **arena-checkpoint tükenmesi** sızıntısını ortaya çıkardı — pool RSS
    9.1 GB'a fırladı. Kök neden: 32-slot checkpoint stack'i (`arena_restore`
    checkpoint'i koruyor, `top=idx+1`), pool/evented kalıcı thread'de bağlantı/
    istek başına `arena_save` yapıp serbest bırakmıyor → 32'den sonra
    `arena_save` -1 döndürüp tüm reset'ler no-op oluyordu. Çözüm: yeni runtime
    primitifi **`arena_drop(handle)`** (rewind + checkpoint'i POP eder,
    `arena_save`'in scope-çıkış eşi) — `_wings_serve_connection`/
    `_wings_serve_one_request` çıkışta drop ediyor; `listen_evented` ayrıca her
    poll tick'ini arena scope'una alıp kalıcı `fds` dizisini **yerinde**
    (clear+refill) güncelliyor. Sonrası: pool 481k istekte **8.4 MB düz**,
    evented 293k istekte **6.9 MB düz**. **DB-bağlı test** (`stress_db_server.tpr`,
    SQLite 1000 satır, global paylaşımlı handle — `orm`'in deseni): read-by-PK
    pool **23.8k** / evented **29–32k RPS**, write rollback **8.8k** → **WAL
    20.4k** (2.3×). Asıl darboğaz **HTTP değil, SQLite paylaşımlı-handle
    serileştirmesi** (THREADSAFE serialized mutex): read'ler pool worker'larıyla
    ölçeklenmiyor, hatta tek-thread evented mutex çekişmesi olmadığı için pool'u
    geçiyor. Detay → `benchmarks/WINGS_STRESS.md`.
  - ✅ **DB varsayılanları + `db_last_insert_id`/`db_error` signature fix
    (2026-06-18):** `db_open` artık server-dostu varsayılanlar uyguluyor —
    `busy_timeout=5000` (SQLITE_BUSY yerine bekle-tekrar dene) + dosya-tabanlı
    DB'lerde **WAL + synchronous=NORMAL** (write throughput stres testinde
    **8.8k → 20.4k RPS / 2.3×**, artık env'siz varsayılan; `:memory:` atlanır,
    `TULPAR_DB_NO_WAL=1` ile opt-out). `db_close`'da WAL dosyaları temizleniyor.
    Ayrıca `db_last_insert_id` ve `db_error` codegen'de `db_open_type` (ptr) ile
    deklare ediliyordu ama runtime impl'leri VMValue-by-value — çağrı by-value
    geçtiği için LLVM **module verification** her DB programında uyarı basıyordu;
    by-value tipiyle deklare edilerek düzeltildi (çıktı zaten doğruydu, artık
    temiz). Detay → `benchmarks/WINGS_STRESS.md`.
  - ✅ **Thread/bağlantı-başına DB handle — paralel read (2026-06-18,
    `runtime_bindings.cpp`):** stres testinin bulduğu asıl darboğaz —
    tek paylaşımlı `sqlite3*` handle'ının SQLite serialized-mutex'inden
    geçip pool worker'larıyla ölçeklenmemesi — kapatıldı. **DB handle artık
    ham pointer değil, 1-tabanlı bir `DbConn` descriptor index'i** (kullanıcı
    API'si değişmedi, hâlâ int64). Dosya-tabanlı DB'lerde **her thread kendi
    `sqlite3` bağlantısını lazily açıyor** (`db_resolve` + `thread_local`
    bağlantı cache'i) → WAL altında çok okuyucu paralel ilerliyor.
    `:memory:`/temp DB'ler **tek paylaşımlı bağlantıda** kalıyor (bağımsız
    bağlantı diğerinin in-memory DB'sini göremez — serialized, tarihsel
    davranış). `db_last_insert_id` çağıran thread'in bağlantısına çözülüyor
    (handler içinde INSERT ile aynı thread → doğru rowid). `db_close`
    idempotent + `closed` bayrağı: tüm per-thread bağlantıları kapatır,
    sonrası `db_resolve` null döner (stale pointer kullanılmaz). **Ölçülen
    kazanım:** read-by-PK pool throughput **23.8k → 35.1k RPS (+~47%)** —
    paralel okuma artık worker'larla ölçekleniyor, SQLite serialized-mutex
    darboğazı kalktı; per-istek log'unda 14 worker'ın **14 ayrı `sqlite3`
    bağlantısı** açtığı ([dbopen] tid/db farklı) ve db_query'nin asla 0-satır
    dönmediği doğrulandı. Kalan küçük fark (evented tek-thread 37.3k) minik
    page-cache okumalarında thread-scheduling overhead'inden — mutex
    çekişmesinden değil. **Bellek düz + ihmal edilebilir:** baseline 9.36 MB →
    14 worker sonrası 9.9 MB, 900 istekte de 9.9 MB (per-bağlantı ~40 KB,
    sızıntı yok). Doğrulandı: smoke (insert/query/last_insert_id/close),
    `examples/13_database.tpr`, `bool_to_int_coerce` 3/3 — hepsi yeşil.
    **İki dev-environment notu:** (1) RSS'i AOT child `/tmp/.tulpar_run`'da ölç
    (`./tulpar` driver'ı LLVM yüzünden ~62 MB gösterir, sunucuyu değil).
    (2) **AOT linker repo kökündeki `libtulpar_runtime.a`'yı önce probe eder** —
    `runtime_bindings.cpp` değişince hem `./tulpar` hem `./libtulpar_runtime.a`
    köke kopyalanmalı, yoksa stale runtime linklenir ve değişiklik test edilmez
    (`build.sh` bunu otomatik yapar; manuel `cmake --build` sonrası elle kopyala).
    Detay → `benchmarks/WINGS_STRESS.md`.
  - ✅ **`toString()` thread-safety fix — pool'daki ~%1.1 sahte 404'ün kök
    nedeni (2026-06-18, `runtime_bindings.cpp`):** `listen_pool`/`listen_async`
    altında handler'ların ~%1.1'i 404 dönüyordu. Uzun teşhisten sonra kök neden
    bulundu: `aot_to_string` (yani `toString()`) **thread_local olmayan**
    `static char aot_string_buffer[1024]` paylaşıyordu. İki worker aynı anda
    `toString()` çağırınca buffer'da yarışıyor, biri diğerinin baytlarını
    eziyordu. Klasik belirti: bir handler'ın `"... id = " + toString(id)` ile
    kurduğu SQL'de **`toString()` boş string dönüyor** (`WHERE id = ` — sayı
    eksik) → 0 satır → handler `not_found()` → sahte 404. Düzeltme tek satır:
    buffer'ı **`thread_local`** yap. Bu, find_route/db_query'den **bağımsızdı**
    (her ikisi de temizdi: `[noroute]=0`, `[zero]=0`; teşhis bunu eledikten
    sonra `toString` kaldı). Doğrulama: fix öncesi pool conc=16/30 ~%1.1 hata
    → fix sonrası **pool conc=16: 107k istek 0 hata, conc=30: 80k 0 hata,
    evented: 149k 0 hata**. Not: aynı dosyadaki `base64_decode_buf`'un lazy-init
    tablosu da non-TLS ama idempotent + cold path (WS accept), zararsız.
  - ✅ **Concurrency audit — `runtime_bindings.cpp`'deki tüm non-TLS shared
    mutable state taraması (2026-06-18):** toString fix'inden sonra tüm
    `static` mutable state sistematik tarandı; iki ek **gerçek** çok-thread bug'ı
    bulunup kapatıldı (her ikisi de `listen_pool`/`listen_async`'i etkiliyordu):
    - **Exception handler context (`eh_main`/`eh_cur`) → `thread_local`:** bunlar
      global'di. Async modeli tek-thread event loop'ta güvenliydi ama bir Wings
      pool/async handler'ı `try`/`throw` kullanırsa **felaket**: worker'lar aynı
      `eh_main.stack[]`/`depth`'i paylaşıp bir thread'in `aot_throw`'u **başka
      thread'in setjmp frame'ine longjmp** ederdi (UB/crash). Stress server
      try/catch kullanmadığı için gizli kalmıştı. TLS yapıldı → her worker kendi
      try-frame stack'ine sahip; async swap hâlâ tek-thread'de çalışır.
      **Doğrulama:** her istekte try/throw/catch yapan pool sunucusu
      **152k istek, 0 hata, sunucu ayakta** (cross-thread longjmp yok).
    - **Dynamic-call cache (`g_call_cache`) → acquire/release atomic publish:**
      lock-free lookup `key`'i okuyup `ptr`'ı kullanıyordu; insert `key`'i en son
      yazıyordu ama **plain store** ile (x86 TSO'da doğru, ama yorumun da kabul
      ettiği gibi **ARM/aarch64'te değil** — proje Apple Silicon + aarch64 CMake
      target'ında çalışıyor). ARM'da lookup `key!=null` görüp **stale `ptr`**
      okuyup yanlış handler'a/crash'e gidebilirdi. `key` `std::atomic<const
      char*>` yapıldı: insert release-store, lookup acquire-load → klen/khash/ptr
      yazımları görünür garanti. x86'da bedava (mov), ARM'da ucuz (ldar/stlr).
    Diğer non-TLS static'ler güvenli doğrulandı: arena/checkpoint/region/
    `js_small_buffer`/`g_wings_current_fd` zaten TLS, `g_call_cache`/`g_db_registry`
    mutex-korumalı, `aot_runtime_init` startup-only. `base64_decode_buf` (cold,
    idempotent) ve `srand`/`rand` (hot-path değil) bilinçli bırakıldı.
    **Regresyon:** 27 focused suite + 30 örnek + async/errors testleri yeşil.
  - ✅ **Aşama 2 — fonksiyon-referans handler'ları + `req` parametresi
    (codegen/dil):**
    - **Fonksiyon adı değer olarak:** bir bare üst-seviye `func` adı codegen'de
      adının string sabitine indiriliyor (`src/aot/llvm_backend.cpp`
      AST_IDENTIFIER fallback'i). Böylece `get("/users", list_users)` çalışıyor
      (dispatch zaten `call(string)`) ve **yanlış isim derleme hatası** —
      sessiz runtime 404 değil. Forward-reference çalışıyor (handler aşağıda
      tanımlı olabilir). Fonksiyon *çağrıları* `foo()` etkilenmez (ayrı AST).
    - **`req` parametresi:** yeni `aot_call_dynamic_1(name, arg)` runtime +
      `call(h, arg)` 2-arg codegen formu; Wings dispatcher artık her handler'a
      `_request`'i geçiyor (`call(route["handler"], _request)`). 0-param
      handler'lar ekstra argümanı **ABI-güvenli** yok sayar, `func h(req)`
      olanlar alır — ikisi de çalışır.
    - **Keyword field erişimi:** parser `.field` konumunda tip-keyword'lerini
      de kabul ediyor (`req.json`, `obj.type` → `["json"]`/`["type"]`).
    - İdeal API (`examples/demo_users_api.tpr`) uçtan uca canlı doğrulandı;
      `tests/funcref.test.tpr` 4/4. 23 focused suite + tüm örnekler yeşil.
- **Native HTTP parser:** `http_parse_request(raw)`,
  `path_match(pattern, path)` (Express-style, `:id` capture, `*`
  wildcard), `parse_query(str)` URL-decoded, `http_status_text(int)`
  (30+ IANA reason), `http_create_response(status, ct, body, [headers])`
  4-arg form custom headers (CORS, Set-Cookie, X-*).
- **Wings handlers:** default CORS on, auto OPTIONS → 204 preflight,
  `_request` TLS (mutex kalkmış), `_wings_handler_mu` artık yok.
- **Streaming `http_recv_request`:** Content-Length-aware,
  `TULPAR_HTTP_MAX_BODY` env override (default 16 MiB).
- **4 listener varyantı:** `listen` (sync), `listen_async`
  (thread-per-conn), `listen_pool(port, n)` (worker pool, n=0 →
  `cpu_count()`), `listen_evented` (poll()-multiplex).
- **Wire-byte cache:** `cached_get(path, handler)` — handler bir kez
  çalışır, sonraki istekler cached bytes'i tek syscall ile gönderir.
- **Counter atomic RMW (PR #81):** Top-level VE imported-module
  int globals için `LLVMBuildAtomicRMW` superinstruction;
  `_wings_requests_total/2xx/4xx/5xx` data-race-free. Imported
  int globals AOT'da `add_local_typed(.., INFERRED_INT, ig)` ile
  kayıtlanır → `AST_ASSIGNMENT` typed-int fast-path'i
  `global_needs_atomic_rmw()` whitelist'ine takılan yazımları
  `atomicrmw add monotonic`'e indirir. `import "wings"`'le çekildiğinde
  de race-free.
- **Thread-local `_request` (PR #79):** `global_needs_tls()` AOT
  helper'ı `_request` global'ini `LLVMGeneralDynamicTLSModel` ile
  işaretliyor → her thread kendi slot'una yazar, mutex serileşmesi
  yok. Wings 4 listener varyantında handler dispatch tamamen paralel
  ilerliyor; `_wings_handler_mu` kalıntısı da PR #79'la kaldırıldı.
- **Native fast path'ler:** `wings_build_response` (envelope+toJson+framing
  tek C çağrısı), `wings_find_route` (route lookup tek C çağrısı),
  `fast_u32_itoa` + el-yazısı framing, co-located ObjString+chars
  allocation. Localhost loopback bind (LAN firewall prompt yok).
- **HTTPS listener (`lib/wings_tls.tpr`):** `wings_tls(port, cert, key)`
  açılışta tek bir `SSL_CTX` kurar, kabul edilen her bağlantıyı
  thread-per-conn worker'la `SSL_accept` → `SSL_read` →
  handler dispatch → `SSL_write` → `SSL_shutdown` zincirinde
  servis eder. OpenSSL gating CMake `find_package(OpenSSL)` ile.
  PR #197 ile CI smoke probe (`examples/api_wings_tls.tpr` +
  `tests/fixtures/tls_dev.crt/.key` 10-yıl geçerli self-signed
  fixture) end-to-end doğrulama altında.

### Pkg ekosistemi

- **CLI:** `init/list/add/remove/install/publish/search/info` + `.tpkg`
  JSON bundle (multi-file) + content sniff (raw `.tpr` vs `.tpkg`).
  `pkg search [query]` registry catalog'unu ASCII-lowercase substring
  match ile filtreler (boş query = tüm listele), `pkg info <name>`
  ise tek paket detayı (versiyon listesi, indirme sayısı, install
  hint string). İkisi de `--registry <url>` flag'i kabul eder ve
  registry'siz çağrıyı hata ile reddeder.
- **Manifest:** TOML alt-kümesi, `[registry]` + `[dependencies]`
  bölümleri, `strict = true` typecheck pre-pass eskaltörü.
- **Semver range:** exact, caret (`^1.2.3`), tilde (`~1.2.3`),
  any (`*`/`""`), bare comparator (`>=`, `<`, `=`), compound
  (`>=1,<2`). Pre-release + build-metadata (`1.0.0-rc1+ci.42`)
  parser + comparator: semver 2.0.0 §11 ordering, build
  metadata round-trips but doesn't affect precedence.
  `tests/pkg_smoke.py` covers add/remove/lockfile round-trip.
- **Lockfile (`tulpar.lock`):** `[resolved]` + `[checksums]` (SHA-256),
  byte-stable re-install + tamper detection.
- **Canlı registry (tulpar-be, Tulpar dilinde yazılmış):**
  `/v1/packages`, `/v1/packages/:name`,
  `/v1/packages/:name/versions/:version`,
  `/v1/packages/:name/versions/:version/source`, `/v1/publish`
  (Bearer auth). Audit log + per-IP rate limit + semver-aware
  `latest`.
- **`pkg init` default registry URL** (PR #147): yeni manifest'te
  `[registry] url = "https://api.pkg.tulparlang.dev"` yazılır;
  out-of-the-box install çalışır.
- **Registry source endpoint hardening** (tulpar-be PR #27):
  not-found durumunda 200+comment yerine 404 döner — silent
  corrupt install önlendi.

### Stdlib + tooling

- **Tame — 2D oyun kütüphanesi (`import "tame"`, v3.10.0, 2026-07-12):**
  Wings'in oyun kardeşi; iki katman, Wings ile aynı model:
  - **Native katman:** vendored **raylib 5.5** (`lib/raylib/`, zlib lisansı,
    SQLite ile aynı vendor deseni; GLFW derlemesi için eksik X11 uzantı
    header'ları `lib/raylib/x11_compat/` altında — MIT, ABI-stabil) + 26
    `aot_tm_*_ptr` builtin'i. Binding iki TU'ya ayrık: `runtime/tame_impl.c`
    (yalnız raylib.h görür, düz-skaler API + tuş-adı eşleme) ve
    `runtime/tame_bindings.cpp` (yalnız vm.hpp görür, VMValue ABI) —
    raylib.h ile windows.h aynı TU'da asla buluşmaz (Rectangle/CloseWindow/
    DrawText çakışmaları). Hepsi **ayrı `libtulpar_tame.a`** arşivinde:
    `tame_link_flags()` (aot_pipeline.cpp) linki yalnız `backend->uses_tame`
    işaretliyken ekler (import "tame" VEYA doğrudan tm_* çağrısı) → sıradan
    binary'lerin ldd'si değişmez; tame binary'si bile X11/GL'i runtime'da
    dlopen'lar (GLFW modül yükleyici + glad) → taşınabilir kalır.
  - **Codegen:** `k_tame_builtins` tablosu (`llvm_backend.cpp`) — 26 ayrı
    dispatch bloğu yerine tablo-güdümlü declare (döngü) + dispatch
    (`LLVMGetNamedFunction`); N-ptr VMValue ABI'si (`aot_ord_ptr` genellemesi),
    eksik trailing arg int 0 padlenir. Typeinfer koordinat pozisyonlarında
    int|float polimorfik (`TYPE_UNKNOWN`), renk/boyut int, tuş str; 26 sembol
    LSP hover/completion tablosunda TR dokümanlı.
  - **Tulpar katmanı (`lib/tame.tpr`, gömülü):** `window(w,h,title)`,
    `running()`, `frame_begin()/frame_end()`, `clear/rect/rect_lines/circle/
    line/pixel/text`, `key_down/key_pressed/key_released` (tuşlar adla:
    `"W"`, `"SPACE"`, `"LEFT"`, `"F1"`...), `mouse_x/y/down/pressed/wheel`,
    `set_fps/get_fps/frame_time/elapsed/screen_width/screen_height`,
    `rgb()/rgba()` + 25 adlı raylib rengi (paketlenmiş `0xRRGGBBAA` int) ve
    oyun yardımcıları `rect_overlap` (AABB çarpışma), `point_in_rect`,
    `clamp`. Varsayılan 60 FPS, ESC ile çıkış.
  - **Headless davranışı:** DISPLAY yoksa `window()` iki dilli hata basar,
    false döner, `running()` false → program temiz biter. Vendored raylib'e
    upstream-master'la birebir `InitWindow`/`InitPlatform` yaması (5.5
    dönüşü yok sayıp `rlglInit`'te segfault ediyordu — `lib/raylib/rcore.c`,
    "TULPAR PATCH" işaretli).
  - **Faz 3 — sprite/texture/font (2026-07-12):** `load_texture(path): int`
    (handle registry, DB-handle deseninin kopyası; 256 slot),
    `draw_texture(tex,x,y)` / `draw_texture_ex(tex,x,y,scale,rotation)`,
    `texture_width/height`, `unload_texture`; `load_font(path,size)` (TTF,
    64 slot) + `text_font(...)`; `measure_text(s,size)` (ortalamak için).
    Kaynaklar `close_window()`'da otomatik bırakılır (GL context / ses
    aygıtı kapanmadan — sıralı teardown).
  - **Faz 4 — ses/müzik (2026-07-12):** `load_sound/play_sound/stop_sound/
    sound_volume` (128 slot) + `load_music/play_music/stop_music/
    music_volume` (16 slot). Ses aygıtı ilk yüklemede otomatik açılır;
    **çalan müzik stream'leri `frame_end()` içinde otomatik pompalanır**
    (kullanıcıya "her karede update çağır" kuralı yıkılmaz).
  - **Faz 5 — `run(update, draw)` yönetilen döngüsü (2026-07-12):** Wings
    `listen()` modeli — fonksiyon-ref alır (`call(fn, 0)` dispatch, group()
    deseni), döngüyü + kare zamanlamasını + **kare belleğini** yönetir:
    döngü öncesi `arena_save`, her kare sonu `arena_restore` (tek-save-çok-
    restore), çıkışta `arena_drop` + pencere kapatma. Kural wings'le aynı:
    kalıcı oyun durumu global'lerde. Ek: `triangle()` (köşe sarımı işaretli
    alanla otomatik düzeltilir — raylib CCW tuzağı kapalı), `screenshot()`
    (PNG, CWD'ye — raylib yol kırpar).
  - **Gamepad (2026-07-13):** `gamepad_available(id)` / `gamepad_name(id)` /
    `gamepad_down(id, btn)` / `gamepad_pressed(id, btn)` /
    `gamepad_axis(id, axis)` — klavyedeki tuş-adı deseni gamepad'e taşındı:
    butonlar `"A"/"B"/"X"/"Y"` (PS eş anlamlıları `"CROSS"/"CIRCLE"/...`),
    `"UP"/"DOWN"/...`, `"LB"/"RB"/"LT"/"RT"` (`"L1"/"L2"...`),
    `"START"/"SELECT"/"GUIDE"`, `"L3"/"R3"`; eksenler `"LX"/"LY"/"RX"/"RY"`
    (-1..1) + `"LT"/"RT"` tetikler. `gamepad_name` string döndüren ilk tame
    builtin'i (`vm_alloc_string_aot` deseni). Donanımsız zarif yol
    (false/""/0.0, bozuk ad 0) canlı doğrulandı.
  - **Test + canlı doğrulama:** `tame_hello` / `tame_sprite_demo` /
    `tame_run_demo` suite'lerde compile-only (pencere bloklar); derlemeleri
    import → codegen → link zincirini doğrular. **WSLg altında pencereli
    canlı doğrulama yapıldı (2026-07-12):** tüm çizim türleri + sprite
    (normal & 3x/30° döndürülmüş) + ortalanmış yazı `tm_screenshot`
    çıktısıyla piksel-kanıtlı; ters-sarım üçgen auto-fix'i görüldü; 60 FPS
    pacing (`frame_time=0.0167`); ses aygıtı açıldı; `run()` 480 kare
    çökmesiz. Headless: iki dilli zarif hata + exit 0. Test varlıkları
    (`examples/tame_assets/ship.png` 239B + `beep.wav`) python stdlib ile
    üretildi. **WASM/web hedefi de tarayıcıda canlı doğrulandı (2026-07-14):
    mini/sprite/`run()` örnekleri headless Chromium'da 60 FPS render; `run()`/
    `call()` web'de bozuktu (dlsym sembol tablosu yok) — `aot_register_func` +
    arity'li dağıtımla düzeltildi (bkz. v1.0 kriterleri → Tame WASM).**
- **Test framework (`lib/test.tpr`):** jest-style `assert`,
  `assert_eq_int/str/bool`, `assert_contains`, `assert_status`,
  `assert_throws`. Runner: `test()` + `test_summary()`.
- **HTTP client (`lib/http_client.tpr`):** `http_get/post/put/delete/
  get_json/post_json`, OpenSSL-gated `https://`. Trust-store
  doğrulaması default açık: `SSL_VERIFY_PEER` + RFC 6125 hostname
  check via `X509_VERIFY_PARAM_set1_host`. `TULPAR_CA_BUNDLE=<pem>`
  ile özel CA bundle (MSYS2 builds default trust-store'a sahip
  değil), `TULPAR_TLS_INSECURE=1` ile self-signed / dev fixture'a
  düşüş — `make_client_tls_ctx` + `apply_tls_hostname_check` hem
  `tulpar pkg install` hem `http_request` builtin'inden geçer,
  handshake hatası mesajında `cert verify: …` detayı taşır.
- **Async HTTP client (non-blocking):** `http_request_async(method, url, body)`
  builtin + `lib/http_client.tpr`'de `http_get_async`/`http_post_async`/
  `http_put_async`/`http_delete_async` sarmalayıcıları. Promise döner; istek bir
  worker thread pool'da (`TULPAR_HTTP_POOL`, default 4) koşarken async event loop
  diğer coroutine'leri pompalamaya devam eder — worker yalnız ağ bacağını yapar,
  ana thread tampondan VM nesnesini kurup promise'i settle eder. Loop
  entegrasyonu `aot_io_register` ile (`runtime/tulpar_async.cpp`); sonuç sync
  client ile aynı `{ok, status, headers, body}` zarfı. `examples/37_async_http.tpr`
  (gerçek concurrency, yerel sunucu thread'i) suite'te PASS. Detay: async/await
  bölümü.
- **Kripto / encoding builtins:** `sha1(s)` (20-bayt ikili),
  `sha1_hex(s)` (40 hex), `base64_encode(s)`, `base64_decode(s)`,
  `wings_ws_accept_key(s)` (RFC 6455 §4.2.2 base64+sha1+GUID).
  Saf C++ (`runtime_bindings.cpp`), OpenSSL bağımlılığı yok —
  signed cookies, JWT HMAC, ETag, content-addressed cache vb. için
  ortak yapı taşı. `examples/31_crypto_sse_ws.tpr` FIPS 180-1
  TEST1 ve RFC 6455 §1.3 ws-handshake vektörlerini smoke test
  ediyor.
- **Wings WebSocket upgrade + frame I/O + SSE helpers:**
  `wings_ws_upgrade(req)` 101 Switching Protocols +
  Sec-WebSocket-Accept üretir; `wings_ws_send_frame(fd, opcode, payload)`
  FIN+opcode + length-encoded frame (< 126 / 16-bit / 64-bit
  uzunluk yolları) bir tek `send()` çağrısıyla yazar;
  `wings_ws_recv_frame(fd)` header parse + 7/16/64-bit length
  decode + masking key XOR'unu yapar, `{ok, opcode, fin, payload}`
  veya `{ok=0, error}` döner. `lib/wings.tpr` ergonomic
  wrapper'ları: `wings_ws_send_text/close/pong` +
  `WS_OPCODE_TEXT/BINARY/CLOSE/PING/PONG` sabitleri. SSE tarafında
  `wings_sse_headers()` + `wings_sse_event(name, data)` —
  `text/event-stream` yanıt başlığı + `data: …\r\n\r\n` event
  çerçevesi formatter'ları. `examples/32_wings_ws_frames.tpr`
  round-trip smoke + accept-key vector doğruluyor.
- **Wings streaming dispatcher (SSE / WS keep-alive akış):**
  Handler `{"_stream": 1}` döndürdüğünde wings dispatcher yanıt
  envelope build'ini atlar, soketi force-close eder
  (keep-alive bir stream'i hayatta tutamaz). Handler aktif istek
  fd'sini `wings_current_fd()` ile alır (C-tarafı thread-local,
  her istek başında dispatcher tarafından set ediliyor), sonra
  `socket_send` + `wings_sse_*` / `wings_ws_*` formatter'ları ile
  doğrudan yazar. Sidechannel `_request[k] = …` yazılımından
  bilinçli olarak kaçınıyor — açık wings cookies miscompile'ı
  tetiklememek için. `examples/api_wings_sse.tpr` end-to-end
  smoke: 5 tick SSE stream + done event, `/` + `/healthz` +
  `/metrics` paralel çalışıyor.
- **Datetime + regex stdlib:** `now`, `format`, `parse_iso8601`,
  `weekday`, `date_add_seconds`, `regex_match/search/capture/replace`.
- **CSV + glob + env:** `csv_parse/emit`, `file_glob`, `env()`,
  `keys()`.
- **ORM (`lib/orm.tpr`):** Active-Record over SQLite (define
  table, insert, find, update, delete).
- **Wings prod observability:** `/healthz`, `/metrics` (JSON ve
  Prometheus text), `wings_openapi(title, version)` OpenAPI 3.0
  generator, `log_info/error` structured JSON.
- **Formatter:** indent + trailing-ws + EOF newline + blank-line
  collapse + keyword-aware spacing, idempotent token-pass.
- **Parser multi-error mode:** ilk hatadan sonra panic-mode
  synchronisation (statement-terminator `;`/`}` veya
  statement-başlangıcı keyword'üne kadar atla) ile devam edip
  geri kalan dosyada bağımsız hata bildirimleri üretiyor. Tek
  derleme çağrısında birden fazla `parse error` rapor
  edilebiliyor — `tulpar build` çıkışında "missing `;`"
  diagnosticleri sıralı bir liste halinde geliyor.
- **`tulpar doc` (PR #219):** Markdown reference üretici.
  `tulpar doc <file.tpr>` → fonksiyon + top-level global +
  leading-comment docstring'leri stdout'a Markdown olarak
  basar. `--include-internal` underscore-prefixed isimleri de
  ekler. LSP hover'ı besleyen aynı `aot_check_and_index`
  helper'ından geçer; iki yüzey lockstep.
- **LSP:** init, diagnostics, hover (functions, builtins, AND
  scope-aware variables), completion, go-to-definition,
  find-references, rename, signatureHelp (active-parameter aware
  for both user functions and builtins), **incremental document
  sync** (`change=2`; full-text replace still accepted for
  clients that don't negotiate the cheaper form).
  `tests/lsp_smoke.py` 9/9 check.
- **AOT debug info (Plan 07 Parça A — PR'lar #160–#173):**
  `tulpar [--debug | -g] build <file>` opt-in. LLVM IR'da `!dbg`
  metadata: `DICompileUnit` + `DIFile` + module flags, her user
  fonksiyon (+ main) için `DISubprogram`, her statement için
  `DILocation` (top-level + boxed + typed-int body), her int/boxed
  VMValue local + parameter için `DILocalVariable` + `dbg.declare`,
  top-level + imported-module globals için
  `DIGlobalVariableExpression` + `dbg` metadata kind. Optimizer
  `--debug` modunda `verify` (`-O0`) — 1:1 source mapping korunur.
  `CMakeLists.txt` `TULPAR_LLVM_MAJOR` macro'su LLVM 18 (CI) ile
  LLVM 19 (MSYS2) arası C API rename'leri için hazır. `gdb
  ./binary` step-through + breakpoint + `info locals/variables`
  artık `.tpr` satırlarına çözünüyor.
- **DAP server (Plan 07 Parça B — TulparLang #178/#180/#186/#188/#190
  ve tüm polish bundle'ları #199–#223, ayrıca TulparLang-ext PR #1):**
  `tulpar debug <file.tpr>` stdio JSON-RPC DAP server. AOT-build
  with --debug → spawn `gdb --interpreter=mi3` (cross-platform:
  Windows `CreatePipe` + `CreateProcessW`, POSIX `pipe` + `fork`) →
  background reader thread MI3 records (`*stopped`, `=...`,
  `~`/`@`/`&` stream) parse edip DAP
  `stopped`/`terminated`/`output` event'lerine çevirir.
  Yapılan handler'lar: `initialize`/`launch`/`setBreakpoints`/
  `setFunctionBreakpoints`/`setDataBreakpoints`/`dataBreakpointInfo`/
  `setInstructionBreakpoints`/`configurationDone`/`threads`/
  `stackTrace`/`scopes`/`variables` (struct/array drill-down via
  `-var-create`)/`evaluate`/`setVariable`/`continue`/`pause`/`next`/
  `stepIn`/`stepOut`/`restart`/`terminate`/`disconnect`.
  Breakpoint'lerin tamamı condition + hit-count destekli; logpoint
  `logMessage`'ları `{expr}` interpolation ile detached worker
  thread'de evaluate edilir + `output` event yayınlanıp
  `-exec-continue` ile devam edilir (reader thread'den synchronous
  evaluate deadlock olur, worker thread bunu sidestep eder). MI
  tuple/list splitter `mi_split_list` ile
  `stack=[frame={...},frame={...}]` ve `variables=[{...},{...}]`
  parse edilir. SIGINT disambiguation (`pause` vs `exception`).
  `tests/dap_smoke.py` gdb-missing branch + gdb-present
  setBreakpoints → stack inspection → continue → terminated
  round-trip'i doğruluyor. `vscode-tulpar` v0.4.0
  `contributes.debuggers` (`type: "tulpar"`) + `breakpoints` +
  `tulpar.debug` komutu ile F5 ergonomi.
- **Editör DX turu (2026-06-16) — `vscode-tulpar` v0.5.0:**
  - **LSP completion genişledi** (`src/lsp/builtins.cpp`): Wings helper'ları
    (`ok`/`created`/`not_found`/`bad_request`/`unauthorized`/`forbidden`/
    `conflict`/`server_error`/`no_content`/`text`/`with_status`),
    `get`/`post`/`put`/`del`/`serve` ve `persist` artık tamamlamada. LSP
    smoke (`tests/lsp_smoke.py`) ALL PASSED.
  - **Snippet'ler** (tulpar-ext): `twings`/`tasync` modern stile güncellendi
    (fonksiyon-ref + `req` + `ok()` + `serve()`; gerçek `async func`/`await`),
    13 yeni snippet (`tcrud` tam CRUD, `tget`/`tpost`, `tok`/`tcreated`/`t404`/
    `t400`, `tpersist`, `tt` t-string, `tmatch`, `tawait`/`tgather`/`thttpgeta`).
  - **Grammar** (`tulpar.tmLanguage.json`): t-string `t"..{expr}.."` (embedded
    highlight), `async`/`await`/`match` keyword'leri, 35+ yeni builtin.
  - Stale AOT-only yorumları + `--vm`/`--repl` notları düzeltildi. (`.vsix`
    paketleme `vsce` ile yapılır — bu ortamda kurulu değil.)

### Test harness

- **CI runtime smoke (build.sh + run_tests.ps1):** her
  `COMPILE_ONLY_TESTS` örneği derleme sonrası 2 s spawn edilir,
  `kill -0` (PS: `HasExited`) ile hayatta mı kontrol edilir, kayıtlı
  HTTP probe URL'i varsa (wings/router examples için
  `127.0.0.1:3000/` veya `:8080/`) `curl --max-time 5` ile çağrılır,
  sonra `SIGTERM` ile durdurulur. Probe HTTP responsesı bekleyenden
  farklıysa veya server probe sırasında ölürse FAIL. `continue-on-error`
  mask'i CI workflow'undan kaldırıldı; gerçek bir runtime regresyonu
  iş kırmızı yapar, release'i bloke eder. PR #76 wings cookies
  miscompile gibi 4 PR boyunca main'de yatan regresyonların
  tekrarını önler.

### Benchmark harness

- `benchmarks/ci_run.py` her main push'unda çalışır, RESULTS.json +
  RESULTS.md + README badge bloğu otomatik güncellenir (bench-bot
  PR'ları).
- CPU bench (loopsum, fib): C, Rust, Go, Node, Python karşılaştırma.
- HTTP bench: 5 Tulpar varyantı + Node.js + Python ThreadingHTTP;
  düşük (3000/4) ve yüksek (12000/16) concurrency iki tablo.
- Localhost-only socket bind: Windows Firewall prompt yok.

### Build / release / CI

- CMake-presets (`CMakePresets.json`), MSYS2 OpenSSL default
  detection, AOT linker `--export-all-symbols` / `-rdynamic`
  (kullanıcı fonksiyonları `call()` ile erişilebilir).
- Inno Setup Windows installer (`installer/tulpar.iss`):
  `tulpar.exe` + `libtulpar_runtime.a` `%LOCALAPPDATA%`'a.
- GitHub Actions: docs-only commit'ler step-level skip (gates
  hala "success"), build-linux/macos/windows + benchmark + auto-merge
  chain.
- VS Code marketplace: `vscode-tulpar` v0.3+ (12 snippet, 60+ builtin
  grammar, LSP-aware README).

### Doc + site

- `pkg.tulparlang.dev` Astro static site (Cloudflare Pages) +
  Pages Functions (legacy `<name>/<version>.tpr` resolver proxy →
  `api.pkg.tulparlang.dev`).
- README + landing güncel performans rakamlarıyla.

---

## 🔜 Açık eksikler

Öncelik sırası: 🔴 kritik, 🟡 önemli, 🟢 nice-to-have. Her madde
**"Sıradaki adım"** satırıyla: bir sonraki oturuma cold-start
girildiğinde ne yapacağımı bilelim.

### 3D oyun katmanı — Faz 7-9 yol haritası ✅ TAMAMLANDI (2026-08-04)

**Durum (2026-08-04):** Faz 7, 8 ve 9 bitti; aşağıdaki maddelerin tamamı
uygulandı ve `tests/scene3d_engine.test.tpr`de **49 headless test** ile
korunuyordu *(o paket 2026-09-22'de (2d72fd0, #341) silindi; sahne hattı
tulpar-engine deposunda ölçülüyor)*. Motor artık "gezilebilir sahne" değil, **üstüne oyun yazılabilir**:
bölüm sistemi, düşman AI, mermi, can/hasar, parçacık, karakter animasyonu,
konumsal ses, kamera-duvar çarpışması, şekil farkında (küre/kapsül/OBB)
çarpışma, katı gövde çözümü ve rampalı zemin var. Örnek:
`examples/scene3d_arena.tpr`. Detay: CHANGELOG "3D oyun motoru (Faz 7-9)".

Uygulama sırasında iki hata çıktı ve düzeltildi (ikisi de CHANGELOG'da):
`lib/test.tpr`'deki **`assert` bool koşullarda hiç başarısız olmuyordu** (yani
test paketi yersiz yeşildi) ve **SAT ayırma vektörünün işareti terstiydi**
(oyuncu duvardan dışarı değil içine itiliyordu).

**Faz 10 — gerçek arazi ✅ (2026-08-04):** `GenMeshHeightmap` tabanlı yükseklik
haritası bağlandı; dünya artık sorgulanabilir sürekli bir yüzey. Örnekleme
mesh'in üçgenlemesini birebir taklit ediyor, yani fizik görselle tam uyuşuyor.
Yükseklik verisi CPU'da / mesh GPU'da ayrıldığı için arazi fiziği headless test
edilebiliyor. Örnek: `examples/scene3d_terrain.tpr`.

**Bundan sonrası:** aşağıdaki "Faz 11+ backlog" bölümü.

<details><summary>Özgün yol haritası (2026-08-01, Faz 6 sonrası) — tarihsel kayıt</summary>

**Durum (2026-08-01, Faz 6 sonrası):** Faz 4-6'nın **üçü render'dı** (ışık,
gölge, doku/gökyüzü/sis) + kamera. Sahne artık iyi görünüyor ve gezilebiliyor
ama `scene3d`'nin **oynanış tarafı hâlâ "toplayıcı demo" seviyesinde** —
kullanıcının değerlendirmesi ("adam akıllı bir kıvama gelmedi") doğru, bu
yüzden 3B oyun yayınlamak Faz 7'den ÖNCE anlamsız. Motorda gerçekten
olmayanlar: bölüm sistemi, düşman/AI, mermi, can/hasar, parçacık/billboard,
karakter animasyonu bağlantısı, kamera-duvar çarpışması, dönen/küresel
çarpışma gövdesi, eğimli zemin.

Not: `scene3d` saf Tulpar (`lib/scene3d.tpr`) — C wiring'i olmayan her madde
yalnız yeniden derleme ister (`cmake --build` 2026-09-27'den beri
yeniden gömüyor). C binding'i olan madde 5-nokta
bağlama + **`wasm/dist` ve `android/dist` yeniden derlemesi** demek.

- ✅ **Faz 7-10'un TAMAMI bitti (2026-08 boyunca).** Bu blok yazıldığında
  hepsi "yapılacak" idi ve her maddede bir "sıradaki adım" duruyordu; hiçbiri
  artık geçerli değil. Kodda doğrulandı:
  - **Slot geri kazanımı** — generation'lı handle (`_mk_handle3`,
    `_slot_of3`, `_alloc_slot3`); bayat handle sessizce yok sayılıyor.
    Mermi eklenince `_e3`'in sonsuza kadar büyümesi engellendi.
  - **Faz 7 (oynanış)** — `level3d`/`bolum3d` (geçiş kare sonuna ERTELENİR),
    `chase3d`, `patrol3d`, `in_range3d`, `bullet3d`, `health3d`, `damage3d`,
    `on_death3d` + dokunulmazlık penceresi.
  - **Faz 8 (his)** — `tm3_billboard` + havuzlu parçacıklar, 3B'ye bağlı 2B
    can barları (`screen_x3d`/`screen_y3d`), `anim3d`, konumsal ses.
  - **Faz 9 (dünya geometrisi)** — kamera-duvar ışını (`_cam_clear_t3`),
    küre/kapsül çarpışma, dönen kutu için SAT (`_sat_axis3`), rampa.
  - **Faz 10 (arazi)** — gerçek yükseklik haritası; yerçekimi, zıplama ve
    kamera hepsi ona uyuyor.
  Sonrasında Faz 11-13 de geldi: menü/duraklat kabuğu, tetikleyici bölgeler,
  sahnenin VERİ olması (JSON + davranışlar + kurallar) ve görsel sahne
  editörü.

- ✅ **3B oyunlar yayınlandı.** "Faz 7 bitmeden yayınlanmayacak" kararı
  (2026-08-01) şartını buldu; dört demo `tulparlang.dev/oyunlar`'da.

</details>

### 3D oyun katmanı — Faz 11+ backlog

**Yazıldığı an: 2026-08-04, Faz 10 sonrası.** Faz 7-10 motoru "gezilebilir
sahne"den "üstüne oyun yazılabilir"e taşıdı. Aşağıdakiler o çalışma sırasında
ya **bilerek ertelenen ödünler** ya da yolda **fark edilen eksikler**. Sıra
öneriyle yazıldı: önce güven altyapısı, sonra motor, sonra içerik.

#### ✅ Güven altyapısı — hepsi kapandı

- ✅ **54 test paketi artık CI'da (2026-08-04; 2026-09-28'de 85).** Bu paketler daha önce
  HİÇBİR otomasyonda koşmuyordu — 49 testlik `scene3d_engine.test.tpr` dahil.
  `assert` hatası tam olarak bu körlükte yaşadı: paketler yeşil görünüyordu
  ama hiçbir şey doğrulamıyordu. Yeni `./build.sh suites` hedefi hepsini
  koşuyor ve `build.yml`'de `./build.sh test`'ten sonra çağrılıyor.
  Özet satırı üretmeyen paket de **hata** sayılıyor, çünkü `exit(1)`'i çağıran
  şey `test_summary()`: onu unutan paket asla kırmızı olamaz. Dördü
  (`arcade_movement`, `arcade_progression`, `methods`, `struct_native`) tam
  olarak bu durumdaydı ve düzeltildi. Koşucunun her iki koruması da bilerek
  hata sokularak doğrulandı.

- ✅ **`assert` sınıfı denetimi tamamlandı (2026-08-06).** Tarama bir hata daha
  buldu ve asıl kök nedeni ortaya çıkardı.
  - **`assert_eq_bool` de no-op'muş.** İmzası `(int actual, int expected)`,
    normalleştirmesi `actual != 0` idi. Bool için `!= 0` **her zaman true**, yani
    iki taraf da 1'e normalleşiyor ve iddia asla başarısız olamıyordu. 15
    dosyada 77 çağrı hiçbir şey doğrulamıyormuş. `assert` ile aynı düzeltme:
    parametreler tipsiz, kontrol doğruluk-değeri üzerinden (`if (actual)`).
    Düzeltildikten sonra 54 paket hâlâ geçti — iddialar doğruymuş, sadece
    denetlenmiyorlarmış.
  - **Kök neden: typechecker `import`'u takip etmiyordu.** Argüman denetimi
    zaten vardı ve `assert(x < y, msg)`'yi (`bool` → `int cond`) anında
    reddederdi; ama typeinfer hiçbir modülün kaynağını açmadığı için `assert`'ün
    imzasını hiç görmedi. Yani `test`, `wings`, `router`, `orm`, `scene3d`,
    `arcade` — **tüm stdlib çağrıları denetimsizdi.** `typeinfer_program` artık
    AOT ile aynı çözüm sırasını kullanarak modülleri parse ediyor ve yalnızca
    **imzalarını** (fonksiyon + struct) kaydediyor; gövdeler denetlenmiyor.
  - **Yeni denetim: sabit karşılaştırma.** `==`/`!=` operandları farklı skaler
    tiplerse uyarı. Çalışma zamanı önce tip etiketine baktığı için `b == 1` hep
    false, `b != 0` hep **true**'dur. `int`/`float` mutually comparable kalıyor
    (`1 == 1.0` gerçekten doğru).
  - **Yol boyunca üç yanlış pozitif ayıklandı:** `json` artık her iki yönde
    uyumlu (dinamik tip; 461 uyarının 418'i tek başına buydu), `if (<tipsiz
    parametre>)` ve `if (<json>)` artık uyarı vermiyor (scene3d/arcade/wings'in
    on/off ev stili), `int x = <bool>` **store**'da serbest — AOT gerçekten
    dönüştürüyor (`tests/bool_to_int_coerce.test.tpr`), **call**'da değil.
    Repoda kalan uyarılar bu çalışmadan önce de vardı (`bigint`,
    `input` arity, `call` arg); ölçüldü ve doğrulandı. **2026-09-15'te ikisi
    teşhis edildi:**
    - `bigint` **DÜZELTİLDİ**: öyle bir tip hiç var olmadı, `examples/04_math_logic.tpr`
      onu öğretiyor ve `123456789012345678901234567890 * 2` için **`-2`** basıyordu
      (literal int64'e doyuyor, çarpım sarıyor). Bölüm, int64 sınırını ve taşma
      davranışını doğru gösteren bir bölümle değiştirildi.
    - `input` arity **DÜZELTİLDİ (a025b44, 2026-09-17)**: bugün
      `VMValue aot_input(VMValue promptVal)` istemi basıyor;
      `tests/dist_archive_audit.py` aynı committe genişletildi, ön-derlenmiş
      arşivlerin kendisi yenilenmedi (plans/09 K174/K232). Aşağısı o günün
      teşhisi: `input("You: ")` istemi
      **sessizce düşüyor** — `aot_input()` sıfır argümanlı (`runtime_bindings.cpp`)
      ve codegen argümanı okumadan atıyor, yani kullanıcı istemi hiç görmüyor
      (`examples/09_socket_server.tpr:38`, `09_socket_client.tpr:17`). Aile
      tutarsız: `aot_input_int`/`aot_input_float` istemi alıp `printf` + `fflush`
      ile **basıyor**. Doğru düzeltme `aot_input`'a aynı `VMValue` istem
      parametresini vermek, ama bu **var olan bir sembolün imzasını** değiştirir
      ve `wasm/dist` + `android/dist` ön-derlenmiş arşivleri eski imzayı taşır;
      `dist_archive_audit.py` sembolün **varlığını** denetler, **imzasını**
      denetlemez — yani arşivler aynı anda yenilenmezse ortaya tam olarak bu
      projenin "sessiz yanlış" sınıfı çıkar. Bu yüzden imza değişikliği
      arşiv yenilemesiyle **birlikte** yapılmalı, sonradan değil.
    - `call` arg **TEŞHİS EDİLDİ ve DÜZELTİLDİ (2026-09-27, K082/K058)**:
      kalan 9 korpus tanısının hepsi `Argument 1 of 'call': expected str,
      got int` idi (`lib/arcade.tpr` 4, `lib/scene3d.tpr` 5). Kök: fonksiyon
      referansı tutan kanca global'leri `var _start_fn = 0;` ile int nöbetçiyle
      başlatılıyordu; typeinfer `var`'ı int sanıyor, `call()` dizgi bekliyor
      (fonksiyon referansı çalışma zamanında fonksiyonun ADI — `typeof`
      "string"). Bir de `int fn = _hitF[h]; call(fn);` (scene3d çarpışma
      kancası, aslında dizgi). Yanlış pozitifti ve zararsızdı (`var` kutulu
      kalıyor; ölçüldü: `0` ve `""` nöbetçiyle aynı davranış) — nöbetçi
      `""`, yerel `str`. Taban **9 → 0**. arcade/scene3d CI dışı olduğu için
      elle doğrulandı: `arcade_zipla`, `scene3d_arena`, `scene3d_collector`
      derleniyor; arcade `on_frame`/`on_start` kancaları pencersiz `step()`
      ile çağrılıyor, `_lx_clear` sonrası çağrılmıyor.
  - Regresyon: `tests/typeinfer/{pass,fail}/` altına 6 fixture. Üç `fail`
    fixture'ının **doğru mesajla** reddedildiği tek tek doğrulandı.

- ✅ **Argüman sınırında bool→int geldi (2026-08-25).** Asimetri kapandı:
  çağrılan tarafın parametre önsözü artık bildirimle AYNI yardımcıyı çağırıyor
  (`llvm_coerce_bool_tag_to_int`), yani ikisi ayrışamıyor.
  Hata SESSİZDİ ve bu yüzden bu kadar yaşadı: aritmetik yol değeri zaten
  zorluyordu (`x + 10` doğru çıkıyor), ama karşılaştırma ÖNCE tip etiketine
  bakıyor — `f(true)` çağrısından sonra gövdedeki `x == 1` HER ZAMAN false idi.
  Ölçüldü. `assert` hatasının kökü buydu ve typecheck düzeltmesinden sonra da
  codegen tarafında AÇIK KALMIŞTI.
  typecheck'in çağrı sınırındaki reddi de kalktı — kural codegen'in ESKİ
  davranışını yansıtıyordu ve artık çalışan bir şeyi reddediyordu.
  Regresyon: `tests/bool_to_int_arg.test.tpr` (7 test) + `typeinfer/pass/06`.
  Bozma denendi: dönüşümü kaldırınca 7 testin 5'i kırmızı.

- ✅ **Codegen: fonksiyon yereli aynı adlı GLOBAL'i eziyordu (düzeltildi
  2026-08-06).**
  ```tulpar
  func inner() { int p = 0; while (p < 5) { p = p + 1; } }
  int p = 99;  inner();  print(p);   // 99 değil, 5 yazıyordu
  ```
  **Sebep:** `AST_VARIABLE_DECL`'in iki global kısayolu da (natif int global
  ve boxed VMValue global) yalnızca *"bu adda modül-düzeyi global var mı?"*
  diye soruyor, bildirimin **fonksiyon gövdesi içinde** olup olmadığına
  bakmıyordu. Fonksiyonun kendi `int p = 0;`i global'e yazıyor ve yerel hiç
  ayrılmıyordu — sonraki `p = p + 1` de doğal olarak global'i sürüyordu.
  **Neden bu kadar keyfî görünüyordu:** parametreler etkilenmiyordu (fonksiyon
  girişinde gerçek alloca alıyorlar), yalnızca okuyan fonksiyonlar da
  etkilenmiyordu. Ölçülen matris: yerel `int`/`float`/`str` ve `for`-init
  bozuk, parametre ve salt-okuma sağlam.
  **Düzeltme:** her iki kısayol da yalnız KÖK SCOPE'ta geçerli. Main'in scope'u
  kök (parent'ı yok) ve her fonksiyon/lambda gövdesi onun üstüne biniyor —
  global'i *okumanın* çalışmasının sebebi de bu, yani sinyal zaten oradaydı.
  Üst düzey `if`/`while` blokları bilerek "üst düzey" sayılıyor: bloklar scope
  açmıyor ve blok kapsamı olmayan bir dilde oradaki yeniden bildirim gerçekten
  aynı değişkendir.
  Regresyon: `tests/global_shadow.test.tpr` (10 test). Yalnız ezilmemeyi değil
  **ters sözleşmeyi** de sabitliyor — fonksiyon global'i hâlâ okuyabilmeli ve
  ATAYABİLMELİ (`scene3d`'nin `_lvl_pending3 = n` deseni), aksi hâlde düzeltme
  fazla hevesli olurdu. Düzeltme geri alınarak doğrulandı: 6 test kırmızıya
  döndü, 4 ters-sözleşme testi yeşil kaldı.

#### ✅ Motor — bilerek bırakılan ödünlerin hepsi kapandı

- ✅ **Çarpışma O(n²)'den çıktı (2026-08-26).** Önce geniş faz sabiti 14×
  küçüldü (2026-08-06), sonra ızgara asimptotu kırdı. Önce
  ÖLÇÜLDÜ, sonra optimize edildi; ölçüm beklentiyi yanlışladı.
  - **Ölçüm (headless, `_s3_collision`):** 50 entity 0.87 ms, 100 → 3.88 ms,
    200 → **15.4 ms** (60fps bütçesinin %92'si), 400 → 57 ms, 800 → 258 ms.
  - **Beklenti yanlıştı.** Şüpheli `Ent3` struct kopyalarıydı; mikro-ölçüm
    (200 entity, 40.000 çift) boş döngü ~0 ms, çift başına iki struct kopyası
    1.8 ms, gerçek `_overlap3` **23.7 ms** dedi. Yani maliyet kopyada değil,
    ZİNCİRİN KENDİSİNDE: şekil seçimi, `Ent3`i değerle alan yardımcılar
    (`_is_round3`, `_radius3`), tekrar tekrar dizi okuması. Doğru hamle zinciri
    hızlandırmak değil, **çağırmamak**.
  - **Geniş faz.** Kareye bir kez düz dizilere konum + kapsayan küre yarıçapı
    (kutunun köşegen yarısı) yazılıyor; kürelerin ayrık olduğu çiftler zincire
    hiç girmiyor. Eleme struct kopyasından ÖNCE, yani kopya da kazanılıyor.
    Yarıçap seçimi kutu/küre/silindiri ve **dönük** kutuyu kapsıyor
    (döndürme kürenin yarıçapını değiştirmez; silindir için Minkowski).
  - **Sonuç:** 200 entity 15.4 → **1.12 ms** (bütçenin %92'si → %6.7),
    800 entity 258 → 16.8 ms. Her ölçekte ~14×. Pratik tavan ~200'den
    ~800 entity'e çıktı.
  - **✅ Uniform ızgara geldi (2026-08-26) — ve bu maddenin tahmini yanlıştı.**
    "800 entity üstüne çıkılmadıkça getirisi yok" ölçümle çürüdü: 400 entity'de
    kare **15.9 ms** sürüyor, yani 60 fps bütçesi (16.7 ms) ZATEN aşılmış.
    Gerçek eşik ~300.
    Ölçüm darboğazın nerede OLMADIĞINI da gösterdi: ızgara yazılıp çarpışma
    taramalarına uygulandı ve tablo HİÇ DEĞİŞMEDİ. Sebep `_ramp_floor3` —
    zemin sorgusu entity başına bütün entity'leri geziyor ve her adımda bir
    `Ent3` struct kopyası alıyordu. Maliyet çarpışmada değil ZEMİN
    SORGUSUNDAYDI.
    Rampa dizini (kare başına bir kez, O(n)) + beş taramaya uygulanan ızgara:

    | entity | fizik önce | fizik sonra | fizik+çarpışma önce | sonra |
    |---|---|---|---|---|
    | 400 | 15.94 | 0.66 | 15.55 | 3.14 |
    | 800 | 69.43 | 1.28 | 59.96 | 8.92 |
    | 1600 | 470.39 | 2.55 | — | — |

    Hücre kenarı = en büyük kapsayan küre ÇAPI; bu 3×3 taramasını korumalı
    yapıyor. Izgara sarmalı (64×64), yani dünya büyüklüğünden bağımsız.
    Doğruluk KABA KUVVETLE karşılaştırılıyor (hem kanca hem veri-kural yolu):
    hızlı ve yanlış bir geniş faz, yavaş ve doğru olandan kötüdür — kaçırılan
    çarpışma sessizdir.
    Kalan: `_grid_near3` her çağrıda yeni dizi ayırıyor; 800 üstünde bakılabilir.
  - Regresyon: 3 test (`t_broadphase_conservative` tüm çiftlerde
    `_bp_far3 ⟹ ¬_overlap3` değişmezini karışık şekil/yaw üzerinde tarar,
    `_prunes` elemenin sessizce kaybolmasını yakalar, `_sync_after_push`
    itme/ışınlanma sonrası bayatlığı yakalar). Üçü de **bilerek hata
    sokularak** doğrulandı ve üçü de doğru testle kırmızıya döndü.

- ✅ **Küre ↔ DÖNÜK kutu düzeldi (2026-08-25).** Küre merkezi kutunun yerel
  çerçevesine taşınıyor; dönüş ifadesi `_seg_aabb3` (ışın/kamera) ile AYNI —
  ayrışsalar nişan aldığın yer ile çarptığın yer farklı olurdu.
  Testler bir kez zayıf çıktı: 90°'de kutu simetrik olduğundan dönüş yönünü
  ters çeviren bozma kaçtı. Testler 45°'ye taşındı (iki köşegen ayrışıyor) ve
  beklenti koda değil bağımsız yazılmış ışın testine bağlandı.

- ✅ **Arazide eğim sınırı + kayma eklendi (2026-08-06).** **Binding
  gerekmedi.** STATUS `tm3_terrain_normal` öneriyordu, ama `terrain_height3d`
  zaten mesh'in üçgenlemesini birebir taklit ediyor — normal, komşu
  örneklerden **merkezi farkla** saf Tulpar'da türetiliyor. Böylece 5 noktalık
  bağlama da, wasm/android arşivlerini yeniden derlemek de tamamen atlandı ve
  özellik üç hedefte anında çalıştı. Merkezi fark hücre sınırlarını
  yumuşatıyor; üçgen bazlı kesin normal keskin sıçrar ve kayma titrerdi.
  - `slope_limit3d(derece)` / `egim_siniri3d`, `slide_accel3d`, ve sorgular
    `terrain_up3d` (eğimin **kosinüsü** — dilde `acos` yok ve karşılaştırma
    zaten kosinüs üzerinden), `terrain_steep3d` / `arazi_dik_mi3d`.
  - **Varsayılan KAPALI**, bilerek: eğim sınırı doğruluk değil tasarım
    tercihi (bazı oyunlar serbest tırmanma ister). Açmayan sahne bit-bit
    eskisi gibi. `examples/scene3d_terrain.tpr` 38° ile açıyor.
  - Yamaç aşağı yön ayrıca hesaplanmıyor: normalin yatay bileşeni zaten
    tepeden dışarı bakıyor.

- ✅ **Kamera ışını artık zemini görüyor (2026-08-06).** `_cam_clear_t3` yalnız
  `TAG_WALL` AABB'lerini tarıyordu; arazi bir kutu olmadığı için kamera
  tepenin içine girip sahneyi topraktan gösteriyordu. Arazide kapalı biçimli
  bir kesişim yok, o yüzden ışın boyunca 14 örnek yürünüp zeminin altına
  düşülen ilk yer bulunuyor. `_floor_at3` kullanıldığı için **rampalar da
  bedavaya** kapsandı — onlar da `TAG_WALL` olmadıkları için taramanın
  dışındaydı.

- ✅ **Rampa artık gerçek kama mesh'i (2026-08-25).** İki seçenekten birincisi
  seçildi. raylib'de kama primitifi yok, mesh'i tame kuruyor (`gen_wedge`);
  eğim tanımı `_ramp_h3` ile birebir aynı. Sarma yönü elle sıralanmıyor: her
  üçgen istenen normale göre kendini düzeltiyor — ters sarılmış bir yüz
  arkayüz ayıklamasıyla sessizce GÖRÜNMEZ olur, yani hata "hata yok" gibi durur.
  Denetim `tests/wedge_mesh_check.py` (build.sh suites içinde) üçgenleri C
  KAYNAĞINDAN okuyup sarma yönünü, kapalılığı ve eğimin fizikle aynı tanımda
  olduğunu ölçüyor.

#### 🟢 Oyun yapımı — motorun hâlâ vermediği şeyler (yayın için şart değil)

- ✅ **Düşman kaçınması geldi.** Maddenin istediği alt sınır ("en az bir
  engelden kaç davranışı") karşılandı: `chase3d` duvara değince bir yana
  BAĞLANIP kayıyor (`e.avoid`), yol açılınca bağlılık bitiyor. Yana seçim
  simetrik — hep aynı yana bakmak düşmanları duvar dibinde kümeliyordu.
  `chase_avoid3d(false)` ile kapatılabiliyor, varsayılan açık.
- ✅ **A\* yol bulma geldi (2026-08-26).** Kaçınmanın çözemediği şey kapandı:
  çıkmaz koridora giren düşman artık orada kalmıyor.
  `nav_build3d(hucre, pay)` / `yol_izgarasi3d` duvarlardan doluluk ızgarası
  kuruyor, `chase_path3d` / `yol_takip3d` onu izliyor. Saf Tulpar.
  - Izgara kurulu değilse ya da yol yoksa `chase3d`e DÜŞÜYOR — bilinen
    davranış, sessiz bir durma değil. `chase3d` varsayılan kalıyor: A* her
    çağrıda ızgara taraması demek, çoğu oyunun ihtiyacı yok ve varsayılanı
    değiştirmek yayınlanmış oyunların düşman davranışını haber vermeden
    değiştirirdi.
  - Yol düşman başına birkaç karede bir yenileniyor (`nav_repath3d`), her
    karede değil.
  - Sezgisel OKTİL: Manhattan sekiz yönlü ızgarada aşırı tahmin eder ve A*'ı
    en kısa yoldan saptırır.
  - **Köşe kesme yasak**: çaprazda iki ortogonaldan biri kapalıysa geçilmiyor,
    yoksa yol duvarın köşesinden sızar ve gövdesi olan ajan oraya sığmaz.
  - Yazarken ÜÇ gerçek hata çıktı, üçü de sessizdi: (1) ızgara yalnız
    duvarlardan kuruluyordu, oysa ajanlar duvarların dışında — başlangıç
    hücresi ızgara dışına düşüyor ve A* hiç aramadan "yol yok" diyordu;
    (2) kenar payı `pad`i saymıyordu, şişmiş duvar ızgara kenarına dayanıp
    cebi mühürlüyordu; (3) `scene3d_reset` nav durumunu temizlemiyordu, yeni
    sahne ESKİ duvarların ızgarasını kullanıyordu.
  - Testler AYIRT EDİCİ: aynı sahnede düz kovalama başarısız, A* başarılı
    olmak zorunda. Ölçüt "ulaşılan en yakın mesafe" — son mesafe yanıltıcıydı,
    çünkü iki katı gövde temas edince birbirini itip birlikte sürükleniyor.
    Köşe kesme ızgara ELLE kurularak sınanıyor (dünya geometrisiyle bu durumu
    üretmek hücre hizasına bağlı olurdu).
  - Örnek: `examples/scene3d_labirent.tpr` — Y tuşu A*'ı açıp kapatıyor,
    fark canlı görülüyor.
  ✅ **Veri odaklı erişim geldi (2026-08-31).** A* yalnız elle yazılan koddan
  erişilebiliyordu; editörün ürettiği `kovala` düz kovalamaya düşüyordu.
  Artık `kovala` davranışının bir bayrağı ("duvarlari dolas"), biçimde
  `"path": 1`. Izgara ihtiyaç anında tembel kuruluyor, bölüm değişince
  geçersiz kılınıyor.
  ⏸ **Kalan (DONDURULDU — sahne hattı 2026-09-22'den beri tulpar-engine
  deposunda; bu depoda iş açılmayacak):** ızgara statik — duvar TAŞINIRSA `nav_build3d` yeniden
  çağrılmalı. Artık sessiz değil: sahne denetimi hareketli duvar + yol bulma
  birlikteyken uyarıyor. Açık liste doğrusal taranıyor (ızgara tavanı 4096,
  yol birkaç karede bir hesaplandığı için ölçülebilir bir sorun değil).
- ✅ **Animasyon harmanlaması geldi (2026-08-25) ve N klibe genelleşti.**
  Geçiş bir `(a, b, w)` üçlüsü; "iki klip" hiç özel değildi, yalnız hedefi
  hesaplayan kural iki seçenekliydi. `anim_set3d`/`anim_auto3d`/`anim_now3d`.
  Geçiş DOĞRUSAL: üstel yumuşatmada ağırlık uca hiç varmaz, yani "boşta" pozu
  sonsuza kadar biraz koşu taşırdı. Kendi iskelet kodumuz yok — tek karelik
  geçici bir `ModelAnimation` kurulup raylib'in kendi skinning yolundan
  geçiliyor.
- ✅ **Kayıt/yükleme 3B'ye bağlandı.** `kayit_ac3d`/`save_progress3d` opt-in;
  rekor (`rekor3d`) ve tamamlanan bölümler diske yazılıyor, başlangıç ve
  oyun-bitti ekranları rekoru gösteriyor. `scene3d_arena` kullanıyor.
- ✅ **Gamepad `scene3d`'de.** Motor kolu kendiliğinden okuyor (sol çubuk
  hareket, sağ çubuk bakış, A zıpla, START duraklat); oyun tek satır girdi
  kodu yazmıyor. `gamepad_active3d`/`kol_bagli_mi3d` yalnız gösterge.
- ✅ **Menü/UI katmanı eklendi (2026-08-06, Faz 11).** Motor Faz 7-10'da
  "üstüne oyun yazılabilir" olmuştu ama **yayınlanabilir** değildi: oyun-bitti
  ekranı yalnız yazı basıyordu, hiçbir tuş iş yapmıyordu, tek çıkış pencereyi
  kapatmaktı.
  - **Ön koşul bir tame binding'iymiş.** raylib `InitWindow`'da çıkış tuşunu
    ESC'ye kuruyor: ESC'ye basılınca `WindowShouldClose()` true dönüyor ve
    döngü bitiyor — yani ESC Tulpar tarafında **yakalanamıyordu**. Duraklat
    menüsünün kurulamamasının tek sebebi buydu. `tm_exit_key(k)` eklendi
    (`exit_key`/`cikis_tusu`); `scene3d` `exit_key(K_NONE)` ile kestirmeyi
    kapatıyor ve ESC sıradan bir tuş oluyor.
  - **Başlangıç ekranı opt-in** (`menu3d(baslik, altbaslik)` /
    `baslangic3d`). Çağırmayan sahne bit-bit eskisi gibi doğrudan oyuna girer.
  - **Duraklat** her zaman açık (ESC/P/GERİ): Devam / Yeniden / Çıkış.
    Duraklatınca oyun **donar** — bakış, update, fizik, çarpışma ve parçacık
    hepsi atlanır; sahne yine çizilir.
  - **Oyun-bitti ekranı** artık gerçek: skor + "Tekrar Oyna" / "Çıkış".
  - **`restart3d()`** sırayla: bölüm varsa en küçüğüne döner, yoksa
    `on_restart3d(fn)` kancasını çağırır, o da yoksa yalnız skoru/durumu
    sıfırlar (belgelenmiş sınır — motor `setup`u tek başına tekrarlayamaz,
    çünkü setup kancaları da kaydediyor ve ikinci çalıştırma onları çoğaltırdı).
  - Her düğme **klavye + fare + dokunmatik** ile çalışır; menü açıkken imleç
    kilidi otomatik bırakılıyor (FPS modunda düğmeye tıklanamazdı).
  - Yan kazanç: `is_over3d()` / `bitti_mi3d()` ve `alive_count3d()` —
    arcade'de karşılıkları vardı, 3B'de yoktu.
  - Regresyon: 9 test (`tests/scene3d_engine.test.tpr`, 52 → 61; paket
    2026-09-22'de #341 ile silindi). Biri
    yazarken gerçek bir hata yakaladı: kanca `int` global'de saklanıyordu ve
    fonksiyon referansı natif i64'e kırpılıyordu — dosyadaki diğer kancalar
    zaten `var` kullanıyordu.

- ✅ **Bölüm seçimi ve "Devam" geldi (2026-08-31).** Kayıt sistemi bitirilen
  bölümleri ZATEN diske yazıyor ve kaldığın yeri (`unlocked_level3d`) ZATEN
  hesaplıyordu — ama hiçbir yer o cevabı sormuyordu: fonksiyon yalnız
  testlerden çağrılıyordu ve beş bölüm bitiren oyuncu ertesi gün yine 1.
  bölümden başlıyordu.
  Başlık ekranı artık **Başla / [Devam (Bölüm N)] / [Bölümler] / Çıkış**;
  koşullu düğmeler yalnız iş görebilecekleri durumda çıkıyor. Bölüm
  ızgarasında kilitli bölüm çiziliyor ama seçilemiyor (gizlemek "kaç bölüm
  var" bilgisini de götürürdü). Dağıtım konuma göre değil TÜRE göre.
  Detay: [[Scene3D]] "Menü katmanı".
- ✅ **Ayarlar ekranı geldi (2026-08-31).** Motorda ANA ses seviyesi yoktu —
  yayınlanmış bir oyunda sesi kısmanın yolu yoktu. Yeni tame binding'i
  `tm_master_volume` (`master_volume`/`ana_ses`) ses ve müziği birden
  ölçekliyor; seviye duraklat menüsündeki Ayarlar ekranından sürülüyor ve
  kayıt açıksa diske yazılıyor. Seviye ses aygıtı açılmadan önce de
  ayarlanabiliyor (C tarafında saklanıp aygıt açılınca uygulanıyor).
- ⏸ **Menü katmanının kalan eksikleri — DONDURULDU** (sahne/arayüz hattı
  2026-09-22'de tulpar-engine deposuna devredildi; bu depoda iş açılmayacak).
  arcade'de olan ama 3B'ye
  taşınmayanlar: rozet/başarım, skor tablosu, dil/FPS ayarı (dil sistem
  yerelinden geliyor, FPS'i motor sürmüyor — ikisi de "ayar" olarak
  eklenirse çalışmayan düğme olurdu).
  `on_hud3d` var ama her oyun kendi menüsünü elden yazıyor.
- ✅ **Tetikleyici bölge API'si geldi.** `trigger3d` / `trigger_sphere3d`
  (`bolge3d`/`bolge_kure3d`) + `on_enter3d`/`on_exit3d`/`on_stay3d`.
  Taklidin iki kusuru da kapandı: kanca artık çakışılan HER KARE değil
  girişte bir kez çağrılabiliyor (`trigger_once3d`), ve bölge ENTITY değil —
  çizilmiyor, slot yemiyor, geniş faza ve MTV çözümüne girmiyor.
- ✅ **Konumsal seste stereo yön geldi (2026-08-25).** Kameranın sağ ekseni
  `move3d`'nin girdi döndürmesiyle AYNI ifadeden geliyor; ayrışsalar "sağa
  yürü" ile "sağdan duy" farklı yönleri gösterirdi ve hata kamera döndükçe
  büyürdü. raylib'in pan'ı TERS (`left = pan`, yani pan 0 SAĞ kanal) —
  çeviri scene3d'de, `tm_sound_pan` bilerek raylib'in anlamını koruyor.
  Değer çalmadan ayrı hesaplanıyor, yani ses aygıtı olmadan sınanabiliyor.

#### ✅ Görsel — hepsi kapandı

- ✅ **Arazi katman boyama geldi.** Yükseklik çim→toprak→kar, eğim kaya —
  ikisi de fiziğin ZATEN kullandığı veri, yeni bir şey ölçülmüyor.
  `terrain_natural3d(tepe)` tek satırlık hazır palet; `terrain_layer3d(x,z)`
  oyun mantığına da aynı eşikleri veriyor (ayak sesi, hız, "karda mısın").
- ✅ **Su, gündüz-gece, bulut ve yıldızlar geldi.** Su dünya çapında tek yatay
  düzlem (vadiler artık kuru değil); gündüz-gece gökyüzü/güneş/ortam ışığı/sis
  rengini birlikte sürüyor ve GÖLGELER bedava dönüyor (gölge haritası güneşin
  yönünden türüyor). Bulut ve yıldızlar gökyüzü shader'ında prosedürel —
  ayrı çizim yok, dolayısıyla dağlar onları doğru örtüyor.
- ✅ **Parçacıklarda dönme ve doku atlası geldi (2026-08-25).** Atlas flipbook
  olarak oynuyor (kare ömürle ilerliyor, SON KAREDE kalıyor — sarmak patlamayı
  ölürken yeniden başlatırdı). Dönme VARSAYILAN KAPALI: dokusuz parçacık dolu
  bir karedir ve dolu kare dönünce silueti değişir, varsayılanı açmak
  yayınlanmış oyunların görünüşünü haber vermeden değiştirirdi.

#### 🟢 Yayın ve belgeler

- ✅ **3B oyunlar `tulparlang.dev/oyunlar`'da yayında.** `3d_collector`,
  `3d_robot`, `3d_models`, `3d_primitives` (web deposunda `b1808b8`).
- ✅ **`scene3d` ve editör belgeleri yazıldı.** Starlight'ta
  `games/{overview,scene3d,editor}` (TR+EN). 197 API adının hepsi motora
  karşı doğrulandı — uydurma ad yok.
  ✅ **Dal birleştirme KAPANDI:** tulpar-lang-web PR #18 (2026-09-11) ile
  birleşti; `games/*` sayfaları master'da ve yayında.
- ✅ **3B örneklerin İngilizce ikizi geldi (2026-08-25).** 15 dosya:
  8 `scene3d_*` + 7 `tame3d_*`. Yan bulgu: `examples/en/` HİÇ test
  edilmiyormuş — koşucu yalnız `examples/*.tpr` üzerinde geziyordu, yani
  ikizler kaynaktan ayrışsa kimse görmezdi. Artık hepsi koşuyor.
  **Güncelleme 2026-09-28:** bu artık YANLIŞ — 2026-09-22'den beri
  `build.sh test`'teki `GRAFIK_DESEN` tame/arcade/scene3d import eden her
  örneği atlıyor; `examples/en/`'in 30 dosyasının 30'u bu yüzden hiç
  derlenmiyor (koşum "N sahne/arayuz ornegi atlandi" satırında sayıyor).

#### 🟢 Temizlik

- ✅ **Windows shim'leri: KARAR VERİLDİ, iş yok.** Dallar bilerek duruyor;
  sökmek soketler/thread'ler/dl/yollar boyunca büyük ve riskli bir refactor,
  kazancı yok. **Güncelleme 2026-09-28:** "bakımsız ve test edilmemiş"
  artık doğru değil — Windows 2026-09-21/22'de geri geldi (#340/#341) ve
  shim'ler `build-windows` CI işinde derlenip örnekler + suites ile koşuyor.
- ✅ **`%` operatörü geldi (2026-08-24).** `mod()` duruyor ve ikisi AYNI
  sonucu veriyor (işaret bölünenden, C ile aynı). Ondalıkta `fmod`.
  Maddenin şikâyet ettiği "sessizce kesen sözcükleyici hatası" da ayrıca
  düzeltildi: ayrılmış kelime bir ad olarak kullanılınca tanı artık SUÇLU
  KELİMEYİ söylüyor (`int tip = 5`, `func f(ad, metin)`), alakasız bir
  "fonksiyon bulunamadı" değil.

### Dil seviyesi

- ✅ **Tipli struct dizisi `Dusman[]` (2026-09-21, P1.1 — `plans/08_oyun_dili_p0.md`).**
  Elemanlar ardışık + kutusuz (`ObjStructArray`); `d[i].x` satır içi eleman
  işaretçisi + GEP. Paralel dizi zorunluluğunu bitirir: `benchmarks/dusman_dizisi`
  2000×500 karede **7,2 ms**, aynı işi yapan 11 paralel dizi 10,8 ms (ilk,
  çağrılı yazım 13,7 — yerinden ettiği yazımdan yavaştı, satır içine alındı).
  Eleman struct'ı yalnız int/bool/float alanlı olabilir. `tests/struct_dizisi.test.tpr`
  10/10, `tests/struct_dizisi_hatalari.sh` 5/5, `examples/45_struct_dizisi.tpr`.
- ✅ **Çoklu dönüş / tuple (2026-09-21, P0.1 — `plans/08_oyun_dili_p0.md`).**
  `func f(): (float, float) { return a, b; }`, `float x, y = f();`,
  `x, y = f();`, `var q, r = bol(17, 5);`. Ayrıştırıcı şekeri: tip listesi
  için sentezlenmiş struct (`__tup_float_float`), P0.3 sayesinde native
  res-ptr → sıfır tahsis (IR kanıtı). Bildirim sırası önemsiz (ön tarama).
  v1 sınırı: sağ taraf aynı dosyadaki adlandırılmış fonksiyonun doğrudan
  çağrısı; tuple tek değişkene bağlanamaz. `tests/tuple_return.test.tpr`
  11/11, `tests/tuple_hatalari.sh` 9/9, `examples/44_coklu_donus.tpr`.
- ✅ **Float alanlı struct kutusuz (2026-09-21, P0.3 — `plans/08_oyun_dili_p0.md`).**
  `struct_is_trivially_unboxable` artık `float`ı da kabul ediyor: alan
  başına 8 baytlık skaler yuva (`i64` / `double`), yerleşim değişmediği
  için `ObjStruct` bit-kopyası aynı. *(2026-09-29 notu: artık her alan 8
  bayt değil — `f32`/`i32` alanlar 4 bayt (#414), `@repr(C)` struct'ta
  `bool` 1 bayt (#418); struct dizisinin eleman adımı `sizeof(T)`.)* `benchmarks/vec3_sum` 1671,8 → 49,5 ms
  (C 6,5). Üç eski sessiz hata da kapandı: bütün-struct yeniden atama
  (0 okunuyordu), bildirimde kopya (SIGSEGV), fonksiyondan struct global
  erişimi (çalışma zamanı hatası) — üçü int struct'ta da vardı.
  `tests/struct_float.test.tpr` 10/10. Kalan: `str`/iç içe alanlar kutulu,
  typed struct dizisi yok (P1).
- ✅ **`enum` eklendi (2026-09-21, P0.2 — bkz. `plans/08_oyun_dili_p0.md`).**
  `enum Ekran { MENU, OYUN, DURAKLAT = 5, AYAR }` → 0, 1, 5, 6; `Ekran.MENU`
  **ayrıştırmada** IntLiteral'e katlanır, `Ekran` tip adı `int` demektir
  (değişken/parametre/dönüş/struct alanı). Bildirim sırası önemsiz (ön
  tarama); `sayım`/`sayim` Türkçe takma ad. Neden: motorun oyun betiği durum
  makinelerini `int EKRAN_MENU = 0;` sihirli sayılarıyla yazıyordu. v1 sınırı:
  yalnız üst düzey ve aynı dosya; nominal değil (int ile karışır, `match`
  tamlık uyarısı yok). `tests/enum.test.tpr` 7/7, `tests/enum_hatalari.sh` 6/6
  (suites içinde), `examples/43_enum.tpr`.
- ✅ **StringBuilder canlandırıldı (düzeltildi 2026-07-21).** `sb_append`
  VMValue argümanını ham {i32,i64} aggregate deklarasyonuyla değerle
  geçiriyordu — `llvm_make_vmvalue_func_type`'ta belgelenen SysV lowering
  tuzağı (socket_server'ı vaktiyle çökerten aynı sınıf) — callee bozuk değer
  alıp ilk `sb_append`'te segfault ediyordu. lib/examples hiç kullanmadığı
  için görünmezdi (ölçünce çıktı). Artık `aot_*_ptr` pointer ABI'siyle
  geçiyor; tüm `sb_*` girişleri null-handle korumalı; belgelenmemiş
  `StringBuilder(capacity)` yaratıcısı LSP tablosuna eklendi.
  `tests/stringbuilder.test.tpr` 4/4.
- ✅ **write_file/append_file bool sözleşmesi (düzeltildi 2026-07-21).**
  İkisi de typeinfer+LSP'de `-> bool` ama runtime koşulsuz VOID dönüyordu —
  başarısız yazma (olmayan dizin, izin yok) başarıdan ayırt edilemiyordu.
  Artık yalnız dosya açılıp her byte yazılınca true. `tests/file_io.test.tpr`
  4/4.
- ⚠ **2026-09-27 yeniden ölçüm (strict sözleşme, K123):** aşağıdaki 07-21
  kaydının iki satırı strict flip'ten (2026-09-10) sonra BAYAT: `int / 0`,
  `int % 0` ve dizi sınır dışı okuma/yazma artık **fırlatıyor** (`try/catch`
  yakalar, yakalanmazsa çıkış 1) — "sessiz 0 / nötr değer" değil. `mod(x, 0)`
  ise hâlâ sessizce 0 dönüyordu (çıkış 0) ve `%` ile ayrışıyordu;
  `mod(INT64_MIN, -1)` SIGFPE ile tek kelime etmeden ölüyordu (çıkış 136),
  ondalıkta `mod(x, 0.0)` 0.0 dönerken `x % 0.0` NaN. Düzeltildi: `mod()`
  üç kolda da `%`'nin aynısı, sayı olmayan argüman fırlatır
  (`tests/modulo.test.tpr` +4). Değişmeyenler yeniden ölçüldü ve aynı:
  `float / 0` → inf, int64 `max + 1` → wrap, `toInt("12abc")` → 12,
  `sqrt(-1)` → NaN, `round(±2.5)` → ±3, `split("a,,b")` → 3 parça, boş
  iğneyle `replace` no-op, `substring` ters → "" / taşma kırpılır, `ord`
  sınır dışı → -1 (fırlatmaz), `pop(boş)` → 0 (fırlatmaz). Yan bulgu: NaN
  için `n != n` **false** dönüyor (IEEE: true; `n == n` doğru biçimde false).
- ✅ **Ölçüldü, bug ÇIKMADI (2026-07-21 taraması):** *(Bu kaydın sıfıra
  bölme ve dizi sınırı kısmı 2026-09-10 strict flip'inden beri BAYAT: int
  `x / 0`, `mod(x, 0)` ve sınır dışı dizi okuma/yazma artık fırlatıyor,
  yakalanmazsa exit ≠ 0 — 2026-09-28'de yeniden ölçüldü. `pop(boş)` → 0
  değişmedi.)* sıfıra bölme (int→0
  sessiz, float→inf IEEE, mod(x,0)→0 — tanımlı davranış), int64 wraparound,
  toInt/toFloat strtol-önek semantiği, sqrt(-1)→NaN, round-half-away,
  string kenarları (split boş parça korunur, replace boş-needle no-op,
  substring ters→"" / taşma clamp, ord sınır→-1), dizi kenarları
  (out-of-bounds oku/yaz "Runtime Error" mesajı + nötr değer/no-op, pop
  boş→0, diziler referans tipi), thread+mutex (2×1000 artış = 2000 doğru),
  base64/sha1/gzip/secure_token/randint(inclusive)/env, 10K özyineleme,
  100K dizi, 1K-key json round-trip. `range(n)` tek-arg (0..n-1) — typecheck
  2-arg çağrıyı yakalıyor. **Etkileşimli katmanlar da ölçüldü (2026-07-21,
  temiz):** TUI PTY altında uçtan uca (`tests/tui_pty_smoke.sh` 10/10 —
  alt-ekran/imleç/senkronize-çıktı ANSI'leri, 80x24 boyut, kuyruklu tuş,
  ok-tuşu decode, read_key_timeout gerçekten bekliyor: stdin-EOF'ta erken
  dönüş sadece kapalı stdin'de); WebSocket maskeli istemci frame'i
  (`tests/ws_masked_client_smoke.py` — RFC 6455 zorunlu client-masking'i
  unmask edilip eko ediliyor; accept-key RFC vektörü birebir); `tulpar
  debug` DAP initialize el sıkışması düzgün Content-Length framing'iyle
  yanıt veriyor. Ayrıca regex ailesi (match=tam-eşleşme,
  search=alt-dize, capture grupları, bozuk desen güvenli — davranış doğru ama
  typeinfer+LSP kaydı eksikti, tamamlandı: `tests/regex.test.tpr` 4/4), TUI
  metin yardımcıları (display_width UTF-8 doğru, fit_width elipsli kesme,
  style ANSI) ve parse_query (%20 decode, boş değer korunur) ölçüldü — temiz.
- ✅ **try/catch handler hijyeni (düzeltildi 2026-07-21).** try'dan `return`/
  `break`/`continue` ile çıkış setjmp handler frame'ini stack'te bırakıyordu →
  sonraki `throw` yok olmuş stack frame'e longjmp ediyordu ("longjmp causes
  uninitialized stack frame" abort). Codegen artık açık try sayısını izliyor
  (`backend->try_depth`): `return` hepsini pop eder (ifade değerlendirildikten
  SONRA — `return f();` kendi try'ına throw edebilir), `break`/`continue`
  döngü-girişindeki derinliğe kadar pop eder, lambda gövdesi try+loop takibini
  sıfırlar (dış frame'i pop edemez / dış döngüye branch edemez). Ayrıca çıplak
  `throw` sonrası aynı block'a kod üretimi "Terminator in middle of basic
  block" verification hatası veriyordu — throw artık break gibi ölü devam
  block'u açar. `tests/try_catch.test.tpr` 5/5.
- ✅ **Closure'lar native-yol fonksiyonlarında ve top-level'da ÇALIŞIYOR
  (düzeltildi 2026-07-21).** İki sessiz-yanlış-sonuç bug'ı: (1) tüm-int imzalı
  fonksiyon (`func f(): int`) gövdesinde lambda varken native i64 hızlı yola
  giriyordu — native yolun closure desteği yok, çöp sayı üretiyordu; yeni
  `expr_has_lambda` gate'i değer-pozisyonunda lambda görünce boxed codegen'e
  düşürür. (2) capture slot'ları yalnız fonksiyon/lambda düğümleri için
  hesaplanıyordu, program kökü için asla — top-level for-init değişkenini
  (`for (int k…) { var g = () => k; }`) yakalayan lambda hiçbir şey çözemeyip
  nullptr dönüyordu (globaller zaten çalışıyordu). Program kökü artık aynı
  capture analizini alıyor ve `main` gerekirse env array ayırıyor. Semantik
  not (**2026-11-26'da DEĞİŞTİ**, RFC C1): döngüde üretilen closure'lar artık
  iterasyon başına bağlama alır (JS `let`); eskiden frame'in TEK slotunu
  paylaşıp son değeri görüyorlardı. Döngüden önce bildirilen yakalanan
  değişken paylaşılır. `tests/closure_edges.test.tpr` 5/5 + top-level kontrol,
  `tests/dongu_kapanis.test.tpr` 12/12 (Decisions.md).
- ✅ **`parse_iso8601` imkânsız takvim gününü reddediyor (düzeltildi
  2026-07-21).** Gün yalnız 1..31 aralık-kontrollüydü; days-from-civil formülü
  "2026-02-30"u sessizce 2 Mart'a normalize ediyordu (diğer her bozuk girişe -1
  veren parser için veri-bozulması tuzağı). Artık ayın gerçek uzunluğu + tam
  Gregoryen artık-yıl kuralı (4 evet / 100 hayır / 400 evet) doğrulanıyor:
  2024-02-29 ve 2000-02-29 geçer; 2025-02-29, 1900-02-29, Nisan 31, Şubat 30
  → -1. `tests/datetime.test.tpr` 3→6.
- ✅ **`contains()`/`indexOf()` dizide çalışıyor (düzeltildi 2026-07-20).** İkisi de
  string-only'di; dizi haystack sessizce reddediliyordu (`contains([1,2,3],2)`→false,
  indexOf→-1 + yanlış typecheck uyarısı). Artık diziyi değere göre de arıyorlar
  (int/float/bool/string) — `contains([1,2,3],2)`→true, `indexOf(["a","b"],"b")`→1;
  string-substring davranışı değişmedi. Typeinfer imzaları polymorphic.
- ✅ **Float→string en-kısa-round-trip (düzeltildi 2026-07-20).** `toString(1000000.5)`
  → "1e+06" veriyordu (`%g` 6 basamak → kesir kaybı + bilimsel gösterim); float 32-bit
  olduğu için sabit yüksek precision da gürültü gösteriyordu (3.14 → "3.14000010490417").
  *(Bugün `float` 64-bit double: 2026-09-28'de `0.1 + 0.2` → `0.30000000000000004`,
  `3.14` → `3.14`; aşağıdaki float32 örnekleri o günün.)*
  Artık aynı float32'ye round-trip eden en kısa ondalık basılıyor (`aot_format_float`;
  toString/print/concat/JSON ortak): 3.14→"3.14", 1000000.5→"1000000.5", 0.1+0.2→"0.3".
- ✅ **String sıralama karşılaştırması (`<`,`>`,`<=`,`>=`) ÇALIŞIYOR (düzeltildi 2026-07-20).**
  `vm_binary_op`'ta string/string çifti `default: VM_BOOL(0)`'a düşüyordu → sıralama
  operatörleri hep false, string dizisi sıralama sessizce hiçbir şey yapmıyordu
  (`==`/`!=` zaten strcmp kullanıyordu). Dördü artık `strcmp` ile lexicographic
  karşılaştırıyor; `"apple" < "banana"` true, string dizisi bubble/insertion sort çalışıyor.
- ✅ **Non-trivially-unboxable struct dönüşü + iç içe struct ÇALIŞIYOR (düzeltildi 2026-07-20).**
  float/string/nested alanlı struct boxed VM_OBJECT'tir; call-site ve `return`
  codegen'i native res-ptr ABI varsayıyordu → `P e = mk(1.5,2.5)`, `push(a, mk())`,
  `arr[i] = mk()` sıfır dönüyordu ve struct-alanlı struct (`Body{V pos}`) hiç
  çalışmıyordu. Native res-ptr yolu artık yalnız `struct_is_trivially_unboxable`'a
  gate'li; diğerleri normal boxed VMValue dönüşü olarak akıyor. İç içe struct
  round-trip yapıyor (`bs[0].pos.x`, `bs[0].mass=99`); float/string/mixed struct
  constructor'dan dönebiliyor. int/bool struct native hızlı yolu değişmedi.
- ✅ **Metot çağrısı her alıcıda ÇALIŞIYOR (düzeltildi 2026-07-20).**
  `recv.method(args)` artık düz kimlik dışında dizi-elemanı (`ents[i].area()`)
  ve çağrı-sonucu (`mk(3,5).area()`) alıcılarda da çalışıyor (eskiden "Null
  closure" çökmesi). Parser `<expr>.<name>(args)`'ı her alıcı için yeniden
  yazar; `resolve_qualified_call` kimlik-olmayan alıcıyı doğrudan metot-dispatch'e
  (`name(recv, args)`) yönlendirir (alias olamaz). Boxed struct alıcı (dizi
  elemanı) struct parametresine unpack edilir (`emit_unpack_boxed_struct_into`).
  Not: field'da saklı closure'ı `.()` ile çağırmak desteklenmez (metot-dispatch
  olur → "fonksiyon bulunamadı").
- ✅ **`call(fn, a, b, …)` N-argüman dispatch ÇALIŞIYOR (düzeltildi 2026-07-20).**
  Eskiden dinamik dispatch yalnızca 0/1 argüman biliyordu; 2+ arg segfault'tu
  (codegen fazlalıkları yutuyor, boxed hedef geçilmeyen pointer'ı çöp okuyordu).
  `aot_call_dynamic_n` + `aot_invoke_boxed_n` (runtime_bindings.cpp) hedefin
  **kayıtlı arity**'sine göre 0–8 arg dispatch eder (eksik→VOID, fazla→atılır,
  wasm tipli `call_indirect` dahil güvenli); codegen `argument_count>=3` dalı +
  typeinfer'de `call` variadic. Wings `call(handler, req)` (tek-arg) regresyonsuz.
  **Sonuç:** callback'ler artık 0-arg olmak zorunda değil. Repro + 76 örnek yeşil.
- ✅ **Dizideki (int/bool) struct'a alan geri-yazma ÇALIŞIYOR (düzeltildi 2026-07-20).**
  `push(ents, mk()); ents[i].x = ents[i].x + 5` artık çalışıyor. Trivially-unboxable
  struct (tümü int/bool) native LLVM aggregate'e iner; diziye girince statik tip
  kaybolur ve `arr[i].x` dinamik string-key araması olur — compact ObjStruct bunu
  karşılamaz. Float-alanlı struct'lar zaten VM_OBJECT olduğu için çalışıyordu; fix
  int/bool struct'ı push/array-literal boxlamasında **aynı string-key'li VM_OBJECT**'e
  çevirir (`box_native_struct_as_object`, llvm_backend.cpp). Statik `s.x` yolu
  değişmedi → regresyon yok (76 örnek + 8 arcade testi yeşil). **Geri çıkarma da
  tamam:** `Ent e = ents[i]` artık saklı alanları değer-semantiğiyle kopyalıyor
  (`aot_struct_unpack_named` — string-key VM_OBJECT'i ada göre çözer, `match`
  öznesinin ObjStruct'ını konuma göre; codegen alan-adı tablosu emit eder).
- ✅ **Lambda + closures (AOT) ÇALIŞIYOR.** `(int a, int b) => a + b`
  lambda'ları, outer-scope capture'lı closure'lar (`make_counter`,
  `make_adder`, sayaç mutasyonu), higher-order ve nested kullanım,
  ayrıca top-level `var f = (..) => ..` hepsi AOT'ta yeşil
  (`tests/closure_basic.test.tpr` 3/3, `tests/closure_capture.test.tpr`
  4/4). Closure modeli: heap env array (slot 0 = parent env, slot 1+ =
  yakalanan değişkenler) + `aot_create_closure`/`aot_call_closure` +
  `analyze_module_captures` capture analizi.
  - **Kök bug (çözüldü):** capture analizi + env codegen vardı ama
    `vm_array_set` 16-baytlık VMValue'yi **değer-geçişiyle** alıyordu;
    SysV/MinGW struct-arg ABI'sinde payload eightbyte düşüyor → her
    yakalanan değişken sessizce 0'a sıfırlanıyordu. Fix: env yazımı
    `vm_array_set_aot_ptr_wrapper` ile **pointer-geçişine** çevrildi
    (`vm_array_push` gibi); ayrıca `codegen_typed_expr`'in
    `AST_IDENTIFIER`'ına ve `AST_VARIABLE_DECL`'e captured-var dalları
    eklendi, `aot_call_closure`'daki `[DEBUG]` print'leri kaldırıldı.
  - **Not:** AOT tek yürütme yolu (AOT-only); VM kaldırıldığı için
    "VM closure paritesi" diye bir iş artık yok.

- ✅ **Pattern matching / `match` ifadesi ÇALIŞIYOR.** Rust-stili
  `match subject { 1 => "a", _ => "f" }`. Hem ifade (değer döndürür,
  `str g = match score {…}`) hem statement pozisyonunda; int/str/bool
  subject + `_` wildcard; arm gövdesi expr veya blok. AOT'ta yeşil
  (`tests/match.test.tpr` 6/6, `examples/33_match.tpr`).
  Pattern'lar: literal, `_` wildcard, `|`-alternatif (`1 | 2 | 3`) ve
  inclusive range (`10 .. 20`). Lowering: subject bir kez değerlendirilir
  (VM'de temp local slot), her atom `==`/range/OR testiyle if-else
  zincirine iner. `match` artık ayrılmış keyword (TR: `eşle`/`esle`),
  `..`=`TOKEN_DOTDOT`, `|`=`TOKEN_PIPE`.
  - ✅ **Destructuring ÇALIŞIYOR (v1.2).** Array `[a, b]`, `[0, x]`
    (literal kısıtı), `[head, ..rest]` (rest binding), `[]`; json object
    `{x, y}` / `{role: "admin", id}`; typed struct varyantları
    `Point{x, y}` / `Circle{r: 0}`. Bare identifier = binding, literal =
    kısıt, `_` = yoksay. Lowering iki aşamalı guard'a iner (tip+uzunluk →
    oku+bind+kısıt); typed-struct subject heap'e box'lanıp alan-indeksiyle
    okunur (`aot_struct_type_is`/`aot_struct_get_field_ptr`), json key ile
    (`vm_get_element`), rest `aot_array_slice` ile. Arm-scoped binding'ler
    bir sonraki arm'a sızmaz. İç içe (nested) destructuring de çalışıyor
    (`{center: {x, y}, radius}`, `[[a, b], [c, d]]`, derin literal kısıt):
    matcher özyinelemeli — her seviye okumadan ÖNCE tip-kontrolü yapıp
    uyuşmazlıkta `fail_bb`'ye dallanır (yanlış-tipli değerden okuma →
    sahte "invalid index" hatası önlenir). `tests/match_destructure.test.tpr`
    12/12, `examples/36_match_destructure.tpr` PASS.

- ✅ **Boxed değer üzerinde tekli `-` ÇALIŞIYOR.** `-o["id"]` /
  `-json_field` (runtime-tipli değer) artık doğru negatifleniyor. Eski
  hata: unary-minus codegen'i VMValue'nun payload'ı (alan 2) yerine
  hizalama pad'ini (alan 1, `[4 x i8]`) çıkarıp 4 byte'ı double'a
  bitcast ediyordu → LLVM "Invalid bitcast". `tests/unary_boxed.test.tpr`
  4/4.

- ✅ **Generics (2026-11-26) — tip silme.** `func f<T, U>(T x, U[] ys): T`,
  `struct Kutu<T> { T deger; }`, `Kutu<int> k`. Kodgen `T`'yi tipsiz (kutulu),
  `T[]`'yi `array` görür — tek gövde, monomorfizasyon YOK (Decisions.md "Jenerikler: tip silme").
  Typeinfer `T`'yi çağrı yerinde bağlar: çelişki hata (`ayni(1, "iki")`),
  dönüş tipi bağlanan `T` (`str s = ilk([1, 2])` hata); açık tip argümanı
  `ilk<int>(xs)` / `bos<str>()`. Sınırlar: jenerik struct alanının okunan tipi bilinmeyen,
  struct tipli argüman `T`'ye bağlanmıyor. `tests/jenerik.test.tpr`,
  `tests/jenerik_hatalari.sh`, `tests/typeinfer/*/…jenerik…`.
- ✅ **Güvenlik ağı (2026-11-26).** Altın çıktı + `-O0`/`-O3` karşılaştırması
  (`tests/altin_cikti.py`, `TULPAR_AOT_OPT`), sarkan işaretçi zehri
  (`TULPAR_ARENA_ZEHIR`, `tests/sarkan_isaretci.sh`) — ilk koşuda async ARC/arena
  sınırını ve `thread_create("ad")` no-op'unu buldu (düzeltildi).
- ✅ **FFI v1 (2026-11-26).** `ptr`, `fn(...)` C-ABI geri çağrı trampolini (K305),
  `cbool` (C `_Bool`), `tulpar bindgen başlık.h` (zlib 80/82, SDL_video 112/114),
  struct DEĞER geçişi (K304: x86-64 SysV / AArch64 / Win64 C ABI'si; Android ve web'de
  derleme hatası).
- ✅ **Profilleyici (2026-11-26).** `tulpar --profile`: öz/kapsayıcı süre, çağrı,
  arena baytı, folded yığın (`tests/profil_smoke.py`).
- ✅ **Dil tanımı v0 + paket imzası (2026-11-26).** `docs/SPEC.md` (örnekleri
  `tests/spec_ornekleri.py` koşar); `tulpar pkg keygen/sign/verify` + `[trust]`.
- ✅ **Async bellek sözleşmesi (2026-11-27, #504/#505).** Coroutine'ler ayrı arena
  bağlamında, coroutine'de açık nokta `await`'i aşamaz, `gather` argümanı kaçar, promise
  bölgede (`promoted_promises`), async'ten ARC çıktı. `tests/async_arena.sh` (üç platform).
- ✅ **İşçi thread belleği + Bellek RFC uyum testleri (2026-11-27).**
  İşçi arenası ve 64 KB başlık tamponu thread bitince bırakılmıyordu: 1000 thread
  +1 GB heap, `listen_async` 2000 yeni bağlantıda +2,2 GB (artık +125 KB). Thread
  bitince kesin ölü bloklar bırakılıyor; işçinin ilk bloğu 4 KB (noktasız işçi ~5 KB
  tutar). Eksik uyum testleri: Kural 4.2 (noktayı aşan yerel, zehir), 6.1
  (`tests/muteks.test.tpr`), 6.4 (`tests/thread_bellek.test.tpr`), 7.1/7.2
  (`tests/wings_baglanti_bellek_smoke.py`: throw → 500, sonra 200, heap düz).
  `sarkan_isaretci` artık Windows'ta da koşuyor.
- ✅ **Thread yaşam katmanı (2026-11-30).** Üç ömür: süreç > thread > kontrol noktası.
  İşçinin nokta dışı ayırmaları thread ömürlü; global'e / kalıcı kaba yazılırken
  kopyalanır, thread bitince arena, kaplar, argüman kopyası ve async bağlamı tamamen
  bırakılır. 1000 thread: noktasız işçi 4 609 → 78 KB, json argümanlı 5 281 → 78,
  async işçi 5 331 → 78 (taban: thread kaydı). Kaçış yolları (dizgi, kap, anahtar,
  kapanış, struct dizisi, iç thread, async) zehir kipinde sınanıyor; beş sabotaj
  kırmızı. `tests/thread_bellek.test.tpr` 8 test.
- ✅ **D3 derinlik katmanı (2026-11-30).** İç içe kontrol noktalarında dış noktanın kabına iç
  noktadan yazılan değer (dizgi, kap, anahtar, kapanış) ve sığ arena kabının büyüyen tamponu
  iç drop'ta bırakılıyordu (normal kipte bile çöp/`null`/`<object>`, bir desende SIGSEGV).
  Artık değer kabın derinliğine kopyalanıyor, kopya o derinlikte bırakılıyor (20 000 tur × 80
  iç içe kopya: heap +1 KB). Nokta dışında kurulan arena kabına (`fromJson`/`keys`/`range`)
  nokta içinden yazma da düzeldi. Noktayı aşan **yerel** (Kural 4.2, `acc = acc + x`) de:
  `arena_save` çağıran fonksiyonda derleyici yerelin bildirim derinliğini saklıyor, atamayı o
  derinliğe kopyalıyor (nokta açmayan fonksiyonda kod yok — 40 örnek bayt bayt aynı). Bedel:
  nokta dışında bildirilen yerelin kopyası kalıcı (elle `persist()` kadar). K131 lint'i
  kaldırıldı. `tests/d3_derinlik.test.tpr` 23 test; sabotajlar ve bariyersiz kontrol kırmızı.
- 🟡 **Noktayı aşan yerel, kalan kollar.** Noktayı başka fonksiyonda açan desen (yardımcı
  `arena_save`'i döndürüyorsa) kopyalanmıyor; nokta dışında bildirilen yerele döngüde atama
  her turda bir kalıcı kopya bırakıyor (çerçeve ömrü yok).
- ✅ **Wings evented (2026-11-26).** Bloklamayan yazma, pipelining düzeltmesi,
  `evented_workers(n)` çok çekirdek; gecikme histogramı Wings Serve Modes.md'de.
- ✅ **Result + `?` (2026-11-26).** `import "sonuc"` (ya da `"result"`):
  `tamam(v)`/`hata(e)` (`ok`/`err`), `ac`, `ac_yoksa`, `donustur`, `sonra`,
  `sarmala`; `match r { {tamam: true, deger} => …, {hata} => … }`. `?`
  ayrıştırıcı şekeri: fonksiyonda `int x = f()?;` hata ise aynı sonucu döner.
  Yalnız deyim sonunda (bildirim/atama/return/ifade). `tests/sonuc.test.tpr`.

- ✅ **`async/await` (AOT) ÇALIŞIYOR.** `async func f(){ await sleep_async(10);
  return 1; }`, `var p = f(); int r = await p;`. Gerçek kooperatif eşzamanlılık:
  bir coroutine `await`'te askıya alınırken diğerleri çalışır (10ms timer'lı
  task, 20ms'liden önce yerleşir — `examples/34_async.tpr` çıktısıyla doğrulandı).
  `tests/async.test.tpr` 8/8 yeşil, `examples/34_async.tpr` + `examples/35_gather.tpr`
  suite'te PASS.
  - **Mimari (state-machine DEĞİL):** stackful coroutine + event loop
    (`runtime/tulpar_async.{h,cpp}`). POSIX `ucontext` / Windows Fiber ile
    yığın takası → compiler dokunuşu minimal (CPS/state-machine transform yok).
    `async func` boxed `t_<name>(ret*,args*)` ABI'ye zorlanır; çağrı
    `aot_async_spawn` ile coroutine başlatıp promise döndürür; `await`
    `aot_await` ile yield eder; `sleep_async(ms)` bloklamayan timer; program
    sonunda `aot_event_loop_run()` kalan task'ları drene eder.
  - **Promise:** yeni `OBJ_PROMISE` obj tipi (`vm.hpp`), `arena_allocated=1`
    ile ARC erken-free etmez (scheduler raw pointer tutar).
  - ✅ **`gather(...)` ÇALIŞIYOR.** `var r = await gather(a, b, c);` — N promise'i
    eşzamanlı bekler, sonuçları **argüman sırasında** dizi olarak verir (toplam
    süre `max(task)`, `sum` değil). Promise olmayan argümanlar olduğu gibi geçer.
    Bir gather-coroutine her çocuğu sırayla `await` eder; çocuklar zaten kuyrukta
    olduğundan paralel ilerler (`aot_gather`, `runtime/tulpar_async.cpp`).
  - ✅ **Gerçek async I/O — async HTTP client ÇALIŞIYOR.**
    `http_request_async(method, url, body)` (ve `lib/http_client.tpr`'deki
    `http_get_async`/`http_post_async`/`http_put_async`/`http_delete_async`
    sarmalayıcıları) bloklamayan bir promise döner; istek bir **worker thread
    pool** üzerinde koşarken event loop diğer coroutine'leri pompalamaya devam
    eder. Worker yalnızca ağ bacağını (`http_request_url`) yapıp std::string
    doldurur; ana thread tampondan VM nesnesini kurup promise'i settle eder —
    scheduler'a worker'dan dokunulmaz, devir tek atomik bayrakla olur. Loop
    entegrasyonu `aot_io_register(poll, ud)` ile (`runtime/tulpar_async.cpp`):
    `loop_step` her tick I/O kaynaklarını yoklar, hiçbir şey hazır değilken
    `kIoPollMs`=1ms ile bekler. Havuz boyutu 4 (env `TULPAR_HTTP_POOL`).
    `examples/37_async_http.tpr` (gerçek concurrency, yerel sunucu thread'i)
    suite'te PASS; in-flight HTTP sırasında timer-tabanlı coroutine'in
    ilerlediği doğrulandı.
  - ✅ **Async fn parametre limiti 8 → 16.** `call_user_fn` (tek arity-bağımlı
    nokta; codegen zaten flat VMValue array + argc ile çağırıyor)
    `runtime/tulpar_async.cpp` içinde 9–16 case'leriyle genişletildi. 16 param +
    karışık tip doğrulandı (`/tmp` smoke). >16 hâlâ net hata mesajı verir.
    **Güncelleme 2026-09-27:** "net hata mesajı" yanıltıcıydı — mesaj basılıp
    `0` dönüyor, süreç 0 ile çıkıyordu. Switch artık `call()`/kapanışla ortak
    (`src/vm/boxed_call.hpp`), tavan **32**, üstü çağrı yerinde fırlatır;
    9–20 ve 33 parametre `tests/async.test.tpr`'de kalıcı test.
  - ✅ **reject/try hata yayılımı ÇALIŞIYOR.** Bir `async func` içindeki
    yakalanmayan `throw` promise'i **reject** eder (state=2); `await` reject'i
    bekleyen tarafta (coroutine veya main) yeniden fırlatır → normal `try/catch`
    ile yakalanır, yakalanmazsa "Uncaught Exception" + exit(1). `gather`
    çocuğunun reject'i de gather-await'inde yayılır. Çözüm: `setjmp/longjmp`
    exception stack'i **coroutine-aware** yapıldı — her coroutine kendi
    `EhContext`'ine sahip (`aot_eh_context_new/free/swap`,
    `src/vm/runtime_bindings.cpp`); `resume()` her dilimde bağlamı takas eder,
    `task_body` bir kök handler kurar (`runtime/tulpar_async.cpp`). Böylece
    askıdaki bir coroutine'in throw'u kardeş bir stack'e longjmp etmez ve
    await-üstü `try` izole çalışır. `tests/async.test.tpr` 12/12 (4 yeni reject
    testi: main'de yakalama, coroutine boyunca yayılım, self-heal, gather
    reject). Senkron `try/catch` davranışı değişmedi (yalnız `eh_main` bağlamı).
  - ✅ **gather reject-yolu ARC temizliği.** Bir `gather` çocuğu reject edince
    `aot_await` throw'u `gather_body`'den longjmp ile çıkıp normal-yol temizliğini
    atlıyordu (retained child arg'ları + kısmi sonuç dizisi sızıyordu). `task_body`
    kök-handler catch dalı artık eşdeğer temizliği yapıyor: N child ref release,
    `items` free, kısmi diziyi (`gs->arr`, `arena_allocated=0 ref=1`) arc_release
    ile serbest bırak, `GatherState` delete. Normal yol değişmedi. **ASan/LSan
    ile kanıtlandı:** 200-iterasyon gather-reject döngüsünde (a) bellek-güvenliği
    çalışması double-free/UAF göstermedi, (b) LSan'de promise'ler (`aot_promise_new`,
    tasarımca arena sızıntısı) bastırılınca **sıfır** kalan sızıntı — yani
    `GatherState`/items/kısmi dizi tamamen serbest bırakılıyor; bastırmasız
    çalışma yalnız 598 promise sızıntısı raporluyor (gather promise'i dahil hepsi
    `aot_promise_new` kaynaklı). Tarama için AOT link adımına env hook eklendi:
    `TULPAR_AOT_LINK_FLAGS` (örn. `-fsanitize=address`) final clang++ link'ine
    forward edilir (`src/aot/aot_pipeline.cpp`); set edilmezse no-op.
  - **Kalan (🟡):** yok — async/await v1 tamam (timer + gather + gerçek async
    HTTP I/O + reject/try, reject-yolu temizliği dahil). ~~Not: `>16`
    parametreli async fn ileride.~~ 32'ye kadar destekli (2026-09-27), üstü
    fırlatır. (VM paritesi yok — AOT-only.)

### Runtime + codegen

- 🟢 **Native fonksiyonda global kabın elemanına yazmak derleyiciyi çökertiyordu —
  ÇÖZÜLDÜ (2026-11-30, aynı gün bulundu).** `str[] g = ["", ""]; func f(int k): int
  { g[1] = "e"; return 0; }` (ya da `g["x"] = {...}`, `g.x = v`, `int[]` eleman)
  → `tulpar` SIGSEGV, `get_local_native` ← `codegen_native_func_def`. Thread yaşam
  katmanı testleri yazılırken bulundu. **Kök neden:** native (i64) ABI kapısı
  `native_codegen_supports_stmt` atamayı `stmt->name != NULL` ile "düz `x = v`"
  sayıyordu; parser'ın C köprüsü ise `Assignment` adını koşulsuz `dup_cstr`'liyor,
  yani alt simge hedefinde ad `""` (null değil) ve `left` = ArrayAccess. Kapı
  `left`'e hiç bakmadan geçti, üretici `get_local_native(left->name == NULL)` ile
  `strcmp` yaptı. Yerel `json`/`str[]` bildirimi zaten kutulu yola düşürdüğü için
  yalnız **global** hedefte görünüyordu; dönüş tipi yokken fonksiyon native aday
  değil, `push(...)` çağrı deyimi de kapıyı kapatıyor. **Düzeltme:** `left` doluysa
  (karmaşık hedef) kutulu yola düş, düz atama boş olmayan ad ister. Kapı:
  `tests/native_global_alt_simge.test.tpr` (str[]/json/alan/int[] yazma, döngü
  gövdesi, düz global atama); düzeltme geri alınınca derleyici rc 139, `Tests:`
  satırı yok → `build.sh suites` kırmızı.
- 🟢 **Fonksiyon içinde `int a = await p;` beklemiyordu — ÇÖZÜLDÜ (2026-11-30).**
  `func f(int x): int { var p = ikiye(x); int a = await p; return a; }` 6 yerine
  promise'in adresini döndürüyordu, görev hazır kuyrukta kalıyordu; ana thread'de
  ve `thread_create` işçisinde aynı. (İlk raporda "`var a = await p;` doğru"
  deniyordu — ölçünce o da yanlıştı; doğru olan dönüş tipi *yazılmamış*
  `func f(int x)` idi.) **Kök neden:** `: int` dönüşlü, int parametreli fonksiyon
  native (i64) ABI'ye düşüyordu; native yol her yereli çıplak i64 alloca'da
  tutar, `var p = ikiye(x)` promise'in yalnız yükünü saklayıp etiketini
  kaybediyordu, `await` bir INT alıp beklemeden döndürüyordu. **Düzeltme:**
  `native_abi_eligible` gövdenin herhangi bir yerinde `await` görürse kutulu
  yolu seçer (`subtree_has_await`, `src/aot/llvm_backend.cpp`). Yan düzeltme
  (typeinfer): dönüş tipi yazılmamış `async func`'ın await sonucu
  `TYPE_UNSPECIFIED` sızdırıyordu → `: int` fonksiyonda `return await p` /
  `var a = await p; return a` sahte "Return type mismatch … got unknown"
  uyarısı (`--strict`'te hata); artık dinamik. Kapılar:
  `tests/async.test.tpr` (fonksiyon içinde `int`/`var`/`str`/`json` tipli
  await + `thread_create` işçisi — kapı kapatılınca 2 test kırmızı, "expected 6
  got 580908000"), `tests/typeinfer/pass/27_await_tipsiz_async_donus.tpr`.
- 🟡 **Native fonksiyonda await'siz promise hâlâ i64'e iniyor (2026-11-30).**
  `func g(int x): int { var p = uzun(x); bool c = cancel(p); return c; }` → `cancel`
  `false` (kutulu yolda `true`). Üstteki düzeltme yalnız `await` içeren gövdeleri
  kutulu yola alıyor. Kapı async çağrıyı görmeli; `is_async` imza ön bildiriminde
  sonradan bildirilen fonksiyonlar için henüz boş, önce program async adları için
  taranmalı (Tuzaklar 7aa).
- 🟢 **Per-request bellek sızıntısı (Wings hot path) — ÇÖZÜLDÜ (2026-06-17).**
  Benchmark ortaya çıkarmıştı: salt-okuma `GET /users/1` altında bile RSS lineer
  ve sınırsız büyüyordu (~2.6 KB/istek; 6.7→33 MB / 10k istek). **Kök neden:**
  AOT'ta her obje/dizi `malloc`'lanıyor (`arena_allocated = 0`) ve istek
  sınırında ARC/GC sweep yok; arena yalnızca string'leri geri alıyordu →
  container'lar (request objesi, ara dict'ler, response envelope) sızıyordu.
  - **Çözüm — per-request malloc region + runtime write-barrier**
    (`runtime_bindings.cpp`): AOT'ta malloc'lanan obje/dizi LITERAL'leri
    per-thread bir region'a (`g_region` vektör + `g_region_set`) zincirlenir;
    `aot_arena_save` region işaretini snapshot'lar, `aot_arena_restore` o
    işaretten sonraki container'ları (+ kendi malloc buffer'larını) arena
    string-rewind'iyle birlikte serbest bırakır. Yalnızca **arena-scope içinde**
    (checkpoint_top>0) yaratılanlar izlenir → top-level global'ler ve
    `aot_persist`/`string_pin` kopyaları izlenmez, dokunulmaz.
  - **Kaçışlar güvenli:** container mutator'larına (`vm_object_set`,
    `aot_array_push`, `vm_array_set`, `aot_array_set_fast/raw_fast`) **runtime
    write-barrier** eklendi (`wb_persist_escape`): transient bir değer kalıcı bir
    container'a (global / persist-kopyası) yazılırken otomatik derin kopyalanır.
    Value-flow tabanlı olduğu için global'i **local'e alias'layıp** yazmayı da
    yakalar (compile-time check'in kaçırdığı boşluk). Compile-time push/index
    barrier'ları kaldırıldı (runtime üstlendi); whole-var atama barrier'ı kaldı,
    `_request` (transient çerçeve global'i) muaf — eskiden her istekte tüm
    request objesini persist'leyip sızdırıyordu.
  - **Doğrulama:** leak probe'ları 476 MB → düz (~6.7 MB); CRUD `GET /users/1`
    500 istek boyunca RSS düz; **ASan** ağır karışık CRUD altında **0 bellek
    ihlali** (UAF/double-free/overflow yok); tüm örnekler + 6 focused suite yeşil.
  - Yan düzeltme: ham dizi dönen handler'larda (`ok(_users)`) dispatcher
    `result["_stream"]`'i diziyle indeksleyince stdout'a zararsız "Invalid index"
    basıyordu. `vm_get_element` artık diziyi non-int (string) key ile
    indekslemeyi — objedeki olmayan key gibi — **sessizce 0** döndürüyor;
    gürültü kalktı, liste yanıtları çalışmaya devam ediyor.

- 🟢 **Ctrl+C / sıfır-olmayan çıkışta yanıltıcı "compile/link failed"
  mesajı (2026-06-18) — ÇÖZÜLDÜ.** `tulpar script.tpr` derleyip programı
  çalıştırıyor; program sıfır-olmayan çıkınca (ör. sunucuya Ctrl+C) sürücü bunu
  "AOT derleme/baglama basarisiz" sanıp yanıltıcı mesaj basıyordu
  (`aot_compile_and_run_silent` `run_result != 0` için `AOT_ERROR_LINK`
  döndürüyordu). Yeni `AOT_RAN_NONZERO` durumu eklendi: derleme+link zaten
  başarılı, program çalıştı → sürücü mesajsız çıkar *(kodu aynen
  iletmiyordu: sıfır olmayan her kod 1'e düzleniyordu — 2026-09-28'de
  `exit(3)` → 1 ölçüldü; #401 kodu aynen geçiriyor, sinyalle ölüm 128 +
  sinyal)*. SIGINT
  (Ctrl+C, sunucu için normal durdurma) `WIFSIGNALED`+`SIGINT` ile temiz çıkışa
  (exit 0) eşlenir. `aot_pipeline.cpp/.hpp` + `main.cpp`.

- 🟢 **Wings cookies miscompile.** Çözüldü ve yeşil yapıldı.
  - **Kök Neden:** AOT/HTTP ayrıştırıcısı (HTTP parser) tarafından oluşturulan yerel HTTP istek nesneleri (request objects/arrays) AOT arena alanında (`aot_arena_alloc`) tahsis edilmektedir ve `arena_allocated = 1` bayrağı taşımaktadır. `lib/wings.tpr` içerisinde bu nesnelere ardışık yeni anahtarlar eklendiğinde (`_request["params"]`, `_request["cookies"]`), nesnenin kapasitesi dolduğu için runtime üzerindeki `vm_object_set` veya `vm_object_set_aot_wrapper` fonksiyonları nesneyi yeniden boyutlandırmaya (resize) çalışıyordu. Orijinal kod, arena üzerinde tahsis edilmiş olan bu nesnelerin `keys`/`values` veya `items` işaretçilerini standart `realloc` ile büyütmeye çalışıyordu. Arena bellek alanları doğrudan `malloc` ile alınmadığı için, `realloc` çağrısı doğrudan heap bozulmasına (`STATUS_HEAP_CORRUPTION` - `0xC0000374`) ve çökmeye yol açıyordu.
  - **Çözüm:** `src/vm/runtime_bindings.cpp` dosyasındaki `vm_object_set`, `vm_object_set_aot_wrapper`, `vm_array_push_aot_wrapper` ve `aot_array_push` fonksiyonları güncellenerek `arena_allocated` bayrağı kontrol edildi ve bu nesnelerin kapasiteleri büyütülürken `realloc` yerine `aot_arena_alloc` kullanılarak elemanlar yeni bir arena bloğuna kopyalandı. `lib/wings.tpr` dosyasında `_request["cookies"] = wings_cookies(req);` satırı başarıyla geri yüklendi ve tüm AOT web testleri başarıyla geçmektedir.

- 🟢 **WebSocket recv multi-call calling-conv quirk** (PR #231
  development sırasında çıktı, doğrudan kullanıcı etkisi yok ama
  smoke'da multi-frame round-trip yazamadık): ardışık
  `wings_ws_recv_frame(fd)` çağrılarında ikinci çağrı `fdVal`
  parametresini ilk çağrıdan farklı (server thread'in accepted
  fd'si) görüyor. Debug print'lerinde `[recv] enter fd=344` sonrası
  `[recv] enter fd=356` çıkıyor. Tek-frame round-trip çalışıyor
  (`examples/32_wings_ws_frames.tpr` PASS).
  - **Sıradaki adım:** AOT'da `wings_ws_recv_frame` dispatch
    site'ına bak — VMValue 1-arg fn ABI'si MinGW64 SysV-shaped
    struct'da sıkışıklık yaşıyor olabilir (aot_socket_close'a
    yapılan ABI fix'inin benzeri). Şu an `string_pin_type`
    kullanılıyor; tek-i64 alan ayrı bir signature deneyebilir,
    veya çağrı taraflı `LLVMBuildAlloca` + value-by-pointer
    ABI'ye geç.
  - **İnceleme notu (2026-06-29):** runtime impl (`aot_wings_ws_recv_frame`)
    doğru; semptom **yalnızca MinGW64/Windows** ABI'sinde (ikinci çağrı
    `fdVal`'i yanlış slottan okuyor). **Linux WSL'de reprodüke/dogrulanamaz**
    olduğundan ve doğrulama kapısı zorunlu olduğundan, çalışan Linux yolunu
    bozma riskiyle körlemesine ABI değişikliği yapılmadı — Windows test
    erişimi gelene kadar açık bırakıldı.
  - ✅ **KAPANDI — ÖLÇÜMLE (2026-09-27).** Windows CI 2026-09-21'den beri var
    ama çok çerçeve vakası hiçbir platformda ölçülmüyordu (sonda tek çerçeve
    gönderiyordu). `tests/ws_masked_client_smoke.py` artık AYNI bağlantıda
    beş maskeli çerçeve gönderiyor (kısa, 16-bit uzunluk, tek `send`'de
    BİTİŞİK iki çerçeve, son kısa) ve `build-windows` işi onu ayrı bir
    adımda koşuyor: MinGW64'te **PASS** (Linux ve macOS'ta da). Güncel ağaçta
    belirti yok; kod değişikliği gerekmedi. Kapı geri gelmesini önlüyor.

- 🟢 **VM'de native struct desteği yok.** `tests/struct_native.test.tpr`
  altında 17/19 yeşil ama `_translate_x(Point p, int dx)` gibi
  "typed struct param + field mutation + return" yolu fail ediyor:
  expected 101 got 1 — yani mutasyon hiç oluşmadan dönüyor. AOT
  Plan 04 native struct codegen'i tamam, VM tarafında karşılığı yok
  (her şey boxed VMValue üzerinden ilerliyor).
  - **Karar (2026-06-29) — YAPILMAYACAK (ölü madde).** Proje AOT-only
    (2026-06-15); "VM için özellik yeniden yazma" proje kararına aykırı.
    `src/vm/` artık yalnızca paylaşılan runtime, yürütme motoru değil — hiçbir
    kullanıcı struct'ı VM yolundan geçmiyor. Bu madde STATUS'ta tarihsel kayıt
    olarak kalıyor; iş listesinden düşürüldü.

- ✅ **AOT bool→int variable-decl coercion divergence (ÇÖZÜLDÜ).**
  `int ok = db_execute(...);` artık AOT'ta da int olarak tutuluyor
  (`toString` "1"). Fix `llvm_backend.cpp` AST_VARIABLE_DECL boxed
  yolunda (~5474): `node->data_type == TYPE_INT` ise boxed VMValue'nun
  type-tag'i `VM_VAL_BOOL` → `VM_VAL_INT` olarak yeniden yazılıyor
  (slot 2 payload her iki tag için de aynı int olduğundan kayıpsız).
  Not: ilk hipotez (i1→i64 zext) yanlıştı — `INFERRED_BOOL` değerleri
  `codegen_typed_expr`'de zaten i64; sorun store değil type-tag idi.

### Stdlib DX (Wings/ORM)

- ✅ **Wings header lookup case-insensitive (düzeltildi 2026-07-21, RFC 7230).**
  Request header'ları istemcinin gönderdiği casing ile saklanır ve her iç okuma
  elle 2-case probe'du ("Cookie" sonra "cookie") — başka her casing (COOKIE,
  AUTHORIZATION, CONTENT-TYPE…) sessizce kaçıyordu: çerez düşer, `jwt_guard`
  geçerli token'a 401 verir, gzip devreye girmez, ETag 304 eşleşmez. Yeni
  `req_header(req, name)` public erişimcisi (+ iç `_hdr_ci`: tam-case hızlı yol
  → lowercase key → key taraması) ve beş iç site (cookies, jwt, form_data,
  If-None-Match, Accept-Encoding) ona geçti. Saklanan casing değişmedi →
  mevcut tam-case kullanıcı kodu kırılmaz. `wings_features` 13→14 + canlı
  curl smoke (COOKIE/CONTENT-TYPE/ACCEPT-ENCODING büyük harf: çerez çözüldü,
  gzip yanıtı geldi).
- ✅ **Native Android — `tulpar build --target=android` (2026-07-21):**
  tame/arcade oyunları gerçek Android APK'sine (NativeActivity + raylib
  GLES2) derlenir; **canlı emülatörde render + 60 FPS animasyon + dokunma
  girdisi doğrulandı** (altın top zıplama örneği + parmak-takip oyunu +
  tam arcade_goktasi motoru — entity/çarpışma/bölüm/HUD/oyun-bitti/`call()`
  kancaları hepsi cihazda). Web hedefinin kardeşi: tek derlenmiş modülden
  İKİ ABI objesi (arm64-v8a = cihaz, x86_64 = emülatör;
  `llvm_backend_emit_object_for_triple`, PIC reloc) → NDK clang++'ıyla
  `lib/<abi>/libtulpargame.so` linki → `<out>_apk/` staging + NativeActivity
  manifesti. `android/build_tame_android.sh` runtime+raylib
  PLATFORM_ANDROID+native_app_glue+tame'i ABI başına statik arşive derler
  (wasm/dist kardeşi); `android/package_apk.sh` aapt2+zipalign(-P 16, 16KB
  sayfa)+apksigner (WSL'de Windows SDK araçlarını interop ile sürer);
  `android/install_run.sh` adb install+başlat+screencap. CMake artık her
  host'ta HEM AArch64 HEM X86 LLVM backend'ini linkler. Yük taşıyan ince
  noktalar: bionic'te makecontext/swapcontext yok → tulpar_async.cpp
  derlenmez (web gibi), `android_stubs.cpp` runtime'ın async-HTTP yolundaki
  `aot_promise_new/settle/io_register` referanslarını karşılar (çağrılırsa
  abort — async Android'de desteklenmiyor); `.so` linki `-Wl,--no-undefined`
  (eksik sembol link'te patlar, cihazda UnsatisfiedLinkError değil);
  x86_64 objesi PIC olmalı (yoksa "R_X86_64_32 cannot be used against local
  symbol"); `-Wl,-z,max-page-size=16384` (Android 15+ 16KB sayfa). Dokunma
  API'si tame'e eklendi (`touch_count/touch_x/touch_y/touched`, 52 tm_*).
  **Arcade dokunmatik kontrol (2026-07-21):** arcade motoru artık ekran-üstü
  yarı-saydam D-pad (sol alt, 4 ok — MV_TOPDOWN 8-yön / MV_PLATFORM sol-sağ) +
  aksiyon butonu (sağ alt — zıpla/ateş) çizip okur; ilk dokunuşta otomatik
  açılır (masaüstü klavye değişmez, girdi = klavye VEYA dokunma). Oyun-bitti
  ekrana dokununca yeniden başlar; `fire_pressed()/ates_basildi()` (SPACE/UP
  VEYA aksiyon butonu) nişancılara eklendi. **10 arcade oyunu da artık tam
  dokunmatik oynanabilir — kullanıcı cihazda labirent oyununu D-pad ile
  oynayıp doğruladı.** Kalan iş yok; native Android + mobil kontrol tamam.
- ✅ **Tame WASM — `tulpar build --target=web` (2026-07-13):** derleyici
  wasm32-unknown-emscripten objesi üretir (CMake her mimaride WebAssembly
  LLVM bileşenlerini bağlar), em++ `wasm/dist` arşivlerine linkler
  (`wasm/build_tame_web.sh`: async'siz runtime + raylib PLATFORM_WEB +
  tame) → `oyun.html + .js + .wasm`; ASYNCIFY bloklu oyun döngüsünü
  tarayıcı event-loop'una çevirir. ⚠️ wasm32'de VMValue C ABI'si Win64
  gibi sret+byval — `vmvalue_abi_uses_sret()` çalışma zamanında seçer ve
  bayrak `llvm_backend_create`'ten ÖNCE kurulmalı (declare create içinde;
  aksi halde wasm'da bozuk bitcast-thunk'ları üretilir — canlı yakalandı,
  kapatıldı). HTML kabuğunu em++ değil Tulpar yazar (npm bağımlılığı yok).
  Varlıklar `TULPAR_WEB_ASSETS=<dizin>` ile gömülür. **Tarayıcıda canlı
  doğrulandı (2026-07-14, headless Chromium + swiftshader WebGL):**
  `tame_web_mini` (elle döngü), `tame_sprite_demo` (gömülü ship.png/beep.wav —
  texture + ses yüklendi) ve `tame_run_demo` (yönetilen `run()` döngüsü) üçü de
  60 FPS render ediyor; global durum kareler arası korunuyor.
  ⚠️ **`run()`/`call()`/wings `listen()` web'de bozuktu — düzeltildi
  (2026-07-14):** isimle dağıtım (`aot_call_dynamic`) native'de `dlsym(RTLD_
  DEFAULT)` + `-rdynamic`'e dayanıyordu; statik wasm modülü dlsym'e sembol
  tablosu açmadığından `run(guncelle, ciz)` her karede "Function not found
  't_...'" veriyordu. Çözüm: AOT backend main prolog'una her boxed top-level
  fonksiyon için `aot_register_func(ad, ptr, arity)` emit ediyor → call()
  önbelleği dlsym olmadan dolduruluyor (native de artık `-rdynamic`'ten
  bağımsız). Ayrıca wasm `call_indirect` katı tip denetimi yüzünden 0-param
  hedefi 2-ptr imzayla çağırmak "function signature mismatch" trap'ı veriyordu;
  önbellek artık **arity** tutuyor ve dağıtıcı (`aot_invoke_boxed`) hedefin
  gerçek imzasıyla eşleşen çağrıyı seçiyor. Önbellek 256→2048 slot (512-fonk
  codegen sınırının üstünde).
  ⚠️ **Ses açan oyunlar web'de çöküyordu — düzeltildi (2026-07-14):** raylib
  ses arka ucu (miniaudio) ScriptProcessorNode geri-çağrısında
  `Module.HEAPF32.buffer` okur; Emscripten 5.0 HEAP view'lerini artık Module'e
  otomatik bağlamadığından `Module.HEAPF32` undefined → `load_sound`/
  `load_music` kullanan her oyun her audio-frame'de "Cannot read properties of
  undefined (reading 'buffer')" ile çöküyordu. Çözüm: web link satırına
  `-sEXPORTED_RUNTIME_METHODS=HEAPF32` (aot_pipeline.cpp) — büyümede otomatik
  yeniden atanır, sessiz oyunlara zararsız. Detay: docs/mindmap/Tame.md
  "Web hedefi".
- ✅ **Tame Faz 0-5 + gamepad — çekirdek + çizim + girdi (klavye/fare/
  gamepad) + sprite/font + ses/müzik + `run()` yönetilen döngü: TAMAMLANDI
  ve pencereli canlı doğrulandı (v3.10.0, 2026-07-12/13).** Adlı gamepad:
  `gamepad_available/name/down/pressed/axis` — buton/eksen adla ("A"/"LB"/
  "START", "LX"/"RT"; PS eş anlamlıları "CROSS"... dahil); donanımsız zarif
  yol (false/""/0.0) doğrulandı. Detay: Yapılanlar → Stdlib + tooling → "Tame".
- ✅ **Wings/ORM yazım kolaylığı turu — TAMAMLANDI (v3.7.0, 2026-07-03).**
  [WINGS_DX.md](WINGS_DX.md)'deki dört ayak da uygulandı; detay:
  Yapılanlar → HTTP runtime → "Wings/ORM DX turu". Testler:
  `tests/orm.test.tpr` 11/11, `tests/wings_dx.test.tpr` 10/10 + canlı curl.
  Faz-0 doğrulamaları: `delete` fn adı ✓, orm+wings çift import ✓, lambda
  route **kaydı** derleniyor ✓ (canlı dispatch'i ayrıca doğrulanmadı — docs
  funcref stilini öğretiyor), param-binder bool'u native bind ediyor ✓.
- ✅ **`where()`/`all()` opsiyonel `order`/`limit` (2026-07-04) — ORM v2
  sonrası ilk aday, kapatıldı.** `lib/orm.tpr`: yeni `_orm_clause(opts)`
  yardımcı fonksiyonu (`typeof(opts) != "object"` ise no-op — default-arg
  padding'in boxed-0'ını sessizce yutar). `where(m, cond, params, opts)` ve
  `all(m, opts)` — her ikisinde de `opts` opsiyonel 4./2. arg:
  `Note.where("done = ?", [0], {"order": "id DESC", "limit": 20})`,
  `Note.all({"order": "id ASC", "limit": 10})`. Eski 3-arg `where()` /
  0-arg `all()` çağrıları değişmeden çalışır (typeinfer eksik trailing arg'ı
  serbest bırakıyor). `order` ham SQL parçasıdır (`raw()` gibi kullanıcı
  girdisini gömme uyarısıyla belgelendi); `limit` `toInt(toString(...))` ile
  coerce edilir. `tests/orm.test.tpr` yeni test + tümü **13/13** (2026-09-28'de
  dosyada 12 test); tüm örnek
  + `wings_dx.test.tpr` 10/10 regresyon temiz. `WINGS_CHEATSHEET.md`
  güncellendi.
  - **Kalan (🟢, talep görürse):** ilişkiler (`has_many`), migration
    sistemi, tipli query-builder (`Note.q().eq(...)`). WINGS_DX.md "Kapsam
    dışı" bölümünde gerekçeli. ~~`where`'siz `first(m)` overload'u~~ —
    yapıldı (2026-09-27, K297): `first(m)` eskiden hata vermiyor, satırlar
    varken sessizce `{}` dönüyordu (SQL "WHERE  LIMIT 1" yutuluyordu).

### Tooling

- 🟢 **JetBrains plugin — YAPILMAYACAK (karar 2026-07-04).** Kullanıcı kararı:
  VS Code eklentisi (`vscode-tulpar`) tek IDE hedefi olarak yeterli;
  IntelliJ/JetBrains desteğine gerek yok. İş listesinden düşürüldü.

### Ağ / I/O

- 🟢 **HTTP/2.** HTTP/1.1 keep-alive + multi-thread bugünkü iş
  yüklerini karşılıyor.
  - **Sıradaki adım:** v1.x sonrası. nghttp2 entegre etmek
    (`wings_h2(port, …)` listener) veya saf C HPACK decoder —
    karar gerekli.

### Pkg ekosistemi (içerik)

- 🟡 **Gerçek 3rd-party paket içeriği.** Registry'de `demo` + `multipkg`
  smoke-test paketlerinin yanında artık **`wings_jwt` canlı ve onaylı**.
  Stdlib paketleri (`wings`, `router`, `http_utils`, vb.) hâlâ registry'de
  publish edilmemiş.
  - ✅ **İlk gerçek paket oluşturuldu VE canlıya yayınlandı: `wings_jwt`
    (oluşturma 2026-06-29, publish 2026-07-04).**
    `packages/wings_jwt/` — HS256 imzalı oturum token'ları (`sign`/`sign_ttl`/
    `verify`/`decode`/`from_header`), sıfır bağımlılık, `hmac_sha256` +
    `base64_encode` üstüne saf Tulpar. 8/8 test yeşil, örnek wings app derleniyor.
    Publish akışı: production `tulpar-be` sunucusunda (`/root/tulpar-be/.env`)
    `PUBLISH_TOKEN` üretilip `TULPAR_PUBLISH_TOKEN` ile
    `tulpar pkg publish` → `HTTP 201`; ardından
    `POST /v1/admin/packages/wings_jwt/approve` ile Faz D onay modelinin
    varsayılan `approved=0` gizliliği kaldırıldı. `GET /v1/packages/wings_jwt`
    artık `{"latest":"0.1.0",...}` dönüyor — `tulpar pkg add wings_jwt`
    herkese açık çalışıyor. Bunu mümkün kılan runtime primitifi
    **`hmac_sha256(key, msg)`** (RFC 4231 vektörleriyle doğrulandı) —
    bkz. Yapılanlar / Çekirdek + [[tulpar-v330-security-apis]].
  - **Sıradaki adım:** ek paketler yayınla — `wings_postgres` vb. (henüz
    yazılmadı; en azından tasarım/kapsam kararı gerekir).

- 🟢 **Server-side `/v1/search` endpoint.** Bugün `pkg search`
  client-side filtreliyor — registry catalog'u büyüdüğünde
  server-side full-text + featured-flag endpoint'ine geçmek gerek.
  Şu anki paket sayısı ile gereksiz (2026-09-28: registry'de 3 — `demo`,
  `multipkg`, `wings_jwt`).
  - **Sıradaki adım:** N>50 paket olduğunda; tulpar-be'ye
    `/v1/search?q=…` ekle, SQLite FTS5 ile.

- ✅ **Registry binary release asset support (2026-07-05) — CLI + registry tarafı, canlıya deploy edildi.**
  - ✅ **Manifest şeması (`src/pkg/manifest.hpp/.cpp`):** `[release.binaries]`
    (bu paketin kendi platform→URL eşlemesi — `linux-x64`/`windows-x64`/
    `macos-universal`, `tulpar update`'in kullandığı aynı platform id'leri)
    + `[binaries]` (tüketici tarafı opt-in tablo, `name = true`). Round-trip
    parse/serialize doğrulandı.
  - ✅ **`tulpar pkg add <name> --binary`:** dependency'yi hem
    `[dependencies]` hem `[binaries]`'e ekler.
  - ✅ **`tulpar pkg publish`:** `[release.binaries]` doluysa JSON gövdeye
    `release_binaries` alanı olarak ekler; **her URL `is_safe_binary_url()`
    ile doğrulanır** (yalnızca düz http(s), tırnak/backtick/`$`/`&`/`;`/boşluk
    yok) — kontrol `--dry-run` dahil her zaman çalışır, çünkü indirme tarafı
    `curl`'u shell string'e gömerek çağırıyor ve URL üçüncü-parti bir
    publisher'dan geliyor (command-injection riski gerçek — kanıtlandı: bir
    `"; touch /tmp/pwned; #` payload'ı publish denemesinde reddedildi, dosya
    oluşmadı).
  - ✅ **`tulpar pkg install`:** `[binaries]`'te opt-in edilmiş bağımlılıklar
    için ekstra `GET /v1/packages/<n>/versions/<v>` (metadata, `/source`
    değil) çağrısı → `release_binaries[current_platform_id()]` varsa indirir
    (`tulpar_modules/<n>/bin/<n>[.exe]`, POSIX'te `chmod 0755`). Opt-in
    yoksa **sıfır ekstra istek** — mevcut davranış değişmedi. Kayıt yoksa/
    indirme başarısızsa install'ın geri kalanını **düşürmez**, bilgilendirici
    satır basar.
  - ✅ **tulpar-be (`registry.tpr`, ayrı repo) — kodlandı ve canlıya deploy
    edildi (commit `71c7257`):** `packages` tablosuna `release_binaries TEXT DEFAULT '{}'`
    kolonu (CREATE TABLE + var olan DB'ler için idempotent `ALTER TABLE`
    migration'ı, `disabled`/`approved`/`repo`/`ref` ile aynı desen).
    `publish()` opsiyonel `release_binaries` alanını kabul eder, sunucu
    tarafında da `_release_binaries_valid()` ile doğrular (400 döner —
    CLI'yi atlayıp doğrudan POST eden bir publisher için savunma katmanı),
    `_get_version()` alanı metadata yanıtına ekler.
  - **Doğrulama:** lokal `tulpar registry.tpr` (scratch SQLite + blob dir)
    ile canlı uçtan uca test edildi — publish→approve→
    `GET .../versions/0.1.0` `release_binaries` doğru döndü; kötücül URL
    400 ile reddedildi; `release_binaries`'siz publish + var olan tohum
    paketler (`demo` vb.) etkilenmedi. CLI tarafı ayrıca gerçek production
    registry'ye (henüz bu alanı sunmayan) karşı test edildi — nazikçe
    "no published binary" diyerek source install'ı bozmadı (ileri-uyumlu
    çöküş). `./build.sh test` + `tests/orm.test.tpr`/`wings_dx.test.tpr`
    regresyon temiz (bu iş `lib/*.tpr` dokunmadı, C++-only).
  - ✅ **Canlıya deploy edildi (2026-07-04, kullanıcı onayıyla).** tulpar-be
    main'e commit+push edildi (`71c7257`), GitHub Actions deploy workflow'u
    tetiklendi. Workflow'un health-check adımı ilk denemede "failed"
    raporladı (60 sn boyunca `connection refused`) — kök neden muhtemelen
    sunucudaki `deploy/auto-deploy.sh` cron fallback'inin (her dakika)
    GH Actions'ın SSH deploy'uyla aynı ana denk gelip container'ı ikinci kez
    `docker compose up -d --build` ile yeniden başlatması; benim değişikliğimden
    kaynaklı bir regresyon değil. **Doğrulama:** `curl https://api.pkg.tulparlang.dev/healthz`
    → `uptime_s` kesintisiz artıyor (crash-loop yok), `GET /v1/packages/demo/
    versions/1.0.1` ve `wings_jwt/versions/0.1.0` artık `"release_binaries":{}`
    döndürüyor — yeni kod canlıda kararlı çalışıyor, mevcut paketler
    etkilenmedi. **Kalan (🟢, talep görürse):** gerçek bir binary-shipping
    paket (ör. `wings_jwt` derlenmiş bir CLI aracıysa) ilk denemeyi yapabilir;
    ayrıca GH Actions health-check script'i cron fallback'iyle yarışma
    ihtimaline karşı sağlamlaştırılabilir (ayrı bir altyapı işi, bu turun
    kapsamı dışında).

### Dokümantasyon

- 🟡 **`tulparlang.dev/docs/` deep dives.** Docs sitesi (`tulpar-lang-web`,
  Astro **Starlight**, EN+TR bilingual) zaten kapsamlı: Introduction,
  Language Guide, Standard Library, Ecosystem & Tooling, Reference. Bu
  turda kapatılan boşluklar:
  - ✅ **async/await dokümantasyonu** — yeni `guide/async.mdx` (EN+TR):
    async func/await, `sleep_async`, `gather`, reject/try, bloklamayan
    HTTP client, sınırlar (stackful coroutine, 16 param, AOT-only),
    async-vs-thread tablosu. Sidebar'a eklendi. `guide/concurrency`'nin
    artık yanlış "no green-thread runtime" iddiası düzeltilip async'e
    cross-ref verildi. `ecosystem/http-client`'a async bölümü.
  - ✅ **Derleyici flag + env-var matrisi** — `reference/cli.mdx` (EN+TR):
    per-invocation flag tablosu (`--aot/--build/--debug/--no-typecheck/
    --strict/--vm/--repl`) + kategorize env-var matrisi (~16 değişken,
    kaynaktan doğrulandı). `TULPAR_LANG` aslında implement değil →
    gerçek mekanizma `LANG`/`LC_*` olarak düzeltildi.
  - ✅ **`reference/language.mdx` syntax highlighting** — ```tpr fence'leri
    kayıtlı ```tulpar diline çevrildi (highlight artık çalışıyor).
  - ✅ **OS-spesifik kurulum kılavuzları** — `intro/installation.mdx` (EN+TR)
    "Build from source" bölümüne per-OS toolchain kurulumu eklendi
    (Ubuntu/Debian apt `llvm-18-dev`, Fedora dnf, Arch pacman, macOS Homebrew
    + `LLVM_DIR` keg-only gotcha, Windows MSYS2 — resmi LLVM installer'ın dev
    lib'leri içermediği notuyla). CI workflow'undan doğrulandı. "native MSVC"
    yanlış çerçevesi düzeltildi (build.bat MSVC↔MSYS2 auto-detect eder).
  - ✅ **Dil reference güncel** — `reference/language.mdx` (EN+TR) yeni
    özelliklerle: **match destructuring** (dizi `[head, ..tail]`, json/struct
    alanları `{role: "admin", name}`, tipli varyant `Circle{r}`, iç içe) ve
    yeni **async/await** bölümü (`examples/36_match_destructure.tpr`'den
    doğrulandı). TR reference'ta `match` bölümü tamamen eksikti → eklendi
    (EN paritesi).
  - ✅ **Kriptografi & güvenlik bölümü (2026-06-29, EN+TR)** —
    `stdlib/builtins.mdx`'e yeni bölüm: `sha256` / `hmac_sha256` /
    `password_hash` / `password_verify` / `secure_token` / base64, hangisini
    nerede kullan rehberiyle + `wings_jwt` örneği. (Daha önce crypto
    builtin'lerinin hiçbir doc bölümü yoktu — gerçek bir boşluktu.) Astro
    build temiz (72 sayfa, EN+TR indexlendi).
  - ✅ **JWT-auth cookbook tarifi (2026-07-04, EN+TR)** —
    `ecosystem/wings-cookbook.mdx`'e yeni "How do I add JWT authentication?"
    / "JWT authentication nasıl eklerim?" bölümü: canlı yayınlanan
    `wings_jwt` paketi (`tulpar pkg add wings_jwt`, `jwt.sign_ttl`) + Wings'in
    yerleşik `jwt_guard`/`jwt_public` middleware'i birlikte — daha önce
    `jwt_guard`/`jwt_public` sitede hiç dokümante edilmemişti (gerçek
    boşluktu). Tarif gerçek bir sunucuda derlenip `curl` ile uçtan uca
    doğrulandı (401 token'sız, hatalı kimlik bilgisinde 401, login→token→
    `/me` claim'leri doğru). `astro build` sonrası 72 sayfa temiz.
  - **Kalan:** pkg/wings derinlemesine başka guide'lar genişletilebilir.
    **Site canlı deploy: KAPANDI.** tulparlang.dev Vercel'de canlı —
    `tulpar-lang-web` `master`'a push = yayın (Cloudflare Pages/wrangler
    yolu kullanılmadı). Belgeler `/docs/` altında değil, kök yollarda.

---

## 🎯 Olgunluk kriterleri (sürüm bağımsız)

> **Sürümleme notu (2026-09-28'de tazelendi):** Proje **v1.0'ın çok ötesinde**
> — yayınlı son tag **`v3.18.3`** (2026-09-28). 2026-09-21'den beri `main`'e
> giren her PR `otomatik-surum.yml` ile bir sürüm çıkarıyor (varsayılan yama;
> `Surum: minor` satırı büyütür). Aşağısı 2026-09-01 notu: `v3.13.0` (2026-09-01) 3B oyun
> motorunu + TameEngine sahne editörünü + mobil hedefleri getirdi (PR #300,
> 165 commit, +23k satır); `v3.13.1` onun iki eksiğini kapattı: macOS'ta
> `tulpar build`in hiçbir şeyi derleyememesi (`library 'ssl' not found`) ve
> TameEngine'in indirilebilir olmaması.
>
> ~~⚠️ **macOS CI işi test KOŞMUYOR**~~ — **KAPANDI:** macOS işi bugün
> "AOT end-to-end smoke" ve "Language suites (arm64)" adımlarını koşuyor
> (`build.yml`). O gün yalnız derleyip artefakt yüklüyordu; v3.13.0'ın iki
> eksiği de bu kör noktadan gelmişti. → [[Tuzaklar]] §3e
> Aşağıdaki kriterler "dil olgun mu?" kalıcı gate'leridir, bir sürüm
> numarasına bağlı değil.
>
> ⚠️ **`v3.5.0` / `v3.6.0` / `v3.7.0` CHANGELOG'da var ama ETİKETLERİ YOK** —
> hiç kesilmemişler (muhtemelen `v3.8.0`'a katlandılar). Karşılaştırma
> bağlantıları bu yüzden `v3.8.0`'ı doğrudan `v3.4.0`'a bağlıyor.

1. **Sıfır bilinen davranış regresyonu** — CI compile + runtime gate'leri
   yeşil (`./build.sh test` 48/48 örnek + 27 focused suite yeşil).
2. **Motto taşınıyor** — bench'ler C/Rust sınıfında (loopsum 3×C içinde,
   HTTP Node'u 2×+ geçiyor); örnekler Python kadar okunur.
   *Ölçüm 2026-09-28:* tamsayı çekirdekleri ✓ (C ile başa baş), kayan nokta
   dizileri ✗ (11–27× C, FINDINGS "Float dizi unboxing"), HTTP ✗ — tek
   süreçte Node'un 1,3 katı, çok çekirdekte (pool ↔ cluster) Node'un 0,8'i
   (`benchmarks/http_vs_node.sh`). *2026-12-27:* çok çekirdekte Node geçildi
   (`evented_workers(4)` ↔ cluster 1,21–1,43×) ama 2× değil. *2026-12-28:*
   io_uring ile `/ping` 2,2–2,4×, `/users` 1,85×, log açık 1,78×: 2×
   sınırında, her yolda değil. Kriter bugün TAM KARŞILANMIYOR.
3. **Ekosistem self-host** — tulpar-be prod'da, kullanıcı `tulpar pkg
   add foo@^1` ile çalışan dep ekleyebiliyor (✓ teknik altyapı; içerik
   eksik).
4. **Dokümantasyon eşiği** — quickstart + reference + pkg guide
   `tulparlang.dev/docs/` altında canlı.
5. **Stable release süreci** — `v*` git tag + binary release artifact'leri;
   `tulpar update` bunu çekiyor (✓ v2.2.0 + v3.0.0 yayınlandı).

**Şu an konumumuz (2026-09-28):** son etiket **`v3.18.3`** (her birleşme
otomatik sürüm çıkarıyor). (1) karşılandı; (2) yalnız tamsayı çekirdeklerinde
— FP ve HTTP (2026-09-28 ölçümü) karşılanmıyor — 85 paket (`build.sh
suites`) · 103 örnek (+30 İngilizce ikiz, `GRAFIK_DESEN` ile atlanıyor) · CI
üç platformda (Linux, macOS arm64, Windows MSYS2). (3) altyapı tam, içerik
az (registry'de 3 paket). (4) reference büyük ölçüde hazır, site Vercel'de
canlı. (5) süreç işliyor. *(Eski metin "v3.13.0 yayınlandı · 59 paket · 129
örnek · canlı deploy eksik" diyordu — 2026-09-01'in durumu.)*

**Sürüm turundan çıkan kalıcı ders:** CI üç kez kırmızı döndü ve üçü de gerçek
hataydı ama üçü de **yerelde görünmeyen ortam farkındandı** — ses aygıtı yok,
zaman bütçesi, `android/dist` arşivleri yok. Sürüm PR'ı açmadan önce CI'yı
yerelde taklit et; komut [[Tuzaklar]] §3d-1'de.

**Sıradaki 🟡 iki madde de kod değil içerik:** registry'de gerçek 3rd-party
paket, ve `tulparlang.dev/docs/` derin sayfalarının canlıya çıkması.

---

## Notlar

- Bilinen ufak konular:
  - ✅ **Parse error satır no off-by-one — ÇÖZÜLDÜ (2026-06-29).** EOF'taki
    bir hata (kapanmamış ifade vb.) lexer'ın trailing-newline sonrası
    artırdığı satır sayacını taşıyordu → 4 satırlık dosyada "line 5" + boş
    fantom excerpt. `render_parse_error_pretty` artık `clamp_line_to_source`
    ile raporlanan satırı içerik taşıyan son satıra sıkıştırıyor (lexer'a
    dokunulmadı → başka diagnostik kaymadı). LSP sink yolu da aynı clamp'i
    kullanır. Doğrulandı: EOF hatası artık doğru satırı + excerpt'i gösteriyor,
    orta-dosya hataları değişmedi, `errors/ternary/match/strings` suite'leri
    yeşil.
  - ✅ **`[AOT]` progress mesajları artık opt-in — ÇÖZÜLDÜ (2026-06-29).**
    `tulpar build` artık yalnız `[AOT] Successfully created: <exe>` (+ hata)
    basıyor; ara adımlar (Parsing/Codegen/Optimizing/Linking + "O3 applied")
    `TULPAR_AOT_VERBOSE=1` arkasına alındı (`aot_pipeline.cpp` `AOT_PROGRESS`
    makrosu + `llvm_backend.cpp` O3 satırı env-gate). Silent run yolu zaten
    temizdi. Doğrulandı: quiet vs verbose çıktı.
  - `assert_throws` çalışıyor; **string `==` incelendi (2026-06-29) — gerçek
    bug değil:** literal/concat/UTF-8/obje-değeri/dizi-elemanı eşitliği ve
    cross-type karşılaştırmalar (int↔str implicit coerce yok — statik dil için
    doğru) tutarlı çalışıyor. Belgelenen "toString roundtrip" edge case'i
    reprodüke edilemedi; not güncellendi.
- `tulpar-be` ayrı bir repo (`d:/yazilim/tulpar-be`); Tulpar dilinde
  yazılmış (`registry.tpr`, ~60 KB), Docker'da deploy.
- `pkg.tulparlang.dev` Astro static site, ayrı bir repo.
- `EKSIKLER.md` ve `OZET.md` (eski) bu dosyada toplandı, repodan kaldırıldı.
