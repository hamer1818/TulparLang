#include "builtins.hpp"

#include "../ext/extensions.hpp"

#include <cstring>
#include <deque>
#include <string>
#include <vector>

namespace tulpar {

namespace {

// Curated list of the builtins users hit most often. Not exhaustive — the
// hover/completion experience degrades gracefully for missing entries
// (the editor just doesn't show docs). New entries land here when they
// graduate from "ad-hoc codegen helper" to "official surface area".
//
// Ordering doesn't matter; lookup is linear (size << 1k).
const BuiltinEntry kBuiltins[] = {
    // ---- I/O ----
    {"print",        "print(value: any): void",                     "Stdout'a yazar (her tip; satır sonu eklenir)."},
    // Ucunun de istemi ISTEGE BAGLI ve ayni kalipta: arguman str ise ekrana
    // basilir (fflush'lu), degilse sessiz okunur. `input` 2026-09-16'ya kadar
    // istemi hic almiyordu; imza da burada 0-argumanli yaziliydi.
    {"input",        "input(prompt?: str): str",                    "İstemi (varsa) basar, stdin'den bir satır okur."},
    {"input_int",    "input_int(prompt?: str): int",                "İstemi (varsa) basar, stdin'den sayı okur."},
    {"input_float",  "input_float(prompt?: str): float",            "İstemi (varsa) basar, stdin'den ondalıklı sayı okur."},

    // ---- String / collection ----
    {"len",          "len(value: any): int",                        "Dizi/JSON/string uzunluğu."},
    {"length",       "length(value: any): int",                     "len() ile aynı; eski API."},
    {"push",         "push(arr: array, value: any): void",          "Dizinin sonuna ekler."},
    {"pop",          "pop(arr: array): any",                        "Dizinin son öğesini çıkarır."},
    {"remove_at",    "remove_at(arr: array, i: int): any",          "i. öğeyi çıkarır ve döndürür; arkadakiler sola kayar (sıra korunur). Struct dizisinde de çalışır."},
    {"trim",         "trim(s: str): str",                           "Baş/son boşlukları siler."},
    {"upper",        "upper(s: str): str",                          "Büyük harfe çevirir."},
    {"lower",        "lower(s: str): str",                          "Küçük harfe çevirir."},
    {"toUpper",      "toUpper(s: str): str",                        "Büyük harfe çevirir (upper takma adı; JS refleksi)."},
    {"toLower",      "toLower(s: str): str",                        "Küçük harfe çevirir (lower takma adı; JS refleksi)."},
    {"capitalize",   "capitalize(s: str): str",                     "Baş harfi büyük yapar."},
    {"reverse",      "reverse(s: str): str",                        "String'i tersine çevirir."},
    {"isEmpty",      "isEmpty(s: str): bool",                       "Boş string kontrolü."},
    {"isDigit",      "isDigit(s: str): bool",                       "Tüm karakterler rakam mı?"},
    {"isAlpha",      "isAlpha(s: str): bool",                       "Tüm karakterler harf mi?"},
    {"replace",      "replace(s: str, old: str, new: str): str",    "Tüm `old` geçişlerini `new` ile değiştirir."},
    {"split",        "split(s: str, sep: str): array<str>",         "Ayraç üzerinden böler."},
    {"array_fill",   "array_fill(n: int, deger): array",            "n elemanlı, hepsi `deger` olan dizi — tek çağrıda."},
    {"dizi_dolu",    "dizi_dolu(n: int, deger): array",             "n elemanlı, hepsi `deger` olan dizi — tek çağrıda."},
    {"substring",    "substring(s: str, start: int, end: int): str", "[start, end) aralığını döner."},
    {"ord",          "ord(s: str, i?: int = 0): int",               "s'nin i. byte'ının işaretsiz değeri (0-255); i aralık dışıysa -1. String'ler UTF-8 byte dizisi olduğundan (length/substring byte-tabanlı) elle UTF-8 işleme için — örn. tam bir çok-byte kod noktasını silmek (0x80-0xBF devam byte'larını geri sayarak)."},
    {"chr",            "chr(c: int): str",                                "Bayt kodundan tek karakterlik dize (ord'un tersi). 0-255 disi bos dize."},
    {"contains",     "contains(s, needle): bool",         "Metinde alt string, dizide eleman, nesnede anahtar arar."},
    {"range",        "range(start: int, end: int, step: int = 1): array<int>",
     "`range(n)`: [0, n). `range(bas, son[, adim])`: [bas, son); negatif adım geriye sayar."},

    // ---- Conversion ----
    {"toString",     "toString(value: any): str",                   "Herhangi bir değeri string'e çevirir."},
    {"toInt",        "toInt(value: any): int",                      "int parse / cast."},
    {"toFloat",      "toFloat(value: any): float",                  "float parse / cast."},
    {"toJson",       "toJson(value: any): str",                     "Değeri JSON string'ine serileştirir."},
    {"fromJson",     "fromJson(s: str): json",                      "JSON string'i tipsiz değere parse eder."},
    {"to_struct",    "to_struct(v: json, tip: \"Ad\"): Ad",         "json nesnesini adı verilen struct'a denetimli çevirir; eksik ya da yanlış tipli alanda hata fırlatır (fazla alanlar yok sayılır). Ad bir dizgi sabiti olmalı."},

    // ---- Atomikler (K040): ilk argüman üst düzey `int` global ----
    // Bellek modeli: release yazmasindan onceki yazmalar, o degeri acquire ile
    // okuyan thread'e gorunur; seq_cst (varsayilan) tek toplam sira verir.
    {"atomic_load",  "atomic_load(g: int, sira?: str): int",          "Global'i atomik okur. sira: \"relaxed\" | \"acquire\" | \"seq_cst\" (varsayılan). Bir release yazmasını gören acquire okuma, o yazmadan önceki bütün yazmaları da görür — bekleme döngüsü böyle okumalı (düz `while (f == 0)` döngüden çıkmayabilir)."},
    {"atomic_store", "atomic_store(g: int, v: int, sira?: str)",      "Global'e atomik yazar. sira: \"relaxed\" | \"release\" | \"seq_cst\"."},
    {"atomic_add",   "atomic_add(g: int, d: int, sira?: str): int",   "Atomik ekler, ESKİ değeri döndürür (kilitsiz sayaç; düz `n = n + 1` thread'ler arasında artırma kaybeder). sira: \"relaxed\" | \"acquire\" | \"release\" | \"acq_rel\" | \"seq_cst\" (varsayılan)."},
    {"atomic_sub",   "atomic_sub(g: int, d: int, sira?: str): int",   "Atomik çıkarır, ESKİ değeri döndürür."},
    {"atomic_xchg",  "atomic_xchg(g: int, v: int, sira?: str): int",  "Atomik değiştirir, ESKİ değeri döndürür."},
    {"atomic_cas",   "atomic_cas(g: int, beklenen: int, yeni: int, sira?: str): bool", "g == beklenen ise yeni'yi yazar; yazıldıysa true (karşılaştır-değiştir)."},

    // ---- Math ----
    {"abs",          "abs(x: int|float): int|float",                "Mutlak değer."},
    {"sqrt",         "sqrt(x: float): float",                       "Karekök."},
    {"pow",          "pow(base: float, exp: float): float",         "Üs alma."},
    {"floor",        "floor(x: float): float",                      "Aşağı yuvarlama."},
    // --- tests/builtin_audit.py'nin bulduğu LSP boşlukları ---
    // Bu builtin'ler codegen'de ve typeinfer tablosunda vardı ama LSP'de
    // yoktu: tamamlama ve hover göstermiyordu. Denetim betiği artık bunu
    // yakalıyor (5 noktalı bağlamanın üçüncü ayağı).
    {"asin",         "asin(x: float): float",                       "Ark sinüs (radyan)."},
    {"acos",         "acos(x: float): float",                       "Ark kosinüs (radyan)."},
    {"atan",         "atan(x: float): float",                       "Ark tanjant (radyan)."},
    {"atan2",        "atan2(y: float, x: float): float",            "İki argümanlı ark tanjant — (y,x) vektörünün açısı (radyan). Yön hesabında tercih edilir: atan(y/x)'in aksine çeyreği doğru verir."},
    {"hypot",        "hypot(x: float, y: float): float",            "sqrt(x²+y²) — taşma/alt taşma güvenli."},
    {"cbrt",         "cbrt(x: float): float",                       "Küp kök."},
    {"sinh",         "sinh(x: float): float",                       "Hiperbolik sinüs."},
    {"cosh",         "cosh(x: float): float",                       "Hiperbolik kosinüs."},
    {"tanh",         "tanh(x: float): float",                       "Hiperbolik tanjant."},
    {"trunc",        "trunc(x: float): float",                      "Ondalık kısmı at (sıfıra doğru). floor'dan farkı: negatifte yukarı gider."},
    {"startsWith",   "startsWith(s: str, prefix: str): bool",       "Metin bu önekle mi başlıyor?"},
    {"endsWith",     "endsWith(s: str, suffix: str): bool",         "Metin bu sonekle mi bitiyor?"},
    {"indexOf",      "indexOf(s: str, needle: str): int",           "Alt metnin ilk konumu; yoksa -1."},
    {"keys",         "keys(o: json): array",                        "Nesnenin anahtarları."},
    {"values",       "values(o: json): array",                      "Nesnenin değerleri. keys() ile AYNI sırada, yani keys(o)[i] ile values(o)[i] eşleşir."},
    {"toBool",       "toBool(v): bool",                             "Doğruluk değeri. Kural `if` koşuluyla AYNI: 0 / 0.0 / \"\" / false yanlış, gerisi doğru."},
    {"socket_poll",  "socket_poll(fds: array, timeout_ms: int): array", "Hazır olan soketleri DİZİ olarak döndürür (sayı değil)."},
    {"args",           "args(): str[]",                                   "Komut satırı argümanları. args()[0] programın kendi yolu."},
    {"clone",        "clone(v): any",                               "Derin kopya — kaynağı paylaşmayan yeni değer."},
    {"env",          "env(name: str): str",                         "Ortam değişkeni; yoksa boş metin."},
    {"sha256",       "sha256(s: str): str",                         "SHA-256 özeti (onaltılık metin)."},

    {"ceil",         "ceil(x: float): float",                       "Yukarı yuvarlama."},
    {"round",        "round(x: float): float",                      "En yakına yuvarlama."},
    {"min",          "min(a, b): float",                            "İki değerin küçüğü."},
    {"max",          "max(a, b): float",                            "İki değerin büyüğü."},
    {"mod",          "mod(a: int|float, b: int|float): int|float",  "a % b ile aynı: iki tamsayıda tamsayı kalan (işaret bölünenden), aksi halde fmod. Tamsayıda sıfıra bölme fırlatır."},
    {"fmod",         "fmod(a: float, b: float): float",             "Float modulo."},
    {"random",       "random(): float",                             "[0.0, 1.0) aralığında rastgele float."},
    {"randint",      "randint(min: int, max: int): int",            "[min, max] aralığında rastgele int."},
    {"sin",          "sin(x: float): float",                        ""},
    {"cos",          "cos(x: float): float",                        ""},
    {"tan",          "tan(x: float): float",                        ""},
    {"log",          "log(x: float): float",                        "Doğal log (ln)."},
    {"log10",        "log10(x: float): float",                      ""},
    {"log2",         "log2(x: float): float",                       ""},
    {"exp",          "exp(x: float): float",                        "e^x."},

    // ---- Time ----
    {"clock_ms",     "clock_ms(): float",                           "Yüksek hassasiyetli zamanlayıcı (ms)."},
    {"timestamp",    "timestamp(): int",                            "Unix epoch (saniye)."},
    {"time_ms",      "time_ms(): int",                              "Unix epoch (milisaniye)."},
    {"sleep",        "sleep(ms: int): void",                        "Verilen milisaniye kadar bekler (bloklar)."},
    {"sleep_async",  "sleep_async(ms: int): promise",               "Bloklamayan timer; `await sleep_async(ms)` ile kullanılır. AOT async."},
    {"gather",       "gather(...promises): promise",                "Tüm promise'leri eşzamanlı bekler, sonuçları dizi olarak verir. `let r = await gather(a, b);`"},
    {"with_timeout", "with_timeout(p: promise, ms: int): promise",  "p `ms` milisaniyede yerine gelmezse \"zaman asimi / timeout\" ile reddedilir ve p'nin işi iptal edilir. `await with_timeout(getir(), 500)`; `try/catch` ile yakalanır."},
    {"cancel",       "cancel(p: promise): bool",                    "Görevi kooperatif iptal eder: bir sonraki `await`'inde \"iptal edildi / cancelled\" fırlatır (yakalanabilir). gather iptali çocuklarını da iptal eder. Zaten bitmişse false."},

    // ---- File ----
    {"read_file",    "read_file(path: str): str",                   "Dosyayı EOF'a kadar okur (boyutu 0 bildiren /proc ve borular dahil). İkili güvenli: NUL içeren içerik aynen gelir. Açılamazsa null."},
    {"write_file",   "write_file(path: str, data: str): bool",      "Dosyayı yeniden yazar; ikili güvenli (NUL dahil tüm baytlar). Her bayt yazılınca true."},
    {"append_file",  "append_file(path: str, data: str): bool",     "Dosyaya ekler."},
    {"file_exists",  "file_exists(path: str): bool",                "Dosya/dizin var mı?"},
    {"delete_file", "delete_file(path: str): bool", "Dosyayı siler; sembolik bağda bağın kendisini. Dizinse, yoksa ya da silinemezse false."},
    {"delete_dir", "delete_dir(path: str): bool", "BOŞ dizini siler; doluysa false (dolu ağaç: delete_tree)."},
    {"delete_tree", "delete_tree(path: str): bool", "Dizini içindekilerle birlikte siler; sembolik bağları izlemez. Kök, `.` ve `..` reddedilir."},
    {"move_file", "move_file(from: str, to: str): bool", "Dosyayı ya da dizini taşır / yeniden adlandırır. Var olan hedef dosyanın yerine geçer; hedef dizinse false."},
    {"copy_file", "copy_file(from: str, to: str): bool", "Dosyayı kopyalar, var olan hedefin üzerine yazar. Kaynak dizinse false."},
    {"list_dir", "list_dir(path: str): array", "Dizindeki adlar (yol değil), sıralı; `.` ve `..` hariç. Dizin okunamazsa null."},
    {"is_dir", "is_dir(path: str): bool", "Yol var olan bir dizin mi?"},
    {"is_file", "is_file(path: str): bool", "Yol var olan düzenli bir dosya mı?"},
    {"file_size", "file_size(path: str): int", "Dosyanın bayt boyutu; dosya yoksa ya da dizinse -1."},
    {"file_mtime", "file_mtime(path: str): int", "Son değişiklik zamanı, Unix saniyesi; yoksa -1."},
    {"current_dir", "current_dir(): str", "Çalışma dizini; Windows'ta da `/` ile."},
    {"temp_dir", "temp_dir(): str", "Sistemin geçici dizini, sonda `/` olmadan; Windows'ta da `/` ile."},

    // ---- System ----
    {"sys_run",      "sys_run(cmd: str): int",                      "Kabuk komutunu çalıştırır; çıktı canlı akar, exit code döner (0=başarı)."},
    {"regex_match",  "regex_match(pattern: str, s: str): int",      "TÜM string desene uyuyorsa 1 (std::regex_match; alt-dize için regex_search)."},
    {"regex_search", "regex_search(pattern: str, s: str): int",     "Desen string içinde herhangi bir yerde geçiyorsa 1."},
    {"regex_capture","regex_capture(pattern: str, s: str): array",  "İlk eşleşmenin yakalama gruplarını dizi olarak döner (0 = tüm eşleşme)."},
    {"regex_replace","regex_replace(pattern: str, s: str, repl: str): str", "Desene uyan her parçayı değiştirir; bozuk desende s'i aynen döner."},
    {"read_key",     "read_key(): str",                             "Tek tuş okur (Enter'sız, ekrana yansımadan). Ok tuşları: up/down/left/right; ayrıca enter/esc/space/tab/backspace; diğerleri karakterin kendisi."},
    {"sys_lang",     "sys_lang(): str",                             "İşletim sistemi arayüz dilini küçük harf ISO-639 kodu olarak döner (\"tr\", \"en\", ...). Yerelleştirme için. Belirlenemezse \"\"."},
    {"read_key_timeout", "read_key_timeout(ms: int): str",          "read_key gibi ama en fazla ms milisaniye bekler; süre dolarsa \"\" (boş) döner. Canlı/animasyonlu TUI (spinner, ilerleme, otomatik yenileme) için."},
    {"term_width",   "term_width(): int",                           "Terminal genişliği (sütun sayısı). Belirlenemezse 80. Responsive TUI düzeni için."},
    {"term_height",  "term_height(): int",                          "Terminal yüksekliği (satır sayısı). Belirlenemezse 24. Responsive TUI düzeni için."},
    {"display_width","display_width(s: str): int",                  "s'nin terminaldeki görünür sütun genişliği. ANSI renk kodları 0; geniş/emoji 2; birleşen işaretler 0; UTF-8 farkında. length()'in aksine hizalama için doğru."},
    {"fit_width",    "fit_width(s: str, width: int): str",          "s'yi tam olarak width sütuna oturtur: uzunsa kod-noktası sınırında keser ve … ekler, kısaysa boşlukla sağa doldurur. TUI kolonları için."},
    {"screen_open",  "screen_open(): void",                         "TUI için alt-ekrana geçer, imleci gizler, satır kaydırmayı kapatır ve ekranı temizler. Ham ANSI yazmadan tam ekran uygulama başlatır."},
    {"screen_close", "screen_close(): void",                        "screen_open()'ın tersi: normal ekrana döner, imleci ve satır kaydırmayı geri açar."},
    {"screen_render","screen_render(frame: str): void",             "Bir kareyi titremesiz (senkronize çıktı) ve kaymadan atomik olarak çizer. Uygulama hiç escape kodu yazmaz; kareyi normal string olarak kurar."},
    {"style",        "style(s: str, spec: str): str",               "s'yi ANSI stilleriyle sarar. spec boşlukla ayrılmış: bold dim italic underline invert; renk adları (red green yellow blue magenta cyan white gray); bright-<renk>; arka plan için on-<renk>. Ham escape yerine okunur isimler."},

    // ---- DB ----
    {"db_open",      "db_open(path: str): int",                     "SQLite veritabanı açar."},
    {"db_close",     "db_close(handle: int): void",                 ""},
    {"db_execute",   "db_execute(handle: int, sql: str, params?: array): bool",      "INSERT/UPDATE/DELETE yürütür. Opsiyonel params dizisi ? yer tutucularına bağlanır (injection-safe)."},
    {"db_query",     "db_query(handle: int, sql: str, params?: array): array<json>", "SELECT döner. Opsiyonel params dizisi ? yer tutucularına bağlanır (injection-safe)."},
    {"db_last_insert_id", "db_last_insert_id(handle: int): int",    ""},
    {"db_error",     "db_error(handle: int): str",                  "Son hatayı döner."},

    // ---- HTTP ----
    {"http_parse_request",  "http_parse_request(raw: str): json",   "Ham HTTP isteğini parçalar."},
    {"http_create_response","http_create_response(status: int, ct: str, body: str): str", "HTTP yanıtı oluşturur."},
    {"http_status_text",    "http_status_text(code: int): str",     "200→\"OK\", 404→\"Not Found\", …"},
    {"http_request",        "http_request(method: str, url: str, body: str, headers?: json): json", "Bloklayan outbound HTTP isteği → {ok, status, headers, body}. Opsiyonel 4. arg {name: value} ek istek başlıkları (örn. Authorization, Accept) gönderir."},
    {"http_request_async",  "http_request_async(method: str, url: str, body: str): promise", "Bloklamayan outbound HTTP; promise döner. `await http_request_async(...)`. Worker pool (TULPAR_HTTP_POOL)."},
    {"path_match",          "path_match(pattern: str, path: str): json", "/users/:id ile gelen path'i eşler."},
    {"parse_query",         "parse_query(qs: str): json",           "?a=1&b=2 → {a: \"1\", b: \"2\"}"},
    {"parse_multipart",     "parse_multipart(body: str, content_type: str): json", "multipart/form-data → {fields, files}"},
    {"parse_cookies",       "parse_cookies(header: str): json",     "Cookie header'ı parse eder: \"a=1; b=2\" → {a: \"1\", b: \"2\"}"},

    // ---- Wings server (lib/wings.tpr) — import \"wings\" ----
    {"get",                 "get(path: str, handler): void",        "GET route kaydı. Handler'ı adıyla bağlayın: get(\"/users\", list_users)."},
    {"post",                "post(path: str, handler): void",       "POST route kaydı."},
    {"put",                 "put(path: str, handler): void",        "PUT route kaydı."},
    {"del",                 "del(path: str, handler): void",        "DELETE route kaydı."},
    {"serve",               "serve(port?: int, workers?: int): void", "Sunucuyu başlatır: serve() → 8484, serve(8080) → açık port, serve(8080, 4) → 4 worker'lı pool. /healthz, /metrics, /docs önayarlı."},
    {"ok",                  "ok(data: json): json",                 "200 OK yanıt helper'ı."},
    {"created",             "created(data: json): json",            "201 Created yanıt helper'ı."},
    {"no_content",          "no_content(): json",                   "204 No Content."},
    {"bad_request",         "bad_request(msg: str): json",          "400 Bad Request — {error: msg}."},
    {"unauthorized",        "unauthorized(msg: str): json",         "401 Unauthorized."},
    {"forbidden",           "forbidden(msg: str): json",            "403 Forbidden."},
    {"not_found",           "not_found(msg: str): json",            "404 Not Found — {error: msg}."},
    {"conflict",            "conflict(msg: str): json",             "409 Conflict."},
    {"server_error",        "server_error(msg: str): json",         "500 Internal Server Error."},
    {"text",                "text(body: str): json",                "text/plain yanıt zarfı."},
    {"with_status",         "with_status(data: json, status: int): json", "Herhangi bir HTTP durum kodu ile yanıt."},
    {"persist",             "persist(value): value",                "Bir değeri kalıcı belleğe derin kopyalar (arena reset'ten sağ çıkar). In-memory global'lerde sakla: push(_users, persist(u))."},

    // ---- Wings DX katmanı (WINGS_DX.md) — kısa isimler + resource ----
    {"resource",            "resource(path: str, model: json, opts?: json): void", "ORM model handle'ından otomatik REST CRUD: GET/POST path, GET/PUT/DELETE path/:id + türetilmiş body_schema (422) + /docs. opts: {\"only\": [...]} / {\"except\": [...]}."},
    {"delete",              "delete(path: str, handler): void",     "DELETE route kaydı (del ile aynı; HTTP fiiliyle birebir isim)."},
    {"patch",               "patch(path: str, handler): void",      "PATCH route kaydı."},
    {"head",                "head(path: str, handler): void",       "HEAD route kaydı (GET gövdesiz)."},
    {"options",             "options(path: str, handler): void",    "OPTIONS route kaydı."},
    {"accepts",             "accepts(schema: json): void",          "Son route'a istek gövdesi şeması bağlar (body_schema aliası); uymayan gövde handler'a girmeden 422."},
    {"returns",             "returns(schema: json): void",          "Son route'a cevap şeması bağlar (response_model aliası); listelenmeyen alanlar cevaptan düşer."},
    {"body_schema",         "body_schema(schema: json): void",      "Son route'a istek gövdesi şeması bağlar: {\"name\": \"str\", \"age?\": \"int\"} → uymayan gövde 422."},
    {"response_model",      "response_model(schema: json): void",   "Son route'a cevap şeması bağlar; sadece listelenen alanlar serialize edilir (sır sızdırmaz)."},
    {"cookies",             "cookies(req: json): json",             "İstek çerezlerini dict olarak okur. UFCS: req.cookies()."},
    {"gzip",                "gzip(min_bytes?: int): void",          "Yanıt gzip sıkıştırmasını açar (enable_gzip aliası); eşik altı gövdeler dokunulmaz."},
    {"ws_upgrade",          "ws_upgrade(req: json): json",          "WebSocket el sıkışmasını tamamlar (wings_ws_upgrade aliası)."},
    {"ws_send",             "ws_send(fd: int, payload: str): int",  "WebSocket text frame gönderir (wings_ws_send_text aliası)."},
    {"ws_close",            "ws_close(fd: int): int",               "WebSocket close frame gönderir."},
    {"ws_pong",             "ws_pong(fd: int, payload: str): int",  "WebSocket pong frame gönderir."},
    {"sse_headers",         "sse_headers(): str",                   "SSE stream başlık bloğu (text/event-stream) döner; socket_send ile yaz."},
    {"sse_event",           "sse_event(name: str, data: str): str", "Tek SSE event frame'i formatlar; name boşsa default message event'i."},
    {"metrics_prom",        "metrics_prom(): str",                  "Prometheus text formatında sunucu metrikleri (wings_metrics_prom aliası)."},
    {"param",               "param(req: json, name: str, fallback: str): str", "Path parametresi okur: req.param(\"id\", \"\"). Tipli: param_int / param_bool."},
    {"query",               "query(req: json, name: str, fallback: str): str", "Query-string parametresi okur: req.query(\"q\", \"\"). Tipli: query_int / query_bool."},
    {"form",                "form(req: json, name: str, fallback: str): str", "Form alanı okur (urlencoded/multipart): req.form(\"name\", \"\")."},

    // ---- ORM v2 (lib/orm.tpr) — import \"orm\", model handle + UFCS ----
    {"database",            "database(path: str): int",             "SQLite dosyasını açar; sonraki model() çağrılarının varsayılan bağlantısı olur. import \"orm\"."},
    {"model",               "model(table: str, schema: json): json", "Tabloyu (yoksa) oluşturur, model handle döner: model(\"notes\", {\"id\": \"pk\", \"title\": \"str!\", \"done\": \"bool\"}). UFCS ile kullan: Note.find(1)."},
    {"find",                "find(m: json, id: int): json",         "id ile tek satır (tipler cast'li) ya da {} — UFCS: Note.find(1). import \"orm\"."},
    {"all",                 "all(m: json): array",                  "Tablodaki tüm satırlar (cast'li) — Note.all()."},
    {"where",               "where(m: json, cond: str, params: array): array", "Bağlı parametreli filtre: Note.where(\"done = ? AND id > ?\", [0, 5]). Değerler asla SQL'e gömülmez."},
    {"first",               "first(m: json, cond: str, params: array): json", "İlk eşleşen satır ya da {} — Note.first(\"done = ?\", [0])."},
    {"count",               "count(m: json): int",                  "Tablodaki satır sayısı — Note.count()."},
    {"create",              "create(m: json, attrs: json): int",    "Parametreli INSERT; yeni kaydın id'sini döner. Şema dışı anahtarlar düşer; 0/\"\"/false değerler de yazılır."},
    {"update",              "update(m: json, id: int, attrs: json): int", "Parametreli UPDATE (id üstünden). 0/\"\"/false dâhil attrs'taki her şemalı anahtar yazılır."},
    {"save",                "save(m: json, obj: json): json",       "Upsert: obj \"id\" taşıyor ve kayıt varsa update, yoksa create; taze satırı döner."},
    {"remove",              "remove(m: json, id: int): int",        "id ile satır siler — Note.remove(3)."},
    {"raw",                 "raw(m: json, where_sql: str): array",  "HAM where parçasıyla SELECT — parametre bağlanmaz, içine kullanıcı girdisi GÖMME. Kaçış kapısı."},

    // ---- Crypto / encoding ----
    {"password_hash",       "password_hash(password: str): str",            "Şifreyi PBKDF2-HMAC-SHA256 ile hash'ler (kendini tanımlayan `pbkdf2_sha256$iters$salt$dk` string). Auth için sha256 yerine bunu kullan."},
    {"password_verify",     "password_verify(password: str, stored: str): bool", "Şifreyi password_hash çıktısına karşı sabit-zamanlı doğrular."},
    {"hmac_sha256",         "hmac_sha256(key: str, msg: str): str",         "HMAC-SHA256 (RFC 2104) — anahtarlı MAC, 64-karakter hex. JWT HS256 / imzalı çerez / webhook imzalama yapı taşı. Doğrulama: yeniden hesaplayıp sabit-zamanlı karşılaştır."},
    {"secure_token",        "secure_token(n: int): str",                    "Kriptografik olarak güvenli, n karakterlik base62 rastgele string (CSPRNG / std::random_device). Oturum token'ları, tuzlar vb. için randint yerine bunu kullan."},
    {"bcrypt_hash",         "bcrypt_hash(parola: str, maliyet: int): str",  "bcrypt ($2b$) parola hash'i. maliyet 4..31, 0 = 10. 72 bayttan uzun parola hata. Go/OpenBSD/PHP bcrypt ile uyumlu."},
    {"bcrypt_verify",       "bcrypt_verify(parola: str, hash: str): bool",  "bcrypt hash'ini ($2a$/$2b$/$2y$) dogrular; sabit zamanli karsilastirma. Bozuk hash false doner, hata vermez."},
    {"bcrypt_cost",         "bcrypt_cost(hash: str): int",                  "bcrypt hash'inin maliyetini doner (bozuksa 0) — maliyet yukseltmesi icin."},
    {"shared_set",          "shared_set(anahtar: str, deger, ttl_sn: int)",  "Surec capinda, butun listen_pool iscilerinin gordugu kilitli sozluge yazar. ttl_sn <= 0 suresiz."},
    {"shared_get",          "shared_get(anahtar: str): str",                "Paylasilan sozlukten okur; yoksa ya da suresi dolduysa \"\"."},
    {"shared_has",          "shared_has(anahtar: str): bool",               "Paylasilan sozlukte canli kayit var mi."},
    {"shared_add",          "shared_add(anahtar: str, deger, ttl_sn: int): bool", "Yoksa yazar ve true doner; varsa dokunmaz, false. Tekillestirme (ayni IP 12 saatte bir kez) icin."},
    {"shared_incr",         "shared_incr(anahtar: str, ttl_sn: int): int",  "Atomik +1; kayit yoksa 1 ve verilen TTL ile baslar (sabit pencere). Hiz sinirlayici sayaci."},
    {"shared_del",          "shared_del(anahtar: str): bool",               "Paylasilan sozlukten siler; canli kayit vardiysa true."},
    {"shared_ttl",          "shared_ttl(anahtar: str): int",                "Kalan saniye; -1 suresiz, -2 yok (Redis TTL gibi). Retry-After icin."},
    {"uuid_v4",             "uuid_v4(): str",                               "Rastgele (CSPRNG) RFC 4122 surum 4 UUID, kucuk harf."},
    {"html_escape",         "html_escape(s: str): str",                     "< > & ' \" karakterlerini HTML varliklarina cevirir (Go html.EscapeString ile ayni)."},
    {"rfc3339",             "rfc3339(x): str",                              "Zaman damgasini (SQLite '2026-10-06 08:58:24.36+00:00' ya da Unix saniyesi) UTC RFC 3339'a cevirir: '2026-10-06T08:58:24.36Z'. Cozulemezse \"\"."},
    {"detect_content_type", "detect_content_type(veri: str): str",          "Ilk 512 bayttan MIME turunu koklar (Go http.DetectContentType imzalari): image/png, image/jpeg, text/html; charset=utf-8, ..."},
    {"hex_decode",          "hex_decode(hex: str): str",                    "Onaltilik dizgiyi baytlara cevirir (ikili guvenli). Gecersizse \"\"."},
    {"socket_timeout",      "socket_timeout(fd, ms: int): bool",            "Sokete okuma/yazma zaman asimi koyar (0 = sinirsiz)."},
    {"shutdown_requested",  "shutdown_requested(): bool",                   "SIGTERM/SIGINT geldi mi. Ilk cagri isleyiciyi kurar; ikinci sinyal sureci hemen sonlandirir."},
    {"tls_connect",         "tls_connect(host: str, port: int): int",       "TLS istemci baglantisi (sertifika + ad dogrulamali). Tutamac tls_send/tls_recv/tls_close ile kullanilir; 0 = hata (tls_error())."},
    {"tls_starttls",        "tls_starttls(fd, host: str): int",             "Acik duz soketi TLS'e yukseltir (SMTP STARTTLS). 0 = hata; soket acik kalir."},
    {"tls_error",           "tls_error(): str",                             "Bu iplikteki son tls_connect/tls_starttls hatasinin nedeni."},
    {"mem_stats",           "mem_stats(): json",                            "Bellek sayaclari (bu iplik): arena_used, arena_reserved (isletim sistemine geri verilmez), arena_blocks, region_objects, checkpoint_depth / checkpoint_max, untracked_objects (checkpoint disinda kurulan kalici obje/dizi), persist_bytes (persist/bariyer kopyalari), heap_in_use (surec; bilinmiyorsa -1)."},
    {"http_recv_error",     "http_recv_error(): int",                       "Son http_recv_request / http_recv_ready neden bos dondu: 0 kapandi/hata (ya da bosta sure doldu), 1 istek eksik (bekle), 408 okuma suresi doldu, 413 govde siniri asildi, 431 baslik blogu sigmadi."},
    {"http_read_timeout",   "http_read_timeout(ms: int): int",              "HTTP istek okuma suresi (surec geneli; 0 = sinirsiz, varsayilan). Baslik icin toplam sure, govdede recv arasi sure. Onceki degeri dondurur; ms < 0 yalniz okur. Slowloris korumasi; wings 10000 kullanir."},
    {"http_recv_ready",     "http_recv_ready(fd, max_bytes): str",          "Bloklamayan istek okuyucu (olay dongusu icin): tamamsa istegi, eksikse \"\" + http_recv_error() == 1 dondurur; yarim istek fd basina saklanir."},
    {"http_send_queued",    "http_send_queued(fd: int, data: str, close: int): int", "Bloklamayan yanit yazimi (olay dongusu): 0 hepsi gitti, 1 kalan kuyrukta (http_poll bosaltir; close=1 ise bosalinca runtime kapatir), -1 hata. Ayni fd'ye sonraki yanit kuyrugun sonuna eklenir."},
    {"http_send_pending",   "http_send_pending(fd): int",                  "fd'nin cikti kuyrugunda bekleyen bayt (fd verilmezse toplam)."},
    {"http_poll",           "http_poll(fds: array, timeout_ms: int): array", "socket_poll gibi okunabilir indeksleri dondurur; ayrica cikti kuyrugu olan fd'leri POLLOUT ile bekler ve yazilabilir olanlari bosaltir."},
    {"http_accept_shared",  "http_accept_shared(server: int): int", "Ayni dinleme soketini paylasan olay donguleri icin kabul: bu dongude ilk istegi gelmemis baglanti varken istek islemeyen ve boylesi daha az olan baska dongu varsa -1 dondurup ona birakir. Bir turda en cok o turda karsilanan istek kadar (en az bir) baglanti verir; -1 gelene kadar cagirin."},
    {"http_header_ci",      "http_header_ci(headers: json, name: str): str", "Basligi buyuk/kucuk harfe bakmadan bulur; yoksa bos dizgi."},
    {"http_loop_register",  "http_loop_register(server: int): int",         "Bu is parcacigini http_accept_shared dagilimina kaydeder; yuva numarasini, yer yoksa -1 dondurur."},
    {"http_access_log",     "http_access_log(method: str, path: str, status: int, ms: float, bytes: int, color: int, defer: int): int", "Tek erisim logu satiri yazar (Wings bicimi). defer=1: satir stdout tamponunda kalir, sonraki http_poll bosaltir."},
    {"http_recv_expired",   "http_recv_expired(): array",                   "Okuma suresi dolan yarim isteklerin fd listesi (http_recv_ready ile baslayanlar); durumlari silinir, cagiran 408 yazip kapatir."},
    {"make_dirs",           "make_dirs(path: str): bool",                   "Dizini ust dizinleriyle birlikte olusturur (mkdir -p). Var olan dizin true; yolun bir parcasi dosyaysa false."},
    {"gzip_compress",       "gzip_compress(s: str): str",                   "Girdi baytlarını gzip (RFC 1952) akışına sıkıştırır — ağaç-içi DEFLATE, zlib bağımlılığı yok. İkili-güvenli (NUL içerir); wings yanıt sıkıştırmasının yapı taşı."},
    {"sha1",                "sha1(s: str): str",                    "20-baytlık ikili SHA-1 özeti döner."},
    {"sha1_hex",            "sha1_hex(s: str): str",                "40 karakter küçük-harf hex SHA-1."},
    {"base64_encode",       "base64_encode(s: str): str",           "Bayt dizisini base64'e çevirir (padding `=` ile)."},
    {"base64_decode",       "base64_decode(s: str): str",           "Base64'ten bayt dizisine. Hatalı girdi → boş str."},
    {"wings_ws_accept_key", "wings_ws_accept_key(client_key: str): str", "RFC 6455 §4.2.2 handshake: base64(sha1(key + GUID))."},
    {"wings_ws_send_frame", "wings_ws_send_frame(fd: int, opcode: int, payload: str): int", "WebSocket frame yazar (FIN=1, unmasked); 1=text, 2=binary, 8=close, 9=ping, 10=pong."},
    {"wings_ws_recv_frame", "wings_ws_recv_frame(fd: int): json",    "WebSocket frame okur, masking key uygular. {ok, opcode, fin, payload} ya da {ok=0, error}."},
    {"wings_set_current_fd","wings_set_current_fd(fd: int): int",   "Wings dispatcher dahili: handler'a aktif istek fd'sini geçirir."},
    {"wings_current_fd",    "wings_current_fd(): int",              "Aktif istek soketinin fd'si. SSE / WS upgrade streaming için."},

    // ---- Socket ----
    {"socket_server",  "socket_server(host: str, port: int): int",  ""},
    {"socket_client",  "socket_client(host: str, port: int): int",  ""},
    {"socket_accept",  "socket_accept(server_fd: int): int",        ""},
    {"socket_send",    "socket_send(client_fd: int, data: str): int", ""},
    {"socket_receive", "socket_receive(client_fd: int, size: int): str", ""},
    {"socket_close",   "socket_close(fd: int): void",               ""},
    {"socket_peer_ip", "socket_peer_ip(fd: int): str",              "Kabul edilen bağlantının uzak (client) IP'sini döner; hata olursa \"\"."},

    // ---- Thread ----
    // Eszamanlilik sozlesmesi (RFC Bolum 6, docs/mindmap/Concurrency.md): bu
    // metinler hover'da GORUNEN tek yer — bos kalirlarsa kullanici "paylasim
    // muteks ister" kuralini ancak sessiz veri kaybindan ogrenir. Bos
    // birakilmasini tests/lsp_audit.py yakaliyor.
    {"thread_create",  "thread_create(func_name: str, arg: any): int",
     "Fonksiyonu yeni bir isletim sistemi thread'inde baslatir, thread kimligini dondurur. **Thread siniri kopyalayarak gecilir:** `arg` derin kopyalanir, donus degeri `thread_join` ile kopya olarak gelir; her thread'in arenasi kendine ozel. **Paylasilan degisebilir global'e** `mutex_lock`/`mutex_unlock` ya da `atomic_*` ile eris: korumasiz erisimde artirmalar kaybolur ve bir thread'in yazdigi deger digerinin dongusunde hic gorunmeyebilir (tanimsiz). Thread basina global: `@thread_local`. Handle'i `thread_join` ya da `thread_detach` ile bir kez tuket."},
    {"at",             "at(arr: array, i: int, default: any): any",
     "Dizi elemani; [0,count) disinda varsayilani dondurur (tani basmaz)."},
    {"json_get",       "json_get(obj: json, key: str, default: any): any",
     "Json alani; anahtar yoksa varsayilani dondurur (tani basmaz)."},
    {"thread_join",    "thread_join(thread_id: int): any",
     "Isciyi bekler ve DONUS DEGERINI verir (kopya)."},
    {"thread_detach",  "thread_detach(thread_id: int): void",
     "Thread'i ayirir: bitince kaynaklari kendiliginden serbest kalir, sonucu alinamaz. Handle'i tuketir — sonrasinda `thread_join` calisma zamani hatasidir."},
    {"mutex_create",   "mutex_create(): int",
     "Yeni bir muteks yaratir, kimligini dondurur. Paylasilan degisebilir durumu `mutex_lock`/`mutex_unlock` arasinda degistir; tek bir sayac icin `atomic_add` daha ucuz."},
    {"mutex_lock",     "mutex_lock(mtx: int): void",
     "Muteksi alir; baska thread tutuyorsa bekler. Bir muteks altinda yapilan yazmalar, ayni muteksi sonradan alan thread'e gorunur. Ayni thread'de ikinci kez kilitleme: POSIX'te kilitlenip kalir (Windows'ta gecer) — yapma."},
    {"mutex_unlock",   "mutex_unlock(mtx: int): void",
     "Muteksi birakir. Kritik bolgede `throw` olabiliyorsa unlock'u `finally` icine koy: istisna unlock satirini atlar ve muteks takili kalir."},
    {"mutex_destroy",  "mutex_destroy(mtx: int): void",
     "Muteksi yok eder ve bellegini birakir. Hicbir thread onu tutmuyorken ve sonra kullanmayacakken cagir."},

    // ---- Misc ----
    {"call",         "call(name: str, ...): any",                   "İsme göre fonksiyon çağırır (handler dispatch)."},
    {"exit",         "exit(code: int): void",                       "Süreci verilen kodla sonlandırır."},
    {"StringBuilder","StringBuilder(capacity: int): int",           "Yeni StringBuilder yaratır, handle döner. sb_append/sb_tostring/sb_free ile kullanılır."},
    {"sb_append",    "sb_append(sb: int, value: any): void",            "StringBuilder'a ekler."},
    {"sb_tostring",  "sb_tostring(sb: int): str",                   "StringBuilder içeriğini döner."},
    {"sb_free",      "sb_free(sb: int): void",                      ""},

    // --- Denetimin bulduğu eksikler (2026-08-25) ---
    // Bu adlar hem codegen'de hem typeinfer'da vardı ama LSP'de yoktu, yani
    // tamamlamada ve hover'da görünmüyorlardı. İmzalar ölçülerek yazıldı.
    {"sort",         "sort(xs: array, cmp?: (a, b) => int|bool): array", "Diziyi YERINDE artan siralar ve ayni diziyi dondurur. cmp: <0 ya da true = a once; kararli."},
    {"map",          "map(xs: array, fn: (x) => any): array",       "Her elemana fn uygular, YENI dizi dondurur."},
    {"filter",       "filter(xs: array, fn: (x) => bool): array",   "fn'in dogru dondugu elemanlardan YENI dizi."},
    {"reduce",       "reduce(xs: array, fn: (acc, x) => any, init: any): any", "Diziyi soldan tek degere indirger."},
    {"join",         "join(sep: str, xs: array): str",              "Diziyi ayırıcıyla birleştirir. ARGÜMAN SIRASI ayırıcı-önce: join(\"-\", dizi)."},
    {"repeat",       "repeat(s: str, n: int): str",                 "Dizeyi n kez tekrarlar."},
    {"isInt",        "isInt(v): bool",                              "Değer tamsayı mı?"},
    {"isFloat",      "isFloat(v): bool",                            "Değer ondalık mı?"},
    {"isString",     "isString(v): bool",                           "Değer dize mi?"},
    {"isBool",       "isBool(v): bool",                             "Değer mantıksal mı?"},
    {"isArray",      "isArray(v): bool",                            "Değer dizi mi?"},
    {"isObject",     "isObject(v): bool",                           "Değer nesne (json) mi?"},
    {"csv_parse",    "csv_parse(s: str): array",                    "CSV metnini satır dizisine ayırır."},
    {"csv_emit",     "csv_emit(rows: array): str",                  "Satır dizisini CSV metnine çevirir."},
    {"file_glob",    "file_glob(pattern: str): array",              "Desene uyan dosya yollarını döner."},
    {"time_ms",      "time_ms(): int",                              "Duvar saati, milisaniye."},
    {"now_iso8601",  "now_iso8601(): str",                          "Şu anı ISO-8601 olarak döner."},
    {"format_iso8601","format_iso8601(secs: int): str",             "Unix saniyesini ISO-8601'e çevirir."},
    {"parse_iso8601","parse_iso8601(s: str): int",                  "ISO-8601 metnini Unix saniyesine çevirir."},
    {"date_add_seconds","date_add_seconds(base: int, delta: int): int", "Unix saniyesine saniye ekler."},
    {"weekday",      "weekday(secs: int): int",                     "Haftanın günü (Unix saniyesinden)."},
};

const size_t kBuiltinCount = sizeof(kBuiltins) / sizeof(kBuiltins[0]);

}  // namespace

const BuiltinEntry *builtin_table(size_t *out_count) {
    if (out_count) *out_count = kBuiltinCount;
    return kBuiltins;
}

const BuiltinEntry *extension_entries(size_t *out_count) {
    // Dizgiler deque'de: push_back mevcut ogelerin adresini korur, yani
    // BuiltinEntry'nin isaretcileri gecerli kalir.
    static std::deque<std::string> strings;
    static std::vector<BuiltinEntry> entries;
    static size_t built_for = (size_t)-1;
    const auto &fns = tulpar::ext::functions();
    if (built_for != fns.size()) {
        entries.clear();
        strings.clear();
        for (const auto &f : fns) {
            strings.push_back(f.name);
            const char *n = strings.back().c_str();
            strings.push_back(f.signature());
            const char *s = strings.back().c_str();
            strings.push_back(f.doc);
            const char *d = strings.back().c_str();
            strings.push_back(tulpar::ext::extensions()[f.ext_index].name);
            const char *e = strings.back().c_str();
            entries.push_back(BuiltinEntry{n, s, d, e});
        }
        built_for = fns.size();
    }
    if (out_count) *out_count = entries.size();
    return entries.empty() ? nullptr : entries.data();
}

// Nitelikler (`@ad`): hover yalniz kelimenin hemen onunde '@' varken bakar —
// `frame` adli bir degisken nitelik sanilmasin. Parser'in bildigi liste
// (parser.cpp parse_attributed_function) ile ayni; yeni nitelik ikisine de.
static const BuiltinEntry kAttributes[] = {
    {"thread_local", "@thread_local int x = 0;",
     "Her thread'in KENDI kopyasi olan ust duzey global (int / float / bool). Baslatici ana thread'de kosar; diger thread'ler sifirdan baslar. Paylasilmadigi icin kilit ya da atomik gerektirmez ve `thread_lint` onu denetlemez. Thread'ler arasi PAYLASILAN durum icin `mutex_*` ya da `atomic_*`."},
    {"frame", "@frame func f(...) { ... }",
     "Govde bir arena checkpoint'inde kosar: giriste `arena_save`, her `return`/`throw`'da donus degeri ya da istisna kaliciya kopyalanip `arena_drop`. Kare/istek basina cagrilan fonksiyonun gecici bellegini geri alir (~50 ns/cagri). Ic ice/ozyinelemeli derinlik 32'yi asarsa yakalanabilir hata. `async` ve tuple donuslu fonksiyonda kullanilamaz."},
    {"no_alloc", "@no_alloc func f(...) { ... }",
     "Govdenin — ve cagirdigi kullanici fonksiyonlarinin, gecisli — Tulpar yiginina ayirmadigini derleme zamaninda denetler (dizi/nesne literali, kapanis, dizgi birlestirme, try/throw ...); ayiran ifade typecheck tanisi verir (`--strict`'te hata)."},
    {"repr", "@repr(C) type T { ... }",
     "Struct'a C yerlesimi sozu: alanlar bildirim sirasinda, hedefin hizalama/dolgu kuraliyla; `bool` 1 bayt, f32/i32 4, int/float 8. Struct dizisinin deposu ayni C struct'inin dizisiyle bayt bayt ayni (C'ye/GPU'ya kopyasiz). Yalniz `type` bildirimine ve yalniz `C`."},
};

const BuiltinEntry *attribute_lookup(const char *name) {
    if (!name) return nullptr;
    for (const auto &a : kAttributes) {
        if (std::strcmp(a.name, name) == 0) return &a;
    }
    return nullptr;
}

const BuiltinEntry *builtin_lookup(const char *name) {
    if (!name) return nullptr;
    for (size_t i = 0; i < kBuiltinCount; i++) {
        if (std::strcmp(kBuiltins[i].name, name) == 0) return &kBuiltins[i];
    }
    size_t n = 0;
    const BuiltinEntry *ext = extension_entries(&n);
    for (size_t i = 0; i < n; i++) {
        if (std::strcmp(ext[i].name, name) == 0) return &ext[i];
    }
    return nullptr;
}

}  // namespace tulpar
