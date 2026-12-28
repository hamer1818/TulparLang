---
tags: [wings, stdlib]
---

# Wings — Serve Modes

Wings **thread-per-connection**. Beş varyant (`lib/wings.tpr`):

| Fonksiyon | Model | Kullanım |
|-----------|-------|----------|
| `serve(port)` → `listen(port)` | tek bağlantı, sync döngü | varsayılan, dev/düşük trafik |
| `listen_pool(port, n)` | çekirdek-başına accept-worker (n≤0 → `cpu_count()`) | CPU-bound handler, max tutarlılık |
| `listen_evented(port)` | tek thread, `poll()` çoğullamalı | çok sayıda hafif keep-alive istemci, en yüksek RPS |
| `listen_async(port)` | bağlantı-başına thread (`thread_create`) | sızıntısız (taze thread) ama thread-başı maliyet |

## Çekirdek fonksiyonlar
- `_wings_serve_connection(client)` — keep-alive döngüsü (pool + async kullanır). Çıkışta `arena_drop(wm)` + `socket_close`.
- `_wings_serve_one_request(client)` — tek istek (evented kullanır), bloklamayan okuma; istek eksikse 1 döner (fd poll kümesinde kalır). Her çıkışta `arena_drop(wm)`.
- `_wings_dispatch_cached(route_idx, keep)` — cache fast-path + handler + sayaçlar + response build. Her return'de `_wings_last_status` yazar.

## ⚠️ Bellek disiplini
Kalıcı thread'de per-connection/per-request `arena_save` → **`arena_drop` ile serbest bırak** yoksa checkpoint stack tükenir → sızıntı. evented ayrıca `fds` setini yerinde günceller. → [[Memory Leak Fixes]] · [[Memory Model]]

## ✅ Slowloris — okuma süresi sınırı (2026-11-26)
Eskiden `http_recv_request` recv'i **sınırsız** bekliyordu: başlığı damla damla gönderen istemci (200 ms'de bir bayt — recv başına zaman aşımı bunu yakalamaz) işçiyi sonsuza dek tutuyordu. `listen_pool(port, N)`'de N yavaş istemci sunucuyu tamamen durduruyordu; `listen_evented`'de **tek** yavaş istemci bütün döngüyü (tek iplik okurken bloklanıyordu).
- `read_timeout(ms)` (varsayılan **10 000**, `0` = sınırsız, `TULPAR_WINGS_READ_TIMEOUT_MS` ezer) → runtime'da süreç geneli `http_read_timeout`. Başlık bloğu (keep-alive'da yeni isteğin ilk baytını beklemek dahil) **toplam** `ms` içinde gelmeli; gövde iki okuma arasında en fazla `ms` durabilir (ilerleyen yavaş yükleme kesilmez). Bayt geldiyse **408**, gelmediyse sessiz kapanış. Soketin `SO_RCVTIMEO`'su (graceful `listen()` 2 s) poll'a uygulanmaya devam ediyor.
- `listen_evented` artık **bloklamadan** okuyor: `http_recv_ready` o an bekleyen baytları alır, yarım isteği fd başına runtime tamponunda tutar; tick başındaki `http_recv_expired()` süresi dolanlara 408 yazıp kapatır. `socket_close` tamponu siler (fd numarası yeniden kullanılınca karışmasın). Bosta keep-alive bağlantılar evented'de zaman aşımına uğramaz (modun amacı bu).
- Kapı `tests/wings_slowloris_smoke.py` (`build.sh suites`): dört mod, yavaş istemci 408 + kapanış, diğer istekler geçer, yavaş gövde kesilmez. Kontrol: süre 0 iken pool **kilitlenmeli**; evented bloklayan okumaya geri döndürülünce kırmızı (4 yavaş istemci = 4,5 s durma — yalnız süre sınırı evented'i kurtarmazdı).
- Kalan: gövdeyi `ms`'den kısa aralıklarla damlatan istemci (R.U.D.Y.) bir işçiyi uzun süre tutabilir (asgari hız kuralı yok); yanıtı okumayan istemciye `socket_send` bloklar; `lib/router.tpr` ve `wings_tls` kendi okuyucularını kullanıyor, süre sınırı onlara uygulanmıyor.

## ✅ evented: bloklamayan YAZMA, pipelining, çok çekirdek (2026-11-26)
- **Yazma:** olay döngüsü yanıtı `http_send_queued(fd, veri, kapat)` ile yazar — soketin aldığı
  kadar gider, kalan fd başına çıktı tamponunda bekler; `http_poll` (socket_poll'un yerine)
  kuyruklu fd'ler için POLLOUT ister ve boşaltır; keep-alive olmayan bağlantıyı **runtime**
  boşalınca kapatır (`_wings_serve_one_request` 2 döner: "poll'dan çıkar, kapatma"). Eskiden
  yanıtını okumayan tek istemci (büyük yanıt) `socket_send`'de bütün döngüyü durduruyordu.
- **Pipelining:** bloklamayan okuyucu aynı `recv`'de gelen İKİNCİ isteği yutuyordu (iki istek
  tek dizgi, ayrıştırıcı ilkini görüp ikincisini atıyordu). Artık fazlası fd tamponunda kalır,
  `http_poll` o fd'yi hemen hazır sayar.
- **Çok çekirdek:** `evented_workers(n)` / `TULPAR_WINGS_WORKERS=n` — n olay döngüsü (iş
  parçacığı) aynı bloklamayan dinleme soketini paylaşır; kabul eden döngü bağlantının sahibi
  (poll kümesi, yarım istek, çıktı kuyruğu iş parçacığına özel). Sayaçlar atomik, istek başına
  durum thread-local (`_request`, `_wings_deps`, `_wings_last_status` — sonuncusu bu turda
  `@thread_local` oldu; pool'da da bir iş parçacığı diğerinin durum kodunu logluyordu).
  Birden çok döngüde her uyanış **tek** bağlantı kabul eder ve önce hazır istemcilerini
  servis eder: kabul kuyruğunu boşaltan döngü, eşzamanlı 4 bağlantıyı tek başına kapıp seri
  işliyordu (CI 4 vCPU: 4.0x; yerelde 32 çekirdekte döngüler hızlı uyandığı için görünmedi).
- **Kabul dağılımı (2026-12-27):** isteği henüz gelmemiş bağlantıyı kabul eden döngü `poll`'a dönüp sonrakileri de
  kapıyordu; istekler onda seri işlenirken diğerleri boştu. Ölçüm (26 ms'lik işleyici, 4 işçi, 4 istek, 150 deneme,
  ≥2,5× süren): bağlan+gönder 4–7, önce bağlan 30 ms sonra gönder **59–71**. Şimdi ikisi de **0**.
  - Linux: dinleme soketinde `TCP_DEFER_ACCEPT` (`http_loop_register`): bağlantı ilk baytı gelince kabul edilir. Susan
    istemci ~1 sn sonra yine devredilir. Yalnız `evented_workers(n>1)`.
  - Her platform: elinde ilk isteği gelmemiş bağlantı olan döngü, istek işlemeyen ve böylesi daha az olan döngü varsa
    kabulü ona bırakır (`http_accept_shared`); aday 1 ms içinde almazsa kendisi alır, yani takılan döngü kabulü durduramaz.
  - Verim: keep-alive aynı (214,6k / 214,6k RPS). `Connection: close`'da fark gürültü içinde (75,1k / 76,6k). Denenip
    bırakılan: **toplam** bağlantı sayısına bakan kural (close 89k → 70k) ve seçeneksiz kural (close p99,9 8 → 13 ms).
- **Turda kaç kabul (2026-12-28):** döngü turda BİR bağlantı alıyordu. İşçiler doluyken tur ~10 ms sürüyor ve uzadıkça
  kabul yavaşlıyor: aynı anda gelen 1000 bağlantının sonuncusu `/big`'de (50 öğelik json, 4 işçi) **1,4–1,75 s**
  bekledi. Go'yla yarışta "aç kalan bağlantı" olarak göründü; p99 (21 ms) ve RPS onu göstermiyordu. Şimdi döngü o turda
  karşıladığı istek kadar alır (boş döngü yine bir): en uzun bekleme **0,21–0,29 s**, RPS aynı (69,2k / 67,9k, gürültü).
  - İlkinden sonrakiler, canlı döngülerin en az bağlantılısını 8'den çok geçemez. Bu olmadan ilk gelen döngü katlanıp
    kaçıyor: dağılım 137/219/250/398, `/big` p90 16 → 23 ms. Pay kuralıyla 248/249/251/256.
  - Denenip bırakılan: turda sınırsız ya da sabit 16 kabul (aynı dengesizlik).
  - `Connection: close` (50 ve 400 bağlantı) ve 50 bağlantılı keep-alive'da fark gürültü içinde.
- Kapı `tests/wings_yazma_smoke.py`: yavaş okuyucu varken /ping hemen (kontrol: bloklu `listen()`
  kilitli), 8 MB eksiksiz + kapanış, pipelining sırası, 4 işçide CPU yoğun 4 istek 1.0x (kontrol:
  1 işçide 4.0x). Kabul kuyruğu: 2 işçi, 1 ms uyuyan işleyici, 240 bağlantı; en geç ilk yanıt bir turluk işin 12 katından
  kısa olmalı.

### İstek başına sistem çağrısı: 8 → 2,4 (2026-12-27)
`strace -c -f`, 4 döngü, 50 keep-alive bağlantı, `/ping`. Node cluster aynı işte ~2 yapıyor.

| çağrı | neden vardı | şimdi |
|---|---|---|
| `poll` (istek başına 1) | `http_recv_ready` okumadan önce soruyordu | `recv(MSG_DONTWAIT)` (`tulpar_socket_recv_nb`) |
| `getpeername` | `remote_addr` her istekte | adres `accept`te saklanıyor (`g_peer_ip4[fd]`), kapanışta siliniyor |
| `rt_sigprocmask` | `try` → `setjmp` **sembolü** maskeyi de saklar | Linux'ta `_setjmp` ([[Tuzaklar]] 7aq) |
| `write` + 2 `futex` | her log satırı `print` + `fflush`, döngüler stdout kilidinde çekişiyor | `http_access_log`, tur sonunda tek boşaltma |

- Log satırları stdio tamponunda bekler, `http_poll` **beklemeye geçmeden önce** boşaltır: `print()`
  ile sıra korunur, boştaki sunucuda satır kalmaz. Süreç tur ortasında SIGKILL yerse o turun
  satırları kaybolur. `listen` / `listen_pool` / `listen_async` her satırı hemen boşaltır.
- Kazanç: log açık 173k → 210k RPS, log kapalı 221k → 233k (`benchmarks/WINGS_STRESS.md`).
- Kapı `tests/wings_istek_yolu_smoke.py`: yeniden kullanılan fd'de doğru adres, log eksiksiz ve
  sıralı, `_setjmp`. Üç sabotajda da kırmızı.
- Kalan: profil düz; en büyük tek kalem nesne anahtarı araması (`obj_find_h`, kullanıcı süresinin ~%12'si).

### Toplu gönderim: io_uring (2026-12-28)
Profilde istek süresinin ~%58'i `send()` içindeydi ve yarısından fazlası gönderim değil, dönüşte uyanan yerel istemciye
geçişti (`finish_task_switch`). Keep-alive yanıtları artık tur sonuna kadar birikir, `http_poll` girişinde tek
`io_uring_enter` ile gider (`platform_batch_send.h`, `runtime_bindings.cpp` "TOPLU GONDERIM"). Döngü başına bir halka.

- 50 bağlantı `/ping` 234k → **297k** RPS, sunucu CPU 9,9 → 7,3 µs/istek, p99,9 1,08 → 0,88 ms. 200 bağlantı 245k → 325k.
  Kazanç aynı tura düşen yanıt sayısından gelir; az bağlantıda yok.
- **Kapalı olduğu yerler:** Docker'ın varsayılan seccomp profili, `kernel.io_uring_disabled`, 5.6 öncesi çekirdek, macOS,
  Windows, Android (orada yasak çağrı süreci öldürür). Halka açılmazsa hiç birikmez, eski yol aynen koşar.
- Hazır yanıt yavaş işleyiciyi beklememeli: 0,2 ms'den uzun süren istekten sonraki 1024 istekte biriktirme kapalı.
  Kalan açık: seyrek gelen yavaş isteğin **ilki**, kendi turunda önce hazırlanan yanıtları bekletebilir.
- `exit()` çağıran handler: birikenler `atexit`'te boşaltılır. İşaretçi TLS şart, değer TLS o anda yıkılmış olur.
- Kapı `tests/wings_toplu_gonderim_smoke.py`: `SIGSTOP` ile istekler aynı tura düşürülür.

### Toplu okuma (2026-12-28)
`http_poll`'un hazır dediği bağlantıların istekleri de tek `io_uring_enter` ile okunur; `http_recv_ready` sokete gitmeden
önce bu tampona bakar (`runtime_bindings.cpp` "TOPLU OKUMA"). İstek yolunda ayrıca: tek geçişli başlık araması
(`http_header_ci`), `sprintf`'siz istemci adresi, sessiz sunucuda saat yok, küçük nesnede ilk harf elemesi.

- `/ping` 271k → **313k** RPS, 200 bağlantıda 302k → **365k**; tablo `benchmarks/WINGS_STRESS.md`.
- Yalnız bu iplikte daha önce `http_recv_ready` ile okunmuş ve yarım isteği olmayan bağlantılar önden okunur.
- **Önden okunan bayt çekirdekte artık yok:** çağıran o turda okumazsa poll bir daha haber vermez. İlk sürüm bunu
  kaybediyordu (istemci sonsuza dek bekler, → [[Tuzaklar]] 7at). Şimdi sonraki `http_poll` girişinde bekleyen istek olur;
  `socket_receive`, WebSocket ve `http_recv_request` de önce elde bekleyen baytlara bakar (`http_soket_oku`).
- Bekleyen baytlar yeni okunmuş gibi ayrıştırılır; ayrı ayrıştırma yolu `max_body` denetimini atlıyordu (ardışık istek).
- Halka 5.4'te açılır ama `SEND`/`RECV` 5.6'da geldi: 5.4/5.5 her işi `-EINVAL` ile bitirir, sağlam bağlantı "kapandı"
  sanılırdı. `IORING_FEAT_CUR_PERSONALITY` (5.6) şart; kapı eski çekirdeği `LD_PRELOAD` ile taklit eder.
- Kapı aynı dosya; dört sabotajda (iade yok, yuva karışık, okuyucu bakmıyor, sınır atlanıyor) kırmızı.

### Gecikme histogramı (2026-11-26, Ryzen 7 9800X3D, `tools/wings_gecikme.py`)
32 keep-alive istemci × 200 `GET /ping`; **kötü** = aynı yük + 2 yavaş okuyucu (8 MB isteyip
okumayan) + 2 slowloris. Çalışma başına 10 s tavan. İstemci Python: mutlak RPS istemcinin
tavanı (~140k), modlar arası FARK anlamlı.

| mod | yük | p50 ms | p99 ms | maks ms | RPS | tamamlanmadı |
|---|---|---:|---:|---:|---:|---:|
| listen | düz | 0.01 | 0.04 | 58.9 | 100 902 | 0 |
| listen | **kötü** | — | — | — | 0 | **6400/6400** (kilit) |
| listen_pool(4) | düz | 0.02 | 0.10 | 31.6 | 165 044 | 0 |
| listen_pool(4) | **kötü** | 0.01 | 0.04 | 635.8 | **2 409** | 32 |
| listen_async | düz | 0.17 | 0.77 | 2.0 | 135 366 | 0 |
| listen_async | kötü | 0.17 | 0.73 | 1.9 | 138 420 | 0 |
| listen_evented | düz | 0.17 | 0.70 | 2.1 | 143 334 | 0 |
| listen_evented | kötü | 0.18 | 0.68 | 1.0 | 141 398 | 0 |
| listen_evented ×4 | düz | 0.17 | 0.71 | 1.4 | 139 488 | 0 |
| listen_evented ×4 | kötü | 0.17 | 0.69 | 1.6 | 140 446 | 0 |

Okuma: kötü istemci bloklayan modları **durduruyor** (listen: tamamen; pool(4): 4 işçinin 4'ü
kötülerle meşgul → RPS 70× düşüyor). async ve evented etkilenmiyor. Boş işleyicide ×4 ile ×1
aynı — darboğaz istemci; çok çekirdeğin kazancı CPU yoğun işleyicide (kapıda 4.0× → 1.0×).

## ✅ Çözülen bug — pool'da ~%1.1 sahte 404 (2026-06-18)
`listen_pool`/`listen_async`'te isteklerin ~%1.1'i 404 dönüyordu. **Kök neden: `toString()` thread-safe değildi** — `aot_to_string` non-TLS `static char aot_string_buffer[1024]` paylaşıyordu; iki worker aynı anda çağırınca yarışıp biri diğerinin baytlarını eziyordu. Belirti: handler'ın `"...id = " + toString(id)` SQL'inde toString **boş** dönüyor → `WHERE id = ` → 0 satır → `not_found()` 404. **Fix: buffer'ı `thread_local` yap** (tek satır). find_route/db_query temizdi — teşhis onları eledi ([noroute]=0, [zero]=0). Doğrulama: pool 107k/80k istek **0 hata**, evented 149k **0 hata**. → [[Wings]] · [[Memory Model]]

## İlgili
[[Wings]] · [[Memory Leak Fixes]] · [[Performance]] · [[Async Runtime]]
