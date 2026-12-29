#include "fnref_layout.h"
#include "../../runtime/cJSON.h"
#include "../lexer/lexer.hpp"
#include "../common/localization.hpp"
#include "../common/platform_dl.h"
#include "../common/platform.h"
#include "../common/platform_memory.h"
#include "../common/platform_sockets.h"
#include "../common/platform_threads.h"
#include "../common/platform_batch_send.h"
#include "../pkg/sha256.hpp"
#include "../../runtime/tulpar_gzip.h"
#include "vm.hpp"
#include "obj_layout.h"   // Obj basligi duzeni — codegen ile tek kaynak
#include "runtime_http_obj.hpp"
#include "boxed_call.hpp"
#include "tutamac.hpp"

// Windows MSVC compatibility: ssize_t is not standard on Windows
#if defined(_MSC_VER) && !defined(ssize_t)
#include <BaseTsd.h>
typedef SSIZE_T ssize_t;
#endif

#define TYPE_BOOL_BOOL ((VM_VAL_BOOL << 4) | VM_VAL_BOOL)
#include <cctype>
#include <ctime>
#include <locale.h>
#include <setjmp.h>
#include <stdbool.h>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <mutex>
#include <optional>
#include <new>
#include <regex>
#include <unordered_set>
#include <unordered_map>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <conio.h>     // _getch — single-key (raw) input for read_key
#else
#include <signal.h>
#if (defined(__linux__) && !defined(__ANDROID__)) || defined(__APPLE__)
#include <sys/ucontext.h>
#endif
#include <sys/wait.h>  // WEXITSTATUS — decode system() status in aot_sys_run
#include <termios.h>   // raw-mode single-key input for read_key
#include <unistd.h>    // read / STDIN_FILENO
#include <sys/ioctl.h> // TIOCGWINSZ / winsize — terminal size for term_width/height
#include <sys/select.h>// select() — timed key wait for read_key_timeout
#endif

// stat(): file_exists icin. Bu dosyada <sys/stat.h> YOKTU — o yuzden `stat`
// adi yalniz TUR olarak gorunuyor ve cagri "no matching function for call to
// 'stat::stat'" ile duşuyordu.
#include <sys/stat.h>
#if defined(__GLIBC__) || defined(__ANDROID__) || defined(__EMSCRIPTEN__)
#include <malloc.h>     // mallinfo2 / mallinfo — mem_stats().heap_in_use
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33))
#pragma weak mallinfo2
#endif
#elif defined(__APPLE__)
#include <malloc/malloc.h> // malloc_zone_statistics — mem_stats().heap_in_use
#endif

// Dosya YA DA dizin var mi? Cagiran `extern "C"` blogunun icinde oldugu icin
// yardimci DISARIDA duruyor.
static bool tulpar_path_exists(const char *path) {
  if (!path || !*path) return false;
  struct stat st;
  return stat(path, &st) == 0;
}

// EXTERN "C" BLOCK - AOT Runtime Functions (called from LLVM compiled code)
// ============================================================================

#ifdef __cplusplus
extern "C" {
#endif

// Exception Handling Globals (Removed duplicates)

// ============================================================
// AOT STRING ARENA - Separate high-performance allocator for AOT mode
// Pre-allocates large blocks, avoids malloc overhead
// ============================================================

#define AOT_ARENA_BLOCK_SIZE (1024 * 1024) // 1MB blocks
#define AOT_ARENA_ALIGNMENT 8

typedef struct AOTArenaBlock {
  char *memory;
  size_t size;
  size_t used;
  struct AOTArenaBlock *next;
} AOTArenaBlock;

typedef struct {
  AOTArenaBlock *current;
  AOTArenaBlock *head;
  size_t total_allocated;
} AOTArena;

// Per-thread arena. Originally a single global — fine for the
// historical single-thread Tulpar runtime, but `thread_create()` user
// code (and the upcoming worker-pool Wings) needs per-worker arenas
// so concurrent allocs don't corrupt the bump pointer.
//
// `thread_local` is C++11; works on both gcc/MinGW and MSVC. Each
// worker thread initialises its own arena lazily on first alloc; the
// `aot_arena_init` path is idempotent per thread.
// ---------------------------------------------------------------------------
// CALISMA ZAMANI HATASI — tek gecis noktasi (R1, 2026-09-10)
//
// Olculdu: dizi sinir disi, sifira bolme, `call` bulunamadi ve eksik json
// anahtari — dordunde de tani STDOUT'a yaziliyordu ve surec 0 ile cikiyordu.
// Iki ayri sorun:
//
//   (1) STDOUT. Tani, programin kendi ciktisina karisiyordu. Ciktiyi
//       karsilastiran her test duzenegini zehirler; merkezi `vm_runtime_error`
//       zaten stderr kullaniyordu ama buradaki 18 site onu ATLAYIP printf
//       cagiriyordu.
//   (2) CIKIS KODU 0. Cikis koduna bakan her arac (CI, supervisor, shell &&)
//       basarisizligi goremiyordu. build.sh'in ornek kosucusu "yalnizca cikis
//       kodunu" karsilastirdigi icin bir ornege `kk[999]` enjekte edildiginde
//       suite "All tests passed!" diyordu (R2, olculdu).
//
// Bu yardimci ikisini de duzeltir, DAVRANISI DEGISTIRMEDEN: hata hala yumusak
// (yerine 0 konur, akis devam eder). Degisen yalniz akis (stderr) ve nihai
// cikis kodu. Goc kapisi olculdu: 50 orneğin SIFIRINDA calisma zamani hatasi
// var, yani bu degisiklik hicbir ornegi kirmiyor.
//
// NOT: `try/catch` bu hatalari HALA yakalamiyor (P26b) — iki hata sistemini
// birlestirmek ayri bir is; bkz. FINDINGS R3.
extern "C" void aot_throw(VMValue exception);
extern "C" VMValue aot_yerel_derin(VMValue v, int32_t *d);
VMValue aot_string_from_cstr(const char *cstr);
static bool g_rt_error_seen = false;

static void rt_error_exit_hook(void) {
  if (g_rt_error_seen) _exit(70);   // 70 = EX_SOFTWARE
}

// TULPAR_SOFT_RUNTIME acik mi. Uretilen kod da OKUR (`t_<ad>.s` girisi,
// llvm_backend.cpp emit_pin_dispatch): o govde "sinir disi hata geri donmez"
// varsayimiyla derleniyor, yumusak kipte oraya girilmez. main'den once dolar.
extern "C" {
extern int aot_yumusak_kip;
int aot_yumusak_kip = [] {
  const char *e = std::getenv("TULPAR_SOFT_RUNTIME");
  return e && *e && std::strcmp(e, "0") != 0 ? 1 : 0;
}();
}

extern "C" void aot_runtime_error(const char *msg) {
  // Cikis kodu SECIME BAGLI (TULPAR_STRICT_RUNTIME=1). Varsayilan hala 0.
  //
  // NEDEN VARSAYILAN DEGIL: "sinir disi okuma 0 dondurur ve program devam
  // eder" davranisi bir kaza degil, TEST EDILMIS SOZLESME —
  // tests/loop_versioning.test.tpr::run_sinir_disi_indeks tam bunu iddia
  // ediyor (`a[64] -> sinir disi -> 0`) ve scene3d_engine ayni deseni
  // kullaniyor. Cikis kodunu kosulsuz 70 yapmak bu iki suite'i (55/55 ve
  // 654/654 gecerken) FAIL'e cevirdi — olculdu.
  //
  // Yani karar dilin hata felsefesine ait: yumusak hata mi kalsin, yoksa
  // firlatilabilir/olumcul mu olsun (bkz. FINDINGS R1/R3). Anahtar, kararin
  // maliyetini olcmeyi mumkun kiliyor; varsayilani degistirmek ayri bir is.
  // FLIP (2026-09-10): STRICT ARTIK VARSAYILAN. `TULPAR_SOFT_RUNTIME=1` eski
  // "tani bas, 0 ikame et, devam et" davranisini BIR SURUM DONGUSU boyunca
  // geri getirir; sonra bu kapi kalkar.
  //
  // Flip'in on kosullarinin hepsi olculdu:
  //   L1  — `&&`/`||` kisa devre yapmiyordu; duzeltildi (yoksa her koruma
  //         deyimi firlatirdi).
  //   P36 — korpus-geneli strict delta: 77 suite, 0 tani.
  //   P37 — goc maliyeti: 1 test dosyasi (loop_versioning), 0 ornek.
  //   P39 — wings istek-basina hata siniri: bozuk istek sunucuyu DUSURMUYOR,
  //         500 donuyor.
  //   R8  — longjmp riski: 76 suite strict altinda, 0 cokme.
  //
  // `TULPAR_STRICT_RUNTIME` hala taniniyor (build.sh harness'i onu set
  // ediyordu) ama artik etkisiz — varsayilan zaten strict.
  if (!aot_yumusak_kip) {
    // P26b BIRLESTIRME: strict modda calisma zamani hatasi bir ISTISNADIR.
    // `aot_throw` zaten dogru sozlesmeyi tasiyor — yakalanirsa `try/catch`e
    // longjmp eder, yakalanmazsa stderr + exit(1) (fail-fast). Yani iki hata
    // sistemi burada bulusuyor ve P26b ("try/catch runtime hatasini
    // yakalamiyor") kapanir.
    //
    // ⚠ RISK, OLCULMESI GEREKEN: longjmp runtime'in C++ ici cagri
    // cerceverlerinden ATLAR. RAII tutan bir cerceve arada kalirsa yikici
    // calismaz. Bu yuzden secime bagli kaliyor ve korpus uzerinde olculuyor.
    // Burada BASMIYORUZ: mesaji ya `catch` blogu kullanir ya da `aot_throw`in
    // yakalanmayan yolu "Uncaught Exception: ..." diye stderr'e yazar. Ikisini
    // birden yapmak ayni tanIyI iki kez basiyordu.
    aot_throw(aot_string_from_cstr(msg));
    return;   // ulasilmaz
  }
  std::fprintf(stderr, "%s\n", msg);
}

static thread_local AOTArena *g_aot_string_arena = nullptr;
// ISCI ARENASI (2026-11-27, Bellek RFC Kural 6.4 testi yazilirken olculdu).
// `thread_create` iscisinin dizgi arenasi thread bitince HIC serbest
// kalmiyordu: ilk dizgi 1 MB'lik blok ayiriyor, 1000 thread heap_in_use'u
// 1 GB buyutuyordu. Wings `listen_async` HER BAGLANTI icin bir thread aciyor:
// 2000 yeni baglanti +2,2 GB (RSS +18 MB).
// 2026-11-27 ara cozumu yalniz KESIN OLU bloklari birakiyordu (arenanin tamami
// birakilamiyordu: nokta disinda iscide ayrilip global'e yazilan dizgi
// "yerlesmis" sayilip KOPYALANMIYORDU). 2026-11-30'dan beri THREAD YASAM
// KATMANI (g_thread_region'in yaninda): iscide nokta disi = THREAD omru;
// SUREC omurlu yere yazilan THREAD degeri kopyalanir, thread bitince arena,
// THREAD bolgesi, arguman kopyasi ve async baglami TAMAMEN birakilir
// (aot_isci_omrunu_bitir). Iscinin ilk blogu yine kucuk: kisa isci 1 MB
// ayirip hemen birakmasin.
static thread_local bool g_arena_isci = false;
#define AOT_ARENA_ISCI_ILK_BLOK (4 * 1024)

// ---------------------------------------------------------------------------
// Dynamic-call dlsym cache.
//
// HTTP handlers go through `call(handler_name)` once per request, which
// previously meant a `tulpar_dlsym` walk of the whole process symbol
// table on every hit — a significant slice of the time budget on a
// keep-alive server doing 20k+ req/sec. Cache the {name -> fn_ptr}
// mapping so the hot path is O(1) hash lookup + an indirect call.
// 256 slots, linear probing; handler names are tiny (<32 chars), so a
// FNV-1a hash + memcmp is plenty.
// ---------------------------------------------------------------------------
typedef struct {
  // `key` is the publish gate: it is written LAST (release) and read FIRST
  // (acquire) so a lock-free lookup never sees a slot whose klen/khash/ptr are
  // still stale. std::atomic makes that ordering correct on weakly-ordered
  // ARM/aarch64 (Apple Silicon, the aarch64 CMake target) too, not just x86 TSO.
  std::atomic<const char *> key{nullptr}; // strdup'd (small leak on shutdown)
  size_t klen;
  uint32_t khash;
  void (*ptr)(VMValue *);
  // User-parameter count of the target (result ptr excluded). WebAssembly's
  // call_indirect is strictly type-checked, so the dispatcher MUST invoke the
  // pointer through a signature whose arity matches the callee exactly or the
  // module traps ("function signature mismatch"). Seeded by aot_register_func;
  // -1 means "unknown" (the native dlsym fallback path, where ABI slack lets a
  // mismatched arity pass harmlessly anyway).
  int arity;
} AOTCallCacheEntry;

// 2048 slots: since aot_register_func() now pre-registers every top-level
// boxed function at program start (so call()/run() resolve without dlsym —
// the only option on wasm, where dlsym can't see the static module's
// exports), the table must comfortably exceed the 512-function codegen cap
// (register_function's kMaxFunctions). 2048 keeps the load factor <0.25 even
// for a maxed-out program, so open-addressing probe chains stay short.
#define AOT_CALL_CACHE_SLOTS 2048
static AOTCallCacheEntry g_call_cache[AOT_CALL_CACHE_SLOTS];
// Worker-pool servers can have several threads racing into
// `aot_call_dynamic` for the same handler name. A spinlock on insert
// is enough — the slow path (hash insert with strdup) is rare; lookups
// stay lock-free since the table is append-only and we only ever
// expose populated slots once their `key` field is non-null.
static std::mutex g_call_cache_mu;

static inline uint32_t aot_call_hash(const char *s, size_t len) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < len; i++) {
    h ^= (unsigned char)s[i];
    h *= 16777619u;
  }
  return h;
}

// Look up a cached entry. Returns the entry pointer (nullptr on miss) and, on
// hit, writes the target's arity through `out_arity` so the dispatcher can pick
// a wasm-type-correct call signature.
static void (*aot_call_cache_lookup(const char *name, size_t nlen,
                                     uint32_t hash, int *out_arity))(VMValue *) {
  uint32_t i = hash & (AOT_CALL_CACHE_SLOTS - 1);
  for (uint32_t step = 0; step < AOT_CALL_CACHE_SLOTS; step++) {
    AOTCallCacheEntry *e = &g_call_cache[(i + step) & (AOT_CALL_CACHE_SLOTS - 1)];
    // Acquire-load the publish gate: if non-null, the matching klen/khash/ptr
    // writes that preceded the release-store in insert are guaranteed visible.
    const char *k = e->key.load(std::memory_order_acquire);
    if (!k) return nullptr;
    if (e->khash == hash && e->klen == nlen && memcmp(k, name, nlen) == 0) {
      if (out_arity) *out_arity = e->arity;
      return e->ptr;
    }
  }
  return nullptr;
}

static void aot_call_cache_insert(const char *name, size_t nlen, uint32_t hash,
                                  void (*ptr)(VMValue *), int arity) {
  std::lock_guard<std::mutex> guard(g_call_cache_mu);
  uint32_t i = hash & (AOT_CALL_CACHE_SLOTS - 1);
  for (uint32_t step = 0; step < AOT_CALL_CACHE_SLOTS; step++) {
    AOTCallCacheEntry *e = &g_call_cache[(i + step) & (AOT_CALL_CACHE_SLOTS - 1)];
    // Re-check inside the lock — another thread may have just inserted
    // the same key while we were waiting on the mutex. Inserts are serialized
    // by the mutex, so a relaxed load of our own table is fine here.
    const char *k = e->key.load(std::memory_order_relaxed);
    if (e->khash == hash && e->klen == nlen && k &&
        memcmp(k, name, nlen) == 0) {
      // Already present. If a real arity is now known (register path) but the
      // slot was seeded with -1 by a prior dlsym-path insert, upgrade it so
      // subsequent wasm dispatches pick the exact signature.
      if (arity >= 0 && e->arity < 0) e->arity = arity;
      return;
    }
    if (!k) {
      char *copy = (char *)malloc(nlen + 1);
      if (!copy) return;
      memcpy(copy, name, nlen);
      copy[nlen] = '\0';
      e->klen = nlen;
      e->khash = hash;
      e->ptr = ptr;
      e->arity = arity;
      // Publish the key last with a release store so a concurrent acquire-load
      // in aot_call_cache_lookup sees the klen/khash/ptr/arity writes above.
      // Correct on weakly-ordered ARM/aarch64, not just x86 TSO.
      e->key.store(copy, std::memory_order_release);
      return;
    }
  }
  // Table full — silently drop. With 2048 slots and the 512-function codegen
  // cap this never trips.
}

// Dinamik cagri (call(), kapanis, gomen) aritesi tavani asti: SESSIZ DEGIL.
// Eskiden call() 8'de kirpiyordu — cagrilan 9. ve sonraki isaretcileri
// yazmaclardan/yigindan COP olarak okuyordu (olculdu 2026-09-27: 10
// parametreli fonksiyon call() ile -> SIGSEGV; 2026-09-27 envanter sondasinda
// bos satir + 0, cikis 0).
static void aot_call_arity_error(const char *ne, int n) {
  char b[256];
  std::snprintf(b, sizeof b, "%s — %s: %d (%s %d)",
                tulpar::i18n::tr_en("Calisma Zamani Hatasi: dinamik cagri tavani asildi",
                                    "Runtime Error: dynamic call limit exceeded"),
                ne, n, tulpar::i18n::tr_en("en fazla", "at most"),
                TULPAR_CALL_MAX_ARGS);
  aot_runtime_error(b);
}

// Varsayilan parametreli dolayli girisler (`td_<ad>`). Eksik arguman onlarda
// TULPAR_EKSIK_ARG isaretiyle gider, digerlerinde eskisi gibi null. Kayit
// main'in girisinde, tek is parcaciginda; sonrasi yalniz okuma.
static std::vector<void *> g_varsayilanli;
extern "C" void aot_varsayilan_kaydet(void *fp) { g_varsayilanli.push_back(fp); }
static inline VMValue aot_eksik_arg(void *fp) {
  VMValue v = VM_VOID();
  if (UNLIKELY(!g_varsayilanli.empty()) &&
      std::find(g_varsayilanli.begin(), g_varsayilanli.end(), fp) != g_varsayilanli.end())
    v.as.int_val = TULPAR_EKSIK_ARG;
  return v;
}

// N-argument dispatch. `fp` is the boxed entry
// `void t_name(VMValue* result, [VMValue* arg0, ...])`; `args`/`argc` are the
// values call(name, a, b, ...) supplied. We call through the signature the
// callee ACTUALLY has (its registered `arity`), padding missing params with
// VOID and dropping extras — so the pointer count always matches the callee
// and wasm's typed call_indirect never traps. When arity is unknown (-1, the
// native dlsym fallback) we trust argc. The switch itself lives in
// boxed_call.hpp (shared with closures and async); above TULPAR_CALL_MAX_ARGS
// it throws instead of truncating.
//
// When the caller supplied at least `n` values the callee gets pointers into
// `args` itself — no copy. That is what closures and async already did: the
// callee's prologue copies every param into its own slot on entry, it never
// writes back through the pointer. Only a SHORT call needs the padded copy.
// (Measured 2026-09-27, Ryzen 7 9800X3D: with the 32-slot copy loop always on,
// call() with 8 args went 8.05 -> 9.31 ns; the 8-cap copy had been unrolled.)
static VMValue aot_invoke_boxed_n(void (*fp)(VMValue *), int arity,
                                  VMValue *args, int argc) {
  VMValue result = VM_VOID();
  int n = (arity >= 0) ? arity : argc;
  if (n < 0) n = 0;
  if (n > TULPAR_CALL_MAX_ARGS) {
    aot_call_arity_error(tulpar::i18n::tr_en("cagrilan fonksiyonun parametre sayisi",
                                             "callee parameter count"),
                         n);
    return result;
  }
  if (argc >= n) {
    tulpar_boxed_call((void *)fp, &result, args, n);
    return result;
  }
  // Short call: materialise exactly `n` param slots so each `&slots[i]` is a
  // valid pointer even though the caller passed fewer values.
  VMValue slots[TULPAR_CALL_MAX_ARGS];
  const VMValue eksik = aot_eksik_arg((void *)fp);
  for (int i = 0; i < n; i++) slots[i] = (i < argc) ? args[i] : eksik;
  tulpar_boxed_call((void *)fp, &result, slots, n);
  return result;
}

// call(name) / call(name, arg): one supplied value (VOID for call(name)).
// arity is the callee's user-parameter count (-1 = unknown -> native ABI
// slack, use the 1-arg shape). The 0- and 1-param shapes stay a direct call —
// they are the Wings handler / game-hook hot path. A callee with MORE params
// used to get the 1-arg shape too and read its 2nd.. pointers from garbage
// registers (measured 2026-09-27: `func uc(a, b, c)` + `call("uc", 1)` ->
// SIGSEGV); it now takes the padded N-path: missing params are VOID, exactly
// like call(name, a, b) with fewer args than the callee declares.
//
// `argp` is a POINTER on purpose. Taken by value, the inlined copy of `arg`
// compiled (GCC 15, x86-64) to two 8-byte spills of the argument registers
// followed by one 16-byte `movdqa` reload of the same bytes — a store-to-load
// forwarding miss on every call. call(name, x) cost 8.4 ns against 3.7 ns for
// call(name) and 5.4 ns for call(name, a, b, c) (measured 2026-09-27, Ryzen 7
// 9800X3D); with the pointer the argument is spilled once and handed over.
static inline VMValue aot_invoke_boxed(void (*fp)(VMValue *), int arity,
                                       VMValue *argp) {
  if (UNLIKELY(arity > 1)) return aot_invoke_boxed_n(fp, arity, argp, 1);
  VMValue result = VM_VOID();
  if (arity == 0) {
    fp(&result); // callee: void(VMValue*) — no user params
  } else {
    // arity 1, or unknown (native dlsym fallback): 0-param handlers ignore the
    // extra arg via ABI slack. On wasm arity is always known.
    ((void (*)(VMValue *, VMValue *))fp)(&result, argp);
  }
  return result;
}

// ---------------------------------------------------------------------------
// FONKSIYON REFERANSI HAVUZU (2026-10-01)
//
// Bir fonksiyonun adi DEGER olarak kullanildiginda (`var t = [f, g]`,
// `call(f, x)`, `thread_create(f, ..)`) codegen eskiden HER DEGERLENDIRMEDE
// `vm_alloc_string_aot` ile yeni bir arena dizgisi kuruyordu ve call() her
// cagrida o adi hash'leyip cagri onbellegini yokluyordu. Olculdu (Ryzen 7
// 9800X3D, 2026-10-01): dongude `acc = call(f, acc)` 20M kez -> 1,26 GB tepe
// bellek (cagri basina 64 bayt arena, hic geri alinmiyor), 400 ms;
// benchmarks/fair/callfn (tablodan dolayli cagri) 15 ns/cagri, C'nin 3,3 kati.
//
// Artik referans, bu statik havuzdaki KALICI bir ObjString: site basina bir
// kez (aot_fn_ref) cozulur ve yaninda kutulu giris noktasi + aritesi durur.
// Dizgi olarak HER YERDE ayni davranir (print "f", typeof "string",
// `== "f"`, dizgi alan her yerlesik) — yalniz call() adresinin havuzda
// oldugunu iki karsilastirmayla gorup ad aramasini atlar. Havuz disina
// kopyalanan bir referans (birlestirme, thread kopyasi...) duz dizgidir ve
// eskisi gibi adla cozulur: yavas ama dogru.
//
// Kayitlar YALNIZ eklenir ve olumsuzdur (ref_count sentinel, arena degil):
// adresi yasadigi surece gecerli, okuyan thread'ler kilitsiz okur.
// ---------------------------------------------------------------------------
// 2026-10-02: ObjString karakterleri nesnenin ICINDE (esnek dizi, vm.hpp) —
// esnek dizili bir struct baska bir struct'in ortasinda duramaz. Kayit artik
// ObjString'in BASLIGINI alan alan tasiyor, ardindan adin kendisi (sabit
// AOT_FNREF_NAME_CAP bayt, NUL dahil), sonra giris noktalari. `fnref_str(e)`
// kaydi dizgi olarak gosterir: baslik ve `name` ofsetleri ObjString'inkiyle
// static_assert'le kilitli. Ad sigmazsa (>= NAME_CAP) havuz kullanilmaz,
// referans duz interned dizgidir — call() onu eskisi gibi adla cozer (dogru,
// yavas).
typedef struct AOTFnRef {
  Obj obj;                  // ObjString::obj    @0
  int length;               // ObjString::length @8
  uint32_t hash;            // ObjString::hash   @12
  char name[AOT_FNREF_NAME_CAP]; // ObjString::chars @16 — adin baytlari + NUL
  void (*fp)(VMValue *);    // kutulu giris noktasi
  int arity;                // kullanici parametre sayisi
  // Tumu-int yerel ABI'li hedefin CIPLAK giris noktasi (`i64 f(i64, ...)`),
  // yoksa nullptr. call() satir ici yolu argumanlarin hepsi INT ise kutulu
  // sarmalayiciyi (`tb_<ad>`: arguman yuklemesi + float kirpma + ikinci
  // cagri + sonuc yuvasi) atlayip bunu dogrudan cagirir (2026-10-01,
  // benchmarks/fair/callfn). aot_register_func_native ile kaydedilir.
  void *nfp;
} AOTFnRef;

#define AOT_FNREF_MAX 1024  // codegen fonksiyon tavani 512 (kMaxFunctions)
// Ad C bagli ve DISA ACIK: codegen'in satir ici call() hizli yolu havuzun
// adres araligini ve kaydin fp/arite ofsetlerini SABIT olarak gomuyor
// (llvm_backend.cpp "call(f, ...) SATIR ICI HIZLI YOL"). Asagidaki kilitler
// o sabitleri tutar; biri degisirse derleme kirilir, uretilen kod sessizce
// yanlis ofsetten okumaz. Sayilar src/vm/fnref_layout.h'de — codegen ayni
// basligi okuyor (eskiden iki dosyada ayri yaziliydi; bkz. o baslik).
AOTFnRef aot_fnref_pool[AOT_FNREF_MAX];
#define g_fnref_pool aot_fnref_pool
static_assert(sizeof(ObjString) == 16 && offsetof(ObjString, chars) == 16,
              "ObjString 16 bayt, karakterler @16 (vm.hpp; her hedefte)");
static_assert(offsetof(AOTFnRef, length) == offsetof(ObjString, length) &&
                  offsetof(AOTFnRef, hash) == offsetof(ObjString, hash) &&
                  offsetof(AOTFnRef, name) == offsetof(ObjString, chars),
              "AOTFnRef basligi ObjString ile ayni duzende olmali (fnref_str)");
static inline ObjString *fnref_str(AOTFnRef *e) { return (ObjString *)(void *)e; }
#if UINTPTR_MAX > 0xFFFFFFFFu
static_assert(offsetof(AOTFnRef, fp) == AOT_FNREF_FP_OFF, "AOTFnRef::fp (fnref_layout.h)");
static_assert(offsetof(AOTFnRef, arity) == AOT_FNREF_ARITY_OFF, "AOTFnRef::arity (fnref_layout.h)");
static_assert(offsetof(AOTFnRef, nfp) == AOT_FNREF_NFP_OFF, "AOTFnRef::nfp (fnref_layout.h)");
static_assert(sizeof(AOTFnRef) == AOT_FNREF_SIZE && AOT_FNREF_MAX == AOT_FNREF_COUNT,
              "AOTFnRef boyu / havuz kayit sayisi (fnref_layout.h)");
#endif
static int g_fnref_count = 0;              // g_call_cache_mu altinda yazilir

// Kutulu giris noktasi -> ciplak yerel int giris noktasi (aot_register_func_native).
// main'in girisinde, aot_fn_ref'ten ONCE doldurulur; aot_fn_ref havuz kaydini
// kurarken buradan okur. Kayit yalniz eklenir.
#define AOT_NATIVE_MAX 1024
static void *g_native_boxed[AOT_NATIVE_MAX];
static void *g_native_bare[AOT_NATIVE_MAX];
static int g_native_count = 0;             // g_call_cache_mu altinda yazilir

static void *native_of_boxed_locked(void *boxed) {
  for (int i = 0; i < g_native_count; i++)
    if (g_native_boxed[i] == boxed) return g_native_bare[i];
  return nullptr;
}
static std::atomic<long long> g_fnref_fast_calls{0};

static inline AOTFnRef *fnref_of(const Obj *o) {
  uintptr_t d = (uintptr_t)o - (uintptr_t)g_fnref_pool;
  return d < sizeof(g_fnref_pool) ? (AOTFnRef *)o : nullptr;
}

// Codegen'in ic yardimcisi: `name` adli fonksiyonun referans dizgisi. Kayitli
// (aot_register_func) bir kutulu fonksiyonsa havuz kaydi; degilse olumsuz
// duz bir dizgi (aot_intern_string) — call() onu eskisi gibi adla cozer.
// main'in girisinde aot_register_func'lar bittikten SONRA cagrilir (ilk
// degerlendirmede), sonucu site global'inde onbelleklenir.
extern "C" ObjString *aot_intern_string(const char *chars, int length);
static inline int fnref_tani_acik(void);
extern "C" ObjString *aot_fn_ref(const char *name, int len) {
  (void)fnref_tani_acik();
  if (!name || len < 0) return aot_intern_string("", 0);
  uint32_t h = aot_call_hash(name, (size_t)len);
  int arity = -1;
  void (*fp)(VMValue *) = aot_call_cache_lookup(name, (size_t)len, h, &arity);
  if (!fp || arity < 0) return aot_intern_string(name, len);
  std::lock_guard<std::mutex> guard(g_call_cache_mu);
  for (int i = 0; i < g_fnref_count; i++) {
    AOTFnRef *e = &g_fnref_pool[i];
    if (e->fp == fp && e->length == len &&
        memcmp(e->name, name, (size_t)len) == 0)
      return fnref_str(e);
  }
  if (g_fnref_count >= AOT_FNREF_MAX || len >= AOT_FNREF_NAME_CAP)
    return aot_intern_string(name, len);
  AOTFnRef *e = &g_fnref_pool[g_fnref_count++];
  e->obj.type = OBJ_STRING;
  e->obj.arena_allocated = 0;     // KALICI: bariyer kopyalamaz
  e->obj.ref_count = 1 << 28;     // olumsuz (aot_intern_string ile ayni)
  e->obj.is_moved = 0;
  e->length = len;
  memcpy(e->name, name, (size_t)len);
  e->name[len] = '\0';
  e->hash = 0;
  e->fp = fp;
  e->arity = arity;
  e->nfp = native_of_boxed_locked((void *)fp);
  return fnref_str(e);
}

// Tani: havuz uzerinden (ad aramasiz) kac call() kostu. Pozitif kontrol icin
// TULPAR_CALL_TANI=1 ile surec sonunda stderr'e basilir (tests/call_fnref.sh).
// `yerel=N`: ciplak yerel int giris noktasi (nfp) tasiyan havuz kaydi sayisi —
// codegen'in satir ici yerel int yolunun kullanabilecegi hedefler
// (tests/call_yerel_int.sh). Satir ici cagrilar sayilmaz (runtime'a hic
// ugramiyorlar); yerel=0 iken satir ici yol hep kutulu sarmalayiciya duser.
static void fnref_tani_bas(void) {
  int yerel = 0;
  for (int i = 0; i < g_fnref_count; i++)
    if (g_fnref_pool[i].nfp) yerel++;
  std::fprintf(stderr, "call-tani: havuz=%d hizli=%lld yerel=%d\n", g_fnref_count,
               g_fnref_fast_calls.load(std::memory_order_relaxed), yerel);
}
// TULPAR_CALL_TANI acik mi; ilk sorguda atexit kaydi. Hem havuz kaydi
// kurulurken hem runtime havuz cagrisinda sorulur — yalniz satir ici
// cagrilan program da tani basar.
static inline int fnref_tani_acik(void) {
  static std::atomic<int> tani{-1};
  int t = tani.load(std::memory_order_relaxed);
  if (UNLIKELY(t < 0)) {
    const char *e = getenv("TULPAR_CALL_TANI");
    t = (e && *e && strcmp(e, "0") != 0) ? 1 : 0;
    int beklenen = -1;
    if (tani.compare_exchange_strong(beklenen, t) && t) atexit(fnref_tani_bas);
  }
  return t;
}
static inline void fnref_count_fast(void) {
  if (UNLIKELY(fnref_tani_acik())) g_fnref_fast_calls.fetch_add(1, std::memory_order_relaxed);
}

// call()'in ilk argumani dizgi degilse: kapanis (lambda / yakalayan ic
// fonksiyon) dogrudan cagrilir — aot_call_closure, yani `cl(a, b)` ile AYNI
// sozlesme (parametre sayisi tutmazsa hata). Eskiden "call() string bekler".
extern "C" VMValue aot_call_closure(ObjClosure *cls, VMValue *args, int argc);
VMValue aot_call_dynamic_n(VMValue func_name, VMValue *args, int argc);

// AOT Dynamic Call Support
// call("ad", ..): once kayit onbellegi (aot_register_func), sonra `t_<ad>`
// sembolu. CIPLAK ada dusulmez: ad veriden gelebilir (`call(istek["f"])`) ve
// surecteki her C fonksiyonu o adla bulunuyordu — `call("abort")` programi
// kapatiyor, `call("puts", 5)` VMValue isaretcisini char* diye okuyordu.
// Bulunamazsa hata firlatir ve nullptr doner.
static void (*adla_cagri_hedefi(const ObjString *ad, int *arity))(VMValue *) {
  // Onbellek anahtari oneksiz ad: her isabette onekli tampon kurulmaz.
  const uint32_t hash = aot_call_hash(ad->chars, (size_t)ad->length);
  void (*fp)(VMValue *) = aot_call_cache_lookup(ad->chars, (size_t)ad->length, hash, arity);
  if (fp) return fp;
  char sembol[256];
  const int n = snprintf(sembol, sizeof sembol, "t_%s", ad->chars);
  if (n > 0 && (size_t)n < sizeof sembol)
    fp = (void (*)(VMValue *))tulpar_dlsym(TULPAR_RTLD_DEFAULT, sembol);
  if (!fp) {
    char b[512];
    snprintf(b, sizeof b, "%s '%s' (AOT)",
             tulpar::i18n::tr_en("Calisma Zamani Hatasi: Fonksiyon bulunamadi",
                                 "Runtime Error: Function not found"),
             sembol);
    aot_runtime_error(b);
    return nullptr;
  }
  // Arite bilinmiyor (-1). wasm'da buraya inilmez: her fonksiyon kayitli.
  aot_call_cache_insert(ad->chars, (size_t)ad->length, hash, fp, -1);
  return fp;
}

VMValue aot_call_dynamic(VMValue func_name) {
  if (IS_OBJ(func_name) && AS_OBJ(func_name)) {
    if (AOTFnRef *e = fnref_of(AS_OBJ(func_name))) {
      fnref_count_fast();
      VMValue none = aot_eksik_arg((void *)e->fp);
      return aot_invoke_boxed(e->fp, e->arity, &none);
    }
    if (AS_OBJ(func_name)->type == OBJ_CLOSURE)
      return aot_call_closure(AS_CLOSURE(func_name), nullptr, 0);
  }
  if (!IS_STRING(func_name)) {
    aot_runtime_error(tulpar::i18n::tr_en("Calisma Zamani Hatasi: call() string bekler",
                                       "Runtime Error: call() expects string"));
    return VM_VOID();
  }

  int arity = -1;
  void (*func_ptr)(VMValue *) = adla_cagri_hedefi(AS_STRING(func_name), &arity);
  if (!func_ptr) return VM_VOID();

  // No-argument dispatch: a 0-param callee is invoked as void(VMValue*); a
  // 1-param callee (called with no arg) gets a VOID placeholder so the wasm
  // signature still matches. aot_invoke_boxed picks the shape from arity.
  VMValue none = aot_eksik_arg((void *)func_ptr);
  return aot_invoke_boxed(func_ptr, arity, &none);
}

// call(name, arg) — dynamic dispatch that passes ONE argument to the target.
//
// Resolution is identical to aot_call_dynamic (same `t_<name>` symbol + cache);
// only the call shape differs. A 1-param callee is invoked as
// `void t_name(VMValue* result, VMValue* arg0)`; a 0-param callee is invoked as
// `void t_name(VMValue* result)` with the arg dropped. On native, passing the
// extra arg to a 0-param handler was ABI-safe (the callee ignored the extra
// register); on wasm the call_indirect type must match exactly, so we branch on
// the callee's arity (aot_invoke_boxed). Either way Wings can hand every handler
// the request object and 0-arg handlers just don't read it — you can write
// `func list_users()` or `func get_user(req)`.
VMValue aot_call_dynamic_1(VMValue func_name, VMValue arg) {
  if (IS_OBJ(func_name) && AS_OBJ(func_name)) {
    if (AOTFnRef *e = fnref_of(AS_OBJ(func_name))) {
      fnref_count_fast();
      return aot_invoke_boxed(e->fp, e->arity, &arg);
    }
    if (AS_OBJ(func_name)->type == OBJ_CLOSURE)
      return aot_call_closure(AS_CLOSURE(func_name), &arg, 1);
  }
  if (!IS_STRING(func_name)) {
    aot_runtime_error(tulpar::i18n::tr_en("Calisma Zamani Hatasi: call() string bekler",
                                       "Runtime Error: call() expects string"));
    return VM_VOID();
  }

  int arity = -1;
  void (*func_ptr)(VMValue *) = adla_cagri_hedefi(AS_STRING(func_name), &arity);
  if (!func_ptr) return VM_VOID();

  return aot_invoke_boxed(func_ptr, arity, &arg);
}

// call(name, a, b, ...) — dynamic dispatch forwarding N arguments (N >= 2) to
// the target. Resolution is identical to aot_call_dynamic/_1 (same `t_<name>`
// symbol + cache); only the number of forwarded params differs. `args` points
// at `argc` contiguous VMValues the codegen stored in a stack array. The
// callee's registered arity drives the exact call signature (aot_invoke_boxed_n),
// so a `func on_hit(a, b)` collision handler can finally be call()'d with its
// two context args instead of smuggling them through globals.
VMValue aot_call_dynamic_n(VMValue func_name, VMValue *args, int argc) {
  if (IS_OBJ(func_name) && AS_OBJ(func_name)) {
    if (AOTFnRef *e = fnref_of(AS_OBJ(func_name))) {
      fnref_count_fast();
      return aot_invoke_boxed_n(e->fp, e->arity, args, argc);
    }
    if (AS_OBJ(func_name)->type == OBJ_CLOSURE)
      return aot_call_closure(AS_CLOSURE(func_name), args, argc);
  }
  if (!IS_STRING(func_name)) {
    aot_runtime_error(tulpar::i18n::tr_en("Calisma Zamani Hatasi: call() string bekler",
                                       "Runtime Error: call() expects string"));
    return VM_VOID();
  }

  int arity = -1;
  void (*func_ptr)(VMValue *) = adla_cagri_hedefi(AS_STRING(func_name), &arity);
  if (!func_ptr) return VM_VOID();

  return aot_invoke_boxed_n(func_ptr, arity, args, argc);
}

// Pre-register a top-level function's name -> boxed entry point so call()
// (and therefore tame's run()/wings' listen()) resolves it from the call
// cache without ever touching dlsym. Native builds resolved by-name handlers
// via dlsym(RTLD_DEFAULT) + `-rdynamic`; that path does not exist under
// Emscripten (a static wasm module exposes no symbol table to dlsym), so the
// managed game loop `run(update, draw)` printed "Function not found 't_...'"
// on every frame. The AOT backend now emits one aot_register_func() call per
// boxed function into main's prologue; here we simply seed the same cache the
// lookup consults. `name` is the unprefixed source name (e.g. "guncelle") to
// match aot_call_dynamic's cache key; `ptr` is the `void t_name(VMValue*,...)`
// entry point; `arity` is its user-parameter count (result ptr excluded), used
// to pick a wasm-type-correct call signature. Idempotent and thread-safe.
extern "C" void aot_register_func(const char *name, void *ptr, int arity) {
  if (!name || !ptr) return;
  size_t len = strlen(name);
  uint32_t hash = aot_call_hash(name, len);
  aot_call_cache_insert(name, len, hash, (void (*)(VMValue *))ptr, arity);
}

// Tumu-int yerel ABI'li fonksiyonun kutulu sarmalayicisi (`tb_<ad>`) ile
// ciplak giris noktasini (`i64 <ad>(i64, ...)`) eslestirir. Codegen bunu
// aot_register_func'in hemen ardindan yayar; havuz kaydinin `nfp` alani
// buradan dolar. Tavan (1024) codegen'in fonksiyon tavanindan (512) buyuk;
// yine de dolarsa kayit yapilmaz ve call() kutulu yoldan (dogru) gider.
extern "C" void aot_register_func_native(void *boxed, void *bare) {
  if (!boxed || !bare) return;
  std::lock_guard<std::mutex> guard(g_call_cache_mu);
  if (native_of_boxed_locked(boxed)) return;
  if (g_native_count >= AOT_NATIVE_MAX) return;
  g_native_boxed[g_native_count] = boxed;
  g_native_bare[g_native_count] = bare;
  g_native_count++;
}

// Bir Tulpar fonksiyonunu ADIYLA coz — CAGIRMADAN ve AYIRMADAN. Gomen (embedder)
// icin C yuzu: donen isaretci `void t_<ad>(VMValue *sonuc, VMValue *a0, ...)`
// kutulu giris noktasi, `*arity` onun kullanici parametre sayisi (sonuc
// isaretcisi haric). Sira call() ile AYNI: once cagri onbellegi (main'in
// girisinde aot_register_func ile tohumlanir, arite KAYITLI), sonra
// dlsym("t_<ad>") — orada arite bilinmez, -1 (cagiran argc'ye guvenir; wasm'da
// bu yol hic yok, her fonksiyon kayitli). Bilinmeyen ad: nullptr, *arity = -1.
//
// NEDEN VAR: tulpar-engine her betik kancasini `call()` yoluyla
// (aot_call_dynamic_n) cagiriyordu ve bu yol HER CAGRIDA adi bir ObjString'e
// kopyalamayi gerektiriyor. O dizgi AOT dizgi arenasina gider ve arena hic
// sifirlanmaz: olculdu (2026-09-25, RTX 5080 + Ryzen 7 9800X3D masaustu,
// motorda 200 bos kanca, 2000 pencersiz kare) kare basina +14.4 KB kalici
// buyume (cagri basina 72 bayt), kanca basina ~56-66 ns dagitim. Motor artik
// kancayi YUKLEMEDE bir kez cozup isaretciyi sakliyor; kare icinde ad, hash ve
// ayirma yok — ayni olcumde ~5.2-5.8 ns ve kancaya dusen buyume 0.
// Arite, eksik parametreyi VOID ile doldurup fazlasini dusurmek icin gerekli
// (aot_invoke_boxed_n'in yaptigi is) — wasm'in tipli call_indirect'i yanlis
// sayida isaretciyle cagrilan fonksiyonda tuzaga duser.
//
// Ciplak `ad` sembolune (call()'daki ikinci dlsym) BILEREK dusulmez: o yol
// VMValue ABI'si OLMAYAN bir fonksiyonu bulabilir — tumu-int `func f(int x):
// int` yerel ABI'li ve ciplak `f` olarak disa aciliyor (Tuzaklar 7g) — ve
// cagiran onu kutulu imzayla cagirirdi. Ad kirpilmaz: sigmayan ad nullptr.
extern "C" void *aot_func_lookup(const char *name, int *arity) {
  if (arity) *arity = -1;
  if (!name || !*name) return nullptr;
  const size_t len = strlen(name);
  int a = -1;
  void (*fp)(VMValue *) =
      aot_call_cache_lookup(name, len, aot_call_hash(name, len), &a);
  if (fp) {
    if (arity) *arity = a;
    return (void *)fp;
  }
  char sym[256];
  if (len + 3 > sizeof(sym)) return nullptr; // "t_" + ad + NUL sigmiyor
  sym[0] = 't';
  sym[1] = '_';
  memcpy(sym + 2, name, len + 1);
  return tulpar_dlsym(TULPAR_RTLD_DEFAULT, sym); // arite bilinmez: -1 kaldi
}

// Program sonu async bosaltmasi. main() bunu KOSULSUZ cagiriyor; govde
// runtime/tulpar_async.cpp'de ve zamanlayici ilk kullanildiginda
// aot_async_set_drain ile kaydoluyor. Burada durmasinin sebebi: tanim
// tulpar_async.cpp'de oldugu surece o nesne async kullanmayan her ikiliye
// giriyordu (web'de +38 KB wasm, +15,6 KB js; olculdu 2026-09-28). Artik
// yalniz async yerlesigi cagiran program onu cekiyor.
static std::atomic<void (*)(void)> g_async_drain{nullptr};
extern "C" void aot_async_set_drain(void (*fn)(void)) {
  g_async_drain.store(fn, std::memory_order_release);
}
extern "C" void aot_event_loop_run(void) {
  void (*fn)(void) = g_async_drain.load(std::memory_order_acquire);
  if (fn) fn();
}

// Ters arama: kutulu giris noktasindan fonksiyonun KAYNAK adini bul (cagri
// onbellegi — main'in girisinde aot_register_func her kutulu fonksiyonu
// tohumluyor). Yalniz soguk yol (hata raporu, async iz): 2048 yuvayi tarar.
// Bulunamazsa nullptr. dladdr degil: Windows ve wasm'da da calissin.
extern "C" const char *aot_func_name_of(void *fn) {
  if (!fn) return nullptr;
  for (uint32_t i = 0; i < AOT_CALL_CACHE_SLOTS; i++) {
    const AOTCallCacheEntry *e = &g_call_cache[i];
    const char *k = e->key.load(std::memory_order_acquire);
    if (k && (void *)e->ptr == fn) return k;
  }
  return nullptr;
}

// aot_func_lookup'in CAGRI esi: cozulmus kutulu giris noktasini call() ile
// AYNI dagitimla cagir — tam `arity` isaretci (eksik parametre VOID, fazlasi
// duser; arity -1 ise argc'ye guvenilir). Gomen kendi switch'ini tasimasin
// diye var: tulpar-engine'in eng_script_invoke'u 8'de kesen elle yazilmis bir
// kopya tutuyordu, yani call() tavani kalksa bile motor kancasi 8'de kalirdi.
// Tavan TULPAR_CALL_MAX_ARGS (vm/boxed_call.hpp); ustu firlatir. `args` const
// DEGIL: yeterince deger verildiyse cagrilan dogrudan bu diziye isaretci alir
// (girişte kopyalar, geri yazmaz — ama sozlesme bunu vaat etmiyor).
extern "C" VMValue aot_func_invoke(void *fn, int arity, VMValue *args,
                                   int argc) {
  if (!fn) return VM_VOID();
  if (argc < 0 || !args) argc = 0;
  return aot_invoke_boxed_n((void (*)(VMValue *))fn, arity, args, argc);
}

static void yeni_bellek_hatasi();

// ---- YIGIN TASMASI ----------------------------------------------------------
// Sinirsiz ozyineleme koruma sayfasina carpar; eskiden program mesajsiz
// SIGSEGV ile oluyordu. Yakalayici yedek yiginda kosar, basip 1 ile cikar.
// `catch` ile YAKALANMAZ: tasma ayirici kilidi tutulurken olabilir (Rust da
// programi bitirir). Yalniz tasmayi ustlenir — baska bellek hatasi eskisi gibi
// SIGSEGV ile olur; baska biri (ASan, gomen) sinyali aldiysa karisilmaz.
#if (defined(__linux__) || defined(__APPLE__)) && !defined(__ANDROID__) && \
    !defined(__EMSCRIPTEN__) && (defined(__x86_64__) || defined(__aarch64__))
#define TULPAR_YIGIN_KORUMA 1
static const char *g_yigin_mesaji = "";
static size_t g_yigin_mesaji_n = 0;
static bool g_yigin_koruma = false;  // yakalayici bizde mi (ASan'da degil)
static const size_t YEDEK_YIGIN = 64 * 1024;

static uintptr_t baglam_sp(void *uc) {
#if defined(__APPLE__) && defined(__aarch64__)
  return (uintptr_t)__darwin_arm_thread_state64_get_sp(((ucontext_t *)uc)->uc_mcontext->__ss);
#elif defined(__APPLE__)
  return (uintptr_t)((ucontext_t *)uc)->uc_mcontext->__ss.__rsp;
#elif defined(__aarch64__)
  return (uintptr_t)((ucontext_t *)uc)->uc_mcontext.sp;
#else
  return (uintptr_t)((ucontext_t *)uc)->uc_mcontext.gregs[REG_RSP];
#endif
}
static void yigin_tasma_yakala(int sig, siginfo_t *si, void *uc) {
  // Yiginin eslenmis bolumunde hata olmaz: adres yigin isaretcisinin
  // yanindaysa yigin bitmistir (koruma sayfasi).
  const uintptr_t a = (uintptr_t)si->si_addr, sp = baglam_sp(uc);
  if (si->si_code > 0 && a + 64 * 1024 >= sp && a < sp + 64 * 1024) {
    if (ftrylockfile(stdout) == 0) fflush(stdout);  // o ana kadarki print'ler
    ssize_t y = write(STDERR_FILENO, g_yigin_mesaji, g_yigin_mesaji_n);
    (void)y;
    _exit(1);
  }
  // Eski davranis: sinyalle ol. `raise` disaridan gonderilen sinyal icin
  // (kill -SEGV): donunce yinelenecek hatali komut yok.
  signal(sig, SIG_DFL);
  raise(sig);
}
// Thread basina yedek yigin.
static void *yigin_koruma_ac(void *yer) {
  if (!g_yigin_koruma || (!yer && !(yer = malloc(YEDEK_YIGIN)))) return nullptr;
  stack_t ss;
  memset(&ss, 0, sizeof ss);
  ss.ss_sp = yer;
  ss.ss_size = YEDEK_YIGIN;
  sigaltstack(&ss, nullptr);
  return yer;
}
static void yigin_koruma_kapat(void *yer) {
  if (!yer) return;
  stack_t ss;
  memset(&ss, 0, sizeof ss);
  ss.ss_flags = SS_DISABLE;
  ss.ss_size = YEDEK_YIGIN;
  sigaltstack(&ss, nullptr);
  free(yer);
}
static void yigin_koruma_kur() {
  g_yigin_mesaji = tulpar::i18n::tr_en(
      "Calisma Zamani Hatasi: yigin tasmasi (ozyineleme cok derin)\n",
      "Runtime Error: stack overflow (recursion is too deep)\n");
  g_yigin_mesaji_n = strlen(g_yigin_mesaji);
  static char ana_yedek[YEDEK_YIGIN];
  for (int sig : {SIGSEGV, SIGBUS}) {
    struct sigaction eski, yeni;
    if (sigaction(sig, nullptr, &eski) != 0 || eski.sa_handler != SIG_DFL) continue;
    memset(&yeni, 0, sizeof yeni);
    yeni.sa_sigaction = yigin_tasma_yakala;
    yeni.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&yeni.sa_mask);
    if (sigaction(sig, &yeni, nullptr) == 0) g_yigin_koruma = true;
  }
  yigin_koruma_ac(ana_yedek);
}
#else
static void *yigin_koruma_ac(void *) { return nullptr; }
static void yigin_koruma_kapat(void *) {}
static void yigin_koruma_kur() {}
#endif

// AOT runtime initialization (locale/UTF-8, console modes)
void aot_runtime_init(void) {
  static int initialized = 0;
  if (initialized)
    return;
  initialized = 1;
  std::set_new_handler(yeni_bellek_hatasi);
  yigin_koruma_kur();

  setlocale(LC_ALL, ".UTF8");
  // Ondalik ayrac her zaman nokta: Turkce Windows'ta toFloat("2.75") 2,
  // print(9.5) "9,5" veriyordu (src/main.cpp'deki esiyle ayni sebep).
  setlocale(LC_NUMERIC, "C");

#if PLATFORM_WINDOWS
  // Make the console speak UTF-8 so box-drawing, emoji, and Turkish
  // characters in `print(...)` render correctly instead of code-page
  // mojibake. The compiler driver (src/main.cpp) already does this for
  // itself; AOT-compiled user binaries have their own entry point and
  // must set it here too.
  SetConsoleOutputCP(CP_UTF8);
  SetConsoleCP(CP_UTF8);

  // Winsock must be started before any socket() call. Without this,
  // socket() in aot_socket_server / aot_socket_client returns
  // WSANOTINITIALISED (10093) and every wings/router server example
  // fails to bind.
  WSADATA wsaData;
  WSAStartup(MAKEWORD(2, 2), &wsaData);
#endif
}

static AOTArenaBlock *aot_arena_new_block_exact(size_t size);
static AOTArenaBlock *aot_arena_new_block(size_t min_size) {
  return aot_arena_new_block_exact(
      min_size > AOT_ARENA_BLOCK_SIZE ? min_size : AOT_ARENA_BLOCK_SIZE);
}
static AOTArenaBlock *aot_arena_new_block_exact(size_t size) {
  AOTArenaBlock *block = static_cast<AOTArenaBlock*>(malloc(sizeof(AOTArenaBlock)));
  if (!block)
    return nullptr;

  block->memory = static_cast<char*>(malloc(size));
  if (!block->memory) {
    free(block);
    return nullptr;
  }
  block->size = size;
  block->used = 0;
  block->next = nullptr;
  return block;
}

static void aot_arena_init(void) {
  if (g_aot_string_arena)
    return;

  g_aot_string_arena = static_cast<AOTArena*>(malloc(sizeof(AOTArena)));
  if (!g_aot_string_arena)
    return;

  // Isci: kucuk ilk blok (asilinca aot_arena_new_block yine 1 MB verir).
  g_aot_string_arena->head = g_arena_isci
      ? aot_arena_new_block_exact(AOT_ARENA_ISCI_ILK_BLOK)
      : aot_arena_new_block(AOT_ARENA_BLOCK_SIZE);
  g_aot_string_arena->current = g_aot_string_arena->head;
  g_aot_string_arena->total_allocated = 0;
}

// Bellek yetmedi. Kucuk bir istek bile karsilanamiyorsa hata metni icin de yer
// yoktur: basip cik.
static void kalici_hedef_sifirla();
static void __attribute__((noinline, cold)) bellek_hatasi(size_t istenen) {
  kalici_hedef_sifirla();
  const char *m = tulpar::i18n::tr_en("Calisma Zamani Hatasi: bellek yetmedi",
                                      "Runtime Error: out of memory");
  if (istenen < 4096) {
    fprintf(stderr, "%s\n", m);
    _exit(70);
  }
  aot_runtime_error(m);
}
// std::string / std::vector icinden gelen ayirma hatasi (eskiden yakalanmayan
// std::bad_alloc -> SIGABRT).
static void yeni_bellek_hatasi() {
  bellek_hatasi(4096);
  std::fputs("out of memory\n", stderr);  // yumusak kip: devam edilemez
  _exit(70);
}
// Dizgi boyu int32. Bunu asan sonuc sessizce kirpilmaz / tasmaz: hata.
static const int64_t DIZGI_EN_COK = INT32_MAX - 64;
static int __attribute__((noinline, cold)) dizgi_boy_hatasi() {
  aot_runtime_error(tulpar::i18n::tr_en("Calisma Zamani Hatasi: Metin cok uzun (sinir 2 GB)",
                                        "Runtime Error: string is too long (limit 2 GB)"));
  return 0;
}
static inline int dizgi_boyu(size_t n) {
  return __builtin_expect(n > (size_t)DIZGI_EN_COK, 0) ? dizgi_boy_hatasi() : (int)n;
}

// ---- TUTAMAC TABLOSU (tutamac.hpp) ------------------------------------------
// Parcalar hic tasinmaz/birakilmaz: arama kilitsiz. Tutamac = (kusak << 3 |
// tur) << BIT | dizin: turu sinamak kaydi okutmaz. 32 bitlik hedefte (wasm) isaretciye sigsin diye dar.
static const int TUTAMAC_BIT = sizeof(void *) == 4 ? 20 : 32;
static const uint32_t TUTAMAC_KUSAK_SON = sizeof(void *) == 4 ? 0xff : 0xfffffff;
static const int TUTAMAC_PARCA = 1024;
struct TutamacKaydi {
  std::atomic<int64_t> h{-1};  // acikken tutamacin kendisi, kapaliyken -1 (0 DEGIL: 0 gecerli girdi)
  uint32_t kusak = 0;
  std::atomic<void *> p{nullptr};
};
static TutamacKaydi g_tutamac_ilk[TUTAMAC_PARCA];
static std::atomic<TutamacKaydi *> g_tutamac[1024];  // en cok 1 048 576 acik kaynak
static std::mutex &tutamac_kilidi() { static std::mutex *m = new std::mutex(); return *m; }
static std::vector<uint32_t> &tutamac_boslari() {
  static std::vector<uint32_t> *v = new std::vector<uint32_t>();
  return *v;
}
static inline __attribute__((always_inline)) TutamacKaydi *tutamac_kaydi(int64_t h, TutamacTuru tur) {
  const uint64_t i = (uint64_t)h & (((uint64_t)1 << TUTAMAC_BIT) - 1);
  if (__builtin_expect(((uint64_t)h >> TUTAMAC_BIT & 7) != (uint64_t)tur, 0)) return nullptr;
  TutamacKaydi *d;
  if (__builtin_expect(i < TUTAMAC_PARCA, 1)) {
    d = g_tutamac_ilk + i;  // program cogunlukla bunu kullanir: isaretci yuklemesi yok
  } else {
    if (i >= 1024u * TUTAMAC_PARCA) return nullptr;
    d = g_tutamac[i / TUTAMAC_PARCA].load(std::memory_order_acquire);
    if (!d) return nullptr;
    d += i % TUTAMAC_PARCA;
  }
  return d->h.load(std::memory_order_acquire) == h ? d : nullptr;
}
int64_t tutamac_ac(TutamacTuru tur, void *p) {
  std::lock_guard<std::mutex> g(tutamac_kilidi());
  static uint32_t son = 0;
  std::vector<uint32_t> &bos = tutamac_boslari();
  uint32_t i;
  if (!bos.empty()) {
    i = bos.back();
    bos.pop_back();
  } else {
    if (son >= 1024u * TUTAMAC_PARCA) return 0;
    if (son % TUTAMAC_PARCA == 0) {
      TutamacKaydi *d = son == 0 ? g_tutamac_ilk : new (std::nothrow) TutamacKaydi[TUTAMAC_PARCA];
      if (!d) return 0;
      g_tutamac[son / TUTAMAC_PARCA].store(d, std::memory_order_release);
    }
    i = son++;
  }
  TutamacKaydi &k = g_tutamac[i / TUTAMAC_PARCA].load(std::memory_order_relaxed)[i % TUTAMAC_PARCA];
  k.kusak++;  // 1'den baslar: kucuk sayilar (0, 1, 5) hicbir zaman gecerli degil
  const int64_t h = (int64_t)(((uint64_t)k.kusak << 3 | (uint64_t)tur) << TUTAMAC_BIT | i);
  k.p.store(p, std::memory_order_release);
  k.h.store(h, std::memory_order_release);
  return h;
}
static void *__attribute__((noinline, cold)) tutamac_hatasi(int64_t h, TutamacTuru tur) {
  if (h == 0) return nullptr;  // "acilamadi" degeri: oteden beri sessiz
  const char *ad = tur == TUTAMAC_SB ? "StringBuilder"
                   : tur == TUTAMAC_MUTEKS ? "mutex"
                   : tur == TUTAMAC_THREAD ? "thread" : "TLS";
  char m[192];
  snprintf(m, sizeof m,
           tur == TUTAMAC_THREAD
               ? tulpar::i18n::tr_en(
                     "Calisma Zamani Hatasi: gecersiz %s tutamaci (join/detach onu tuketir)",
                     "Runtime Error: invalid %s handle (join and detach consume it)")
               : tulpar::i18n::tr_en(
                     "Calisma Zamani Hatasi: gecersiz %s tutamaci (birakilmis ya da hic acilmamis)",
                     "Runtime Error: invalid %s handle (already freed or never created)"),
           ad);
  aot_runtime_error(m);
  return nullptr;
}
static inline __attribute__((always_inline)) void *tutamac_coz(int64_t h, TutamacTuru tur) {
  TutamacKaydi *k = tutamac_kaydi(h, tur);
  return __builtin_expect(k != nullptr, 1) ? k->p.load(std::memory_order_relaxed)
                                           : tutamac_hatasi(h, tur);
}
void *tutamac_bul(int64_t h, TutamacTuru tur) { return tutamac_coz(h, tur); }
void *tutamac_bak(int64_t h, TutamacTuru tur) {
  TutamacKaydi *k = tutamac_kaydi(h, tur);
  void *p = k ? k->p.load(std::memory_order_acquire) : nullptr;
  // Yuva bu arada kapanip yeni bir kaynaga verilmis olabilir.
  return k && k->h.load(std::memory_order_relaxed) == h ? p : nullptr;
}
void *tutamac_kapat(int64_t h, TutamacTuru tur) {
  TutamacKaydi *k = tutamac_kaydi(h, tur);
  int64_t beklenen = h;
  if (!k || !k->h.compare_exchange_strong(beklenen, -1)) return tutamac_hatasi(h, tur);
  void *p = k->p.load(std::memory_order_relaxed);
  // Kusagi biten yuva bir daha verilmez.
  std::lock_guard<std::mutex> g(tutamac_kilidi());
  if (k->kusak < TUTAMAC_KUSAK_SON)
    tutamac_boslari().push_back((uint32_t)((uint64_t)h & (((uint64_t)1 << TUTAMAC_BIT) - 1)));
  return p;
}

// Fast arena allocation - no free needed until arena reset
void *aot_arena_alloc(size_t size) {
  if (!g_aot_string_arena)
    aot_arena_init();
  if (!g_aot_string_arena || !g_aot_string_arena->current)
    return malloc(size);

  // Align size
  size = (size + AOT_ARENA_ALIGNMENT - 1) & ~(AOT_ARENA_ALIGNMENT - 1);

  AOTArenaBlock *block = g_aot_string_arena->current;

  // Check if current block has space
  // Cikarma bicimi: `used + size` dev istekte sarip sinavi geciyordu.
  if (size > block->size - block->used) {
    // Re-use the next block in the chain when possible — after a
    // checkpoint restore (`aot_arena_restore`), `block->next` holds an
    // already-allocated 1MB block whose `used` is 0. Plain bump
    // allocation should reach for that *before* mallocing a fresh
    // block. Without this, every restore-then-grow would overwrite
    // `block->next` with a new pointer and leak the old chain.
    if (block->next && size <= block->next->size) {
      g_aot_string_arena->current = block->next;
      block = block->next;
      block->used = 0;  // defensive — should already be 0 post-restore
    } else {
      AOTArenaBlock *new_block = aot_arena_new_block(size);
      if (!new_block) {
        bellek_hatasi(size);
        return nullptr;  // yalniz TULPAR_SOFT_RUNTIME
      }

      // Splice into the chain rather than dropping `block->next`.
      new_block->next = block->next;
      block->next = new_block;
      g_aot_string_arena->current = new_block;
      block = new_block;
    }
  }

  void *ptr = block->memory + block->used;
  block->used += size;
  g_aot_string_arena->total_allocated += size;

  return ptr;
}

// Reset arena (reuse memory without freeing)
void aot_arena_reset(void) {
  if (!g_aot_string_arena)
    return;

  // Just reset used counters, keep memory
  AOTArenaBlock *block = g_aot_string_arena->head;
  while (block) {
    block->used = 0;
    block = block->next;
  }
  g_aot_string_arena->current = g_aot_string_arena->head;
  g_aot_string_arena->total_allocated = 0;
}

// ---------------------------------------------------------------------------
// Scoped arena reset (checkpoint stack).
//
// Long-running servers (Wings/Router) build up arena memory each request:
// every parsed VMObject, every response string, every JSON serialisation
// is arena-allocated. Without scoping, a server doing 10k req/sec would
// consume gigabytes after a minute.
//
// `arena_save()` returns an opaque handle to the current arena tip;
// `arena_restore(handle)` rolls allocations forward of that tip back so
// the next request reuses the same blocks. Static state allocated BEFORE
// the save (route registrations, default headers, module-level globals)
// stays intact.
//
// Recycle policy: we don't actually free freed blocks — `used` is just
// reset to 0. The next allocation re-uses them in O(1) without thrashing
// malloc. For genuine memory release, `aot_arena_reset()` (which truncates
// everything) is still the right call.
//
// The checkpoint stack itself is bounded at 32 to keep accidental save-
// without-restore from leaking arbitrary memory; HTTP servers only ever
// need 1 outstanding checkpoint, so 32 is generous.
// ---------------------------------------------------------------------------

// Bir dongunun (kaynakta tek yer; codegen modulde sifirli global kurar) geri
// alma olcumu: ilk turlarda birakilan ve disari tasinan yaklasik bayt. Thread'ler
// paylasir; sayi tahmindir, kaybolan bir toplama zararsiz (gevsek atomik).
struct DonguYeri {
  std::atomic<uint64_t> cop, kalan;
  std::atomic<uint32_t> tur;
  std::atomic<uint32_t> karar;  // 0: olculuyor, 1: geri al, 2: kapali
  std::atomic<uint32_t> giris;  // olcum sirasindaki giris sayisi
  uint32_t metin;               // codegen: metin tamponu buyutuyor (asagida)
};
static_assert(sizeof(DonguYeri) == 32, "llvm_backend.cpp dongu_geri_ile_uret");
static inline void gevsek_ekle(std::atomic<uint64_t> &a, uint64_t n) {
  a.store(a.load(std::memory_order_relaxed) + n, std::memory_order_relaxed);
}
typedef struct {
  AOTArenaBlock *block;  // block we were appending to at save time
  size_t used;            // its `used` value at save time
  size_t region_mark;     // g_region size at save time (malloc-object region)
  bool oto;               // derleyicinin dongu noktasi: throw kendisi toplar
  size_t ek_mark;         // g_region_ek'te bu noktadan derin giris buradan sonra
  struct DonguYeri *yer;  // yalniz oto: dongunun kaynak yeri basina olcumu
} AOTArenaCheckpoint;

#define AOT_ARENA_CHECKPOINT_MAX 32
// Per-thread checkpoint stack — has to follow the per-thread arena.
// A single shared stack would point at one thread's arena blocks while
// another thread tried to restore against its own.
static thread_local AOTArenaCheckpoint g_arena_checkpoints[AOT_ARENA_CHECKPOINT_MAX];
static thread_local int g_arena_checkpoint_top = 0;

// ---------------------------------------------------------------------------
// Per-request malloc-object region (leak fix — benchmarks/WINGS_VS_FASTAPI.md)
//
// In AOT (vm == nullptr) every object/array LITERAL is malloc'd with
// arena_allocated = 0 and, with no VM object list to chain into, was never
// freed: a steady per-request leak. We now chain those malloc'd containers
// into a per-thread region that arena_save/arena_restore bracket, so a
// request's transient containers are freed in lockstep with its arena
// strings. Only literals allocated *inside* an arena scope are tracked —
// top-level globals (allocated before any save) and the deep copies made by
// aot_persist / string_pin are never tracked, so persistent data is untouched.
//
// `g_region_set` gives the runtime write barrier an O(1) "is this object
// transient?" test: a store of a transient value into a persistent container
// (a global, or an already-persisted object) deep-copies the value so it
// survives the next arena_restore. That barrier — value-flow based — is what
// makes the freeing safe even when a global is aliased through a local.
VMValue aot_persist(VMValue v); // defined below; used by the write barrier
static void dizi_bellek_hatasi();
static VMValue dilim_dizi(const ObjDilim *d);  // split dilimleri -> dizi (aot_split'in yaninda)
static VMValue dilim_dizgi(const ObjDilim *d, long long i);

// KUCUK BLOK HAVUZU (2026-12-29): geri sarmanin biraktigi basliklar ve kucuk
// dizi tamponlari boy sinifina gore thread'in kendi listesinde bekler, sonraki
// kurulus oradan alir. Her blok SIRADAN bir malloc blogu: havuzdan cikan her
// yerde free/realloc edilebilir, baska yoldan gelen de havuza girebilir (boyu
// en az `n` olsun yeter). Siniflar 16k+8 bayt — glibc parcasinin tam boyu.
// Sinif basina 1 MB tavan; TULPAR_NO_HAVUZ=1 kapatir (valgrind'de sarkan
// isaretci gorunsun diye), ASan derlemesinde hep kapali.
struct Havuz {
  static const int SINIF = 17;  // 264 bayta kadar
  void *bas[SINIF];
  uint32_t bayt[SINIF];
};
static thread_local Havuz g_havuz;
static uint32_t havuz_tavani() {
#if defined(__SANITIZE_ADDRESS__)
  return 0;
#else
  return getenv("TULPAR_NO_HAVUZ") || getenv("TULPAR_HAVUZ_SINAMA") ? 0 : 1u << 20;
#endif
}
// POZITIF KONTROL (tests/havuz_omru.py): birakilan blok listeden hic cikmaz,
// yani iki kap ayni bellegi alir. Yalniz yavas dalda sorulur.
static const bool g_havuz_bozuk = getenv("TULPAR_HAVUZ_SINAMA") != nullptr;
static const uint32_t g_havuz_tavan = havuz_tavani();
static inline size_t havuz_boyu(size_t n) { return n <= 24 ? 24 : ((n + 7) & ~(size_t)15) + 8; }
static inline void *havuz_al(size_t n) {
  n = havuz_boyu(n);
  const size_t c = n >> 4;
  if (c < (size_t)Havuz::SINIF && g_havuz.bas[c]) {
    void *p = g_havuz.bas[c];
    memcpy(&g_havuz.bas[c], p, sizeof(void *));
    g_havuz.bayt[c] -= (uint32_t)n;
    return p;
  }
  return malloc(n);
}
// `n`: blogun bilinen EN AZ boyu (kapasite * eleman); sinif asagi yuvarlanir.
static inline void havuz_ver(void *p, size_t n) {
  if (!p) return;
  const size_t c = n < 24 ? 0 : (n - 8) >> 4;
  if (c - 1 < (size_t)(Havuz::SINIF - 1) && g_havuz.bayt[c] < g_havuz_tavan) {
    memcpy(p, &g_havuz.bas[c], sizeof(void *));
    g_havuz.bas[c] = p;
    g_havuz.bayt[c] += (uint32_t)(c << 4) + 8;
    return;
  }
  if (g_havuz_bozuk && c - 1 < (size_t)(Havuz::SINIF - 1)) {
    memcpy(p, &p, sizeof(void *));
    g_havuz.bas[c] = p;
    return;
  }
  free(p);
}
static void havuzu_bosalt(void) {  // thread biterken
  if (g_havuz_bozuk) return;
  for (int c = 0; c < Havuz::SINIF; c++) {
    while (void *p = g_havuz.bas[c]) {
      memcpy(&g_havuz.bas[c], p, sizeof(void *));
      free(p);
    }
    g_havuz.bayt[c] = 0;
  }
}

static thread_local std::vector<Obj *> g_region;
// D3 DERINLIK KATMANI (2026-11-30): nokta bolgesindeki her nesne KURULDUGU
// nokta derinligini (o anki g_arena_checkpoint_top) tasir. Bir nokta geri
// sarilinca (rewind_to(idx)) yalniz derinligi idx+1 ve ustu olan birakilir.
// Ic noktanin degeri dis noktanin kabina yazilinca kabin derinligine
// KOPYALANIR (wb_derin) — eskiden ikisi de "gecici" sayiliyordu, ic drop
// dis kabin degerini sarkitiyordu (Bellek RFC D3, "noktayi asan kap").
// Acik adresli harita (2026-12-27; eskiden std::unordered_map): her kap
// kurulusunda bir ekleme ve birakmada bir silme var, dugum malloc'u ve soguk
// kova zinciri buyuk bolgede nesne basina ~2 us tutuyordu. Silme geri
// kaydirmali (mezar tasi yok). Yineleyici yuva isaretcisi: ekleme ve silme
// onu gecersiz kilar.
class BolgeHaritasi {
 public:
  struct Yuva { Obj *first; int second; };
  BolgeHaritasi() = default;
  BolgeHaritasi(const BolgeHaritasi &) = delete;
  BolgeHaritasi &operator=(const BolgeHaritasi &) = delete;
  ~BolgeHaritasi() { free(t_); }
  Yuva *end() const { return nullptr; }
  bool empty() const { return n_ == 0; }
  Yuva *find(Obj *o) const {
    if (n_ == 0) return nullptr;
    for (size_t i = yer(o);; i = (i + 1) & maske_) {
      if (t_[i].first == o) return &t_[i];
      if (!t_[i].first) return nullptr;
    }
  }
  size_t count(Obj *o) const { return find(o) != nullptr; }
  void emplace(Obj *o, int d) { (*this)[o] = d; }
  int &operator[](Obj *o) {
    if (n_ * 2 >= boy_) buyut();
    size_t i = yer(o);
    while (t_[i].first && t_[i].first != o) i = (i + 1) & maske_;
    if (!t_[i].first) { t_[i] = Yuva{o, 0}; n_++; }
    return t_[i].second;
  }
  size_t erase(Obj *o) {
    Yuva *y = find(o);
    if (y) erase(y);
    return y != nullptr;
  }
  void erase(Yuva *y) {
    size_t bos = (size_t)(y - t_);
    for (size_t i = (bos + 1) & maske_; t_[i].first; i = (i + 1) & maske_)
      if (((i - yer(t_[i].first)) & maske_) >= ((i - bos) & maske_)) {
        t_[bos] = t_[i];
        bos = i;
      }
    t_[bos].first = nullptr;
    n_--;
  }
  void clear() {
    if (n_) memset(t_, 0, boy_ * sizeof(Yuva));
    n_ = 0;
  }
  void swap(BolgeHaritasi &b) {
    std::swap(t_, b.t_);
    std::swap(boy_, b.boy_);
    std::swap(maske_, b.maske_);
    std::swap(kay_, b.kay_);
    std::swap(n_, b.n_);
  }

 private:
  // Sayfa numarasi karistirilir, sayfa ici sira KORUNUR: art arda kurulan
  // nesneler tabloda da yan yana, buyuk bolgede her erisim onbellek iskasi
  // olmaz (1M kayitlik istek 1,8 -> 1,1 s).
  size_t yer(Obj *o) const {
    const uint64_t a = (uint64_t)(uintptr_t)o >> 4;
    return ((size_t)(((a >> 8) * 0x9E3779B97F4A7C15ull) >> kay_) + (size_t)(a & 255)) & maske_;
  }
  void buyut() {
    const size_t yeni = boy_ ? boy_ * 2 : 64;
    Yuva *t = static_cast<Yuva *>(calloc(yeni, sizeof(Yuva)));
    if (!t) abort();
    Yuva *eski = t_;
    const size_t eski_boy = boy_;
    t_ = t;
    boy_ = yeni;
    maske_ = yeni - 1;
    kay_ = 64;
    for (size_t b = yeni; b > 1; b >>= 1) kay_--;
    for (size_t j = 0; j < eski_boy; j++) {
      if (!eski[j].first) continue;
      size_t i = yer(eski[j].first);
      while (t_[i].first) i = (i + 1) & maske_;
      t_[i] = eski[j];
    }
    free(eski);
  }
  Yuva *t_ = nullptr;
  size_t boy_ = 0, maske_ = 0, n_ = 0;
  int kay_ = 64;
};
static thread_local BolgeHaritasi g_region_set;
// Kabin derinligine kopyalanan ya da terfi eden nesneler ve sig (dis
// noktadaki) arena kaplarinin buyurken aldigi tamponlar: g_region'in ortasina
// eklenemezler (yigin), bu listede derinlikleriyle durur; o derinlik geri
// sarilinca birakilir.
struct DerinEk {
  void *p;
  int derinlik;
  uint32_t boy;   // ham tampon boyu (zehir kipi doldurur); nesnede 0
  bool nesne;     // true: Obj* (region_free_one), false: ham malloc tamponu
};
static thread_local std::vector<DerinEk> g_region_ek;

// THREAD YASAM KATMANI (2026-11-30, Bellek RFC "thread basina yasam katmani",
// Tuzaklar 7y). Uc omur var: SUREC > THREAD > NOKTA. Ana thread'de THREAD
// omru SURECle ayni (kontrol noktasi disinda kurulan her sey kalici). ISCI
// thread'de (aot_thread_entry, g_arena_isci) kontrol noktasi DISINDA kurulan
// her kap bu bolgeye girer ve arena dizgileri de thread omurludur: thread
// bitince HEPSI birakilir (aot_isci_omrunu_bitir).
// Bunu guvenli kilan yazma bariyeri: deger KABINDAN kisa yasiyorsa kopyalanir.
//   NOKTA kap (bolgede)      -> kopya yok (eskisi gibi; ikisi birlikte olur)
//   THREAD kap (bu kume)     -> yalniz NOKTA degeri kopyalanir, kopya THREAD
//                               omurlu (bu bolgeye kaydedilir)
//   SUREC kap (global, kalici) -> NOKTA ve THREAD degeri kopyalanir (kalici)
// Iki eski deneme ikili gecici/kalici ayrimiyla bunu yapamadi: isci kabini
// kalici sayinca global'e PAYLASILDI (dizgisi isci arenasinda, sarkti); gecici
// sayinca ic noktanin degerleri ona KOPYASIZ yazildi (onbellek deseni sarkti).
// Uyelik yalniz bu kumeyle (baslik bayragi degil): basliklar her kurulus
// yolunda sifirlanmiyor, arena bellegi geri sarmadan sonra cop tasir.
static thread_local std::vector<Obj *> g_thread_region;
static thread_local std::unordered_set<Obj *> g_thread_region_set;

static inline void thread_region_track(Obj *o) {
  if (o && g_thread_region_set.insert(o).second) g_thread_region.push_back(o);
}
// YALNIZ iscide dokunulur (g_arena_isci): ana thread'de bu kume hic yok.
// MinGW'de yikicili thread_local kabin ILK erisimi bir coroutine'in (fiber)
// icinde olursa kap DeleteFiber'da yikiliyor (runtime/tulpar_async.cpp
// "SchedState" notu); isci onlari aot_thread_entry'de, kendi ilk fiber'inda
// ilklendirir.
static inline bool obj_thread_owned(Obj *o) {
  return g_arena_isci && o && !g_thread_region_set.empty() &&
         g_thread_region_set.count(o) != 0;
}

// mem_stats() sayaclari (RFC C4, 2026-11-26) — bu iplik, surec basindan beri.
// Sicak yolda tek bir TLS artirmasi; atomik degil (iplige ozel).
//   g_mem_untracked: checkpoint ACIK DEGILKEN kurulan obje/dizi/struct dizisi
//     basliklari — hicbir geri sarma onlari birakmaz (D2: checkpoint'siz dongu).
//   g_mem_persist_bytes: persist() / yazma bariyerinin KALICIYA kopyaladigi
//     baytlar (aot_persist'in her malloc'u) — hic serbest kalmaz (D1: kare
//     basina yeniden atanan global).
static thread_local uint64_t g_mem_untracked = 0;
static thread_local uint64_t g_mem_persist_bytes = 0;
// Async RFC A.4 (2026-11-27): geri sarmada serbest BIRAKILAMAYAN (bekleyen,
// gorevi suren ya da red kokeni tasiyan) promise'ler kaliciya terfi eder.
// Sizinti sessiz kalmasin diye sayilir (mem_stats "promoted_promises").
static thread_local uint64_t g_mem_promise_promoted = 0;

static inline void region_track(Obj *o) {
  if (!o) return;
  if (g_arena_checkpoint_top <= 0) {
    // Iscide nokta disi = THREAD omru (bkz. "THREAD YASAM KATMANI"); thread
    // bitince birakilir. Ana thread'de kalici (izlenmeyen sayilir).
    if (g_arena_isci) {
      thread_region_track(o);
      return;
    }
    g_mem_untracked++;
    return; // outside any request scope → permanent (e.g. top-level globals)
  }
  g_region.push_back(o);
  g_region_set.emplace(o, g_arena_checkpoint_top);
}

// A value is "transient" if it lives only until the next arena_restore: arena
// memory, or a malloc container tracked in the current region. Persistent
// objects (top-level globals, aot_persist/string_pin copies) are neither.
static inline bool obj_is_transient(Obj *o) {
  return o && (o->arena_allocated || g_region_set.count(o));
}

// Bir DEGER (kaba yazilan, global'e atanan) gecici mi? obj_is_transient'ten
// tek farki kapanis: basligi aot_create_closure'da malloc'lu ve bolgeye
// KAYDEDILMEZ — baslik hic olmez. Olen sey ORTAMI (`env`, yakalanan
// degiskenlerin dizisi): checkpoint icinde cagrilan fonksiyonun ortami
// bolgede. Yani kapanis ortami geciciyse gecicidir; yoksa kalici bir kaba
// konan kapanis bariyeri hic tetiklemez ve geri sarmadan sonra ortami serbest
// bellege bakar (K129, Tuzaklar 7f "bilinen sinir").
//
// obj_is_transient'e KATILMADI: o, KAP denetimi olarak gecici kaba her
// push/set'in sicak yolunda. Kapanis kolu eklenince GCC onu satir ici
// acmayi birakti ve gecici diziye push 5.2 -> 7.5 ns, kare olcusu 182 -> 285
// ns oldu (olculdu 2026-09-27, Ryzen 7 9800X3D). Deger denetimi yalniz KALICI
// kaba yazarken kosuyor.
// YERLESMIS ARENA DIZGISI (2026-10-01). Arena bellegi YALNIZ checkpoint geri
// sarmasiyla geri aliniyor: aot_arena_reset / aot_arena_destroy'un cagiran
// hicbir yeri yok. ISCI thread'in arenasi ise thread bitince birakilir
// (THREAD YASAM KATMANI): iscide "yerlesmis" yalniz THREAD omrune kadar
// yerlesmis demek — SUREC omurlu yere yazilirken deger_surece_kisa onu yine
// kopyalar. Geri sarma da yalniz bir arena_save'in kaydettigi UCA kadar gidiyor. Demek
// ki bu thread'de ACIK checkpoint YOKKEN arenanin canli kisminda (ucun
// altinda) duran bir nesne artik hicbir zaman geri alinamaz: ileride
// alinacak her checkpoint onun USTUNDE olacak.
//
// Yazma bariyeri bunu bilmiyordu: arena = gecici sayip kalici kaba yazilan
// her dizgiyi malloc'a KOPYALIYORDU. Olculen iki bedel (Ryzen 7 9800X3D):
//   * hashmap: 1M yeni anahtarin her biri once arenaya sonra malloc'a.
//   * parse: ust duzey `str s = sb_tostring(sb)` 29 MB'lik metni ikinci kez.
// Kaplar da (2026-12-27): `json p = fromJson(s); push(l, p); p["x"] = 1;`
// listede gorunmuyordu — arenadaki kap kopyalaniyordu, malloc'lu `{...}` ise
// paylasiliyordu (SPEC 8.1: push paylasir). Global'e ATAMANIN derin kopyasi
// (aot_persist_global) ayri bir sozlesme, ona dokunulmuyor.
//
// Neden "ucun altinda" da soruluyor, yalniz `top == 0` degil: checkpoint
// icinde ayrilip arena_drop ile birakilmis (OLU) bir dizgi, uzerine yazilana
// kadar dogru okunuyor; eski bariyer onu kopyalayip "kurtariyordu". O dizgi
// simdi ucun USTUNDE (bos bolgede) duruyor -> yerlesmis sayilmaz, kopya
// eskisi gibi alinir. Baska thread'in arenasindaki dizgi burada bulunmaz ->
// kopya (eski davranis). Blok yuruyusu 64 adimla sinirli; asilirsa yine
// kopya (dogru, eskisi kadar pahali).
//
// ⚠ Biri ileride aot_arena_reset'i (butun arenayi kesen) bir yerden
// cagirirsa bu varsayim YIKILIR: o gun bu fonksiyon `false` dondurmeli.
static inline bool arena_yerlesmis(const Obj *o) {
  // Split dilimi (ObjDilim) dizgi gibi degismez; kaynagi kendisinden once
  // ayrildi, o da yerlesmis.
  if (g_arena_checkpoint_top != 0 || !o || !o->arena_allocated) return false;
  const AOTArena *a = g_aot_string_arena;
  if (!a || !a->current) return false;
  const char *p = (const char *)o;
  const AOTArenaBlock *cur = a->current;
  if (p >= cur->memory && p < cur->memory + cur->used) return true;
  int steps = 0;
  // Dizgide sinirda vazgecmek yalniz bir kopya; kapta paylasimi bozardi.
  const int sinir = o->type == OBJ_STRING ? 64 : INT32_MAX;
  for (const AOTArenaBlock *b = a->head; b && b != cur && steps < sinir;
       b = b->next, steps++)
    if (p >= b->memory && p < b->memory + b->used) return true;
  return false;
}

static inline bool value_is_transient(Obj *o) {
  if (obj_is_transient(o)) return !arena_yerlesmis(o);
  if (!o || o->type != OBJ_CLOSURE) return false;
  Obj *env = (Obj *)((ObjClosure *)o)->env;
  return env && g_region_set.count(env) != 0;
}

// SUREC omurlu bir hedefe (global, kalici kap) yazilan deger ondan kisa mi
// yasiyor? Ana thread'de value_is_transient'in ta kendisi. Iscide THREAD
// omurlu olan da kisa: bu thread'in bolgesindeki kap ve HER arena nesnesi
// (iscinin arenasi thread bitince birakilir; "yerlesmis" dizgi yalniz THREAD
// omrune kadar yerlesmis).
static inline bool deger_surece_kisa(Obj *o) {
  if (value_is_transient(o)) return true;
  if (!g_arena_isci || !o) return false;
  if (o->arena_allocated || obj_thread_owned(o)) return true;
  if (o->type != OBJ_CLOSURE) return false;
  return obj_thread_owned((Obj *)((ObjClosure *)o)->env);
}

// Nesne BU thread'in arenasinda mi? (Ana dosyanin `json g = fromJson(..)`
// global'i ana thread'in arenasinda durur, isci onu da gorur.)
static bool arenamda(const Obj *o) {
  const AOTArena *a = g_aot_string_arena;
  const char *p = (const char *)o;
  // Sicak durum: istekte kurulan kap uc blokta.
  if (const AOTArenaBlock *b = a ? a->current : nullptr; b && p >= b->memory && p < b->memory + b->size)
    return true;
  for (const AOTArenaBlock *b = a ? a->head : nullptr; b; b = b->next)
    if (p >= b->memory && p < b->memory + b->size) return true;
  return false;
}

// ---- D3 DERINLIK yardimcilari -------------------------------------------
// Arena adresinin nokta derinligi: hangi kontrol noktasinin isaretinden
// SONRA ayrildigi (0 = ilk noktadan once: ana thread'de kalici, iscide THREAD
// omurlu). Blok sirasi zincirdeki konum (yeni blok akimdakinin ardina girer,
// geri sarmadan sonra kuyruk sirayla yeniden kullanilir). Bu arenada degilse
// (baska thread / async baglami) 0: eski davranis, kopya yok. Yalniz ic ice
// noktada ya da arena kabina yazarken kosar; sicak yolda degil.
static int arena_derinligi(const void *p) {
  const int top = g_arena_checkpoint_top;
  const AOTArena *a = g_aot_string_arena;
  if (top <= 0 || !a) return 0;
  const char *c = (const char *)p;
  const AOTArenaBlock *zincir[256];
  int n = 0, bi = -1;
  size_t off = 0;
  for (const AOTArenaBlock *b = a->head; b; b = b->next) {
    if (n == 256) return top;  // asiri uzun zincir: ihtiyatli, en derin say
    zincir[n] = b;
    if (bi < 0 && c >= b->memory && c < b->memory + b->size) {
      bi = n;
      off = (size_t)(c - b->memory);
    }
    n++;
  }
  if (bi < 0) return 0;
  for (int k = top - 1; k >= 0; k--) {
    const AOTArenaBlock *cb = g_arena_checkpoints[k].block;
    int ci = -1;
    for (int j = 0; j < n; j++)
      if (zincir[j] == cb) { ci = j; break; }
    if (ci < 0) continue;
    if (bi > ci || (bi == ci && off >= g_arena_checkpoints[k].used)) return k + 1;
  }
  return 0;
}
// Nesnenin nokta derinligi: bolgedeyse kaydi, arenadaysa adresi, yoksa 0
// (kalici ya da THREAD omurlu — her noktadan uzun yasar).
static inline int nesne_derinligi(Obj *o) {
  if (!o) return 0;
  auto it = g_region_set.find(o);
  if (it != g_region_set.end()) return it->second;
  if (o->arena_allocated) return arena_derinligi(o);
  return 0;
}
// Degerin derinligi: kapanis ORTAMIYLA olur (baslik kalici malloc).
static inline int deger_derinligi(Obj *o) {
  if (o && o->type == OBJ_CLOSURE) {
    Obj *env = (Obj *)((ObjClosure *)o)->env;
    return env ? nesne_derinligi(env) : 0;
  }
  return nesne_derinligi(o);
}
// NOKTA kabinda derinlik sorusu gerekiyor mu? Bolgedeki malloc kap en az 1
// derinlikte: tek nokta acikken (sunucunun istek basina deseni) hep en icte,
// soru yok. Arena kabi 0 derinlikte de olabilir (nokta disinda kurulan
// fromJson/keys/range sonucu): bir nokta acikken bile sorulur.
static inline bool derinlik_sorulmali(Obj *kap) {
  const int top = g_arena_checkpoint_top;
  return top >= 2 || (top >= 1 && kap->arena_allocated);
}

// D3: ARENA kabinin buyuyen tamponu. Arena o anki noktada ayirir; kap daha
// sig (dis noktada ya da nokta disinda kurulmus) ise ic drop tamponu
// birakir ve kap serbest bellege bakar. O durumda tampon malloc'tan gelir ve
// kabin derinligine kaydedilir (derinlik 0: kalici — sizar ama sarkmaz).
static void *kap_tamponu_al(Obj *kap, size_t n) {
  if (g_arena_checkpoint_top >= 1) {
    const int dk = nesne_derinligi(kap);
    if (dk < g_arena_checkpoint_top) {
      void *p = malloc(n);
      if (p && dk >= 1)
        g_region_ek.push_back(DerinEk{p, dk, (uint32_t)(n > 0xFFFFFFFFu ? 0xFFFFFFFFu : n), false});
      return p;
    }
  }
  return aot_arena_alloc(n);
}

// Deger `kap`tan kisa mi yasiyor (yazilirsa kopyalanmali mi)?
static inline bool deger_kaptan_kisa(Obj *kap, Obj *o) {
  if (obj_is_transient(kap))                        // NOKTA kap (D3: derinlik)
    return derinlik_sorulmali(kap) && deger_derinligi(o) > nesne_derinligi(kap);
  if (!g_arena_isci) return value_is_transient(o);  // ana thread: SUREC kap
  if (obj_thread_owned(kap)) return value_is_transient(o);  // THREAD kap
  return deger_surece_kisa(o);                      // iscide SUREC kap
}

// Free a tracked malloc container plus its own malloc'd backing buffers. Does
// NOT recurse: nested containers are tracked separately, and element strings
// are arena-owned (reclaimed by the arena rewind).
static void obj_index_note(ObjObject *o); // json nesnesi hash indeksi (asagida)
static ObjIndex *kalip_indeksi(ObjString **keys, int n, ObjIndex **yuva); // asagida

// Async RFC A.4: kontrol noktasi icinde kurulan promise bolgede izlenir.
// Geri sarmada YALNIZ yerine gelmis, gorevi bitmis, red kokeni olmayan ve
// bekleyeni kalmamis olani serbest kalir. Digerine hala zamanlayici (gorev,
// zamanlayici, bekleyen listesi, red kaydi) bakiyor: kaliciya terfi eder.
static inline bool promise_must_survive(const ObjPromise *p) {
  return p->state == 0 || p->task || p->origin || p->nwaiters;
}

static inline void region_free_one(Obj *o) {
  if (!o || o->arena_allocated)
    return;
  if (o->type == OBJ_PROMISE) {
    ObjPromise *p = (ObjPromise *)o;
    if (promise_must_survive(p)) { g_mem_promise_promoted++; return; }
    free(p->waiters);
    free(p);
    return;
  }
  if (o->type == OBJ_OBJECT) {
    ObjObject *x = (ObjObject *)o;
    size_t boy = sizeof(ObjObject);
    if (!nesne_kalipli(x)) {
      free(x->keys);
      havuz_ver(x->values, sizeof(VMValue) * (size_t)x->capacity);
    } else {
      boy = sizeof(NesneKalip) + sizeof(VMValue) * (size_t)x->capacity;
    }
    if (x->index) obj_index_release(x);
    havuz_ver(o, boy);
    return;
  } else if (o->type == OBJ_ARRAY) {
    ObjArray *a = (ObjArray *)o;
    if (a->idata) havuz_ver(a->idata, arr_unboxed_esz(a) * (size_t)a->capacity);
    else havuz_ver(a->items_, sizeof(VMValue) * (size_t)a->capacity);
    havuz_ver(o, sizeof(ObjArray));
    return;
  } else if (o->type == OBJ_STRUCT_ARRAY) {
    // Eleman deposu aot_sarr_push_ptr'de realloc'lu. Eskiden yalniz baslik
    // serbest birakiliyordu: karede kurulan her `P[] tmp` geri sarmada
    // verisini SIZDIRIYORDU (kare basina kapasite * alan * 8 bayt).
    free(((ObjStructArray *)o)->data);
    ((ObjStructArray *)o)->data = nullptr;
  }
  free(o);
}

// Runtime write barrier: storing a transient value into a persistent container
// deep-copies it to permanent storage. No-op on the hot path (transient
// container ← anything), so building a response costs nothing.
VMValue aot_persist_thread(VMValue v); // THREAD omurlu kopya (asagida)
// Derinlik `dk`nin ustundeki butun noktalar derleyicinin dongu noktasi mi?
static inline bool hepsi_oto(int dk) {
  for (int k = g_arena_checkpoint_top; k > dk; k--)
    if (!g_arena_checkpoints[k - 1].oto) return false;
  return g_arena_checkpoint_top > dk;
}
TULPAR_NOINLINE static VMValue aot_tasi(VMValue v, int dk); // asagida
// Iscinin kalici-kap yolu ayri ve satir disi: ana thread'in sicak yolu (bu
// fonksiyon her push/set'te satir ici) yalniz bir TLS dallanmasi kazanir.
TULPAR_NOINLINE static VMValue wb_isci(Obj *container, VMValue v) {
  if (!IS_OBJ(v) || !AS_OBJ(v)) return v;
  Obj *o = AS_OBJ(v);
  if (obj_thread_owned(container)) {
    // THREAD kap: yalniz NOKTA degeri kisa; kopya da THREAD omurlu.
    if (!value_is_transient(o)) return v;
    if (hepsi_oto(0)) return aot_tasi(v, 0);
    return aot_persist_thread(v);
  }
  if (!deger_surece_kisa(o)) return v;  // SUREC kap
  return aot_persist(v);
}

// D3: NOKTA kabina yazma. Deger kabindan DERINDEYSE (ic noktada kuruldu,
// kap dis noktada) kabin derinligine kopyalanir; kopya o derinlik geri
// sarilinca birakilir. Satir disi: tek nokta acik malloc kapta hic cagrilmaz.
VMValue aot_persist_derin(VMValue v, int derinlik); // asagida
TULPAR_NOINLINE static VMValue wb_derin(Obj *kap, VMValue v) {
  if (!IS_OBJ(v) || !AS_OBJ(v)) return v;
  const int dk = nesne_derinligi(kap);
  if (dk >= g_arena_checkpoint_top) return v;  // kap en icte
  if (hepsi_oto(dk)) return aot_tasi(v, dk);
  if (deger_derinligi(AS_OBJ(v)) <= dk) return v;
  return aot_persist_derin(v, dk);
}

static inline VMValue wb_persist_escape(Obj *container, VMValue v) {
  if (!IS_OBJ(v) || !container) return v;  // sayi: kabin omrunu sormaya gerek yok
  if (obj_is_transient(container)) {
    // Isci, ana thread'in arenasindaki kaba yaziyor (`json g = fromJson(..)`).
    if (__builtin_expect(g_arena_isci && container->arena_allocated, 0) && !arenamda(container))
      return wb_isci(container, v);
    // container itself is transient → freed together with v — unless it is
    // SHALLOWER than v (D3: nested checkpoints).
    if (__builtin_expect(derinlik_sorulmali(container), 0))
      return wb_derin(container, v);
    return v;
  }
  if (__builtin_expect(g_arena_isci, 0)) return wb_isci(container, v);
  if (!value_is_transient(AS_OBJ(v)))
    return v; // value already persistent
  if (hepsi_oto(0)) return aot_tasi(v, 0);
  return aot_persist(v);
}

// Sessiz surum: yigin doluysa (ya da arena acilamadiysa) -1. Yalniz @frame
// sekeri cagirir (`__frame_arena_save`): -1'i gorup FONKSIYON ADLI kendi
// hatasini atiyor (parser.cpp frame_desugar).
VMValue aot_arena_save_try(void) {
  if (!g_aot_string_arena) aot_arena_init();
  if (!g_aot_string_arena || g_arena_checkpoint_top >= AOT_ARENA_CHECKPOINT_MAX)
    return VM_INT(-1);
  int idx = g_arena_checkpoint_top++;
  g_arena_checkpoints[idx].block = g_aot_string_arena->current;
  g_arena_checkpoints[idx].used =
      g_aot_string_arena->current ? g_aot_string_arena->current->used : 0;
  g_arena_checkpoints[idx].region_mark = g_region.size();
  g_arena_checkpoints[idx].oto = false;
  g_arena_checkpoints[idx].ek_mark = g_region_ek.size();
  return VM_INT(idx);
}

// arena_save() — kullanicinin cagirdigi yol (RFC C3, 2026-11-26). Yigin
// doluyken eskiden SESSIZCE -1 donuyordu: ardindaki restore/drop(-1) no-op,
// geri sarma durur, bellek sinirsiz birikir ve program dogru calismaya devam
// eder (Memory.md P14: 200k'da 23 MB, 1M'de 132 MB). Simdi @frame gibi
// YAKALANABILIR bir hata: drop'suz tekrarlanan arena_save ilk 32'de sorunsuz,
// 33.'de hata. Dengeli desenler (save + drop, tek save + cok restore) etkilenmez.
VMValue aot_arena_save(void) {
  VMValue r = aot_arena_save_try();
  if (AS_INT(r) >= 0) return r;
  const char *msg =
      g_aot_string_arena
          ? "arena_save: arena kontrol noktasi yigini dolu (32) — drop'suz tekrarlanan "
            "arena_save ya da cok derin ic ice checkpoint; her arena_save bir arena_drop "
            "ile kapanmali (ya da @frame) / arena checkpoint stack full (32): an "
            "arena_save repeated without arena_drop, or checkpoints nested too deep"
          : "arena_save: arena acilamadi (bellek yok) / arena could not be allocated";
  aot_throw(VM_OBJ((Obj *)aot_intern_string(msg, (int)strlen(msg))));
  return r; // ulasilmaz
}

// ZEHIR KIPI — TULPAR_ARENA_ZEHIR=1 (2026-11-26, sarkan isaretci kapisi).
//
// Geri sarilan arena bolgesi uzerine YAZILANA KADAR dogru okunur: checkpoint
// icinde kurulup drop'tan sonra okunan gecici deger (Kural 2.1) cogu kosuda
// "calisir" ve hata ancak bellek yeniden kullanilinca, baska bir yerde,
// sessizce yanlis veri olarak cikar. ASan bunu goremez — runtime arsivi
// enstrumante degil ve arena malloc degil. Bu kip geri sarmada olu baytlari
// 0xDB ile doldurur ve bolgedeki malloc kaplarini serbest birakmak yerine
// KARANTINAYA alir (icerigi 0xDB, bellek geri verilmez — adresi baska bir
// nesneye gecmesin). Boylece olu bir degere her erisim ILK okumada bozuk
// gorunur. Bellek kipte geri donmez; yalniz test icin.
//
// Kapi: tests/sarkan_isaretci.sh — (a) bilinen sarkan desen normal kipte
// "dogru" basar, zehirde basamaz (pozitif kontrol); (b) desteklenen guvenli
// desenler iki kipte ayni; (c) butun regresyon paketleri zehirde gecer.
// Kapaliyken maliyet: geri sarma basina bir dallanma (sicak yolda degil).
static int g_arena_zehir = -1;
static inline bool arena_zehir_acik(void) {
  if (__builtin_expect(g_arena_zehir < 0, 0)) {
    const char *z = getenv("TULPAR_ARENA_ZEHIR");
    g_arena_zehir = (z && *z && *z != '0') ? 1 : 0;
  }
  return g_arena_zehir == 1;
}
static const unsigned char ARENA_ZEHIR_BAYT = 0xDB;

static void region_zehirle_one(Obj *o) {
  if (!o || o->arena_allocated) return;
  if (o->type == OBJ_PROMISE && promise_must_survive((const ObjPromise *)o)) {
    g_mem_promise_promoted++;
    return;
  }
  size_t boy = o->type == OBJ_PROMISE ? sizeof(ObjPromise) : sizeof(Obj);
  if (o->type == OBJ_OBJECT) {
    ObjObject *x = (ObjObject *)o;
    if (x->keys && !nesne_kalipli(x)) memset(x->keys, ARENA_ZEHIR_BAYT, sizeof(ObjString *) * (size_t)x->capacity);
    if (x->values) memset(x->values, ARENA_ZEHIR_BAYT, sizeof(VMValue) * (size_t)x->capacity);
    obj_index_release(x);
    boy = sizeof(ObjObject);
  } else if (o->type == OBJ_ARRAY) {
    ObjArray *a = (ObjArray *)o;
    if (a->items_) memset(a->items_, ARENA_ZEHIR_BAYT, sizeof(VMValue) * (size_t)a->capacity);
    if (a->idata)
      memset(a->idata, ARENA_ZEHIR_BAYT, (size_t)a->capacity * arr_unboxed_esz(a));
    boy = sizeof(ObjArray);
  } else if (o->type == OBJ_STRUCT_ARRAY) {
    boy = sizeof(ObjStructArray);
  } else if (o->type == OBJ_STRING) {
    // THREAD bolgesindeki kalici kopya dizgisi (aot_persist_thread): tek
    // malloc, karakterler dahil.
    boy = sizeof(ObjString) + (size_t)((ObjString *)o)->length + 1;
  }
  memset((char *)o, ARENA_ZEHIR_BAYT, boy);
}

// D3: bolgeden yalniz derinligi `esik` ve ustu olani cikar. Haritada yoksa
// (kaliciya / THREAD'e terfi etti) ya da derinligi dusuruldu ise (kabinin
// derinligine terfi etti, g_region_ek'te) dokunulmaz.
static inline bool bolgeden_cikar(Obj *o, int esik) {
  auto it = g_region_set.find(o);
  if (it == g_region_set.end() || it->second < esik) return false;
  g_region_set.erase(it);
  return true;
}
static inline void bolge_nesnesini_birak(Obj *o, bool zehir) {
  if (zehir) region_zehirle_one(o);
  else region_free_one(o);
}
// g_region_ek'te derinligi `esik` ve ustu olan girisleri birak ve listeden
// at. Nesne girisi icin haritadaki GUNCEL derinlige bakilir (bir nesne iki kez
// terfi edebilir: her terfi yeni bir giris ekler, eskisi burada duser).
//
// Tarama noktanin `ek_mark`indan baslar: nokta acildiktan sonra eklenen giris
// ondan sonradadir, kalanlar da her geri sarmada isaretin ALTINA alinir —
// yoksa dis listeye nesne tasiyan dongu her turda butun listeyi yeniden tarardi.
static void derin_ekleri_birak(int esik, bool zehir) {
  size_t &isaret = g_arena_checkpoints[esik - 1].ek_mark;
  if (g_region_ek.size() <= isaret) return;
  size_t w = isaret;
  for (size_t i = isaret; i < g_region_ek.size(); i++) {
    DerinEk &e = g_region_ek[i];
    if (e.derinlik < esik) { g_region_ek[w++] = e; continue; }
    if (e.nesne) {
      if (bolgeden_cikar((Obj *)e.p, esik)) bolge_nesnesini_birak((Obj *)e.p, zehir);
    } else if (zehir) {
      memset(e.p, ARENA_ZEHIR_BAYT, e.boy);   // karantina: geri verilmez
    } else {
      free(e.p);
    }
  }
  g_region_ek.resize(w);
  isaret = w;
}

// Roll the arena (and the malloc-object region) back to checkpoint `idx`.
// Shared by arena_restore (keeps the checkpoint) and arena_drop (releases it).
static void aot_arena_rewind_to(int idx) {
  AOTArenaCheckpoint *cp = &g_arena_checkpoints[idx];
  if (arena_zehir_acik()) {
    if (cp->block) {
      for (AOTArenaBlock *b = cp->block->next; b; b = b->next)
        memset(b->memory, ARENA_ZEHIR_BAYT, b->used);
      if (cp->block->used > cp->used)
        memset(cp->block->memory + cp->used, ARENA_ZEHIR_BAYT,
               cp->block->used - cp->used);
    }
    for (size_t i = cp->region_mark; i < g_region.size(); i++)
      if (bolgeden_cikar(g_region[i], idx + 1)) region_zehirle_one(g_region[i]);
    if (cp->region_mark < g_region.size()) g_region.resize(cp->region_mark);
    derin_ekleri_birak(idx + 1, true);
    if (cp->block) {
      for (AOTArenaBlock *b = cp->block->next; b; b = b->next) b->used = 0;
      cp->block->used = cp->used;
      g_aot_string_arena->current = cp->block;
    }
    return;
  }
  if (cp->block) {
    // Zero out every block AFTER the checkpoint's block: keep the
    // memory mapping but reset `used` so the next alloc reuses it.
    for (AOTArenaBlock *b = cp->block->next; b; b = b->next) {
      b->used = 0;
    }
    // Inside the checkpoint's block, rewind to where we were when
    // saved. Anything allocated since then is now logically free.
    cp->block->used = cp->used;
    g_aot_string_arena->current = cp->block;
  }
  // Free the malloc'd containers tracked since this checkpoint (a request's
  // transient objects/arrays), in lockstep with the arena string rewind.
  // Persisted/global objects were never tracked, so they survive untouched.
  // An object that left the set while still listed here was PROMOTED in place
  // (a closure environment, aot_persist) — it is permanent now, skip it. The
  // erase was already paid for; only its return value is new.
  // D3: derinligi dusurulmus (dis kaba terfi etmis) nesne de atlanir; o
  // g_region_ek'te kendi derinligiyle duruyor.
  for (size_t i = cp->region_mark; i < g_region.size(); i++) {
    if (bolgeden_cikar(g_region[i], idx + 1))
      region_free_one(g_region[i]);
  }
  if (cp->region_mark < g_region.size())
    g_region.resize(cp->region_mark);
  derin_ekleri_birak(idx + 1, false);
}

// 64-bit indeksi int'e DOYURARAK indirir (2026-10-06, Tuzaklar 7r). Asagidaki
// erisim yollari `(int)AS_INT(i)` yaziyordu: 2^32 + 1 indeksi 1'e kesiliyor ve
// `a[4294967297]` SESSIZCE a[1]'i okuyup yaziyordu (sinir disi hatasi yerine).
// Uzunluklar <= INT32_MAX oldugu icin doyurulmus deger her sinir sinavinda
// gercek degerle ayni sonucu verir (buyuk pozitif >= uzunluk, buyuk negatif < 0).
static inline int idx_doyur(long long v) {
  return v > INT32_MAX ? INT32_MAX : v < INT32_MIN ? INT32_MIN : (int)v;
}

// DONGU GERI ALMASI (2026-12-27) — derleyici, turda kurulan nesnesi disari
// kacamayan donguyu bunlarla sarar (src/aot/llvm_dongu_geri.cpp). Yigin doluysa
// -1: dongu eski davranisla (birikerek) calisir, kullanicinin arena_save'i gibi
// hata vermez. `*derin`: dongunun disinin derinligi (aot_yerel_derin'in olcusu).
//
// Kurdugunun cogunu dis kapta BIRAKAN dongude geri alma yalniz masraf: olcum
// penceresinde birakilan bellek tasinanin yarisina varmiyorsa dongunun YERI
// kapanir ve orasi noktasiz (birikerek, eskisi gibi) kosar. Olcum yer basina,
// giris basina degil: 5 turluk bir dongu bin kez cagrilinca da karar verilir.
// Hic tasimayan donguye dokunmaz.
static const uint32_t DONGU_PENCERE = 64;
static const uint64_t DONGU_KARAR_BAYT = 1 << 20;
static const uint64_t DONGU_NESNE_BAYT = 160;  // kucuk kap: baslik + tampon
extern "C" int32_t aot_dongu_basla(int32_t *derin, DonguYeri *yer) {
  *derin = g_arena_checkpoint_top;
  const uint32_t karar = yer->karar.load(std::memory_order_relaxed);
  if (karar == 2) return -1;
  // Kisa ic dongu (`for (j < 5) { s = s + upper(x); }`): coplugu azsa kendi
  // noktasi masraf, distaki dongunun turu zaten birakiyor. Karar girise ozel,
  // yer acik kalir. Yalniz metin buyuten dongude: otekilerin davranisi ayni.
  if (yer->metin) {
    const uint32_t g = yer->giris.load(std::memory_order_relaxed);
    if (karar == 0) {
      yer->giris.store(g + 1, std::memory_order_relaxed);
    } else if (g * 32 > yer->tur.load(std::memory_order_relaxed) &&
               yer->cop.load(std::memory_order_relaxed) < (uint64_t)g * 4096 &&
               g_arena_checkpoint_top > 0 && g_arena_checkpoints[g_arena_checkpoint_top - 1].oto) {
      return -1;
    }
  }
  VMValue v = aot_arena_save_try();
  const int idx = (int)AS_INT(v);
  if (idx >= 0) {
    g_arena_checkpoints[idx].oto = true;
    g_arena_checkpoints[idx].yer = yer;
  }
  return idx;
}
static inline void dongu_kalan(AOTArenaCheckpoint &cp, uint64_t bayt) {
  if (cp.oto && cp.yer->karar.load(std::memory_order_relaxed) == 0)
    gevsek_ekle(cp.yer->kalan, bayt);
}
static TULPAR_NOINLINE void dongu_geri_al(int32_t idx) {
  const AOTArenaCheckpoint *cp = &g_arena_checkpoints[idx];
  const AOTArenaBlock *uc = g_aot_string_arena->current;
  size_t nesne = g_region.size() - cp->region_mark;
  const size_t ek = g_region_ek.size();
  const uint64_t arena = (uc ? uc->used : 0) - (cp->block == uc ? cp->used : 0);
  aot_arena_rewind_to(idx);
  DonguYeri *y = cp->yer;
  if (y->karar.load(std::memory_order_relaxed) == 0) {
    nesne += ek - g_region_ek.size();  // disari tasinanin kaydi listede kaldi
    gevsek_ekle(y->cop, nesne * DONGU_NESNE_BAYT + arena);
    const uint32_t tur = y->tur.load(std::memory_order_relaxed) + 1;
    y->tur.store(tur, std::memory_order_relaxed);
    const uint64_t cop = y->cop.load(std::memory_order_relaxed);
    const uint64_t kalan = y->kalan.load(std::memory_order_relaxed);
    if (tur >= DONGU_PENCERE || cop + kalan >= DONGU_KARAR_BAYT) {
      // `cop` tasinanlari da saydi (nesne kaydi ve kopyalanan dizginin aslisi).
      const uint64_t net = cop > kalan ? cop - kalan : 0;
      y->karar.store(net * 2 < kalan ? 2 : 1, std::memory_order_relaxed);
    }
  }
  if (y->karar.load(std::memory_order_relaxed) == 2) g_arena_checkpoint_top = idx;
}
extern "C" void aot_dongu_geri(int32_t idx) {
  if (idx < 0 || g_arena_checkpoint_top <= idx) return;  // yigin dolu ya da kapandi
  const AOTArenaCheckpoint *cp = &g_arena_checkpoints[idx];
  // Turda hic ayrilmadiysa is yok (ayri: her turun odedigi yalniz bu sinav).
  const AOTArenaBlock *uc = g_aot_string_arena->current;
  if (cp->block == uc && (!uc || cp->used == uc->used) && g_region.size() == cp->region_mark &&
      g_region_ek.size() == cp->ek_mark)
    return;
  dongu_geri_al(idx);
}
extern "C" void aot_dongu_kapat(int32_t idx) {
  aot_dongu_geri(idx);
  if (idx >= 0 && g_arena_checkpoint_top > idx) g_arena_checkpoint_top = idx;
}
// throw, try'in ICINDE acilmis dongu noktalarini atlar: istisna degerini disari
// tasi ve onlari kapat. Kullanicinin arena_save'ine dokunulmaz (eski kural).
static VMValue dongu_noktalarini_topla(VMValue ex, int hedef) {
  int t = g_arena_checkpoint_top;
  while (t > hedef && g_arena_checkpoints[t - 1].oto) t--;
  if (t == g_arena_checkpoint_top) return ex;
  int32_t d = t;
  ex = aot_yerel_derin(ex, &d);
  aot_arena_rewind_to(t);
  g_arena_checkpoint_top = t;
  return ex;
}

VMValue aot_arena_restore(VMValue idxVal) {
  if (!IS_INT(idxVal) || !g_aot_string_arena) return VM_INT(0);
  int idx = idx_doyur(AS_INT(idxVal));
  if (idx < 0 || idx >= g_arena_checkpoint_top) return VM_INT(0);
  aot_arena_rewind_to(idx);
  // Drop any *nested* checkpoints (idx+1..top) — those scopes have
  // just been wiped — but KEEP the one we restored to so the caller
  // can roll back to it again. Wings/Router relies on this: a single
  // top-of-listen() `arena_save` is restored after every request.
  g_arena_checkpoint_top = idx + 1;
  return VM_INT(0);
}

// arena_drop(handle): like arena_restore, but RELEASES the checkpoint (and any
// nested above it) instead of keeping it. The scope-exit counterpart of
// arena_save — a function that does `wm = arena_save(); ...; arena_drop(wm)` is
// balanced, so the 32-slot checkpoint stack does NOT grow when that function is
// called repeatedly in the same thread. Wings pool workers (one serve call per
// connection) and the evented loop (one per request) need this: with plain
// arena_restore the stack exhausted after 32 calls, after which every
// arena_save returned -1 and every arena_restore no-op'd → the per-request
// arena/region stopped being reclaimed → unbounded leak under connection churn.
VMValue aot_arena_drop(VMValue idxVal) {
  if (!IS_INT(idxVal) || !g_aot_string_arena) return VM_INT(0);
  int idx = idx_doyur(AS_INT(idxVal));
  if (idx < 0 || idx >= g_arena_checkpoint_top) return VM_INT(0);
  aot_arena_rewind_to(idx);
  g_arena_checkpoint_top = idx; // release this checkpoint, not just rewind it
  return VM_INT(0);
}

// ---------------------------------------------------------------------------
// GECICI ANAHTAR IFADESI ICIN ARENA ISARETI (codegen'in ic yardimcisi,
// 2026-10-01). `m["k" + toString(i)]` her degerlendirmede anahtar dizgisini
// arenaya ayiriyor ve arena bu dizgiyi HICBIR ZAMAN geri almiyordu: 1M
// aramalik bir dongu 64 MB birikti (benchmarks/fair hashmap). Codegen yalniz
// SAF anahtar ifadesinde (literal, degisken, aritmetik, birlestirme,
// toString — kullanici cagrisi, atama, dizi erisimi YOK; bkz.
// llvm_backend.cpp key_expr_is_pure) anahtardan ONCE isaret alir, erisimden
// SONRA geri birakir. Aradaki her ayirma yalniz o ifadenin ara/son
// dizgileri; hicbiri bir yere yazilmadi (saf ifade yazamaz), erisim de onlari
// tutmadi (cagiran yardimci bunu denetliyor: aot_get_element_tmpkey /
// aot_set_element_tmpkey).
//
// Checkpoint degil: g_region'a ve yigina dokunmuyor, yalniz arena ucunu
// geri cekiyor. Isaretten sonra yeni bloga gecildiyse aradaki bloklarin
// `used`'u sifirlanir — aot_arena_rewind_to ile ayni degismez (ucun
// sonrasindaki bloklar bos).
void *aot_arena_mark(long long *used_out) {
  if (!g_aot_string_arena) aot_arena_init();
  AOTArenaBlock *b = g_aot_string_arena ? g_aot_string_arena->current : nullptr;
  if (used_out) *used_out = b ? (long long)b->used : 0;
  return b;
}

void aot_arena_release(void *blk, long long used_ll) {
  AOTArena *a = g_aot_string_arena;
  AOTArenaBlock *b = (AOTArenaBlock *)blk;
  if (!a || !b || used_ll < 0) return;
  size_t used = (size_t)used_ll;
  if (used > b->used) return;
  // Aradaki yazma turu sabitlediyse (tur_sabitle) nokta isareti ileri alindi:
  // ucu onun altina cekme.
  if (g_arena_checkpoint_top > 0) {
    const AOTArenaCheckpoint &cp = g_arena_checkpoints[g_arena_checkpoint_top - 1];
    if (cp.block == b && used < cp.used) used = cp.used;
    else if (cp.block != b && cp.block == a->current) return;
  }
  if (b != a->current) {
    // Once b'nin ucun ONUNDE oldugunu dogrula, sonra sifirla (olmamali, ama
    // yarim sifirlanmis bir zincir birakmaktansa hic dokunmamak).
    AOTArenaBlock *x = b->next;
    while (x && x != a->current) x = x->next;
    if (!x) return;
    for (x = b->next; x; x = x->next) {
      x->used = 0;
      if (x == a->current) break;
    }
  }
  b->used = used;
  a->current = b;
}

// Free all arena memory
void aot_arena_destroy(void) {
  if (!g_aot_string_arena)
    return;

  AOTArenaBlock *block = g_aot_string_arena->head;
  while (block) {
    AOTArenaBlock *next = block->next;
    free(block->memory);
    free(block);
    block = next;
  }
  free(g_aot_string_arena);
  g_aot_string_arena = nullptr;
}

// ============================================================
// FAST STRING ALLOCATION using AOT Arena
// ============================================================

// Helper for AOT string allocation (no GC) - NOW USES ARENA
static inline ObjString *aot_dizgi_yeri(int length) {  // metni cagiran yazar
  // Single arena allocation for struct + chars together (cache friendly)
  ObjString *str = (ObjString *)aot_arena_alloc(sizeof(ObjString) + (size_t)length + 1);
  if (!str)
    return nullptr;
  str->obj.type = OBJ_STRING;
  str->obj.arena_allocated = 1; // Mark as arena allocated
  str->obj.ref_count = 1;
  str->obj.is_moved = 0;
  str->length = length;
  str->hash = 0;  // Lazy hash - compute only when needed
  str->chars[length] = '\0';
  return str;
}
ObjString *aot_allocate_string(const char *chars, int length) {
  if (__builtin_expect(length < 0, 0)) length = dizgi_boy_hatasi();
  ObjString *str = aot_dizgi_yeri(length);
  if (str) memcpy(str->chars, chars, (size_t)length);
  return str;
}

// string_pin(s) -> str
//
// Copies an arena-allocated string into permanent (malloc'd) storage
// and returns a new ObjString whose lifetime is the process. Used by
// the wings response cache: the cached wire bytes must outlive the
// per-request arena (which is reset via `arena_restore` after every
// `socket_send`) — without pinning, the next request's allocations
// stomp the cache's char buffer and subsequent reads return garbage.
//
// The malloc-based ObjString is marked `arena_allocated = 0`, so any
// future GC pass (if/when AOT gains one) skips it; today it leaks for
// the process lifetime, which is bounded by `unique_cached_routes ×
// response_size` and intentional.
VMValue aot_string_pin(VMValue strVal) {
  if (!IS_STRING(strVal)) return strVal;
  ObjString *src = AS_STRING(strVal);

  // Single contiguous malloc: ObjString header + char payload + NUL.
  ObjString *pinned = (ObjString *)malloc(sizeof(ObjString) + src->length + 1);
  if (!pinned) return strVal; // OOM — fall back to arena string

  pinned->obj.type = OBJ_STRING;
  pinned->obj.arena_allocated = 0; // permanent — not part of arena
  pinned->obj.ref_count = 1;
  pinned->obj.is_moved = 0;
  pinned->length = src->length;
  memcpy(pinned->chars, src->chars, src->length);
  pinned->chars[src->length] = '\0';
  pinned->hash = 0;

  return VM_OBJ((Obj *)pinned);
}

// Wrapper for AOT string literals (matches vm_alloc_string signature)
ObjString *vm_alloc_string_aot(void *vm, const char *chars, int length) {
  return aot_allocate_string(chars, length);
}

// ---- YEREL EKLENTI ABI'si (K303, 2026-10-02) --------------------------------
//
// Derleyici bir eklenti fonksiyonunu dogrudan C sembolu olarak cagiriyor
// (llvm_backend.cpp emit_ext_call). `str` parametresi kopyasiz gecer:
// karakterler nesnenin icinde, bu ofsette — codegen ayni sayiyi gomuyor.
static_assert(offsetof(ObjString, chars) == TULPAR_OBJSTRING_CHARS_OFFSET,
              "ObjString::chars ofseti obj_layout.h ile ayni olmali (eklenti str argumani)");

// `str` donusu: C'nin dondurdugu dizgi HEMEN kopyalanir (C tamponu statik
// olabilir, bir sonraki cagrida degisir). NULL -> "".
extern "C" Obj *aot_ext_cstr_to_obj(const char *s) {
  if (!s) s = "";
  return (Obj *)vm_alloc_string_aot(nullptr, s, (int)strlen(s));
}

// Eklentinin TULPAR'I geri cagirmasi icin DUZ C yuzu — VMValue/ObjString
// gormeden. Bir eklenti (ornegin betik kancasi cagiran bir motor) Tulpar
// fonksiyonunu YUKLEMEDE bir kez adiyla cozer, sonra isaretciyle cagirir.
// Bildirimleri tests/yerel_eklenti/ornek_eklenti.c'de ve
// docs/mindmap/Eklentiler.md'de; tulpar_ext.h yok bilerek: iki satirlik
// sozlesme icin kurulan ikinci bir baslik dosyasi, surumu kayan ikinci bir
// hakikat kaynagi olurdu.
//
// tulpar_ext_func_lookup: aot_func_lookup ile ayni (cagri onbellegi, sonra
// kutulu `t_<ad>`; ayirma yok). Bulunamazsa NULL, *arity -1.
extern "C" void *tulpar_ext_func_lookup(const char *name, int *arity) {
  return aot_func_lookup(name, arity);
}

// Cozulmus fonksiyonu SAYISAL argumanlarla cagir: her arguman Tulpar'a float
// olarak gider (tipli `int` parametresi kendi prologunda cevirir). call() ile
// AYNI dagitim: tam `arity` arguman, eksikler VOID, fazlasi duser (arity -1:
// argc'ye guvenilir). Donus: 1 cagrildi, 0 cagrilmadi (fn NULL ya da tavan
// asildi). Sonuc atilir — olay kancasinin sicak yolu; imza bilerek
// `int (*)(void *, int, const double *, int)`: bir gomen bunu ARADA katman
// olmadan kendi geri cagri tablosuna koyabilir (tulpar-engine TengScriptVm
// .invoke). Arada bir sarmalayici, olculdu (2026-10-02, Ryzen 7 9800X3D,
// 200 bos kanca), kanca basina ~1.5 ns ekliyordu.
// Tek gecis: tam `n` yuva (eksik VOID) dogrudan kurulur. Olay kancalarinin
// tipik aritesi (0..4) SATIR ICI cagrilir; ustu paylasilan dagitima
// (boxed_call.hpp) gider. Neden ayri kollar: derleyici tulpar_boxed_call'i
// (33 kol) bir yardimciya disari aliyor ve kanca basina iki fazladan cagri
// katmani olusuyordu — olculdu (2026-10-02, Ryzen 7 9800X3D, tulpar-engine
// tools/kanca_olcumu.py, 200 bos kanca): katmanli 6.4-7.7 ns, tek
// fonksiyonda motorun eski uretilmis baglamasi 5.2-5.8 ns.
__attribute__((always_inline)) static inline VMValue tulpar_ext_invoke_f64(void *fn, int arity,
                                                                          const double *args,
                                                                          int argc) {
  const int n = arity >= 0 ? arity : argc;
  VMValue a[TULPAR_CALL_MAX_ARGS];
  for (int i = 0; i < n; i++) a[i] = i < argc ? VM_FLOAT(args[i]) : VM_VOID();
  VMValue r = VM_VOID();
  typedef VMValue *P;
  switch (n) {
  case 0: ((void (*)(P))fn)(&r); break;
  case 1: ((void (*)(P, P))fn)(&r, &a[0]); break;
  case 2: ((void (*)(P, P, P))fn)(&r, &a[0], &a[1]); break;
  case 3: ((void (*)(P, P, P, P))fn)(&r, &a[0], &a[1], &a[2]); break;
  case 4: ((void (*)(P, P, P, P, P))fn)(&r, &a[0], &a[1], &a[2], &a[3]); break;
  default: tulpar_boxed_call(fn, &r, a, n); break;
  }
  return r;
}
// ---- Ext siniri: throw C yigin cercevelerinin UZERINDEN atlamaz (RFC C2,
// 2026-11-26). Eskiden C'den cagrilan bir Tulpar fonksiyonu icindeki throw,
// disarida bir Tulpar `try`'i varsa oraya longjmp yapiyordu: aradaki C
// cerceveleri hic bitmiyordu (kilidi birakma, sayaci geri alma, free — hepsi
// atlaniyordu; tests/yerel_eklenti.sh'te olculdu). Simdi:
//   * disarida yakalayici YOKSA (eh derinligi 0) hicbir sey degismez ve ek
//     maliyet yok: yakalanmayan throw eskisi gibi mesaj + exit(1) — longjmp
//     yok, C cercevesi atlanmaz, surec biter;
//   * VARSA sinirda bir try cercevesi kurulur. Throw orada yakalanir, istisna
//     kaliciya kopyalanir (@frame kalibi), C'ye hata kodu doner
//     (tulpar_ext_call_f64 -> -1, tulpar_ext_eval_f64 -> 0.0 +
//     tulpar_ext_threw() == 1) ve C fonksiyonu Tulpar'a dondugu anda codegen
//     istisnayi YENIDEN FIRLATIR (aot_ext_rethrow_pending). Bekleyen istisna
//     varken gelen yeni bir throw ilki kazanir.
// tulpar_ext_pending_any: bekleyen istisnasi olan iplik sayisi (surec geneli).
// Her ext cagrisindan sonra codegen yalniz bunu okur — sicak yolda bir yukleme
// ve dallanma; sifir degilse aot_ext_rethrow_pending kendi ipligine bakar.
extern "C" {
int tulpar_ext_pending_any = 0;
}
static thread_local bool g_ext_has_pending = false;
static thread_local VMValue g_ext_pending;
static thread_local int g_ext_last_threw = 0;

static int aot_eh_depth(void); // istisna bolumunde tanimli

// Runtime'in KENDI try cerceveleri (ext siniri) icin setjmp. Windows x64'te
// MinGW'nin `setjmp` makrosu `_setjmp(buf, __builtin_frame_address(0))`
// demek: NULL olmayan cerceve eslesen longjmp'i SEH GERI SARMASINA
// (RtlUnwindEx) ceviriyor ve o yuruyus bir `call()` / kutulu cagri
// cercevesini gecen throw'da cokuyordu (kodgendeki AST_TRY_CATCH notu,
// errors.test.tpr). Kodgen bu yuzden `_setjmpex(buf, NULL)` cagiriyor;
// runtime ayni anlambilimi kullanmazsa ayni yigindaki iki tur cerceve
// farkli longjmp yolundan doner. POSIX'te duz setjmp.
#if defined(_WIN32) && defined(__x86_64__)
#define TULPAR_RT_SETJMP(b) _setjmp((b), nullptr)
#else
#define TULPAR_RT_SETJMP(b) setjmp(b)
#endif
jmp_buf *aot_try_push(void);
void aot_try_pop(void);
VMValue aot_get_exception(void);

// YAVAS YOL — yalniz disarida bir Tulpar try'i varken (eh derinligi > 0).
// setjmp iceren fonksiyon satir ici acilamaz; o yuzden ayri ve noinline:
// try disindaki sicak yol (olay kancalari) bu cagriyi ve setjmp'i hic odemez.
// Olculdu (2026-11-26, Ryzen 7 9800X3D, bos kanca, 10M cagri): eski 2.15 ns;
// tek fonksiyonda korumali 3.70 ns idi (setjmp'li yardimci her cagrida
// cagriliyordu); bu ayrimla try disi eskiyle ayni, try ici ~+3 ns.
// 1 = cagrildi (sonuc *out'ta), -1 = throw sinirda yakalandi.
__attribute__((noinline)) static int tulpar_ext_guarded_slow(void *fn, int arity,
                                                            const double *args,
                                                            int argc, VMValue *out) {
  jmp_buf *jb = aot_try_push();
  if (!jb) { // try yigini dolu (mesaj basildi): korumasiz eski yol
    *out = tulpar_ext_invoke_f64(fn, arity, args, argc);
    return 1;
  }
  volatile int saved_top = g_arena_checkpoint_top;
  if (TULPAR_RT_SETJMP(*jb) == 0) {
    VMValue r = tulpar_ext_invoke_f64(fn, arity, args, argc);
    aot_try_pop();
    *out = r;
    return 1;
  }
  // aot_throw cerceveyi zaten dusurdu. Geri cagrinin icinde kapatilmadan
  // kalan checkpoint yuvalari birakilir (bellek dis checkpoint'le geri sarilir).
  if (g_arena_checkpoint_top > saved_top) g_arena_checkpoint_top = saved_top;
  VMValue ex = aot_persist(aot_get_exception());
  if (!g_ext_has_pending) {
    g_ext_pending = ex;
    g_ext_has_pending = true;
    __atomic_add_fetch(&tulpar_ext_pending_any, 1, __ATOMIC_RELAXED);
  }
  g_ext_last_threw = 1;
  *out = VM_VOID();
  return -1;
}

// Donus: 1 cagrildi, 0 cagrilmadi (fn NULL ya da tavan asildi), -1 Tulpar
// fonksiyonu throw etti (istisna C fonksiyonu Tulpar'a donunce yeniden
// firlatilir; C temizligini yapip donmeli).
extern "C" int tulpar_ext_call_f64(void *fn, int arity, const double *args, int argc) {
  if (!fn) return 0;
  if (argc < 0 || !args) argc = 0;
  if (argc > TULPAR_CALL_MAX_ARGS || arity > TULPAR_CALL_MAX_ARGS) return 0;
  if (__builtin_expect(aot_eh_depth() != 0, 0)) {
    VMValue r;
    return tulpar_ext_guarded_slow(fn, arity, args, argc, &r);
  }
  (void)tulpar_ext_invoke_f64(fn, arity, args, argc);
  return 1;
}

// tulpar_ext_call_f64'un SONUCLU esi: donus sayi/bool ise double olarak
// (bool 1/0), degilse — ya da cagrilamadiysa, ya da throw ettiyse — 0.
// Throw'u ayirt etmek icin hemen ardindan tulpar_ext_threw().
extern "C" double tulpar_ext_eval_f64(void *fn, int arity, const double *args, int argc) {
  if (__builtin_expect(g_ext_last_threw, 0)) g_ext_last_threw = 0;
  if (!fn) return 0.0;
  if (argc < 0 || !args) argc = 0;
  if (argc > TULPAR_CALL_MAX_ARGS || arity > TULPAR_CALL_MAX_ARGS) return 0.0;
  VMValue r;
  if (__builtin_expect(aot_eh_depth() != 0, 0)) {
    if (tulpar_ext_guarded_slow(fn, arity, args, argc, &r) < 0) return 0.0;
  } else {
    r = tulpar_ext_invoke_f64(fn, arity, args, argc);
  }
  if (IS_INT(r)) return (double)AS_INT(r);
  if (IS_FLOAT(r)) return AS_FLOAT(r);
  if (IS_BOOL(r)) return AS_BOOL(r) ? 1.0 : 0.0;
  return 0.0;
}

// GERI CAGRI TRAMPOLINI (2026-11-26, FFI `fn(...)` parametresi). Derleyicinin
// urettigi C-ABI trampolini C argumanlarini VMValue'ya cevirip buradan
// Tulpar fonksiyonunu cagirir. tulpar_ext_eval_f64'ten farki: argumanlar ve
// sonuc VMValue — 64-bit isaretci/tamsayi double'a sigmaz (2^53 ustu:
// arm64 etiketli isaretciler), dizgi de gecebilir. Throw ayni C2 kurali:
// disarida try varsa sinirda yakalanir, *out VOID, dis ext cagrisi donunce
// yeniden firlatilir; yoksa eskisi gibi mesaj + exit(1).
static inline VMValue tulpar_ext_invoke_v(void *fn, int arity, const VMValue *args, int argc) {
  const int n = arity >= 0 ? arity : argc;
  VMValue a[TULPAR_CALL_MAX_ARGS];
  for (int i = 0; i < n; i++) a[i] = i < argc ? args[i] : VM_VOID();
  VMValue r = VM_VOID();
  tulpar_boxed_call(fn, &r, a, n);
  return r;
}
__attribute__((noinline)) static void tulpar_ext_cb_guarded(void *fn, int arity,
                                                           const VMValue *args, int argc,
                                                           VMValue *out) {
  jmp_buf *jb = aot_try_push();
  if (!jb) { *out = tulpar_ext_invoke_v(fn, arity, args, argc); return; }
  volatile int saved_top = g_arena_checkpoint_top;
  if (TULPAR_RT_SETJMP(*jb) == 0) {
    VMValue r = tulpar_ext_invoke_v(fn, arity, args, argc);
    aot_try_pop();
    *out = r;
    return;
  }
  if (g_arena_checkpoint_top > saved_top) g_arena_checkpoint_top = saved_top;
  VMValue ex = aot_persist(aot_get_exception());
  if (!g_ext_has_pending) {
    g_ext_pending = ex;
    g_ext_has_pending = true;
    __atomic_add_fetch(&tulpar_ext_pending_any, 1, __ATOMIC_RELAXED);
  }
  g_ext_last_threw = 1;
  *out = VM_VOID();
}
extern "C" void tulpar_ext_cb_call(void *fn, int arity, const VMValue *args, int argc,
                                   VMValue *out) {
  *out = VM_VOID();
  if (!fn || argc < 0 || argc > TULPAR_CALL_MAX_ARGS || arity > TULPAR_CALL_MAX_ARGS) return;
  if (__builtin_expect(aot_eh_depth() != 0, 0)) {
    tulpar_ext_cb_guarded(fn, arity, args, argc, out);
    return;
  }
  *out = tulpar_ext_invoke_v(fn, arity, args, argc);
}

// Bu iplikte son tulpar_ext_eval_f64 throw ile mi bitti (eval'in 0.0'i
// "sonuc 0" ile "throw" arasinda ayrim yapamaz). tulpar_ext_call_f64 bunu
// donus degeriyle (-1) zaten soyler ve bayragi sifirlamaz — sicak yoldan bir
// TLS yazmasi daha cikmasin diye.
extern "C" int tulpar_ext_threw(void) { return g_ext_last_threw; }

// DİZGİ SABİTİNİ BİR KEZ AYIR (interning).
//
// Eskiden her `AST_STRING_LITERAL` DEĞERLENDİRMESİ yeni bir ObjString
// ayırıyordu — arena'dan, yani GEÇİCİ işaretli. Sonucu ölçüldü
// (2026-09-03): kalıcı bir diziye sabit bir literal push etmek **34.8 ns**
// sürüyordu, bir tamsayı push etmek 4.5 ns. Aradaki ~30 ns iki yerden
// geliyordu: her turda yeni ayırma, ve yazma bariyerinin (wb_persist_escape)
// geçici olduğu için her birini KALICIYA DERİN KOPYALAMASI. Bir derleme
// zamanı sabiti için ikisi de gereksiz iş.
//
// Burada ayrılan dizgi KALICI (arena değil, malloc): `obj_is_transient`
// false döner, yani bariyer erken çıkar ve kopya hiç yapılmaz. Dizgiler
// DEĞİŞMEZ (kaynakta ObjString::chars'ı yerinde yazan tek bir yer yok),
// dolayısıyla paylaşmak gözlemlenebilir bir fark yaratmıyor.
//
// ÖMÜR: bilerek ölümsüz. Sayı derleme zamanında sınırlı (kaynaktaki farklı
// literal sayısı) ve program boyunca yaşamaları gerekiyor. ref_count sentinel
// bir değerle başlıyor: AOT yolu bugün `arc_release`i HİÇ çağırmıyor
// (ölçüldü: llvm_backend.cpp ve runtime_bindings.cpp'de sıfır çağrı), ama
// ileride biri çağırırsa sayaç sıfıra inip serbest bırakılmasın diye.
// DUZEN KILIDI. AOT codegen dizi erisimini SATIR ICI GEP ile yapiyor ve
// asagidaki ofsetleri sabit olarak gomuyor (llvm_types.cpp, obj_array_type).
// Bir alan eklenir/sirasi degisirse bu static_assert'ler derlemeyi KIRAR —
// alternatifi, uretilen kodun sessizce yanlis adrese yazmasiydi.
static_assert(sizeof(VMValue) == 16, "VMValue 16 bayt olmali (codegen varsayimi)");
static_assert(offsetof(VMValue, as) == 8, "VMValue::as @8 olmali");
// Obj BASLIGI (2026-10-02): her hedefte 8 bayt, tur tek bayt @0. Codegen
// (llvm_types.cpp) ayni sayilari src/vm/obj_layout.h'den okuyor — basligi
// `{ i8 type, [7 x i8] }` diye modelleyip tur sinavlarinda i8 yukluyor.
// Iki taraf ayni basligi okudugu icin biri degisip oteki kalamaz: sayi ile
// struct ayrisirsa ASAGIDAKI kilit derlemeyi kirar.
static_assert(sizeof(Obj) == TULPAR_OBJ_HEADER_SIZE, "Obj basligi boyu (obj_layout.h)");
static_assert(offsetof(Obj, is_moved) == TULPAR_OBJ_IS_MOVED_OFFSET, "Obj::is_moved ofseti (obj_layout.h)");
static_assert(sizeof(((Obj *)nullptr)->type) == TULPAR_OBJ_TYPE_SIZE,
              "Obj::type genisligi (obj_layout.h; codegen bu genislikte yukler)");
static_assert(offsetof(Obj, ref_count) == 4, "Obj::ref_count @4");
// Basligin ardindaki ofsetler ISARETCI BOYUTUNA bagli; kilit iki duzeni de
// ayri ayri sabitler. Tek bir 64-bit iddiasi yazmak web runtime derlemesini
// KIRIYORDU (ve wasm/dist tazelenemiyordu).
#if UINTPTR_MAX > 0xFFFFFFFFu
static_assert(sizeof(ObjArray) == 40, "ObjArray 40 bayt olmali (codegen varsayimi, 64-bit)");
static_assert(offsetof(ObjArray, count) == 8, "ObjArray::count @8 olmali");
static_assert(offsetof(ObjArray, capacity) == 12, "ObjArray::capacity @12 olmali");
static_assert(offsetof(ObjArray, items_) == 16, "ObjArray::items_ @16 olmali");
static_assert(offsetof(ObjArray, idata) == 24, "ObjArray::idata @24 olmali");
static_assert(offsetof(ObjArray, elem_bits) == 32, "ObjArray::elem_bits @32 olmali");
#else
static_assert(sizeof(ObjArray) == 28, "ObjArray 28 bayt olmali (codegen varsayimi, 32-bit)");
static_assert(offsetof(ObjArray, count) == 8, "ObjArray::count @8 olmali (32-bit)");
static_assert(offsetof(ObjArray, capacity) == 12, "ObjArray::capacity @12 olmali (32-bit)");
static_assert(offsetof(ObjArray, items_) == 16, "ObjArray::items_ @16 olmali (32-bit)");
static_assert(offsetof(ObjArray, idata) == 20, "ObjArray::idata @20 olmali (32-bit)");
static_assert(offsetof(ObjArray, elem_bits) == 24, "ObjArray::elem_bits @24 olmali (32-bit)");
#endif
// Yakalanan struct'in alanlarina codegen dogrudan erisir (llvm_backend.cpp
// emit_obj_struct_fields_ptr).
#if UINTPTR_MAX > 0xFFFFFFFFu
static_assert(offsetof(ObjStruct, fields) == 24, "ObjStruct::fields @24 olmali");
#else
static_assert(offsetof(ObjStruct, fields) == 16, "ObjStruct::fields @16 olmali (32-bit)");
#endif
// Codegen ayni sabiti kullanir (llvm_backend.cpp kArrElemF64).
static_assert(ARR_ELEM_F64 == -64, "ARR_ELEM_F64 codegen'deki kArrElemF64 ile ayni olmali");
static_assert(ARR_ELEM_STR == -8, "ARR_ELEM_STR codegen'deki kArrElemStr ile ayni olmali");
static_assert(ARR_ELEM_BOOL == -1, "ARR_ELEM_BOOL codegen'deki kArrElemBool ile ayni olmali");
static_assert(sizeof(double) == sizeof(long long), "double depo idata yuvasina sigmali");
// P1.1 tipli struct dizisi: eleman erisimi SATIR ICI (llvm_backend.cpp
// sarr_elem_ptr) — `count` ve `data` alanlarini GEP ile okuyor. Ayni
// gerekce, ayni iki duzen.
#if UINTPTR_MAX > 0xFFFFFFFFu
static_assert(sizeof(ObjStructArray) == 56, "ObjStructArray 56 bayt olmali (codegen varsayimi, 64-bit)");
static_assert(offsetof(ObjStructArray, type_name) == 8, "ObjStructArray::type_name @8 olmali");
static_assert(offsetof(ObjStructArray, field_count) == 32, "ObjStructArray::field_count @32 olmali");
static_assert(offsetof(ObjStructArray, count) == 36, "ObjStructArray::count @36 olmali");
static_assert(offsetof(ObjStructArray, capacity) == 40, "ObjStructArray::capacity @40 olmali");
static_assert(offsetof(ObjStructArray, elem_size) == 44, "ObjStructArray::elem_size @44 olmali (dolgu boslugu)");
static_assert(offsetof(ObjStructArray, data) == 48, "ObjStructArray::data @48 olmali");
#else
static_assert(sizeof(ObjStructArray) == 40, "ObjStructArray 40 bayt olmali (codegen varsayimi, 32-bit)");
static_assert(offsetof(ObjStructArray, type_name) == 8, "ObjStructArray::type_name @8 olmali (32-bit)");
static_assert(offsetof(ObjStructArray, field_count) == 20, "ObjStructArray::field_count @20 olmali (32-bit)");
static_assert(offsetof(ObjStructArray, count) == 24, "ObjStructArray::count @24 olmali (32-bit)");
static_assert(offsetof(ObjStructArray, capacity) == 28, "ObjStructArray::capacity @28 olmali (32-bit)");
static_assert(offsetof(ObjStructArray, elem_size) == 32, "ObjStructArray::elem_size @32 olmali (32-bit)");
static_assert(offsetof(ObjStructArray, data) == 36, "ObjStructArray::data @36 olmali (32-bit)");
#endif

// ---- Struct dizisi eleman erisimi (K037/K035, 2026-09-29) ------------------
// Eleman BAYT adimi ve alan cozumu. elem_size 0: eski yerlesim (field_count
// adet 8 baytlik yuva, kodlar 0/1/2). elem_size > 0: C yerlesimi, tip tablosu
// kodlar + ofsetler (bkz. vm.hpp ObjStructArray). Elemani okuyan HER yer
// buradan gecsin — yeni bir okuyucu 8 bayt varsayarsa f32 dizide cop okur.
static inline size_t sarr_esz(const ObjStructArray *a) {
  return a->elem_size > 0 ? (size_t)a->elem_size : (size_t)a->field_count * sizeof(int64_t);
}
static inline char *sarr_elem_at(const ObjStructArray *a, long long i) {
  return (char *)a->data + (size_t)i * sarr_esz(a);
}
static VMValue sarr_field_value(const ObjStructArray *a, const char *e, int f) {
  const int code = a->field_types ? a->field_types[f] : 0;
  const size_t off = (a->elem_size > 0 && a->field_types)
                         ? (size_t)a->field_types[a->field_count + f]
                         : (size_t)f * sizeof(int64_t);
  const char *p = e + off;
  switch (code) {
  case 1: { double d; memcpy(&d, p, sizeof d); return VM_FLOAT(d); }
  case 2: { int64_t v; memcpy(&v, p, sizeof v); return VM_BOOL(v != 0); }
  case 3: { float x; memcpy(&x, p, sizeof x); return VM_FLOAT((double)x); }
  case 4: { int32_t v; memcpy(&v, p, sizeof v); return VM_INT((long long)v); }
  case 5: { uint8_t v; memcpy(&v, p, sizeof v); return VM_BOOL(v != 0); }   // @repr(C) bool (K036)
  default: { int64_t v; memcpy(&v, p, sizeof v); return VM_INT((long long)v); }
  }
}
static_assert((int)OBJ_STRUCT_ARRAY == 7, "OBJ_STRUCT_ARRAY = 7 olmali (codegen varsayimi)");
static_assert((int)OBJ_DILIM == 8, "OBJ_DILIM = 8 olmali (codegen kObjDilim)");
// Kalipli nesne: codegen (obj_object_type + [0 x VMValue]) ayni ofsetleri kurar.
#if UINTPTR_MAX > 0xFFFFFFFFu
static_assert(sizeof(ObjObject) == 40 && offsetof(ObjObject, count) == 8 &&
                  offsetof(ObjObject, keys) == 16 && offsetof(ObjObject, values) == 24 &&
                  offsetof(NesneKalip, d) == 40,
              "ObjObject / NesneKalip yerlesimi (codegen varsayimi, 64-bit)");
#else
static_assert(sizeof(ObjObject) == 28 && offsetof(ObjObject, count) == 8 &&
                  offsetof(ObjObject, keys) == 16 && offsetof(ObjObject, values) == 20 &&
                  offsetof(NesneKalip, d) == 32,
              "ObjObject / NesneKalip yerlesimi (codegen varsayimi, 32-bit)");
#endif
static_assert((int)OBJ_OBJECT == 2 && (int)OBJ_STRING == 0, "codegen varsayimi");
static_assert(offsetof(ObjDilim, count) == 8, "ObjDilim::count @8 olmali (codegen varsayimi)");
static_assert(offsetof(Obj, type) == 0, "Obj::type @0 olmali");
static_assert((int)VM_VAL_INT == 0 && (int)VM_VAL_OBJ == 4,
              "VMValueType sirasi codegen ile uyusmali");
static_assert((int)OBJ_ARRAY == 1, "OBJ_ARRAY = 1 olmali (codegen varsayimi)");

// Kutulanmamis diziyi kutulu bicime cevirir (bkz. vm.hpp'deki ObjArray notu).
//
// Genel amacli her yol `arr_items()` uzerinden geciyor ve o da gerekiyorsa
// burayi cagiriyor: yani bir dizi, kutulanmamis hizli yolun disinda ilk kez
// kullanildigi anda bir kez cevriliyor ve oyle kaliyor. Yavaslamiyor, cunku
// cevrim eleman basina tek bir yazma ve yalniz BIR KEZ oluyor.
// ESZAMANLILIK: bu cevrim bir OKUMA yolundan tetikleniyor (`arr_items`), yani
// ayni diziyi "yalnizca okuyan" iki thread ayni anda BURAYA girebilir. Once
// oyle oluyordu ve program cokuyordu: 8 thread paylasilan bir int[]'i okurken
// "gecersiz hedef veya indeks". Iki hata birdeydi — (1) iki thread ayni anda
// cevirip birbirinin isaretcilerini eziyordu, (2) `free(a->idata)` sirasinda
// baska bir thread hala `idata[i]` okuyordu (use-after-free).
//
// Duzeltme iki parcali:
//   (1) Cift denetimli kilit: yalniz BIR thread cevirir, otekiler kilidi alip
//       isin bittigini gorup doner. Hizli yol (arr_items'taki `a->idata`
//       kontrolu) kilitsiz kalir — cevrim dizi omrunde en fazla bir kez olur.
//   (2) `idata` SERBEST BIRAKILMIYOR. Cevrim aninda baska bir thread'in elinde
//       o isaretci olabilir; okudugu veri bayat degil (icerik ayni, yalniz
//       temsil degisti), yani okumasi DOGRU sonuc verir. Serbest biraksaydik
//       ayni okuma use-after-free olurdu. Bedeli: dizi omru boyunca eski
//       tampon duruyor. Bilerek: dogruluk > o bellek. (Zaten P14'e gore bu
//       runtime deger bellegini genel olarak geri kazanmiyor —
//       docs/mindmap/Memory.md.)
//
// Tek is parcacikli programlarda davranis aynidir; yalniz `free` gitti.
//
//
extern "C++" {
// ---- PAYLASILAN KAPLAR (2026-12-29, Tuzaklar 7ax) ---------------------------
// Kilitsiz veri yarisi programin MANTIGINI bozar ama BELLEGI bozamaz. Kurallar:
//   * YAZARLAR: isci thread calisirken baska bir thread'in gorebilecegi kabin
//     yapisini degistiren her islem (push, pop, remove_at, sort, json yazma,
//     depo donusumu) kabin kilidini alir (KapKilidi: dizide basliktaki bayt,
//     digerlerinde adrese gore 64 parca).
//   * OKUYUCULAR kilitsizdir. Bunun icin eski tampon BIRAKILMAZ (geometrik
//     buyume: toplam en cok 2 kat) ve yayin sirasi sabittir: once tampon, sonra
//     uzunluk; okuyan once uzunlugu okur. Paylasilan dizide 32 -> 64 bit
//     genisletme yok (dogrudan kutulu depo), yani eleman boyu tamponla degisir.
//   * KUTULU DEGER 16 bayt TEK komutla okunur/yazilir (deger_oku/deger_yaz):
//     etiket bir yazardan, isaretci otekinden gelemez.
// Isci yokken (aot_canli_isci == 0) tek ek bedel o sayacin okunmasi.
// Ayri onbellek satirlari: sayac her yazmada OKUNUR, kilitler yazilir; ayni
// satirda dursalardi her kilit alis obur cekirdeklerin sayacini duserdi.
extern "C" { alignas(128) int aot_canli_isci = 0; }  // kodgen de okur (isci_yok)
struct alignas(128) KapKilitYuvasi { std::mutex m; };
static KapKilitYuvasi g_kap_kilidi[64];
static inline bool isci_var() {
  return __builtin_expect(__atomic_load_n(&aot_canli_isci, __ATOMIC_ACQUIRE) != 0, 0);
}
// Tutulan kilit: aot_throw (longjmp) yikicilari kosturmaz, kilidi o birakir.
static thread_local std::mutex *g_tutulan_kilit = nullptr;
static thread_local uint8_t *g_tutulan_bayt = nullptr;
static bool kap_paylasimli_yavas(Obj *o);
// Paylasilan DIZININ kilidi kendi basliginda (KAP_ORTAK -> KAP_KILITLI): yazan
// zaten o onbellek satirini alir, ayri bir kilit satiri cekirdekler arasinda
// ikinci bir gidis gelisti. Kisa bekle, sonra cekirdegi birak.
static const uint8_t KAP_KILITLI = KAP_ORTAK + 1;
static void bayt_kilitle(uint8_t *p) {
  for (int tur = 0;; tur++) {
    uint8_t b = KAP_ORTAK;
    if (__atomic_compare_exchange_n(p, &b, KAP_KILITLI, true, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) break;
    if (tur < 64) {
#if defined(__x86_64__) || defined(__i386__)
      __builtin_ia32_pause();
#endif
    } else if (tur < 512) {
      std::this_thread::yield();
    } else {
      std::this_thread::sleep_for(std::chrono::microseconds(50));
    }
  }
  g_tutulan_bayt = p;
}
static void kap_kilidini_birak() {
  if (uint8_t *p = g_tutulan_bayt) {
    g_tutulan_bayt = nullptr;
    __atomic_store_n(p, (uint8_t)KAP_ORTAK, __ATOMIC_RELEASE);
  }
  if (std::mutex *m = g_tutulan_kilit) {
    g_tutulan_kilit = nullptr;
    m->unlock();
  }
}
struct KapKilidi {
  // Dizi: her kilitleyen ayni yolu secmeli, o yuzden isaret once konur ve bir
  // daha degismez; arena dizisi ile thread'in kendi dizisi parcali kilitte.
  explicit KapKilidi(ObjArray *a) {
    Obj *o = (Obj *)a;
    if (!o->arena_allocated && isci_var()) {
      if (__atomic_load_n(&o->is_moved, __ATOMIC_RELAXED) == 0) kap_paylasimli_yavas(o);
      if (__atomic_load_n(&o->is_moved, __ATOMIC_RELAXED) >= KAP_ORTAK) {
        bayt_kilitle(&o->is_moved);
        return;
      }
    }
    parcali(a);
  }
  explicit KapKilidi(const void *kap) { parcali(kap); }
  void parcali(const void *kap) {
    const uintptr_t x = (uintptr_t)kap >> 4;
    std::mutex *m = &g_kap_kilidi[(x ^ (x >> 6)) & 63].m;
    m->lock();
    g_tutulan_kilit = m;
  }
  ~KapKilidi() { kap_kilidini_birak(); }
  KapKilidi(const KapKilidi &) = delete;
};
TULPAR_NOINLINE static bool kap_paylasimli_yavas(Obj *o) {
  if (!o) return false;
  // Arena kabi: kendi arenamdaysa ve global'e kopyasiz gidemezse ozel.
  if (o->arena_allocated && (g_arena_isci || arena_derinligi(o) > 0) && arenamda(o)) return false;
  // NOKTA omurlu ya da iscinin kendi kabi.
  const bool ozel = g_region_set.count(o) || (g_arena_isci && obj_thread_owned(o));
  uint8_t bos = 0;
  if (!o->arena_allocated)  // baska thread de koyuyor / kilitliyor olabilir
    __atomic_compare_exchange_n(&o->is_moved, &bos, (uint8_t)(ozel ? KAP_OZEL : KAP_ORTAK), false,
                                __ATOMIC_RELAXED, __ATOMIC_RELAXED);
  return !ozel;
}
// TULPAR_KAP_KORUMA_SINAMA=kapat: sayac hep 0 (tests/yaris_bellek.sh pozitif kontrolu).
static void isci_say(int d) {
  static const bool kapali = [] {
    const char *e = getenv("TULPAR_KAP_KORUMA_SINAMA");
    return e && strcmp(e, "kapat") == 0;
  }();
  if (!kapali) __atomic_add_fetch(&aot_canli_isci, d, __ATOMIC_ACQ_REL);
}
// Baska bir thread bu kabi gorebilir mi? Iscinin kendi kaplari ve kontrol
// noktasindaki kaplar goremez (kopyalanarak cikarlar).
static inline bool kap_paylasimli(Obj *o) {
  if (!isci_var() || !o) return false;
  const uint8_t m = __atomic_load_n(&o->is_moved, __ATOMIC_RELAXED);
  return m != KAP_OZEL && (m >= KAP_ORTAK || kap_paylasimli_yavas(o));
}

static void degerleri_kopyala(VMValue *d, const VMValue *k, size_t n) {
  if (!isci_var()) { memcpy(d, k, sizeof(VMValue) * n); return; }
  for (size_t i = 0; i < n; i++) deger_yaz(d + i, deger_oku(k + i));
}
template <class T> static inline T yayin_oku(T *p) { return __atomic_load_n(p, __ATOMIC_ACQUIRE); }
template <class T, class V> static inline void yayinla(T *p, V v) {
  __atomic_store_n(p, (T)v, __ATOMIC_RELEASE);
}
// Nesnenin i. degeri (i, daha once okunan uzunluktan kucuk).
static inline VMValue nesne_deger(const ObjObject *o, int i) {
  return deger_oku(yayin_oku(&o->values) + i);
}
}  // extern "C++"

// Ham malloc tamponunu, sahibi olan dizi bir noktanin bolgesindeyse o nokta
// geri sarilinca birakilmak uzere kaydeder. Bolgesiz (kalici) dizide tampon
// surec sonuna kadar durur.
static void bolgeyle_birak(ObjArray *a, void *p, size_t nb) {
  if (g_arena_checkpoint_top < 1) return;
  const int dk = nesne_derinligi((Obj *)a);
  if (dk >= 1)
    g_region_ek.push_back(DerinEk{p, dk, (uint32_t)(nb > 0xFFFFFFFFu ? 0xFFFFFFFFu : nb), false});
}

static void arr_debox_kilitli(ObjArray *a) {
  if (!a->idata) return;   // baska bir thread cevirdi
  int n = a->count;
  int cap = a->capacity > n ? a->capacity : (n > 0 ? n : 1);
  VMValue *boxed = (VMValue *)malloc(sizeof(VMValue) * cap);
  if (!boxed) return;   // cevrilemedi: idata oldugu gibi kalir
  if (a->elem_bits == 32) {
    const int32_t *src = (const int32_t *)a->idata;
    for (int i = 0; i < n; i++) boxed[i] = VM_INT((long long)src[i]);
  } else if (a->elem_bits == ARR_ELEM_F64) {
    const double *src = (const double *)a->idata;
    for (int i = 0; i < n; i++) boxed[i] = VM_FLOAT(src[i]);
  } else if (a->elem_bits == ARR_ELEM_STR) {
    ObjString *const *src = (ObjString *const *)a->idata;
    for (int i = 0; i < n; i++) boxed[i] = VM_OBJ((Obj *)src[i]);
  } else if (a->elem_bits == ARR_ELEM_BOOL) {
    const uint8_t *src = (const uint8_t *)a->idata;
    for (int i = 0; i < n; i++) boxed[i] = VM_BOOL(src[i]);
  } else {
    for (int i = 0; i < n; i++) boxed[i] = VM_INT(a->idata[i]);
  }
  // Uzunlugu pop'tan once okumus olan okuyucu kuyruga bakabilir.
  if (isci_var())
    for (int i = n; i < cap; i++) boxed[i] = VM_INT(0);
  // items_ ONCE yayinlanir, idata SONRA temizlenir: hizli yolun `idata`yi hala
  // gordugu bir an varsa eski (gecerli, ayni icerikli) tampondan okur; tersi
  // sirada items_ henuz yokken idata null gorunup null dereference olurdu.
  yayinla(&a->items_, boxed);
  a->capacity = cap;   // kapasite KORUNUR: buyume kodu old_capacity'yi onceden okumus olabilir
  // NOT: eski tampon BURADA serbest birakilmiyor — yukaridaki nota bak. Dizi
  // bir kontrol noktasinin bolgesindeyse o nokta geri sarilirken birakilir
  // (2026-12-26: sayi dizileri artik kutusuz basladigi icin cevrim siklasti;
  // istek basina bir kucuk tampon sizmasin).
  if (!a->obj.arena_allocated) bolgeyle_birak(a, a->idata, (size_t)cap * arr_unboxed_esz(a));
  else bolgeyle_birak(a, boxed, sizeof(VMValue) * (size_t)cap);
  yayinla(&a->idata, nullptr);
}
void arr_debox(ObjArray *a) {
  if (!a || !a->idata) return;
  KapKilidi k(a);
  arr_debox_kilitli(a);
}

}  // extern "C" — sablon C ilintili olamaz
// YAZAN yoldan kutulama (push): cagiran diziyi zaten yeniden ayirabiliyor
// (realloc), yani eszamanli okuyucu sozlesme disi — eski tampon hemen
// birakilir. Arena dizisinin yeni tamponu da arenadan gelir (sizmaz).
extern "C" void aot_arr_widen(void *p);
static void __attribute__((noinline, cold)) dizi_boy_hatasi() {
  aot_runtime_error(tulpar::i18n::tr_en(
      "Calisma Zamani Hatasi: Dizi cok uzun (sinir 2147483647 eleman)",
      "Runtime Error: array is too long (limit 2147483647 elements)"));
}
static inline int kap_ikile(int c) {  // 2^30'dan sonra `c * 2` tasiyordu
  return c < 8 ? 8 : c > INT32_MAX / 2 ? INT32_MAX : c * 2;
}
static void __attribute__((noinline, cold)) dizi_bellek_hatasi() {
  aot_runtime_error(tulpar::i18n::tr_en("Calisma Zamani Hatasi: Dizi icin bellek yetmedi",
                             "Runtime Error: Out of memory growing an array"));
}
template <bool TAZE = false>
static inline void *arr_tampon_al(ObjArray *a, size_t nb) {
  if (!a->obj.arena_allocated) return havuz_al(nb);
  return TAZE ? aot_arena_alloc(nb) : kap_tamponu_al((Obj *)a, nb);
}
template <bool TAZE = false>
static bool arr_kutula_yazan(ObjArray *a) {
  const int n = a->count;
  // Kucuk dizide yer yetiyorsa YERINDE: `push(a, 1); push(a, "x")` gibi
  // karisik diziler ek ayirma yapmasin (kSayiIlkBayt bunun icin). Kopya
  // gecici uzerinden: iki bicim ayni bellekte ust uste biniyor.
  const size_t bayt = arr_unboxed_esz(a) * (size_t)a->capacity;
  if (n < 8 && bayt >= sizeof(VMValue) * (size_t)(n + 1)) {
    VMValue tmp[8];
    for (int i = 0; i < n; i++) tmp[i] = arr_unboxed_get(a, i);
    memcpy((void *)a->idata, tmp, sizeof(VMValue) * (size_t)n);
    a->items_ = (VMValue *)a->idata;
    a->idata = nullptr;
    a->capacity = (int)(bayt / sizeof(VMValue));
    return true;
  }
  int cap = a->capacity > n ? a->capacity : n + 1;
  // Bool deposunun ilk tamponu 64 eleman: karisik cikan kisa diziye 1 KB ayirma.
  if (a->elem_bits == ARR_ELEM_BOOL && cap > 2 * n + 2) cap = 2 * n + 2;
  VMValue *b = (VMValue *)arr_tampon_al<TAZE>(a, sizeof(VMValue) * (size_t)cap);
  if (!b) { dizi_bellek_hatasi(); return false; }
  for (int i = 0; i < n; i++) b[i] = arr_unboxed_get(a, i);
  if (!a->obj.arena_allocated) free(a->idata);
  a->items_ = b;
  a->idata = nullptr;
  a->capacity = cap;
  return true;
}

// SAYI DIZILERI KUTUSUZ BASLAR (2026-12-26). Eskiden yalniz `array_fill`
// kutusuz kuruyordu: `push` ya da `[5, 3]` ile kurulan int dizisi eleman
// basina 16 bayt tutuyor ve codegen'in hizli yollarinin hicbirine
// giremiyordu. Artik bos diziye ilk eklenen deger depoyu seciyor (int -> 32
// bit, sigmazsa 64; float -> double); turu uymayan ilk deger diziyi kutuya
// cevirir (eleman turleri korunur). TULPAR_NO_SAYI_DIZI=1: eski kutulu
// baslangic (A/B olcumu ve pozitif kontrol, tests/sayi_dizisi.sh).
static bool sayi_dizi_acik() {
  static const bool acik = [] {
    const char *e = getenv("TULPAR_NO_SAYI_DIZI");
    return !(e && *e && strcmp(e, "0") != 0);
  }();
  return acik;
}
// bool dizileri eleman basina 1 bayt (ARR_ELEM_BOOL, 2026-12-28).
// TULPAR_NO_BOOL_DIZI=1 eski kutulu bicime dondurur: calisma zamaninda depoyu,
// DERLERKEN satir ici yollari (llvm_backend.cpp bool_dizi_kod) kapatir.
static bool bool_dizi_acik() {
  static const bool acik = [] {
    const char *e = getenv("TULPAR_NO_BOOL_DIZI");
    return !(e && *e && strcmp(e, "0") != 0);
  }();
  return acik;
}
// Degerin kutusuz deposu; 0 = kutulu.
static inline int sayi_deposu(VMValue v) {
  if (IS_INT(v)) return (long long)(int32_t)AS_INT(v) == AS_INT(v) ? 32 : 64;
  if (IS_FLOAT(v)) return ARR_ELEM_F64;
  return IS_BOOL(v) && bool_dizi_acik() ? ARR_ELEM_BOOL : 0;
}

// Bos diziye ilk sayi: 18 int ya da 9 float'lik tampon (havuz sinifi).
static const size_t kSayiIlkBayt = 72;
static ObjString *tek_karakter_bos();  // olumsuz "" (asagida)
static inline bool depoya_uyar(int eb, VMValue v) {
  return eb == 32                ? IS_INT(v) && (long long)(int32_t)AS_INT(v) == AS_INT(v)
         : eb > 0                ? IS_INT(v)
         : eb == ARR_ELEM_F64    ? IS_FLOAT(v)
         : eb == ARR_ELEM_BOOL   ? IS_BOOL(v)
                                 : IS_STRING(v) && AS_OBJ(v);
}
static inline void depoya_yaz(void *d, int eb, long long i, VMValue v) {
  switch (eb) {
  case 32: __atomic_store_n((int32_t *)d + i, (int32_t)AS_INT(v), __ATOMIC_RELAXED); break;
  case ARR_ELEM_STR: yayinla((ObjString **)d + i, AS_STRING(v)); break;
  case ARR_ELEM_BOOL: __atomic_store_n((uint8_t *)d + i, (uint8_t)(AS_BOOL(v) != 0), __ATOMIC_RELAXED); break;
  default: __atomic_store_n((long long *)d + i, v.as.int_val, __ATOMIC_RELAXED); break;  // i64 / double biti
  }
}
// Paylasilan dizinin yeni tamponu (`cap` eleman): eskisi okuyucular icin durur.
// `kutula`: kutusuz depodan kutuluya. false: bellek yok (dizi degismedi).
static bool arr_tampon_yenile(ObjArray *a, int cap, bool kutula) {
  const int n = a->count;
  if (cap < n) cap = n;
  const size_t esz = a->idata && !kutula ? arr_unboxed_esz(a) : sizeof(VMValue);
  char *t = (char *)malloc(esz * (size_t)(cap > 0 ? cap : 1));
  if (!t) return false;
  // `n`den sonrasi da dolsun: uzunlugu pop'tan once okumus okuyucu bakabilir.
  if (esz == sizeof(VMValue) && (kutula || !a->idata)) {
    VMValue *y = (VMValue *)t;
    if (a->idata) for (int i = 0; i < n; i++) deger_yaz(y + i, arr_unboxed_get(a, i));
    else if (n > 0) degerleri_kopyala(y, a->items_, (size_t)n);
    for (int i = n; i < cap; i++) deger_yaz(y + i, VM_INT(0));
    yayinla(&a->items_, y);
    if (a->idata) yayinla(&a->idata, nullptr);
  } else {
    if (n > 0) memcpy(t, a->idata, esz * (size_t)n);
    memset(t + esz * (size_t)n, 0, esz * (size_t)(cap - n));
    if (a->elem_bits == ARR_ELEM_STR)
      for (int i = n; i < cap; i++) ((ObjString **)t)[i] = tek_karakter_bos();
    yayinla(&a->idata, (long long *)t);
  }
  a->capacity = cap;
  return true;
}
static void arr_ekle_paylasimli(ObjArray *a, VMValue item) {
  KapKilidi kilit(a);
  const int n = a->count;
  if (n == INT32_MAX) { dizi_boy_hatasi(); return; }
  if (!a->idata && !a->items_ && a->capacity == 0 && n == 0 && sayi_dizi_acik()) {
    if (const int eb = sayi_deposu(item)) {
      if (void *t = calloc(1, kSayiIlkBayt)) {
        a->elem_bits = eb;
        a->capacity = (int)(kSayiIlkBayt / arr_unboxed_esz_of(eb));
        yayinla(&a->idata, (long long *)t);
      }
    }
  }
  const bool kutula = a->idata && !depoya_uyar(a->elem_bits, item);
  if (n >= a->capacity || kutula) {
    const int cap = n >= a->capacity ? kap_ikile(a->capacity) : a->capacity;
    if (!arr_tampon_yenile(a, cap <= n ? n + 1 : cap, kutula)) { dizi_bellek_hatasi(); return; }
  }
  if (a->idata) depoya_yaz(a->idata, a->elem_bits, n, item);
  else deger_yaz(&a->items_[n], item);
  yayinla(&a->count, n + 1);
}
// 0: yazildi, 1: sinir disi, 2: bellek yok.
static int arr_yaz_paylasimli(ObjArray *a, int i, VMValue v) {
  KapKilidi kilit(a);
  if (i < 0 || i >= a->count) return 1;
  if (a->idata && depoya_uyar(a->elem_bits, v)) { depoya_yaz(a->idata, a->elem_bits, i, v); return 0; }
  if (a->idata && !arr_tampon_yenile(a, a->capacity, true)) return 2;
  deger_yaz(&a->items_[i], v);
  return 0;
}
// `i` < 0: son eleman (pop). false: bos / sinir disi.
static bool arr_cikar_paylasimli(ObjArray *a, long long i, VMValue *cikan) {
  KapKilidi kilit(a);
  const int n = a->count;
  if (i < 0) i = (long long)n - 1;
  if (i < 0 || i >= n) return false;
  *cikan = arr_get(a, i);
  if (i < n - 1) {
    if (!a->idata) {
      for (long long j = i; j < n - 1; j++) deger_yaz(&a->items_[j], deger_oku(&a->items_[j + 1]));
    } else {
      const size_t esz = arr_unboxed_esz(a);
      char *d = (char *)a->idata;
      memmove(d + (size_t)i * esz, d + (size_t)(i + 1) * esz, (size_t)(n - 1 - i) * esz);
    }
  }
  yayinla(&a->count, n - 1);
  return true;
}

// Diziye deger ekler (yazma bariyeri cagiranin isi). TAZE: dizi su anki
// noktada kuruldu (JSON ayristirma) — tampon derinlik sorusu olmadan arenadan.
template <bool TAZE = false>
static void arr_ekle(ObjArray *a, VMValue item) {
  if (!TAZE && kap_paylasimli((Obj *)a)) { arr_ekle_paylasimli(a, item); return; }
  if (a->idata) {
    const int eb = a->elem_bits;
    const bool uygun = eb > 0                ? IS_INT(item)
                      : eb == ARR_ELEM_F64  ? IS_FLOAT(item)
                      : eb == ARR_ELEM_BOOL ? IS_BOOL(item)
                                            : IS_OBJ(item) && AS_OBJ(item) && IS_STRING(item);
    if (uygun && eb == 32 && (long long)(int32_t)AS_INT(item) != AS_INT(item)) aot_arr_widen(a);
    if (!uygun && a->idata && !arr_kutula_yazan<TAZE>(a)) return;
  } else if (a->capacity == 0 && a->count == 0 && sayi_dizi_acik()) {
    if (const int eb = sayi_deposu(item)) {
      a->elem_bits = eb;
      if ((a->idata = (long long *)arr_tampon_al<TAZE>(a, kSayiIlkBayt))) {
        a->items_ = nullptr;
        a->capacity = (int)(kSayiIlkBayt / arr_unboxed_esz_of(eb));
      }
    }
  }
  if (a->count >= a->capacity) {
    // KAPASITE HER ZAMAN count+1'i KARSILAMALI. Buyume normalde iki katina
    // cikiyor ve bu yeterli, AMA capacity ile count tutarsiz kalirsa
    // (ornegin diziyi toplu dolduran bir yol capacity'yi ayarlamayi
    // unutursa) buradaki realloc buffer'i KUCULTUP items[count]'a yazardi:
    // sessiz bir yigin tasmasi. Olculdu (2026-09-03): capacity'yi 0
    // birakan bir bozma 500 elemanli dizide bile HICBIR testi kirmiyor,
    // cunku yazma malloc'un bos alanina dusuyor. Testle guvenilir bicimde
    // yakalanamayan bir sinif; o yuzden ihlal imkansiz kilindi.
    if (a->count == INT32_MAX) { dizi_boy_hatasi(); return; }
    int cap = kap_ikile(a->capacity);
    if (cap <= a->count) cap = a->count + 1;
    const size_t esz = a->idata ? arr_unboxed_esz(a) : sizeof(VMValue);
    if (esz * (size_t)cap <= 264) cap = (int)(havuz_boyu(esz * (size_t)cap) / esz);
    void *eski = a->idata ? (void *)a->idata : (void *)a->items_, *yeni;
    if (a->obj.arena_allocated) {
      yeni = arr_tampon_al<TAZE>(a, esz * (size_t)cap);
      if (yeni && a->count > 0) memcpy(yeni, eski, esz * (size_t)a->count);
    } else if (esz * (size_t)cap <= 264) {
      yeni = havuz_al(esz * (size_t)cap);
      if (yeni && a->count > 0) memcpy(yeni, eski, esz * (size_t)a->count);
      if (yeni) havuz_ver(eski, esz * (size_t)a->capacity);
    } else {
      yeni = realloc(eski, esz * (size_t)cap);
    }
    if (!yeni) { dizi_bellek_hatasi(); return; }
    if (a->idata) a->idata = (long long *)yeni;
    else a->items_ = (VMValue *)yeni;
    a->capacity = cap;
  }
  const int i = a->count++;
  if (!a->idata) { a->items_[i] = item; return; }
  switch (a->elem_bits) {
  case 32: ((int32_t *)a->idata)[i] = (int32_t)AS_INT(item); break;
  case ARR_ELEM_F64: ((double *)a->idata)[i] = AS_FLOAT(item); break;
  case ARR_ELEM_STR: ((ObjString **)a->idata)[i] = AS_STRING(item); break;
  case ARR_ELEM_BOOL: ((uint8_t *)a->idata)[i] = AS_BOOL(item) != 0; break;
  default: a->idata[i] = AS_INT(item); break;
  }
}

extern "C" {
ObjArray *vm_allocate_array_aot_wrapper(void *vm);
// Literalin kapasitesi: blogun gercek boyunu doldur (en kucugu 24 bayt) —
// sonraki ilk `push` hemen yeniden ayirmasin.
static inline int dizi_kap(int n, size_t esz) {
  const size_t b = esz * (size_t)n;
  return b > 256 ? n : (int)(havuz_boyu(b) / esz);
}
// `[e0, e1, ...]`: butun degerler hazir; depo tek seferde, tam boyda secilir.
ObjArray *aot_dizi_kur(const VMValue *v, int n) {
  ObjArray *a = vm_allocate_array_aot_wrapper(nullptr);
  if (!a || n <= 0) return a;
  int eb = sayi_dizi_acik() ? sayi_deposu(v[0]) : 0;
  for (int i = 1; eb && i < n; i++) {
    const int e = sayi_deposu(v[i]);
    if (e == eb) continue;
    eb = (e > 0 && eb > 0) ? 64 : 0;
  }
  const size_t esz = eb ? arr_unboxed_esz_of(eb) : sizeof(VMValue);
  const int cap = dizi_kap(n, esz);
  void *p = havuz_al(esz * (size_t)cap);
  if (!p) return a;
  if (!eb) {
    memcpy(p, v, sizeof(VMValue) * (size_t)n);
    a->items_ = (VMValue *)p;
  } else {
    if (eb == 32) for (int i = 0; i < n; i++) ((int32_t *)p)[i] = (int32_t)AS_INT(v[i]);
    else if (eb == 64) for (int i = 0; i < n; i++) ((long long *)p)[i] = AS_INT(v[i]);
    else if (eb == ARR_ELEM_BOOL) for (int i = 0; i < n; i++) ((uint8_t *)p)[i] = AS_BOOL(v[i]) != 0;
    else for (int i = 0; i < n; i++) ((double *)p)[i] = AS_FLOAT(v[i]);
    a->idata = (long long *)p;
    a->elem_bits = eb;
  }
  a->capacity = cap;
  a->count = n;
  return a;
}
// Butun elemanlari SABIT sayi (ya da bool) olan literal: codegen'in salt okunur
// tablosundan kopya. `eb` depoyla ayni kodlama (32 / 64 / ARR_ELEM_F64 / _BOOL).
ObjArray *aot_dizi_sabit(const void *src, int n, int eb) {
  ObjArray *a = vm_allocate_array_aot_wrapper(nullptr);
  if (!a || n <= 0) return a;
  const size_t esz = arr_unboxed_esz_of(eb);
  const int cap = dizi_kap(n, esz);
  if (!(a->idata = (long long *)havuz_al(esz * (size_t)cap))) return a;
  memcpy(a->idata, src, esz * (size_t)n);
  a->elem_bits = eb;
  a->capacity = cap;
  a->count = n;
  if (!sayi_dizi_acik() || (eb == ARR_ELEM_BOOL && !bool_dizi_acik())) arr_kutula_yazan(a);
  return a;
}

// 32-bit depolamayi 64'e GENISLETIR. Kutulanmamis dizi i32 baslar; i32'ye
// sigmayan bir deger yazilmak istendiginde once bu cagriliyor. Kutulamiyor:
// dizi 8 bayta cikiyor ama KUTUSUZ kaliyor, yani hizli yollar acik kaliyor.
// Genisletilemezse (bellek yok) kutulu yola duser: yavas ama dogru.
extern "C" void aot_arr_widen(void *p) {
  ObjArray *a = (ObjArray *)p;
  if (!a || !a->idata || a->elem_bits != 32) return;
  // Paylasilan dizide genisletme yok: okuyucu eleman boyunu ve tamponu ayri okur.
  if (kap_paylasimli((Obj *)a)) { arr_debox(a); return; }
  int cap = a->capacity > 0 ? a->capacity : 1;
  size_t nb = sizeof(long long) * (size_t)cap;
  long long *wide = a->obj.arena_allocated ? (long long *)kap_tamponu_al((Obj *)a, nb)
                                           : (long long *)malloc(nb);
  if (!wide) { arr_debox(a); return; }
  const int32_t *src = (const int32_t *)a->idata;
  for (int i = 0; i < a->count; i++) wide[i] = (long long)src[i];
  if (!a->obj.arena_allocated) free(a->idata);
  a->idata = wide;
  a->elem_bits = 64;
}

// Tamsayi bolme hatasi bildirici. Codegen'in IC yardimcisi: kullanici
// yerlesigi degil, o yuzden typeinfer/LSP kaydi yok (5 noktali baglama
// yalniz cagrilabilir yerlesikler icin).
//
// Neden var: tipli hizli yol ham `sdiv`/`srem` uretiyordu ve sifira bolme
// x86'da SIGFPE demek — program TEK KELIME ETMEDEN oluyordu (olculdu
// 2026-09-04: `10 / n` (n=0) cikis 1, hicbir cikti, sonraki satir hic
// calismiyor). Kutulu yol zaten mesaj basip 0 donuyordu; simdi ikisi ayni.
// kind: 0 = sifira bolme, 1 = tasma (INT_MIN / -1).
extern "C" void aot_div_error(long long kind) {
  if (kind == 1) {
    // Bu dal FLIP'te GOZDEN KACTI: `aot_runtime_error` donusumu regex'le
    // yapilmisti ve bu printf farkli bicimdeydi, o yuzden yakalanmadi —
    // tasma tanIsI stdout'a yaziliyor ve surec 0 ile cikiyordu, sifira
    // bolme ise firlatiyordu. AYNI AILEDEN IKI HATA, IKI FARKLI SOZLESME.
    // Yakalayan sey `INT_MIN / -1` sondasinin ESKI beklentiyle GECMESI oldu:
    // yesil bir sonda, donusumun eksik kaldigini gosterdi.
    aot_runtime_error(tulpar::i18n::tr_en(
        "Calisma Zamani Hatasi: Tamsayi bolme tasmasi",
        "Runtime Error: Integer division overflow"));
  } else {
    aot_runtime_error(tulpar::i18n::tr_en("Calisma Zamani Hatasi: Sifira bolme",
                                       "Runtime Error: Division by zero"));
  }
}

ObjString *aot_intern_string(const char *chars, int length) {
  if (!chars) return nullptr;
  size_t total = sizeof(ObjString) + (size_t)length + 1;
  char *block = static_cast<char *>(malloc(total));
  if (!block) return nullptr;

  ObjString *str = (ObjString *)block;
  str->obj.type = OBJ_STRING;
  str->obj.arena_allocated = 0;   // KALICI: bariyer bunu kopyalamaz
  str->obj.ref_count = 1 << 28;   // ölümsüz (yukarıdaki ÖMÜR notu)
  str->obj.is_moved = 0;
  str->length = length;
  memcpy(str->chars, chars, (size_t)length);
  str->chars[length] = '\0';
  str->hash = 0;
  return str;
}

// `s[i]`, `chr()` ve tek harflik `substring` icin ortak, degismez dizgiler: her
// cagrida arena'dan yeni dizgi ayrilmiyor. Paylasmak guvenli — dizgiler degismez
// ve bunlar kalici (yazma bariyeri kopyalamaz), sabit literallerle ayni omur.
//
// DERLEYICI BU TABLOYA DOGRUDAN ADRES KURAR (llvm_backend.cpp emit_tek_harf:
// taban + 24 * bayt): kayit boyu ve yerlesim orada gomulu. 256. kayit "".
// const DEGIL: `hash` ilk kullanimda yazilir.
struct TekHarf {
  Obj obj;
  int length;
  uint32_t hash;
  char c[8];
};
static_assert(sizeof(TekHarf) == 24 && offsetof(TekHarf, length) == offsetof(ObjString, length) &&
                  offsetof(TekHarf, hash) == offsetof(ObjString, hash) &&
                  offsetof(TekHarf, c) == sizeof(ObjString),
              "TekHarf ObjString ile ayni yerlesimde olmali (llvm_backend.cpp kTekHarfBoy)");
struct TekHarfTablo {
  TekHarf d[257];
};
static constexpr TekHarfTablo tek_harf_kur() {
  TekHarfTablo t{};
  for (int i = 0; i <= 256; i++) {
    t.d[i].obj.type = OBJ_STRING;
    t.d[i].obj.ref_count = 1 << 28;  // olumsuz (aot_intern_string ile ayni)
    t.d[i].length = i < 256;
    t.d[i].c[0] = i < 256 ? (char)(unsigned char)i : '\0';
  }
  return t;
}
extern "C" {
extern TekHarfTablo aot_tek_harf;
TekHarfTablo aot_tek_harf = tek_harf_kur();
}
static inline ObjString *tek_karakter_dizgisi(unsigned char c) {
  return (ObjString *)&aot_tek_harf.d[c];
}
extern "C++" {
static ObjString *tek_karakter_bos() { return (ObjString *)&aot_tek_harf.d[256]; }
}

// persist(value) -> value
//
// Deep-copies a value into permanent (malloc'd, ARC-managed) storage that
// survives an `arena_restore`. This is the escape hatch for handler code that
// keeps request-built data in a long-lived global — the in-memory "database"
// pattern: `push(_users, persist(u))`. Without it, the per-request arena reset
// reclaims `u`'s memory and the global ends up holding a dangling pointer
// (→ crash on the next read).
//
// Scalars (int/float/bool/void) are returned by value — no heap, nothing to
// copy. Strings, arrays and objects are rebuilt recursively with malloc and
// `arena_allocated = 0` so the arena reset skips them. They live as long as
// something references them (today effectively process lifetime; a future GC
// would reclaim via ref_count).
// aot_persist'in butun ayirmalari buradan: kalici kopya bayti sayilir (mem_stats).
static inline void *persist_malloc(size_t n) {
  void *p = malloc(n);
  // Eskiden null doner, cagiran KAYNAGI (gecici degeri) kalici kaba koyardi:
  // geri sarmadan sonra serbest bellege bakan deger ya da hemen SIGSEGV.
  if (__builtin_expect(!p, 0)) { bellek_hatasi(n); return p; }
  g_mem_persist_bytes += n;
  return p;
}

// aot_persist'in HEDEF OMRU (THREAD YASAM KATMANI). false: SUREC (kalici,
// izlenmez — eskisi gibi). true: THREAD — her yeni baslik bu thread'in
// bolgesine girer, thread bitince birakilir (iscide THREAD kaba yazilan NOKTA
// degeri). g_persist_toplayici: thread_create argumani CAGIRANDA kopyalanir
// (cagiranin noktasi isci baslamadan dusebilir); basliklar toplanir ve
// iscinin bolgesine tasinir — arguman kopyasi da thread bitince birakilir.
static thread_local bool g_persist_thread_hedef = false;
static thread_local std::vector<Obj *> *g_persist_toplayici = nullptr;
// D3: > 0 ise hedef bir NOKTA derinligi — kopya o derinlikte bolgeye girer
// (g_region_ek), o derinlik geri sarilinca birakilir.
static thread_local int g_persist_derin = 0;
// Kopya yarida hata firlatirsa (longjmp) hedefi eski haline getiren satirlar
// kosmaz; ic ice hedef yok, en distaki hal hep bu.
static void kalici_hedef_sifirla() {
  g_persist_derin = 0;
  g_persist_thread_hedef = false;
  g_persist_toplayici = nullptr;
}
static inline void derinlige_kaydet(Obj *o, int d) {
  g_region_set[o] = d;
  g_region_ek.push_back(DerinEk{o, d, 0, true});
}
static inline void persist_kayit(Obj *o) {
  if (g_persist_derin > 0) derinlige_kaydet(o, g_persist_derin);
  else if (g_persist_thread_hedef) thread_region_track(o);
  else if (g_persist_toplayici) g_persist_toplayici->push_back(o);
}

// Kalipli nesnenin govdesi (vm.hpp NesneKalip): baslik tam, degerler BOS —
// cagiran hemen yazar.
static ObjObject *nesne_kalip_ayir(ObjString **keys, int n, ObjIndex *indeks, bool kalici) {
  const size_t boy = sizeof(NesneKalip) + sizeof(VMValue) * (size_t)n;
  NesneKalip *k = (NesneKalip *)(kalici ? persist_malloc(boy) : havuz_al(boy));
  if (!k) return nullptr;
  ObjObject *o = &k->o;
  o->obj.type = OBJ_OBJECT;
  o->obj.arena_allocated = 0;
  o->obj.is_moved = NESNE_KALIPLI;
  o->obj.struct_tag = 0;
  o->obj.ref_count = 1;
  o->count = n;
  o->capacity = n;
  o->keys = keys;
  o->values = k->d;
  o->index = indeks;
  return o;
}
// `{"x": .., "y": ..}`: `keys` modulun sabit tablosu (hepsi olumsuz ve AYRI).
// Derleyici degerleri kendisi yazar. Cagri yerinde `allockind(alloc)`: nesneyi
// hicbir sey gormuyorsa LLVM ayirmayi siler (llvm_backend.cpp emit_nesne_kalip)
// — bu yuzden baslik burada TAM kurulur, derleyicinin yazdigina guvenilmez.
// 16+ anahtarda `yuva` kalibin indeksini tutar (modul global'i), yoksa null.
extern "C" ObjObject *aot_nesne_kalip(ObjString **keys, int32_t n, ObjIndex **yuva) {
  ObjIndex *ix = nullptr;
  if (yuva && !(ix = __atomic_load_n(yuva, __ATOMIC_ACQUIRE))) ix = kalip_indeksi(keys, n, yuva);
  ObjObject *o = nesne_kalip_ayir(keys, n, ix, false);
  region_track((Obj *)o);
  return o;
}

static ObjString *aot_persist_string_obj(ObjString *src) {
  ObjString *p = (ObjString *)persist_malloc(sizeof(ObjString) + src->length + 1);
  if (!p) return src;
  p->obj.type = OBJ_STRING;
  p->obj.arena_allocated = 0;
  p->obj.ref_count = 1;
  p->obj.is_moved = 0;
  p->length = src->length;
  memcpy(p->chars, src->chars, src->length);
  p->chars[src->length] = '\0';
  p->hash = 0;
  persist_kayit((Obj *)p);
  return p;
}

// Kaynak -> kopya, acik adresli (persist ve clone paylasir).
struct KlonHarita {
  std::vector<std::pair<Obj *, Obj *>> t;
  size_t n = 0;
  static size_t yer(const Obj *o, size_t m) {
    return (size_t)(((uint64_t)(uintptr_t)o * 0x9E3779B97F4A7C15ull) >> 32) & m;
  }
  void koy(Obj *k, Obj *d) {
    if ((n + 1) * 2 > t.size()) {
      std::vector<std::pair<Obj *, Obj *>> eski(t.empty() ? 16 : t.size() * 2);
      eski.swap(t);
      n = 0;
      for (auto &e : eski)
        if (e.first) koy(e.first, e.second);
    }
    size_t i = yer(k, t.size() - 1);
    while (t[i].first) i = (i + 1) & (t.size() - 1);
    t[i] = {k, d};
    n++;
  }
  Obj *bul(const Obj *k) const {
    if (t.empty()) return nullptr;
    for (size_t i = yer(k, t.size() - 1); t[i].first; i = (i + 1) & (t.size() - 1))
      if (t[i].first == k) return t[i].second;
    return nullptr;
  }
};

// persist'in is yigini. Ozyineleme YOK: bir milyonluk bagli liste C yiginini
// (ana thread 8 MB, coroutine 256 KB) tasiriyordu, kendini iceren deger
// (`a["ben"] = a; g = a;`) ise hic bitmiyordu (2026-12-29). Sira derinlik
// oncelikli: kopyalar eskisi gibi kaynagin gezilme sirasiyla yan yana durur.
struct KaliciCerceve {
  VMValue *yuva;     // kopyanin kutulu yuvalari
  ObjString **anahtar;  // json nesnesinde kopyalanacak anahtar tablosu, yoksa null
  int i, n;
  bool ortam;        // kapanis ortami: yalniz kisa omurlu yuva kopyalanir
};
// Paylasim KORUNUR (`[x, x]`in kopyasinda iki oge yine ayni nesne; yerel deger
// ve clone gibi): her gorundugu yerde yeniden kopyalamak 40 kez `a = [a, a]`
// icin 2^40 kopya demekti. Harita yalniz gerektiginde (kap_haritali).
struct KaliciIs {
  std::vector<KaliciCerceve> yigin;
  KlonHarita harita;
};
// Harita gerekli mi? Kapanis, 64 kattan derin deger ya da iki kez gorulen kap
// (paylasim, dongu) varsa evet. Agacta duz ozyineli kopya yeter: nesne basina
// harita kaydi buyuk json'un kopyasini 2,5-3 kat yavaslatiyordu. Gorulen kaplar
// ilk 16'da dogrudan, sonrasinda adres bit kumesinde: 4 KB'lik dilim basina
// tek kayit, art arda ayrilmis nesneler ayni kayda duser.
struct KapSayim {
  static const int kIlk = 16, kSigDerinlik = 64;
  struct Dilim { uint64_t no, bit[8]; };  // no 0: bos
  const Obj *ilk[kIlk];
  int n = 0;
  std::vector<Dilim> t;
  size_t dolu = 0;
  Dilim *son = nullptr;

  Dilim *bul(uint64_t no) {
    const size_t m = t.size() - 1;
    size_t i = (size_t)((no * 0x9E3779B97F4A7C15ull) >> 32) & m;
    while (t[i].no && t[i].no != no) i = (i + 1) & m;
    return &t[i];
  }
  bool kumeye(const Obj *o) {
    const uint64_t a = (uint64_t)(uintptr_t)o, no = (a >> 12) + 1, bit = 1ull << (a >> 3 & 63);
    if (!son || son->no != no) {
      if ((dolu + 1) * 2 > t.size()) {
        std::vector<Dilim> eski(t.empty() ? 16 : t.size() * 2);
        eski.swap(t);
        for (const Dilim &d : eski)
          if (d.no) *bul(d.no) = d;
      }
      son = bul(no);
      if (!son->no) { son->no = no; dolu++; }
    }
    uint64_t &w = son->bit[a >> 9 & 7];
    if (w & bit) return false;
    w |= bit;
    return true;
  }
  // false: bu kap daha once goruldu.
  bool ekle(const Obj *o) {
    if (n < kIlk) {
      for (int i = 0; i < n; i++)
        if (ilk[i] == o) return false;
      ilk[n++] = o;
      return true;
    }
    if (t.empty())
      for (const Obj *g : ilk) kumeye(g);
    return kumeye(o);
  }
};
// Kabin kutulu yuvalari (kutusuz depo, struct dizisi: 0).
static inline int kap_yuvalari(const Obj *o, const VMValue *&y) {
  // Once uzunluk, sonra tampon ("PAYLASILAN KAPLAR").
  if (o->type == OBJ_OBJECT) {
    const int n = yayin_oku(&((const ObjObject *)o)->count);
    y = yayin_oku(&((const ObjObject *)o)->values);
    return n;
  }
  if (o->type != OBJ_ARRAY) return 0;
  const int n = yayin_oku(&((const ObjArray *)o)->count);
  if (yayin_oku(&((const ObjArray *)o)->idata)) return 0;
  y = yayin_oku(&((const ObjArray *)o)->items_);
  return n;
}
static inline bool kap_mi(VMValue v) {
  return IS_OBJ(v) && AS_OBJ(v) && AS_OBJ(v)->type != OBJ_STRING;
}
static bool kap_haritali(const Obj *o, KapSayim &s, int d) {
  if (o->type == OBJ_CLOSURE || d > KapSayim::kSigDerinlik || !s.ekle(o)) return true;
  const VMValue *y = nullptr;
  const int n = kap_yuvalari(o, y);
  for (int i = 0; i < n; i++)
    if (kap_mi(y[i]) && kap_haritali(AS_OBJ(y[i]), s, d + 1)) return true;
  return false;
}

// KAPANIS (K129). Baslik kalici malloc (aot_create_closure, bolgeye
// kaydedilmez); olen sey ORTAM: checkpoint icinde kurulduysa bolgede ve geri
// sarmada serbest kalir. Olculdu (2026-09-27): kare icinde global'e konan
// `() => etiket` geri sarma + coplamadan sonra "Dizi indeksi sinir disinda"
// firlatiyordu (ortam dizisinin sayaci cop).
//
// Ortam KOPYALANMAZ, yerinde KALICILASTIRILIR (bolge kumesinden cikar; geri
// sarma onu atlar — aot_arena_rewind_to). Iki sebep:
//   * paylasilan yakalama: ayni cercevede kurulan kapanislar ve cercevenin
//     kendisi AYNI ortami gosteriyor. Kopya onlari ayirirdi (birinin yazdigi
//     digerinde gorunmezdi); yerinde kalicilastirmada hepsi ayni diziye
//     bakmaya devam eder.
//   * dongu: kendini yakalayan kapanis (`f` ortaminda `f`) ortamina geri
//     doner. Ortam kumeden ISLENMEDEN ONCE cikiyor, yani ikinci ziyaret
//     `erase` 0 dondurur ve durur — ziyaret kumesi gerektirmez.
// Kalicilasan ortamin gecici DEGERLERI (yakalanan dizgi, dizi, ic kapanis)
// bu kuralla kalicilastirilir: yalniz geciciyse, kapanis ise ortami icin.
// Sonraki yazmalar zaten bariyerden geciyor (vm_array_set ->
// wb_persist_escape; kap artik kalici). Yuva 0 ust ortam (ic ice lambda);
// zincir onun uzerinden yurunur. Ust duzey ortamin yuva 0'i VM_OBJ(nullptr).
//
// Hedef omur (THREAD YASAM KATMANI): THREAD hedefte NOKTA ortami bu thread'in
// bolgesine terfi eder; SUREC hedefte iscinin THREAD ortami da kalicilasir
// (ikisinden de cikar) ve onun THREAD degerleri de kopyalanir. D3'te hedef bir
// NOKTA derinligi.
static bool ortam_terfi(Obj *o) {
  if (const int dh = g_persist_derin; dh > 0) {
    auto it = g_region_set.find(o);
    if (it == g_region_set.end() || it->second <= dh) return false;
    derinlige_kaydet(o, dh);
    return true;
  }
  if (g_region_set.erase(o)) {
    if (o->is_moved == KAP_OZEL && !g_persist_thread_hedef) o->is_moved = 0;
    if (g_persist_thread_hedef) thread_region_track(o);
    else if (g_arena_isci) g_thread_region_set.erase(o);
    return true;
  }
  if (g_persist_thread_hedef || !g_arena_isci || !g_thread_region_set.erase(o)) return false;
  if (o->is_moved == KAP_OZEL) o->is_moved = 0;
  return true;
}
static void kapanis_kalicilastir(KaliciIs *is, ObjClosure *c) {
  for (ObjArray *e = c->env; e && ortam_terfi((Obj *)e);) {
    VMValue *it = arr_items(e);
    is->yigin.push_back(KaliciCerceve{it, nullptr, 1, e->count, true});
    VMValue p = e->count > 0 ? it[0] : VM_VOID();
    e = (IS_OBJ(p) && AS_OBJ(p) && AS_OBJ(p)->type == OBJ_ARRAY) ? (ObjArray *)AS_OBJ(p)
                                                                 : nullptr;
  }
}

// Yeni kabin yuvalari KAYNAGI gosteriyor: sig degerde hemen, derinde is
// yigininda kalici karsiliklariyla degistirilir.
static VMValue persist_kat(KaliciIs *is, VMValue v);
static inline ObjString *kalici_anahtar(ObjString *k) {  // olumsuz sabit paylasilir
  return k && k->obj.ref_count < (1 << 28) ? aot_persist_string_obj(k) : k;
}
static inline void kalici_yuvalar(KaliciIs *is, VMValue *y, ObjString **anahtar, int n) {
  if (is) {
    is->yigin.push_back(KaliciCerceve{y, anahtar, 0, n, false});
    return;
  }
  for (int i = 0; i < n; i++) {
    if (anahtar) anahtar[i] = kalici_anahtar(anahtar[i]);
    if (IS_OBJ(y[i])) y[i] = persist_kat(is, y[i]);
  }
}

// Tek degerin kalici karsiligi.
static VMValue persist_kat(KaliciIs *is, VMValue v) {
  // VM_OBJ(nullptr): kapanis ortaminin yuva 0'i (ust duzey ortamin "ust
  // ortam yok" isareti) boyle; asagida tur isaretciden okunuyor.
  if (!IS_OBJ(v) || !AS_OBJ(v)) return v;
  if (IS_DILIM(v)) v = dilim_dizi(AS_DILIM(v));
  Obj *const o = AS_OBJ(v);
  switch (o->type) {
  case OBJ_STRING:
    // Fonksiyon referansi (havuz kaydi) olumsuz ve degismez: kopyalamak
    // yalniz havuz kimligini kaybettirir (call() yeniden adla cozmeye duser).
    if (fnref_of(o)) return v;
    return VM_OBJ((Obj *)aot_persist_string_obj((ObjString *)o));
  // Promise KOPYALANMAZ — kimligi (bekleyenler, gorev) onun kendisi. Kaciste
  // yerinde terfi eder: bolge kumesinden cikar, geri sarma ona dokunmaz
  // (Async RFC A.4). Kontrol noktasi disinda kurulan promise zaten kalici.
  case OBJ_PROMISE:
    if (g_persist_derin > 0) {
      // D3: daha derindeyse kabin derinligine terfi (yerinde).
      auto it = g_region_set.find(o);
      if (it != g_region_set.end() && it->second > g_persist_derin)
        derinlige_kaydet(o, g_persist_derin);
      return v;
    }
    // Hedef omre terfi: THREAD -> bu thread'in bolgesine; SUREC -> iki
    // bolgeden de cikar (thread bitince de birakilmaz).
    if (g_region_set.erase(o) && g_persist_thread_hedef) thread_region_track(o);
    if (g_arena_isci && !g_persist_thread_hedef) g_thread_region_set.erase(o);
    return v;
  case OBJ_CLOSURE:
    kapanis_kalicilastir(is, (ObjClosure *)o);
    return v;
  // Heap struct (ObjStruct, `match` konusunun kutusu): ARENADA ayriliyor
  // (aot_struct_alloc). Alanlar skaler.
  case OBJ_STRUCT: {
    const ObjStruct *src = (const ObjStruct *)o;
    const int n = src->field_count > 0 ? src->field_count : 0;
    const size_t nb = sizeof(ObjStruct) + (n > 1 ? (size_t)(n - 1) * sizeof(int64_t) : 0);
    ObjStruct *dst = static_cast<ObjStruct *>(persist_malloc(nb));
    if (!dst) return v;
    memcpy(dst, src, nb);
    dst->obj.arena_allocated = 0;
    dst->obj.ref_count = 1;
    dst->obj.is_moved = 0;
    persist_kayit((Obj *)dst);
    return VM_OBJ((Obj *)dst);
  }
  case OBJ_ARRAY:
  case OBJ_OBJECT:
  case OBJ_STRUCT_ARRAY:
    break;
  default:
    return v;
  }
  // Kendini iceren deger ilk kopyasinda biter.
  if (is)
    if (Obj *k = is->harita.bul(o)) return VM_OBJ(k);

  if (o->type == OBJ_ARRAY) {
    ObjArray *src = (ObjArray *)o;
    ObjArray *dst = (ObjArray *)persist_malloc(sizeof(ObjArray));
    if (!dst) return v;
    const int n = yayin_oku(&src->count);
    long long *const kid = yayin_oku(&src->idata);
    dst->obj.type = OBJ_ARRAY;
    dst->obj.arena_allocated = 0;
    dst->obj.ref_count = 1;
    dst->obj.is_moved = 0;
    dst->count = dst->capacity = n;
    dst->items_ = nullptr;
    dst->idata = nullptr;
    dst->elem_bits = 0;
    if (n > 0) {
      // Kutusuz depo kalici kopyada da kutusuz, kaynaga dokunulmaz. DIZGI
      // tablosunda her dizgi kopyalanir, sayilar ham kopya.
      const bool kutusuz = kid != nullptr;
      const size_t nb = (kutusuz ? arr_unboxed_esz(src) : sizeof(VMValue)) * (size_t)n;
      void *t = persist_malloc(nb);
      if (!t) {
        dizi_bellek_hatasi();
        dst->count = dst->capacity = 0;
      } else if (kutusuz) {
        dst->idata = (long long *)t;
        dst->elem_bits = src->elem_bits;
        if (src->elem_bits == ARR_ELEM_STR) {
          ObjString *const *from = (ObjString *const *)kid;
          for (int i = 0; i < n; i++) {
            ObjString *k = yayin_oku(&from[i]);
            ((ObjString **)t)[i] = fnref_of((Obj *)k) ? k : aot_persist_string_obj(k);
          }
        } else {
          memcpy(t, kid, nb);
        }
      } else {
        dst->items_ = (VMValue *)t;
        degerleri_kopyala(dst->items_, yayin_oku(&src->items_), (size_t)n);
        kalici_yuvalar(is, dst->items_, nullptr, n);
      }
    }
    if (is) is->harita.koy(o, (Obj *)dst);
    persist_kayit((Obj *)dst);
    return VM_OBJ((Obj *)dst);
  }
  if (o->type == OBJ_OBJECT) {
    ObjObject *src = (ObjObject *)o, *dst;
    int n = yayin_oku(&src->count);
    ObjString **anahtar = nullptr;
    if (nesne_kalipli(src)) {
      dst = nesne_kalip_ayir(src->keys, n, src->index, true);
      if (!dst) return v;
      if (n > 0) degerleri_kopyala(dst->values, yayin_oku(&src->values), (size_t)n);
    } else {
      dst = (ObjObject *)persist_malloc(sizeof(ObjObject));
      if (!dst) return v;
      dst->index = nullptr;
      dst->obj.type = OBJ_OBJECT;
      dst->obj.arena_allocated = 0;
      dst->obj.ref_count = 1;
      dst->obj.is_moved = 0;
      dst->keys = n > 0 ? (ObjString **)persist_malloc(sizeof(ObjString *) * (size_t)n) : nullptr;
      dst->values = n > 0 ? (VMValue *)persist_malloc(sizeof(VMValue) * (size_t)n) : nullptr;
      if (n > 0 && (!dst->keys || !dst->values)) {
        dizi_bellek_hatasi();
        n = 0;
      }
      dst->count = dst->capacity = n;
      if (n > 0) {
        memcpy(dst->keys, yayin_oku(&src->keys), sizeof(ObjString *) * (size_t)n);
        degerleri_kopyala(dst->values, yayin_oku(&src->values), (size_t)n);
        anahtar = dst->keys;
      }
      obj_index_note(dst); // kopya yeni nesne: buyukse kendi indeksini kursun
    }
    dst->obj.struct_tag = src->obj.struct_tag;  // kutulu struct adi tasinir
    if (is) is->harita.koy(o, (Obj *)dst);
    if (n > 0) kalici_yuvalar(is, dst->values, anahtar, n);
    persist_kayit((Obj *)dst);
    return VM_OBJ((Obj *)dst);
  }
  // TIPLI STRUCT DIZISI (`P[] d`). aot_sarr_new basligi istek-yerel bolgeye
  // kaydediyor, yani kopyalanmadan kalici bir kaba konan tutamac geri sarmada
  // serbest bellege bakar (olculdu 2026-09-25). Elemanlar ARDISIK ve SKALER,
  // derin kopya tek memcpy; ad/tur tablolari modul duzeyi SABIT, paylasilir.
  const ObjStructArray *src = (const ObjStructArray *)o;
  ObjStructArray *dst = static_cast<ObjStructArray *>(persist_malloc(sizeof(ObjStructArray)));
  if (!dst) return v;
  *dst = *src;
  dst->obj.arena_allocated = 0;
  dst->obj.ref_count = 1;
  dst->obj.is_moved = 0;
  dst->capacity = src->count;
  dst->data = nullptr;
  if (const size_t bytes = (size_t)src->count * sarr_esz(src)) {
    dst->data = static_cast<int64_t *>(persist_malloc(bytes));
    if (!dst->data) {
      free(dst);
      return v;
    }
    memcpy(dst->data, src->data, bytes);
  } else {
    dst->count = dst->capacity = 0;
  }
  if (is) is->harita.koy(o, (Obj *)dst);
  persist_kayit((Obj *)dst);
  return VM_OBJ((Obj *)dst);
}

static inline bool ortam_yuvasi_kisa(Obj *o) {
  if (g_persist_derin > 0) return deger_derinligi(o) > g_persist_derin;
  return g_persist_thread_hedef ? value_is_transient(o) : deger_surece_kisa(o);
}

TULPAR_NOINLINE static VMValue persist_kap(VMValue v) {
  const VMValue *y = nullptr;
  const int n = kap_yuvalari(AS_OBJ(v), y);
  bool haritali = AS_OBJ(v)->type == OBJ_CLOSURE;
  for (int i = 0; i < n; i++)
    if (kap_mi(y[i])) {
      KapSayim sayim;  // kopyadan once birakilir
      haritali = kap_haritali(AS_OBJ(v), sayim, 0);
      break;
    }
  if (!haritali) return persist_kat(nullptr, v);
  KaliciIs is;
  const VMValue sonuc = persist_kat(&is, v);
  while (!is.yigin.empty()) {
    KaliciCerceve &c = is.yigin.back();
    if (c.i >= c.n) { is.yigin.pop_back(); continue; }
    const int i = c.i++;
    if (c.anahtar) c.anahtar[i] = kalici_anahtar(c.anahtar[i]);
    VMValue *y = &c.yuva[i];
    if (!IS_OBJ(*y) || !AS_OBJ(*y) || (c.ortam && !ortam_yuvasi_kisa(AS_OBJ(*y)))) continue;
    *y = persist_kat(&is, *y);  // `c` bundan sonra gecersiz olabilir
  }
  return sonuc;
}

VMValue aot_persist(VMValue v) {
  if (!IS_OBJ(v) || !AS_OBJ(v)) return v;
  if (IS_STRING(v))
    return fnref_of(AS_OBJ(v)) ? v : VM_OBJ((Obj *)aot_persist_string_obj(AS_STRING(v)));
  return persist_kap(v);
}

VMValue aot_persist_ptr(VMValue *v) {
  if (!v) return VM_VOID();
  return aot_persist(*v);
}

// ---------------------------------------------------------------------------
// KURESEL DEPOLAMA BARIYERLERI (codegen'in ic yardimcilari — kullanici
// yerlesigi degil, typeinfer/LSP kaydi yok; aot_div_error gibi).
//
// Codegen bir GLOBAL'e yazan her yolda (duz atama, bilesik atama, struct
// dizisi yeniden kurma, ust duzey bildirim) degeri bunlardan birinden
// geciriyor (emit_global_store_barrier). Iki ayri giris var, cunku iki yolun
// GECMIS anlambilimi farkli ve bu duzeltme onceden bellek-guvenli olan hicbir
// programin davranisini degistirmemeli:
//
// aot_persist_global — duz/bilesik atama (`g = v`, `g += v`):
//   * dizgi ve struct dizisi: YALNIZ GECICIYSE kopya (aot_persist_escape).
//     Dizgi degismez, yani kopya/paylasim ayrimi gozlemlenemez; kalici bir
//     dizgiyi (interned literal, zaten kalicilastirilmis deger) yeniden
//     kopyalamak yalniz SIZINTIYDI: `durum = "menu"` her atamada bir malloc
//     (olcum: Tuzaklar 7f). Struct dizisinin belgelenmis anlambilimi TUTAMAC
//     (`g = h` paylasir); kalici kaynakta o korunuyor, gecici kaynakta kopya
//     zorunlu (yoksa geri sarmada serbest kalan bellege bakar).
//   * dizi/json: HER ZAMAN derin kopya — atamanin oteden beri yaptigi sey.
//     Kalici bir kabi paylasmaya cevirmek gozlemlenebilir bir anlam degisimi
//     olurdu (`g = h; push(h, 1)` g'de gorunmeye baslardi); bu duzeltmenin
//     konusu degil, Tuzaklar 7f'de kayitli.
//
// aot_persist_escape — ust duzey bildirim (`str g = ...` checkpoint icinde)
//   ve yukaridaki dizgi/struct dizisi kolu: yalniz GECICIYSE kopya. Bildirim
//   yolu hic bariyer uygulamiyordu (paylasim); kalici kaynakta paylasim
//   korunuyor, yalniz geri sarmada olecek deger kopyalaniyor.
//
// "Gecici" = obj_is_transient: arena bellegi ya da bu thread'in bolgesinde
// izlenen malloc kabi. Calisma zamani yazma bariyeri (wb_persist_escape)
// AYNI testi kullaniyor; "kalici kap yalniz kalici deger tutar" degismezine
// o bariyer bakiyor.
// Global SUREC omurlu: iscide THREAD omurlu deger de kopyalanir (thread
// bitince bolgesi ve arenasi birakilir — THREAD YASAM KATMANI). Iscide
// paylasilan struct dizisi tutamaci bu yuzden kopyaya doner.
VMValue aot_persist_escape(VMValue v) {
  if (!IS_OBJ(v) || !deger_surece_kisa(AS_OBJ(v)))
    return v;
  return aot_persist(v);
}

// D3: NOKTA derinligi `derinlik`e kopya (kabin derinligi). 0: nokta disi —
// ana thread'de kalici, iscide THREAD omurlu.
VMValue aot_persist_derin(VMValue v, int derinlik) {
  if (derinlik <= 0) return g_arena_isci ? aot_persist_thread(v) : aot_persist(v);
  const int onceki = g_persist_derin;
  const bool onceki_thr = g_persist_thread_hedef;
  std::vector<Obj *> *onceki_top = g_persist_toplayici;
  g_persist_derin = derinlik;
  g_persist_thread_hedef = false;
  g_persist_toplayici = nullptr;
  VMValue r = aot_persist(v);
  g_persist_derin = onceki;
  g_persist_thread_hedef = onceki_thr;
  g_persist_toplayici = onceki_top;
  return r;
}

// ---- DISARI TASIMA (2026-12-27) --------------------------------------------
// Dongu noktasini program acmadi; varligi GOZLENEMEMELI. `push(l, o); o["i"] =
// 5;` listede de gorunur, yani o noktalari asan deger kopyalanamaz: kap
// YERINDE hedef derinlige iner, icindekiler de. Dizgi degismez, onun kopyasi
// gorunmez (arena dizgisi zaten yerinde tasinamaz).
//
// Basligi arenada olan kap (fromJson / keys / split sonucu), kapanis ve
// promise yerinde inemez: o zaman BUTUN TUR sabitlenir — isaretler uca alinir,
// turda kurulan her sey hedef derinlikte sayilir. O tur geri almasiz donguyle
// ayni bellegi tutar, sonraki turlar etkilenmez.
static inline void derinlik_indir(Obj *o, int dk) {
  if (o->is_moved == KAP_OZEL) o->is_moved = 0;  // kalicilasabilir
  if (dk > 0) { g_region_set[o] = dk; return; }
  g_region_set.erase(o);
  if (g_arena_isci) thread_region_track(o);
  else if (o->type != OBJ_STRING) g_mem_untracked++;
}
static void tur_sabitle(int dk) {
  AOTArenaCheckpoint &ilk = g_arena_checkpoints[dk];
  for (size_t i = ilk.region_mark; i < g_region.size(); i++) {
    auto it = g_region_set.find(g_region[i]);
    if (it != g_region_set.end() && it->second > dk) derinlik_indir(g_region[i], dk);
  }
  if (dk == 0) g_region.resize(ilk.region_mark);
  size_t w = ilk.ek_mark;
  for (size_t i = ilk.ek_mark; i < g_region_ek.size(); i++) {
    DerinEk e = g_region_ek[i];
    if (e.derinlik > dk) {
      if (e.nesne) {
        auto it = g_region_set.find((Obj *)e.p);
        if (it != g_region_set.end() && it->second > dk) derinlik_indir((Obj *)e.p, dk);
      }
      if (dk == 0) continue;
      e.derinlik = dk;
    }
    g_region_ek[w++] = e;
  }
  g_region_ek.resize(w);
  AOTArenaBlock *uc = g_aot_string_arena->current;
  for (int k = dk; k < g_arena_checkpoint_top; k++) {
    AOTArenaCheckpoint &cp = g_arena_checkpoints[k];
    dongu_kalan(cp, (g_region.size() > cp.region_mark ? g_region.size() - cp.region_mark : 0) *
                            DONGU_NESNE_BAYT +
                        (uc ? uc->used - (cp.block == uc ? cp.used : 0) : 0));
    cp.block = uc;
    cp.used = uc ? uc->used : 0;
    cp.region_mark = g_region.size();
    cp.ek_mark = g_region_ek.size();
  }
}
// Arena adresi `dk` derinliginden sonra mi ayrildi? (arena_derinligi butun
// zinciri gezer; burada yalniz noktanin blogundan uca.)
static inline bool arenada_derin(const void *p, int dk) {
  const AOTArenaCheckpoint &cp = g_arena_checkpoints[dk];
  const AOTArena *a = g_aot_string_arena;
  const char *c = (const char *)p;
  const AOTArenaBlock *b = cp.block ? cp.block : a->head;
  size_t bas = cp.block ? cp.used : 0;
  for (; b; b = b->next, bas = 0) {
    if (c >= b->memory && c < b->memory + b->used) return c >= b->memory + bas;
    if (b == a->current) break;
  }
  return false;
}
TULPAR_NOINLINE static VMValue aot_tasi(VMValue v, int dk) {
  uint64_t bayt = 0;
  bool sabit = false;
  size_t tasinan = 0;
  std::vector<Obj *> sira;  // ozyineleme yok: uzun bagli liste yigini tasirmasin
  // Bir basvuruyu indir; dizgi kopyalandiysa yenisi doner.
  auto indir = [&](Obj *o) -> Obj * {
    if (!o || sabit) return o;
    if (o->type == OBJ_STRING) {
      if (o->arena_allocated) {
        if (!arenada_derin(o, dk)) return o;
        bayt += sizeof(ObjString) + (size_t)((ObjString *)o)->length + 1;
        return AS_OBJ(aot_persist_derin(VM_OBJ(o), dk));
      }
      if (o->ref_count >= (1 << 28)) return o;  // olumsuz sabit
    } else if (o->type != OBJ_ARRAY && o->type != OBJ_OBJECT && o->type != OBJ_STRUCT_ARRAY) {
      if (deger_derinligi(o) > dk) sabit = true;
      return o;
    }
    if (o->arena_allocated) {
      if (arenada_derin(o, dk)) sabit = true;
      return o;
    }
    auto it = g_region_set.find(o);
    if (it == g_region_set.end() || it->second <= dk) return o;
    derinlik_indir(o, dk);
    if (dk > 0) g_region_ek.push_back(DerinEk{o, dk, 0, true});
    bayt += DONGU_NESNE_BAYT;
    // Turda kurulanin coguysa tek tek tasimak (rastgele erisim + dizgi
    // kopyasi) sabitlemekten pahali; birakilacak bir sey de kalmamis.
    if (++tasinan >= 1024 && (tasinan & 1023) == 0 &&
        tasinan * 4 > g_region.size() - g_arena_checkpoints[dk].region_mark)
      sabit = true;
    if (o->type == OBJ_ARRAY || o->type == OBJ_OBJECT) sira.push_back(o);
    return o;
  };
  auto indir_deger = [&](VMValue &x) {
    if (!IS_OBJ(x) || !AS_OBJ(x)) return;
    Obj *y = indir(AS_OBJ(x));
    if (y != AS_OBJ(x)) x = VM_OBJ(y);
  };
  indir_deger(v);
  while (!sira.empty() && !sabit) {
    Obj *o = sira.back();
    sira.pop_back();
    if (o->type == OBJ_OBJECT) {
      ObjObject *x = (ObjObject *)o;
      if (!nesne_kalipli(x))  // kalibin anahtarlari olumsuz, tablosu salt okunur
        for (int i = 0; i < x->count; i++) x->keys[i] = (ObjString *)indir((Obj *)x->keys[i]);
      for (int i = 0; i < x->count; i++) indir_deger(x->values[i]);
    } else if (ObjArray *a = (ObjArray *)o; a->idata) {
      if (a->elem_bits != ARR_ELEM_STR) continue;
      ObjString **t = (ObjString **)a->idata;
      for (int i = 0; i < a->count; i++) t[i] = (ObjString *)indir((Obj *)t[i]);
    } else {
      for (int i = 0; i < a->count; i++) indir_deger(a->items_[i]);
    }
  }
  if (sabit) tur_sabitle(dk);
  else if (bayt)
    for (int k = dk; k < g_arena_checkpoint_top; k++) dongu_kalan(g_arena_checkpoints[k], bayt);
  return v;
}

// THREAD omurlu derin kopya: yeni basliklar bu thread'in bolgesine girer.
// Yalniz iscide anlamli (ana thread'de THREAD = SUREC, duz kopya).
VMValue aot_persist_thread(VMValue v) {
  if (!g_arena_isci) return aot_persist(v);
  const bool onceki = g_persist_thread_hedef;
  const int onceki_derin = g_persist_derin;
  g_persist_thread_hedef = true;
  g_persist_derin = 0;
  VMValue r = aot_persist(v);
  g_persist_thread_hedef = onceki;
  g_persist_derin = onceki_derin;
  return r;
}

// Async zamanlayicisina kacis (promise degeri, gorev argumani, gather ogesi,
// bekleyeni olan promise): zamanlayici THREAD basina, yani hedef THREAD
// omru. Yalniz NOKTA degeri kopyalanir; kopya iscide thread bitince gider.
// Ana thread'de eski aot_persist_escape'in ta kendisi.
extern "C" VMValue aot_persist_escape_thread(VMValue v) {
  if (!IS_OBJ(v) || !value_is_transient(AS_OBJ(v)))
    return v;
  return aot_persist_thread(v);
}

VMValue aot_persist_global(VMValue v) {
  if (IS_STRING(v) || IS_STRUCT_ARRAY(v))
    return aot_persist_escape(v);
  return aot_persist(v);
}

// ---- Async arena baglami (Async RFC A.1, 2026-11-27) ----------------------
// Arena (dizgi arenasi + kontrol noktasi yigini + bolge) iplik basina; async
// coroutine'ler ise ayni iplikte sirayla kosar. Eskiden bir kontrol noktasi
// await'i asinca araya giren BASKA coroutine'in dizgileri/kaplari o noktaya
// dusuyor, drop'ta oluyordu (dizgide sessizce `<object>` — olculdu). Simdi
// zamanlayici her coroutine diliminin cevresinde iplik durumunu bu baglamla
// DEGIS TOKUS eder (EhContext ile ayni kalip): coroutine'ler ayri, ortak bir
// async baglamda kosar; ana akisin drop'u onlara dokunmaz.
//
// Neden isaretci dolaylamasi degil de degis tokus: sicak yol (region_track,
// her dizgi ayirmasi) bugun duz bir TLS okumasi. Her erisime bir dolaylama
// eklemek yerine maliyet yalniz baglam gecisine gidiyor: birkac isaretci +
// acik kontrol noktasi kadar 24 baytlik kayit + iki O(1) kap degisimi.
struct AotArenaCtx {
  AOTArena *arena = nullptr;
  int top = 0;
  AOTArenaCheckpoint cps[AOT_ARENA_CHECKPOINT_MAX];
  std::vector<Obj *> region;
  BolgeHaritasi region_set;
  std::vector<DerinEk> ek;  // D3 (g_region_ek)
};
// Bu thread'in async baglami (zamanlayici thread basina tek baglam kurar):
// thread bitince arenasi ve bolgesi de birakilir (aot_isci_omrunu_bitir).
static thread_local AotArenaCtx *g_async_ctx = nullptr;
extern "C" void *aot_arena_ctx_new(void) {
  AotArenaCtx *c = new AotArenaCtx();
  if (!g_async_ctx) g_async_ctx = c;
  return c;
}
extern "C" void aot_arena_ctx_swap(void *ctx) {
  AotArenaCtx *c = static_cast<AotArenaCtx *>(ctx);
  std::swap(c->arena, g_aot_string_arena);
  const int n = c->top > g_arena_checkpoint_top ? c->top : g_arena_checkpoint_top;
  for (int i = 0; i < n; i++) std::swap(c->cps[i], g_arena_checkpoints[i]);
  std::swap(c->top, g_arena_checkpoint_top);
  c->region.swap(g_region);
  c->region_set.swap(g_region_set);
  c->ek.swap(g_region_ek);
}
// Bir blok zincirini birak (zehirde: zehirle ve KARANTINAYA al — o bloklara
// bakan sarkan isaretci 0xDB okusun).
static void arena_zincirini_birak(AOTArenaBlock *b) {
  const bool zehir = arena_zehir_acik();
  while (b) {
    AOTArenaBlock *next = b->next;
    if (zehir) {
      memset(b->memory, ARENA_ZEHIR_BAYT, b->size);
    } else {
      free(b->memory);
      free(b);
    }
    b = next;
  }
}
// Bir bolgenin (nokta ya da THREAD) hala uye olan nesnelerini birak (zehirde
// karantinaya al). Kumeden cikmis olan yerinde TERFI etmistir (aot_persist):
// atlanir — geri sarmanin ayni kurali.
// D3 ekleri (thread ya da baglam biterken): hepsi birakilir. bolgeyi_birak'tan
// ONCE kosmali — o haritayi bosaltir, yalniz ekte duran kopyalar kalirdi.
static void ekleri_hepsini_birak(std::vector<DerinEk> &ek, BolgeHaritasi &harita) {
  const bool zehir = arena_zehir_acik();
  for (DerinEk &e : ek) {
    if (e.nesne) {
      if (harita.erase((Obj *)e.p)) bolge_nesnesini_birak((Obj *)e.p, zehir);
    } else if (zehir) {
      memset(e.p, ARENA_ZEHIR_BAYT, e.boy);
    } else {
      free(e.p);
    }
  }
  std::vector<DerinEk>().swap(ek);
}
}  // extern "C" — sablon C ilintili olamaz
template <class Kume>
static void bolgeyi_birak(std::vector<Obj *> &v, Kume &set) {
  const bool zehir = arena_zehir_acik();
  for (Obj *o : v)
    if (set.erase(o)) {
      if (zehir) region_zehirle_one(o);
      else region_free_one(o);
    }
  std::vector<Obj *>().swap(v);
  Kume().swap(set);
}
extern "C" {
static void arenayi_birak(AOTArena *&a) {
  if (!a) return;
  arena_zincirini_birak(a->head);
  if (!arena_zehir_acik()) free(a);
  a = nullptr;
}

// aot_thread_entry'nin son adimi (sonuc SUREC omurlu kopyaya alindiktan
// SONRA): THREAD omrunun sonu. Iscinin butun arenasi, THREAD bolgesi (nokta
// disinda kurulan kaplar, THREAD kopyalari, arguman kopyasi), acik kalmis
// noktalarin bolgesi ve async baglaminin arenasi/bolgesi birakilir.
// Guvenli, cunku THREAD omurlu hicbir sey SUREC omurlu bir yerden
// gosterilmiyor: global ve kalici kaba her yazma onu kopyaladi
// (deger_surece_kisa), sonuc da kopya. Bkz. "THREAD YASAM KATMANI".
// (2026-11-27 ara cozumu yalniz KESIN OLU bloklari birakiyordu; noktasiz
// isci 4 KB ilk blogu, async kullanan isci async arenasini tutuyordu.)
extern "C" void aot_async_thread_exit(void);  // runtime/tulpar_async.cpp
// Async baglamini birak (zamanlayici durumu silinirken): arenasi, bolgesi,
// kendisi.
extern "C" void aot_arena_ctx_free(void *ctx) {
  AotArenaCtx *c = static_cast<AotArenaCtx *>(ctx);
  if (!c) return;
  ekleri_hepsini_birak(c->ek, c->region_set);
  bolgeyi_birak(c->region, c->region_set);
  arenayi_birak(c->arena);
  if (g_async_ctx == c) g_async_ctx = nullptr;
  delete c;
}

static void aot_isci_omrunu_bitir(void) {
  aot_async_thread_exit();  // bekleyen is yoksa baglam burada gider
  ekleri_hepsini_birak(g_region_ek, g_region_set);
  bolgeyi_birak(g_region, g_region_set);
  g_arena_checkpoint_top = 0;
  bolgeyi_birak(g_thread_region, g_thread_region_set);
  arenayi_birak(g_aot_string_arena);
  if (AotArenaCtx *c = g_async_ctx) {
    ekleri_hepsini_birak(c->ek, c->region_set);
    bolgeyi_birak(c->region, c->region_set);
    c->top = 0;
    arenayi_birak(c->arena);
  }
  havuzu_bosalt();
}

// Etkin baglamin acik kontrol noktasi sayisi (A.2 denetimi: coroutine'de
// await aninda 0 olmali).
extern "C" int aot_arena_checkpoint_depth(void) { return g_arena_checkpoint_top; }

// D3 YEREL (Kural 4.2, 2026-11-30): noktayi asan YEREL degiskene atama. Yerel
// atama bir LLVM store'u, kap yazmasi degil — calisma zamani bariyeri onu
// gormez. Derleyici, `arena_save` cagiran fonksiyonda nesne tutabilecek her
// yerel icin bildirim aninda derinligi (`aot_arena_checkpoint_depth`) bir
// yuvaya yazar ve atamada (yalniz etiket NESNE ise) bunu cagirir:
//   top >  *d : deger yerelden derinde kurulmus olabilir -> *d derinligine
//               kopya (o derinlik geri sarilinca birakilir);
//   top <  *d : yerelin bildirildigi nokta kapandi; yeni deger daha sig,
//               yerel artik `top` derinliginde yasiyor -> *d = top;
//   top == *d : ayni nokta — paylasim (Bolum 8.1).
extern "C" VMValue aot_yerel_derin(VMValue v, int32_t *d) {
  const int top = g_arena_checkpoint_top;
  if (top < *d) { *d = top; return v; }
  if (top == *d || !IS_OBJ(v) || !AS_OBJ(v)) return v;
  if (hepsi_oto(*d)) return aot_tasi(v, *d);
  if (deger_derinligi(AS_OBJ(v)) <= *d) return v;
  return aot_persist_derin(v, *d);
}
// Promise'i (ya da baska bir nesneyi) etkin baglamin bolgesine kaydet:
// kontrol noktasi aciksa izlenir, degilse kalici (izlenmeyen sayilir).
extern "C" void aot_region_track_obj(Obj *o) { region_track(o); }
// Bolgede OLMAYAN bir kabi serbest birak (reddedilen gather'in kismi sonuc
// dizisi). Bolgedeyse geri sarma birakacak — iki kez birakmamak icin dokunma
// (Async RFC A3: eskiden arc_release + bolge = cift free adayi).
extern "C" void aot_free_untracked_container(Obj *o) {
  if (!o || o->arena_allocated || g_region_set.count(o) || obj_thread_owned(o))
    return;  // bolgede (nokta ya da THREAD): o birakacak
  region_free_one(o);
}

// Wrapper for AOT print (takes pointer to VMValue, calls vm_print_value which
// takes value)
#include <cstddef>
void aot_print_value(VMValue *v) { vm_print_value(*v); }

// ============================================================
// FAST STRING CONCATENATION (for AOT optimization)
// Uses Arena allocator for O(1) allocation overhead
// ============================================================

// Fast string append - ultra-optimized version with Arena
// Defined further down (next to the toString builtin); forward-declared so the
// concat path can coerce a non-string operand to its string form.
VMValue aot_to_string(VMValue value);

// Dizgi olmayan bir degerin toString metni, AYIRMADAN (asagida, aot_to_string
// ile ayni dallar). Donus: uzunluk; metin `buf`ta.
static int aot_value_text(VMValue value, char *buf, size_t n);
// Nesne operandli birlestirme (soguk kol) ve ortak metin bicimleyici —
// ikisi de asagida, toString'in yaninda.
static VMValue aot_concat_obj(VMValue a, VMValue b);
static void ikili_islem_yedek(VM *vm, VMValue a, VMValue b, int op,
                              VMValue *result);
static void aot_value_repr(std::string &out, VMValue v);

VMValue aot_string_concat_fast(VMValue a, VMValue b) {
  // `+` with a string on either side is concatenation: the other operand is
  // coerced with toString semantics so `"n = " + 5` yields "n = 5" instead of
  // a silently-wrong 0. (string+string skips coercion — the common fast path.)
  //
  // Zorlama ARA DIZGI AYIRMIYOR (2026-10-01): eskiden aot_to_string ile
  // arenaya bir dizgi kurulup hemen kopyalaniyordu — `"k" + i` iki ayirma
  // idi. Codegen ayrica `S + toString(x)` kalibini `S + x` olarak buraya
  // getiriyor (llvm_backend.cpp tostring_concat_arg), yani o kalip da tek
  // ayirma. Metin aot_to_string'inkiyle bayt bayt ayni (ayni fonksiyon).
  //
  // Nesne operand (`"x" + dizi`) soguk kola gider: metni sinirsiz uzun, 64
  // baytlik yigin tamponuna sigmaz (aot_concat_obj, toString ile ayni metin).
  char ta[64], tb[64];
  const char *pa, *pb;
  int len1, len2;
  if (IS_STRING(a)) { pa = AS_STRING(a)->chars; len1 = AS_STRING(a)->length; }
  else if (__builtin_expect(IS_OBJ(a), 0)) return aot_concat_obj(a, b);
  else { len1 = aot_value_text(a, ta, sizeof ta); pa = ta; }
  if (IS_STRING(b)) { pb = AS_STRING(b)->chars; len2 = AS_STRING(b)->length; }
  else if (__builtin_expect(IS_OBJ(b), 0)) return aot_concat_obj(a, b);
  else { len2 = aot_value_text(b, tb, sizeof tb); pb = tb; }

  int total_len = (int)((unsigned)len1 + (unsigned)len2);
  if (__builtin_expect(total_len < 0, 0)) {
    dizgi_boy_hatasi();
    return a;
  }

  // Single AOT ARENA allocation for both struct and chars
  size_t alloc_size = sizeof(ObjString) + (size_t)total_len + 1;
  char *block = static_cast<char *>(aot_arena_alloc(alloc_size));
  if (!block)
    return VM_INT(0);

  ObjString *result = (ObjString *)block;
  result->obj.type = OBJ_STRING;
  result->obj.arena_allocated = 1;
  result->obj.ref_count = 1;
  result->obj.is_moved = 0;
  result->length = total_len;

  // Direct memory copy
  memcpy(result->chars, pa, len1);
  memcpy(result->chars + len1, pb, len2);
  result->chars[total_len] = '\0';

  // Lazy hash
  result->hash = 0;

  return VM_OBJ((Obj *)result);
}

// METIN TAMPONU (2026-12-28) — dongude `s = s + x` ile buyuyen dizgi yereli.
// Eskiden her ekleme butun metni yeni bir dizgiye kopyaliyordu: n ekleme n^2/2
// bayt, ve arena hicbirini geri almiyordu. Derleyici `s`e baska basvuru
// olmadigini biliyorsa (llvm_backend.cpp metin_dongusu_uret) `sahip` tamponu
// yerinde buyur; bilmedigi her kullanimdan once `sahip`i sifirlar.
//
// Omur: `derin` (degiskenin nokta derinligi). O derinlikteyken kucuk tampon
// arenadan gelir, uctaysa kopyasiz uzar; ic noktadayken ve buyukken malloc —
// buyuyunce eskisi hemen birakilir.
void vm_binary_op(VM *vm, VMValue *a_ptr, VMValue *b_ptr, int op_token,
                  VMValue *result);
struct MetinDurum {  // yerlesim: llvm_backend.cpp metin_durum_tipi
  ObjString *sahip;
  int64_t kap;       // karakter kapasitesi (NUL haric)
  int32_t derin;
  int32_t malloclu;  // 1: buyurken eskisi birakilabilir
};
static const size_t METIN_ARENA_SINIR = 64 * 1024;

static inline size_t metin_arena_boyu(int64_t kap) {
  return (sizeof(ObjString) + (size_t)kap + 1 + AOT_ARENA_ALIGNMENT - 1) &
         ~(size_t)(AOT_ARENA_ALIGNMENT - 1);
}

// `o`nun metnini tasiyan, en az `gerek` karakterlik sahipli tampon. Eski malloc
// tamponu `*eski`ye yazilir: parcalar onu gosterebilir, kopyadan sonra birakilir.
static ObjString *metin_buyut(MetinDurum *d, ObjString *o, int64_t gerek, ObjString **eski) {
  const int top = g_arena_checkpoint_top;
  if (top < d->derin) d->derin = top;
  int64_t kap = gerek * 2 < 47 ? 47 : gerek * 2;
  if (kap > INT32_MAX) kap = INT32_MAX;
  const bool sahipli = o == d->sahip;
  const size_t boy = metin_arena_boyu(kap);
  const bool arenadan =
      top == d->derin && (boy <= METIN_ARENA_SINIR || (g_arena_isci && d->derin == 0));
  if (sahipli && !d->malloclu && arenadan && o->obj.arena_allocated && g_aot_string_arena) {
    AOTArenaBlock *b = g_aot_string_arena->current;
    const size_t eski_boy = metin_arena_boyu(d->kap);
    if (b && (char *)o + eski_boy == b->memory + b->used && (char *)o >= b->memory &&
        b->used + (boy - eski_boy) <= b->size) {
      b->used += boy - eski_boy;
      g_aot_string_arena->total_allocated += boy - eski_boy;
      d->kap = kap;
      return o;
    }
  }
  ObjString *y = (ObjString *)(arenadan ? aot_arena_alloc(boy) : malloc(boy));
  if (!y) return nullptr;
  y->obj.type = OBJ_STRING;
  y->obj.arena_allocated = arenadan ? 1 : 0;
  y->obj.ref_count = 1;
  y->obj.is_moved = 0;
  y->length = o->length;
  memcpy(y->chars, o->chars, (size_t)o->length);
  if (sahipli && d->malloclu) *eski = o;
  d->malloclu = 0;
  if (!arenadan) {
    if (d->derin > 0) derinlige_kaydet((Obj *)y, d->derin);
    else if (g_arena_isci) thread_region_track((Obj *)y);
    d->malloclu = d->derin > 0 || !g_arena_isci;
  }
  d->sahip = y;
  d->kap = kap;
  return y;
}

// v[0] = v[0] + v[1] + ... + v[n]. `soyulan`: derleyicinin toString(x) yerine
// x gecirdigi parcalar.
extern "C" void aot_metin_ekle(VMValue *v, int32_t n, uint32_t soyulan, MetinDurum *d) {
  if (__builtin_expect(!IS_STRING(v[0]), 0)) {  // `str s = null`: siradan `+`
    VMValue a = v[0];
    for (int i = 1; i <= n; i++) {
      VMValue b = (soyulan >> (i - 1)) & 1 ? aot_to_string(v[i]) : v[i], r;
      vm_binary_op(nullptr, &a, &b, TOKEN_PLUS, &r);
      a = r;
    }
    int32_t derin = d->derin;
    v[0] = aot_yerel_derin(a, &derin);
    return;
  }
  char metin[16][64];
  const char *p[16];
  int boy[16];
  ObjString *o = AS_STRING(v[0]);
  int64_t toplam = o->length;
  for (int i = 0; i < n; i++) {
    VMValue &x = v[i + 1];
    if (IS_OBJ(x) && !IS_STRING(x)) x = aot_to_string(x);
    if (IS_STRING(x)) { p[i] = AS_STRING(x)->chars; boy[i] = AS_STRING(x)->length; }
    else { boy[i] = aot_value_text(x, metin[i], sizeof metin[i]); p[i] = metin[i]; }
    toplam += boy[i];
  }
  ObjString *eski = nullptr;
  if (o != d->sahip || toplam > d->kap) {
    o = toplam > INT32_MAX - 64 ? nullptr : metin_buyut(d, o, toplam, &eski);
    if (!o) {
      aot_runtime_error(tulpar::i18n::tr_en("Calisma Zamani Hatasi: Metin icin bellek yetmedi",
                                            "Runtime Error: out of memory growing a string"));
      return;
    }
  }
  char *uc = o->chars + o->length;
  for (int i = 0; i < n; i++) {
    memcpy(uc, p[i], (size_t)boy[i]);
    uc += boy[i];
  }
  *uc = '\0';
  o->length = (int)toplam;
  o->hash = 0;
  if (eski) {
    if (d->derin > 0) g_region_set.erase((Obj *)eski);  // g_region_ek girisi bosa duser
    if (arena_zehir_acik()) memset(eski, ARENA_ZEHIR_BAYT, sizeof(ObjString) + (size_t)eski->length);
    else free(eski);
  }
  v[0] = VM_OBJ((Obj *)o);
}

// `s = "sabit"`: sahipli tampon varsa onu yeniden kullan.
extern "C" void aot_metin_yaz(VMValue *v, MetinDurum *d) {
  if (!d->sahip || !IS_STRING(*v)) return;
  const ObjString *k = AS_STRING(*v);
  ObjString *o = d->sahip;
  if (k->length > d->kap) return;
  memcpy(o->chars, k->chars, (size_t)k->length + 1);
  o->length = k->length;
  o->hash = 0;
  *v = VM_OBJ((Obj *)o);
}

// v[0] + v[1] + ... + v[n-1], tek ayirma (kodgen emit_metin_zinciri; n <= 16).
VMValue aot_metin_birlestir_ptr(VMValue *v, int32_t n) {
  char metin[16][64];
  const char *p[16];
  int boy[16];
  int64_t toplam = 0;
  for (int i = 0; i < n; i++) {
    VMValue x = v[i];
    if (__builtin_expect(IS_OBJ(x) && !IS_STRING(x), 0)) x = aot_to_string(x);
    if (IS_STRING(x)) { p[i] = AS_STRING(x)->chars; boy[i] = AS_STRING(x)->length; }
    else { boy[i] = aot_value_text(x, metin[i], sizeof metin[i]); p[i] = metin[i]; }
    toplam += boy[i];
  }
  if (__builtin_expect(toplam > INT32_MAX, 0)) {
    dizgi_boy_hatasi();
    return v[0];
  }
  ObjString *o = (ObjString *)aot_arena_alloc(sizeof(ObjString) + (size_t)toplam + 1);
  if (!o) return VM_INT(0);
  o->obj.type = OBJ_STRING;
  o->obj.arena_allocated = 1;
  o->obj.ref_count = 1;
  o->obj.is_moved = 0;
  o->length = (int)toplam;
  o->hash = 0;
  char *uc = o->chars;
  for (int i = 0; i < n; i++) {
    memcpy(uc, p[i], (size_t)boy[i]);
    uc += boy[i];
  }
  *uc = '\0';
  return VM_OBJ((Obj *)o);
}

// Kap parcanin metnini hemen al (sonraki parca kabi degistirebilir).
extern "C" void aot_metin_sabitle(VMValue *v) {
  if (IS_OBJ(*v) && !IS_STRING(*v)) *v = aot_to_string(*v);
}

VMValue aot_string_concat_fast_ptr(VMValue *a_ptr, VMValue *b_ptr) {
  if (!a_ptr || !b_ptr)
    return VM_INT(0);
  return aot_string_concat_fast(*a_ptr, *b_ptr);
}

// `a + b`, iki yan da nesne etiketli (codegen'in hizli yolu). Iki yan da
// dizgi degilse birlestirme yok: `[1] + [2]` "[1][2]" DIZGISI veriyordu
// (2026-12-28). toString'li birlestirme buraya ugramaz (yukaridaki giris).
extern "C" VMValue aot_nesne_arti_ptr(VMValue *a, VMValue *b) {
  if (IS_STRING(*a) || IS_STRING(*b) || IS_DILIM(*a) || IS_DILIM(*b))
    return aot_string_concat_fast(*a, *b);
  VMValue r = VM_INT(0);
  ikili_islem_yedek(nullptr, *a, *b, TOKEN_PLUS, &r);
  return r;
}

// Create string from C string literal (fast path)
VMValue aot_string_from_cstr(const char *cstr) {
  int len = strlen(cstr);
  ObjString *str = aot_allocate_string(cstr, len);
  return VM_OBJ((Obj *)str);
}

// Pre-allocated string builder for loops
typedef struct {
  char *buffer;
  int length;
  int capacity;
} StringBuilder;

static_assert(sizeof(int64_t) >= sizeof(StringBuilder *), "tutamac int64'e sigar");
// Uretilen kod tutamaci isaretci turunde tasiyor (int <-> ptr); gercek adres
// tablodan (tutamac.hpp). 0 sessizce yok sayilir, gecersizi hata firlatir.
static inline StringBuilder *sb_coz(StringBuilder *h) {
  return (StringBuilder *)tutamac_coz((int64_t)(uintptr_t)h, TUTAMAC_SB);
}

StringBuilder *aot_stringbuilder_new(int initial_capacity) {
  StringBuilder *sb = static_cast<StringBuilder*>(malloc(sizeof(StringBuilder)));
  char *t = nullptr;
  if (sb) {
    // Kapasite ipucudur: dev deger ayrilamiyorsa kucukten baslanir.
    sb->capacity = initial_capacity > 64 ? initial_capacity : 64;
    t = static_cast<char *>(malloc((size_t)sb->capacity));
    if (!t) t = static_cast<char *>(malloc((size_t)(sb->capacity = 64)));
  }
  if (!t) {
    free(sb);
    bellek_hatasi(4096);
    return nullptr;
  }
  sb->buffer = t;
  sb->buffer[0] = '\0';
  sb->length = 0;
  const int64_t h = tutamac_ac(TUTAMAC_SB, sb);
  if (!h) { free(t); free(sb); }
  return (StringBuilder *)(uintptr_t)h;
}

// En az `ek` + NUL baytlik yer ac. false: sigmadi (yalniz yumusak kipte doner).
static bool __attribute__((noinline, cold)) sb_buyut(StringBuilder *sb, int ek) {
  const int64_t gerek = (int64_t)sb->length + ek + 1;
  if (gerek > DIZGI_EN_COK) {
    dizgi_boy_hatasi();
    return false;
  }
  const int64_t kap = std::min<int64_t>(gerek * 2, INT32_MAX);
  char *t = static_cast<char *>(realloc(sb->buffer, (size_t)kap));
  if (!t) {
    bellek_hatasi((size_t)kap);
    return false;
  }
  sb->buffer = t;
  sb->capacity = (int)kap;
  return true;
}

static inline __attribute__((always_inline)) void sb_ekle(StringBuilder *sb, const char *str, int len) {
  if (!sb || !str || len <= 0) return;
  if (len >= sb->capacity - sb->length && !sb_buyut(sb, len)) return;
  char *d = sb->buffer + sb->length;
  // Kisa parca (ayrac, sayi, ad) satir icinde: memcpy cagrisi parcanin
  // kendisinden pahali, tutamac denetiminin bedelini de karsiliyor.
  if (len <= 16) {
    if (len >= 8) {
      uint64_t a, b;
      memcpy(&a, str, 8); memcpy(&b, str + len - 8, 8);
      memcpy(d, &a, 8); memcpy(d + len - 8, &b, 8);
    } else if (len >= 4) {
      uint32_t a, b;
      memcpy(&a, str, 4); memcpy(&b, str + len - 4, 4);
      memcpy(d, &a, 4); memcpy(d + len - 4, &b, 4);
    } else {
      const char a = str[0], b = str[len >> 1], c = str[len - 1];
      d[0] = a; d[len >> 1] = b; d[len - 1] = c;
    }
  } else {
    memcpy(d, str, (size_t)len);
  }
  d[len] = '\0';
  sb->length += len;
}

// Isci varken StringBuilder islemleri tutamac basina siralanir. Tutamac kilit
// ALTINDA cozulur: baska bir thread'in sb_free'si araya giremez.
#define SB_KILIDI(h) \
  std::optional<KapKilidi> sb_kilit; \
  if (isci_var()) sb_kilit.emplace((const void *)((uintptr_t)(h) << 4))

// Kilitli kol ayri fonksiyonda: sicak yolun cercevesine kilit girmesin
// (benchmarks/fair strcat: ayni govdede +%13).
static void __attribute__((noinline, cold)) sb_ekle_kilitli(StringBuilder *h, const char *str, int len) {
  KapKilidi k((const void *)((uintptr_t)h << 4));
  sb_ekle(sb_coz(h), str, len);
}
void aot_stringbuilder_append(StringBuilder *h, const char *str, int len) {
  if (isci_var()) { sb_ekle_kilitli(h, str, len); return; }
  sb_ekle(sb_coz(h), str, len);
}

// Format a Tulpar float for display: en KISA, ayni double'a geri donen
// ondalik gosterim. 3.14 -> "3.14", 1000000.5 -> "1000000.5",
// 0.1+0.2 -> "0.30000000000000004". Python/Go/Rust/JS ile ayni davranis.
//
// ONCEDEN float32'ye YUVARLIYORDU. Yorumundaki gerekce ("the LLVM backend
// uses a 32-bit float type") YANLISTI: backend->float_type ilk gunden beri
// LLVMDoubleType ve VMValue payload'i 8 bayt. Yani her basilan float ~7
// haneye kirpiliyordu ve print, tuttugu sayidan BASKA bir sayi yaziyordu.
// Bu ayni zamanda parser'daki gercek kirpma hatasini (ASTNode_C.value
// .float_value `float` idi) GIZLIYORDU — ikisi birlikte olculdu 2026-09-05.
// Regresyon: tests/float_precision.test.tpr
//
// NaN / sonsuz (2026-10-02, Tuzaklar 7j): PLATFORMDAN BAGIMSIZ sabit metin —
// "nan", "inf", "-inf". NaN'in isareti YAZILMAZ. Eskiden printf'e
// birakiliyordu ve ayni program farkli seyler basiyordu: glibc isaret bitli
// NaN'a "-nan" der ve x86'da calisma aninda 0.0/0.0 ISARET BITLI NaN uretir
// (AArch64'te isaretsiz) — yani `print(z/z)` Linux x86_64'te "-nan", macOS
// arm64'te "nan"; MSVCRT ise "-nan(ind)" / "1.#INF" yazar. NaN'da strtod
// geri donusu hic tutmadigi icin dongu 17 haneye kadar bosuna donuyordu.
// Isaretsiz "nan": Python ve Go da NaN'in isaretini basmaz. -0.0 ise "-0"
// kalir (geri donen en kisa gosterim; isaret bir bilgi).
//
// HIZ (2026-12-29): eskiden 1..17 hanenin HER BIRI snprintf + strtod ile
// deneniyordu (0.1+0.2 icin 17 cift). `float_kisa_bicim` en cok 15 anlamli haneli
// sayilari (gundelik degerlerin hemen hepsi) tamsayi aritmetigiyle yazar; kalan
// 15/16/17 haneyi dener. Metin ayni: 15 haneli ondaliklar double araligindan
// SEYREK, yani geri donen <= 15 haneli gosterim tektir ve `%.15g` onu (sondaki
// sifirlari atarak) verir. Eski dongu ile karsilastirma: tests/float_metin.sh.
static const double k_on_us[23] = {1e0,  1e1,  1e2,  1e3,  1e4,  1e5,  1e6,  1e7,
                                   1e8,  1e9,  1e10, 1e11, 1e12, 1e13, 1e14, 1e15,
                                   1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
static inline int aot_itoa(long long v, char *out);

// a in [1e-4, 1e15), a = m / 10^k (m < 10^15, k en kucuk) ise yazar; yoksa 0.
static int float_kisa_bicim(char *buf, double value) {
  const double a = value < 0 ? -value : value;
  if (!(a >= 1e-4 && a < 1e15)) return 0;
  char *w = buf;
  if (value < 0) *w++ = '-';
  for (int k = 0; k <= 19; k++) {
    // a * 10^k, m'den en cok m * 2^-52 < 0,23 uzakta: yuvarlama dogru m'yi verir.
    const double t = a * k_on_us[k];
    if (t >= 1e15) return 0;
    const int64_t m = (int64_t)(t + 0.5);
    const double d = t - (double)m;
    if ((d < 0 ? -d : d) > t * 4.5e-16) continue;
    // Tam iki sayinin bolumu DOGRU yuvarlanir: strtod("m / 10^k") ile ayni.
    if (m >= 1000000000000000LL || (double)m / k_on_us[k] != a) continue;
    if (k == 0) return (int)(w - buf) + aot_itoa(m, w);
    char h[24];
    const int hn = aot_itoa(m, h);
    const int tam = hn > k ? hn - k : 0;
    if (tam) memcpy(w, h, (size_t)tam);
    else *w = '0';
    w += tam ? tam : 1;
    *w++ = '.';
    for (int z = hn; z < k; z++) *w++ = '0';
    memcpy(w, h + tam, (size_t)(hn - tam));
    w += hn - tam;
    *w = '\0';
    return (int)(w - buf);
  }
  return 0;
}

int aot_format_float(char *buf, size_t n, double value) {
  if (__builtin_expect(!__builtin_isfinite(value), 0)) {
    const char *t = value != value ? "nan" : (value < 0 ? "-inf" : "inf");
    return snprintf(buf, n, "%s", t);
  }
  if (n >= 32)
    if (int len = float_kisa_bicim(buf, value)) return len;
  // Normal alti (denormal) sayilarda aralik genis, 15 hane kurali tutmaz.
  const double buyukluk = value < 0 ? -value : value;
  const int ilk_hane = buyukluk != 0 && buyukluk < 2.2250738585072014e-308 ? 1 : 15;
  for (int prec = ilk_hane; prec <= 17; prec++) {  // 17 sig-fig herhangi bir double'i geri dondurur
    int len = snprintf(buf, n, "%.*g", prec, value);
    if (strtod(buf, nullptr) != value) continue;
    // `%g` us [-4, prec) araligindan cikinca bilimsele geciyor. En kisa
    // gosterimde bu siradan sayilarda da tetikleniyor: 30.0 -> "3e+01",
    // 100.0 -> "1e+02". Ikisi de geri donuyor, yani dongu kabul ediyor —
    // ama kimse bir skoru ya da koordinati boyle yazmaz ve print'in
    // gosterdigi bu. Okurun duz bekledigi buyuklukte sabit gosterime don;
    // bilimsel yalniz uclarda kalsin.
    if (memchr(buf, 'e', (size_t)len) == nullptr) return len;
    double a = value < 0 ? -value : value;
    if (a < 1e-4 || a >= 1e16) return len;
    // Buraya YALNIZCA `%g`nin BUYUK tarafta bilimsele gectigi durum dusuyor:
    // kucuk taraf (us < -4) yukaridaki buyukluk korumasina takiliyor, sifir
    // ise hic 'e' uretmiyor. Buyuk tarafta bilimsel demek "us >= anlamli
    // basamak sayisi" demek — yani tam sayi kismi anlamli basamaklardan
    // uzun, dolayisiyla KESIR YOK. O yuzden ondalik basamak hesabi
    // gereksiz: her zaman sifir cikiyor. (Once genel bir `prec - 1 - exp10`
    // hesabi yazilmisti; enjeksiyon o hesabi bozunca hicbir test kirilmadi
    // ve sebebi buydu — ulasilabilir yolda sonuc degismiyordu.)
    int flen = snprintf(buf, n, "%.0f", value);
    // Sabit gosterim de geri DONMELI; donmuyorsa bilimsel olani birak,
    // tuttugundan baska bir sayi yazma.
    //
    // NOT: bu denetim ile yukaridaki `memchr` erken donusu KARSILIKLI
    // GEREKSIZ — birini tek basina kaldirinca butun testler yine geciyor
    // (olculdu), cunku kalan digerinin durumunu da kapsiyor. Ikisi birden
    // kalkarsa 3.14 "3" basiyor. Cift olarak BILEREK duruyor: erken donus
    // hizli yol (yaygin durumda ikinci snprintf yok), bu ise dogruluk
    // agi. "Olu goruniyor" diye birini silme.
    if (strtod(buf, nullptr) == value) return flen;
    return snprintf(buf, n, "%.*g", prec, value);
  }
  return snprintf(buf, n, "%.17g", value);
}

// Append VMValue to StringBuilder (handles any type)
// Tamsayi -> ondalik metin. printf bicim cozumlemesi YOK, strlen YOK:
// basamaklari yazip UZUNLUGU dondururuyor.
//
// Niye: `toString(int)` snprintf("%lld") + strlen + ayirma yapiyordu, yani
// basamaklar uzerinden uc gecis ve her cagrida bicim dizesinin cozumlenmesi.
// Olculdu (2026-09-03): cagri basina ~29 ns; dizgi kurma kiyaslamasinin
// 2M cagrisinda 58 ms.
//
// LLONG_MIN guvenli: negatifi dogrudan negatiflemek tasar, o yuzden
// isaretsize (-(v+1))+1 ile geciliyor.
//
// IKI HANE BIRDEN, SONDAN BASA (2026-10-02). Eski yol her haneyi bir
// `% 10` / `/ 10` ile gecici tampona tersten yazip sonra ters kopyaliyordu.
// Simdi once hane SAYISI bulunur (karsilastirmayla), hedefe dogrudan sondan
// basa yazilir ve her adim `% 100` ile iki hane uretip "00".."99" tablosundan
// kopyalar: bolme sayisi yariya, ara tampon ve ters kopya yok. Cikti bayt
// bayt ayni (tests/itoa_esdeger.test.tpr, aot_itoa'dan bagimsiz bir Tulpar
// basvurusuyla karsilastirir). Olculdu (Ryzen 7 9800X3D, 2026-10-02, 5M bes
// haneli sb_append(int)): 30 -> 17 ms; benchmarks/fair/parse metin kurma
// 41 -> 27 ms (C 27).
static const char kItoaDigits2[201] =
    "0001020304050607080910111213141516171819"
    "2021222324252627282930313233343536373839"
    "4041424344454647484950515253545556575859"
    "6061626364656667686970717273747576777879"
    "8081828384858687888990919293949596979899";
static inline int aot_itoa_ndigits(unsigned long long u) {
  int n = 1;
  for (;;) {
    if (u < 10ULL) return n;
    if (u < 100ULL) return n + 1;
    if (u < 1000ULL) return n + 2;
    if (u < 10000ULL) return n + 3;
    u /= 10000ULL;
    n += 4;
  }
}
static inline int aot_itoa(long long v, char *out) {
  const bool neg = v < 0;
  unsigned long long u = neg ? (unsigned long long)(-(v + 1)) + 1ULL
                             : (unsigned long long)v;
  if (neg) *out++ = '-';
  const int n = aot_itoa_ndigits(u);
  char *p = out + n;
  *p = '\0';
  while (u >= 100ULL) {
    const unsigned r = (unsigned)(u % 100ULL);
    u /= 100ULL;
    p -= 2;
    memcpy(p, kItoaDigits2 + 2 * r, 2);
  }
  if (u >= 10ULL) {
    p -= 2;
    memcpy(p, kItoaDigits2 + 2 * u, 2);
  } else {
    *--p = (char)('0' + (int)u);
  }
  return n + (neg ? 1 : 0);
}

// TAMSAYI icin ozel giris noktasi: VMValue kurmadan, dogrudan i64.
//
// Niye: genel yol VMValue'yu yigina yazip POINTER geciriyor (aot_*_ptr ABI).
// Olculdu (2026-09-03) — sb_append'e SABIT bir int vermek 5.8 ns, HESAPLANMIS
// bir int vermek 16.6 ns suruyordu. Fark modulodan degil (0.55 ns): sabitte
// LLVM yigina yazmayi dongu disina tasiyor, hesaplanmista her turda yaziyor.
// Aradaki ~11 ns tamamen o kutulama+yazma.
static void __attribute__((noinline, cold)) sb_ekle_int_kilitli(StringBuilder *h, long long v) {
  char buf[24];
  sb_ekle_kilitli(h, buf, aot_itoa(v, buf));
}
void aot_stringbuilder_append_int(StringBuilder *h, long long v) {
  if (isci_var()) { sb_ekle_int_kilitli(h, v); return; }
  StringBuilder *sb = sb_coz(h);
  if (!sb) return;
  // Rakamlari DOGRUDAN tampona yaz. Eskiden once yigindaki `buf`a yazilip
  // sonra aot_stringbuilder_append ile memcpy'leniyordu; bu, cagri basina
  // bir memcpy (uzunluk degisken oldugu icin satir ici alinmiyor) + ikinci
  // bir sinir hesabi + gereksiz bir yazma gecisi demekti.
  //
  // Yer ayirma sabit: int64 en fazla 20 hane + isaret + NUL = 22. Her
  // seferinde 24 bayt garanti etmek, uzunluga gore hesap yapmaktan hem
  // ucuz hem de tasmaya kapali.
  if (24 >= sb->capacity - sb->length && !sb_buyut(sb, 24)) return;
  sb->length += aot_itoa(v, sb->buffer + sb->length);   // itoa NUL'u da yaziyor
}

static void __attribute__((noinline, cold)) aot_sb_append_obj(StringBuilder *sb, VMValue val) {
  std::string s;
  aot_value_repr(s, val);
  sb_ekle(sb, s.data(), dizgi_boyu(s.size()));
}

static void __attribute__((noinline, cold)) sb_ekle_deger_kilitli(StringBuilder *h, VMValue val) {
  if (IS_STRING(val)) { sb_ekle_kilitli(h, AS_STRING(val)->chars, AS_STRING(val)->length); return; }
  if (IS_INT(val)) { sb_ekle_int_kilitli(h, (long long)AS_INT(val)); return; }
  if (!IS_FLOAT(val) && !IS_BOOL(val) && !IS_OBJ(val)) return;
  char buf[64];
  if (IS_FLOAT(val)) {
    const int n = aot_format_float(buf, sizeof buf, AS_FLOAT(val));
    sb_ekle_kilitli(h, buf, n);
  } else if (IS_BOOL(val)) {
    sb_ekle_kilitli(h, AS_BOOL(val) ? "true" : "false", AS_BOOL(val) ? 4 : 5);
  } else {  // kap metni kilit almadan once kurulur
    std::string s;
    aot_value_repr(s, val);
    sb_ekle_kilitli(h, s.data(), dizgi_boyu(s.size()));
  }
}
void aot_stringbuilder_append_vmvalue(StringBuilder *h, VMValue val) {
  if (isci_var()) { sb_ekle_deger_kilitli(h, val); return; }
  StringBuilder *sb = sb_coz(h);
  if (!sb) return;
  if (IS_STRING(val)) {
    ObjString *str = AS_STRING(val);
    sb_ekle(sb, str->chars, str->length);
  } else if (IS_INT(val)) {
    // snprintf DEGIL: olculdu (2026-09-03) sb_append(int) cagri basina
    // ~22 ns suruyordu ve dizgi kurma kiyaslamasinin 2M cagrisinda 44.5 ms
    // ile tek basina baskin maliyetti. Bicim dizesi cozumlemesi bir tamsayi
    // yazmak icin gereksiz is.
    char buf[24];
    int len = aot_itoa((long long)AS_INT(val), buf);
    sb_ekle(sb, buf, len);
  } else if (IS_FLOAT(val)) {
    char buf[64];
    int len = aot_format_float(buf, sizeof(buf), AS_FLOAT(val));
    sb_ekle(sb, buf, len);
  } else if (IS_BOOL(val)) {
    const char *s = AS_BOOL(val) ? "true" : "false";
    sb_ekle(sb, s, strlen(s));
  } else if (IS_OBJ(val)) {
    // Dizi / json / struct dizisi: toString ile ayni metin (eskiden HICBIR
    // sey eklenmiyordu — sessizce kayboluyordu). Soguk kol ayri fonksiyonda:
    // std::string'in yikicisi sicak int/dizgi yolunun cercevesine girmesin.
    aot_sb_append_obj(sb, val);
  }
}

// Pointer-ABI wrapper (the aot_*_ptr pattern): codegen passes the VMValue
// through a stack slot instead of by value. The old by-value call was
// declared with the raw {i32,i64} aggregate — the SysV lowering trap the
// llvm_make_vmvalue_func_type comment documents — so the callee received a
// corrupted VMValue and AS_STRING dereferenced garbage (segfault on the
// very first sb_append).
void aot_stringbuilder_append_vmvalue_ptr(StringBuilder *sb, VMValue *val) {
  if (!val) return;
  aot_stringbuilder_append_vmvalue(sb, *val);
}

VMValue aot_stringbuilder_to_string(StringBuilder *h) {
  SB_KILIDI(h);
  StringBuilder *sb = sb_coz(h);
  if (!sb) return VM_OBJ((Obj *)aot_allocate_string("", 0));
  ObjString *str = aot_allocate_string(sb->buffer, sb->length);
  return VM_OBJ((Obj *)str);
}

void aot_stringbuilder_free(StringBuilder *h) {
  SB_KILIDI(h);
  StringBuilder *sb = (StringBuilder *)tutamac_kapat((int64_t)(uintptr_t)h, TUTAMAC_SB);
  if (!sb) return;
  free(sb->buffer);
  free(sb);
}

// Dizi / nesne / struct `==` (asagida, vm_values_equal'in yaninda).
static bool obj_values_equal(VMValue a, VMValue b);

// SAYI OLMAYAN ISLENEN (2026-12-28). Aritmetik eskiden `"5" * 2`, `[1] - [1]`,
// `1 + true` icin SESSIZCE 0, siralama (`"5" > 3`) sessizce false veriyordu:
// JSON'dan dizgi gelen bir sayi hesabi uyarisiz sifirliyordu. Kural, sayi
// yuvasinin (codegen num_unbox_checked) aynisi: bool 1/0, null 0 sayilir;
// dizgi/dizi/nesne yakalanabilir hatadir. Siralamada null hala hicbir seyden
// kucuk/buyuk degildir (SQL NULL gibi: false).
void vm_binary_op(VM *vm, VMValue *a_ptr, VMValue *b_ptr, int op_token,
                  VMValue *result);
static const char *deger_tur_adi(VMValue v) {
  if (IS_INT(v)) return "int";
  if (IS_FLOAT(v)) return "float";
  if (IS_BOOL(v)) return "bool";
  if (IS_VOID(v)) return "null";
  if (IS_STRING(v) || IS_DILIM(v)) return "str";
  if (IS_ARRAY(v) || IS_STRUCT_ARRAY(v)) return "array";
  if (IS_OBJECT(v)) return "json";
  return "object";
}
static bool sayi_islenen(VMValue *v) {
  if (IS_BOOL(*v)) *v = VM_INT(AS_BOOL(*v) ? 1 : 0);
  else if (IS_VOID(*v)) *v = VM_INT(0);
  return IS_INT(*v) || IS_FLOAT(*v);
}
// Matematik yerlesiklerinin argumani (`max`, `pow`, `floor`...). Dizgi/dizi
// gelince eskiden ISARETCI bitleri double okunuyordu: `max("a","b")` 6.06e-316.
static double sayi_argumani(VMValue v) {
  if (!sayi_islenen(&v)) {
    char m[192];
    snprintf(m, sizeof m,
             tulpar::i18n::tr_en(
                 "Calisma Zamani Hatasi: matematik fonksiyonu sayi bekler, %s geldi",
                 "Runtime Error: math function expects a number, got %s"),
             deger_tur_adi(v));
    aot_runtime_error(m);
    return 0.0;
  }
  return IS_INT(v) ? (double)AS_INT(v) : AS_FLOAT(v);
}
// Uzunlukla: strcmp ilk NUL baytinda durup `"a\0b" == "a\0c"` diyordu.
static inline bool dizgi_ayni(const ObjString *a, const ObjString *b) {
  return a->length == b->length && memcmp(a->chars, b->chars, (size_t)a->length) == 0;
}
static inline int dizgi_sira(const ObjString *a, const ObjString *b) {
  const int n = a->length < b->length ? a->length : b->length;
  const int c = memcmp(a->chars, b->chars, (size_t)n);
  return c ? c : (a->length > b->length) - (a->length < b->length);
}
static void ikili_islem_yedek(VM *vm, VMValue a, VMValue b, int op,
                              VMValue *result) {
  const bool sirala = op == TOKEN_LESS || op == TOKEN_GREATER ||
                      op == TOKEN_LESS_EQUAL || op == TOKEN_GREATER_EQUAL;
  if (sirala && (IS_VOID(a) || IS_VOID(b))) {
    *result = VM_BOOL(0);
    return;
  }
  VMValue x = a, y = b;
  if (sayi_islenen(&x) && sayi_islenen(&y)) {
    vm_binary_op(vm, &x, &y, op, result);
    return;
  }
  const char *ad = op == TOKEN_PLUS            ? "+"
                   : op == TOKEN_MINUS         ? "-"
                   : op == TOKEN_MULTIPLY      ? "*"
                   : op == TOKEN_DIVIDE        ? "/"
                   : op == TOKEN_MODULO        ? "%"
                   : op == TOKEN_LESS          ? "<"
                   : op == TOKEN_GREATER       ? ">"
                   : op == TOKEN_LESS_EQUAL    ? "<="
                                               : ">=";
  const bool dizgi = IS_STRING(a) || IS_STRING(b);
  char m[256];
  snprintf(m, sizeof m,
           tulpar::i18n::tr_en(
               "Calisma Zamani Hatasi: '%s' islemi %s ile %s arasinda yapilamaz%s",
               "Runtime Error: cannot apply '%s' to %s and %s%s"),
           ad, deger_tur_adi(a), deger_tur_adi(b),
           dizgi ? tulpar::i18n::tr_en(" (once toInt/toFloat ile sayiya cevirin)",
                                       " (convert with toInt/toFloat first)")
                 : "");
  *result = sirala ? VM_BOOL(0) : VM_INT(0);
  aot_runtime_error(m);
}

// Helper for binary operations with mixed types
// Corresponds to BINARY_OP macro in vm.c
void vm_binary_op(VM *vm, VMValue *a_ptr, VMValue *b_ptr, int op_token,
                  VMValue *result) {
  VMValue a = *a_ptr;
  VMValue b = *b_ptr;

  // Use the same Type Pair logic as VM
  uint8_t type_pair = TYPE_PAIR(a, b);

  switch (op_token) {
  case TOKEN_PLUS: // +
    switch (type_pair) {
    case TYPE_INT_INT:
      *result = VM_INT(AS_INT(a) + AS_INT(b));
      return;
    case TYPE_FLOAT_FLOAT:
      *result = VM_FLOAT(AS_FLOAT(a) + AS_FLOAT(b));
      return;
    case TYPE_INT_FLOAT:
      *result = VM_FLOAT((double)AS_INT(a) + AS_FLOAT(b));
      return;
    case TYPE_FLOAT_INT:
      *result = VM_FLOAT(AS_FLOAT(a) + (double)AS_INT(b));
      return;
    default: {
      // String concatenation when either side is a string — the concat
      // helper coerces the non-string operand (so `"n = " + 5` → "n = 5"
      // rather than a silently-wrong 0).
      if (IS_STRING(a) || IS_STRING(b)) {
        *result = aot_string_concat_fast(a, b);
        return;
      }
      ikili_islem_yedek(vm, a, b, op_token, result);
      return;
    }
    }

  case TOKEN_MINUS: // -
    switch (type_pair) {
    case TYPE_INT_INT:
      *result = VM_INT(AS_INT(a) - AS_INT(b));
      return;
    case TYPE_FLOAT_FLOAT:
      *result = VM_FLOAT(AS_FLOAT(a) - AS_FLOAT(b));
      return;
    case TYPE_INT_FLOAT:
      *result = VM_FLOAT((double)AS_INT(a) - AS_FLOAT(b));
      return;
    case TYPE_FLOAT_INT:
      *result = VM_FLOAT(AS_FLOAT(a) - (double)AS_INT(b));
      return;
    default:
      ikili_islem_yedek(vm, a, b, op_token, result);
      return;
    }

  case TOKEN_MULTIPLY: // *
    switch (type_pair) {
    case TYPE_INT_INT:
      *result = VM_INT(AS_INT(a) * AS_INT(b));
      return;
    case TYPE_FLOAT_FLOAT:
      *result = VM_FLOAT(AS_FLOAT(a) * AS_FLOAT(b));
      return;
    case TYPE_INT_FLOAT:
      *result = VM_FLOAT((double)AS_INT(a) * AS_FLOAT(b));
      return;
    case TYPE_FLOAT_INT:
      *result = VM_FLOAT(AS_FLOAT(a) * (double)AS_INT(b));
      return;
    default:
      ikili_islem_yedek(vm, a, b, op_token, result);
      return;
    }

  case TOKEN_DIVIDE: // /
    switch (type_pair) {
    case TYPE_INT_INT:
      if (AS_INT(b) == 0) {
        aot_runtime_error(tulpar::i18n::tr_en("Calisma Zamani Hatasi: Sifira bolme",
                                           "Runtime Error: Division by zero"));
        *result = VM_INT(0);
        return;
      }
      if (AS_INT(a) == INT64_MIN && AS_INT(b) == -1) {
        aot_div_error(1);   // INT_MIN / -1: kutulu yolda da UB idi
        *result = VM_INT(0);
        return;
      }
      *result = VM_INT(AS_INT(a) / AS_INT(b));
      return;
    case TYPE_FLOAT_FLOAT:
      *result = VM_FLOAT(AS_FLOAT(a) / AS_FLOAT(b));
      return;
    case TYPE_INT_FLOAT:
      *result = VM_FLOAT((double)AS_INT(a) / AS_FLOAT(b));
      return;
    case TYPE_FLOAT_INT:
      *result = VM_FLOAT(AS_FLOAT(a) / (double)AS_INT(b));
      return;
    default:
      ikili_islem_yedek(vm, a, b, op_token, result);
      return;
    }

  case TOKEN_MODULO: // %
    // Kutulu yol. Tam sayıda işaretli kalan (C ile aynı: işaret bölünenden),
    // ondalıkta `fmod`. Sıfıra bölmede bölmeyle AYNI davranış — iki farklı
    // hata biçimi tutmak kullanıcı için sürpriz olurdu.
    switch (type_pair) {
    case TYPE_INT_INT:
      if (AS_INT(b) == 0) {
        aot_runtime_error(tulpar::i18n::tr_en("Calisma Zamani Hatasi: Sifira bolme",
                                           "Runtime Error: Division by zero"));
        *result = VM_INT(0);
        return;
      }
      if (AS_INT(a) == INT64_MIN && AS_INT(b) == -1) {
        aot_div_error(1);
        *result = VM_INT(0);
        return;
      }
      *result = VM_INT(AS_INT(a) % AS_INT(b));
      return;
    case TYPE_FLOAT_FLOAT:
      *result = VM_FLOAT(fmod(AS_FLOAT(a), AS_FLOAT(b)));
      return;
    case TYPE_INT_FLOAT:
      *result = VM_FLOAT(fmod((double)AS_INT(a), AS_FLOAT(b)));
      return;
    case TYPE_FLOAT_INT:
      *result = VM_FLOAT(fmod(AS_FLOAT(a), (double)AS_INT(b)));
      return;
    default:
      ikili_islem_yedek(vm, a, b, op_token, result);
      return;
    }

  case TOKEN_LESS: // <
    switch (type_pair) {
    case TYPE_INT_INT:
      *result = VM_BOOL(AS_INT(a) < AS_INT(b));
      return;
    case TYPE_FLOAT_FLOAT:
      *result = VM_BOOL(AS_FLOAT(a) < AS_FLOAT(b));
      return;
    case TYPE_INT_FLOAT:
      *result = VM_BOOL((double)AS_INT(a) < AS_FLOAT(b));
      return;
    case TYPE_FLOAT_INT:
      *result = VM_BOOL(AS_FLOAT(a) < (double)AS_INT(b));
      return;
    default:
      // Lexicographic string ordering (was: always false).
      if (IS_STRING(a) && IS_STRING(b)) {
        *result = VM_BOOL(dizgi_sira(AS_STRING(a), AS_STRING(b)) < 0);
        return;
      }
      ikili_islem_yedek(vm, a, b, op_token, result);
      return;
    }

  case TOKEN_GREATER: // >
    switch (type_pair) {
    case TYPE_INT_INT:
      *result = VM_BOOL(AS_INT(a) > AS_INT(b));
      return;
    case TYPE_FLOAT_FLOAT:
      *result = VM_BOOL(AS_FLOAT(a) > AS_FLOAT(b));
      return;
    case TYPE_INT_FLOAT:
      *result = VM_BOOL((double)AS_INT(a) > AS_FLOAT(b));
      return;
    case TYPE_FLOAT_INT:
      *result = VM_BOOL(AS_FLOAT(a) > (double)AS_INT(b));
      return;
    default:
      if (IS_STRING(a) && IS_STRING(b)) {
        *result = VM_BOOL(dizgi_sira(AS_STRING(a), AS_STRING(b)) > 0);
        return;
      }
      ikili_islem_yedek(vm, a, b, op_token, result);
      return;
    }

  case TOKEN_LESS_EQUAL: // <=
    switch (type_pair) {
    case TYPE_INT_INT:
      *result = VM_BOOL(AS_INT(a) <= AS_INT(b));
      return;
    case TYPE_FLOAT_FLOAT:
      *result = VM_BOOL(AS_FLOAT(a) <= AS_FLOAT(b));
      return;
    case TYPE_INT_FLOAT:
      *result = VM_BOOL((double)AS_INT(a) <= AS_FLOAT(b));
      return;
    case TYPE_FLOAT_INT:
      *result = VM_BOOL(AS_FLOAT(a) <= (double)AS_INT(b));
      return;
    default:
      if (IS_STRING(a) && IS_STRING(b)) {
        *result = VM_BOOL(dizgi_sira(AS_STRING(a), AS_STRING(b)) <= 0);
        return;
      }
      ikili_islem_yedek(vm, a, b, op_token, result);
      return;
    }

  case TOKEN_GREATER_EQUAL: // >=
    switch (type_pair) {
    case TYPE_INT_INT:
      *result = VM_BOOL(AS_INT(a) >= AS_INT(b));
      return;
    case TYPE_FLOAT_FLOAT:
      *result = VM_BOOL(AS_FLOAT(a) >= AS_FLOAT(b));
      return;
    case TYPE_INT_FLOAT:
      *result = VM_BOOL((double)AS_INT(a) >= AS_FLOAT(b));
      return;
    case TYPE_FLOAT_INT:
      *result = VM_BOOL(AS_FLOAT(a) >= (double)AS_INT(b));
      return;
    default:
      if (IS_STRING(a) && IS_STRING(b)) {
        *result = VM_BOOL(dizgi_sira(AS_STRING(a), AS_STRING(b)) >= 0);
        return;
      }
      ikili_islem_yedek(vm, a, b, op_token, result);
      return;
    }

  case TOKEN_EQUAL: // ==
    switch (type_pair) {
    case TYPE_INT_INT:
      *result = VM_BOOL(AS_INT(a) == AS_INT(b));
      return;
    case TYPE_FLOAT_FLOAT:
      *result = VM_BOOL(AS_FLOAT(a) == AS_FLOAT(b));
      return;
    case TYPE_BOOL_BOOL:
      *result = VM_BOOL(AS_BOOL(a) == AS_BOOL(b));
      return;
    case TYPE_INT_FLOAT:
      *result = VM_BOOL((double)AS_INT(a) == AS_FLOAT(b));
      return;
    case TYPE_FLOAT_INT:
      *result = VM_BOOL(AS_FLOAT(a) == (double)AS_INT(b));
      return;
    default: {
      if (IS_STRING(a) && IS_STRING(b)) {
        ObjString *s1 = AS_STRING(a);
        ObjString *s2 = AS_STRING(b);
        *result = VM_BOOL(dizgi_ayni(s1, s2));
        return;
      }
      // null equals only null (not 0, "" or false). Until 2026-11-25 this fell
      // through to false, so `x == null` was false even for `json x = null`
      // and a NULL column could not be tested at all.
      *result = VM_BOOL((IS_VOID(a) && IS_VOID(b)) || obj_values_equal(a, b));
      return;
    }
    }

  case TOKEN_NOT_EQUAL: // !=
  {
    bool eq = false;
    switch (type_pair) {
    case TYPE_INT_INT:
      eq = AS_INT(a) == AS_INT(b);
      break;
    case TYPE_FLOAT_FLOAT:
      eq = AS_FLOAT(a) == AS_FLOAT(b);
      break;
    case TYPE_BOOL_BOOL:
      eq = AS_BOOL(a) == AS_BOOL(b);
      break;
    case TYPE_INT_FLOAT:
      eq = (double)AS_INT(a) == AS_FLOAT(b);
      break;
    case TYPE_FLOAT_INT:
      eq = AS_FLOAT(a) == (double)AS_INT(b);
      break;
    default: {
      if (IS_STRING(a) && IS_STRING(b)) {
        ObjString *s1 = AS_STRING(a);
        ObjString *s2 = AS_STRING(b);
        eq = dizgi_ayni(s1, s2);
      } else {
        eq = (IS_VOID(a) && IS_VOID(b)) || obj_values_equal(a, b); // same rule as == above
      }
      break;
    }
    }
    *result = VM_BOOL(!eq);
    return;
  }

  default:
    *result = VM_INT(0);
    return;
  }
}

// Array Wrappers
void vm_array_push_wrapper(VM *vm, ObjArray *array, VMValue value) {
  if (!array)
    return;
  vm_array_push(vm, array, value);
}

VMValue vm_array_get(ObjArray *array, int index) {
  // ⚠ OKUMA DEPOYU DEGISTIRMEZ — codegen buna GUVENIYOR: okuma yavas yolundan
  // sonra dongunun sekil onbellegi (idata/count) tazelenmiyor
  // (llvm_backend.cpp emit_shape_refresh_after_read, 2026-10-06). Burada
  // kutulama / genisletme / yeniden ayirma yapan bir degisiklik oradaki
  // tazelemeyi geri acmali; tests/okuma_tazeleme.sh bunu olcer.
  //
  // Kutusuz diziden okumak icin KUTULAMAYA gerek yok. Eskiden asagidaki
  // `arr_items()` diziyi kutuya ceviriyordu: genel yoldan TEK bir okuma bile
  // butun diziyi 8 bayttan 16 bayta cikariyor ve bir daha geri donmuyordu.
  if (!array || index < 0 || index >= yayin_oku(&array->count)) {
    aot_runtime_error(tulpar::i18n::tr_en("Calisma Zamani Hatasi: Dizi indeksi sinir disinda",
                               "Runtime Error: Array index out of bounds"));
    return VM_INT(0);
  }
  return arr_get(array, index);
}

void vm_array_set(ObjArray *array, int index, VMValue value) {
  if (array)
    value = wb_persist_escape((Obj *)array, value);
  if (array && kap_paylasimli((Obj *)array)) {
    const int s = arr_yaz_paylasimli(array, index, value);
    if (s == 1)
      aot_runtime_error(tulpar::i18n::tr_en("Calisma Zamani Hatasi: Dizi indeksi sinir disinda",
                                 "Runtime Error: Array index out of bounds"));
    else if (s) dizi_bellek_hatasi();
    return;
  }
  // Kutusuz diziye TAMSAYI yazmak da kutulamayi gerektirmiyor. i32 depoya
  // sigmayan deger once GENISLETIYOR (kutulamiyor).
  // Double depoya FLOAT yazmak da kutulamiyor; baska her tur asagidaki
  // arr_items() ile diziyi kutuya cevirir (eleman turu korunur).
  if (array && array->idata && array->elem_bits == ARR_ELEM_F64) {
    if (IS_FLOAT(value) && index >= 0 && index < array->count) {
      ((double *)array->idata)[index] = AS_FLOAT(value);
      return;
    }
  } else if (array && array->idata && array->elem_bits == ARR_ELEM_STR) {
    // Dizgi depoya DIZGI yazmak kutulamiyor; baska her tur asagida kutuya
    // cevirir (ARR_ELEM_F64 ile ayni sozlesme).
    if (IS_STRING(value) && index >= 0 && index < array->count) {
      ((ObjString **)array->idata)[index] = AS_STRING(value);
      return;
    }
  } else if (array && array->idata && array->elem_bits == ARR_ELEM_BOOL) {
    if (IS_BOOL(value) && index >= 0 && index < array->count) {
      ((uint8_t *)array->idata)[index] = AS_BOOL(value) != 0;
      return;
    }
  } else if (array && array->idata && IS_INT(value) && index >= 0 &&
      index < array->count) {
    long long iv = AS_INT(value);
    if (array->elem_bits == 32 && (long long)(int32_t)iv != iv)
      aot_arr_widen(array);
    if (array->idata) {
      if (array->elem_bits == 32)
        ((int32_t *)array->idata)[index] = (int32_t)iv;
      else
        array->idata[index] = iv;
      return;
    }
  }
  if (!array || index < 0 || index >= array->count) {
    aot_runtime_error(tulpar::i18n::tr_en("Calisma Zamani Hatasi: Dizi indeksi sinir disinda",
                               "Runtime Error: Array index out of bounds"));
    return;
  }
  arr_items(array)[index] = value;
}

// Pointer-based wrapper used by AOT closure-env codegen. The 16-byte
// VMValue must cross the C boundary by pointer (mirroring
// vm_array_push_aot_ptr_wrapper): passing it by value drops the payload
// eightbyte on the SysV/MinGW struct-arg ABI, which silently corrupted
// every captured variable to 0.
void vm_array_set_aot_ptr_wrapper(ObjArray *array, int index,
                                  VMValue *value_ptr) {
  if (!value_ptr)
    return;
  vm_array_set(array, index, *value_ptr);
}

// ============================================================
// VALUE-BASED ARRAY ACCESS (no alloca needed, stack-safe)
// These functions take/return VMValue directly for efficiency
// ============================================================

// Enable/disable bounds checking for performance testing
#ifndef TULPAR_UNSAFE_ARRAYS
#define TULPAR_UNSAFE_ARRAYS 0 // Set to 1 to disable bounds check
#endif

// Fast array get - takes VMValue array and int index, returns VMValue
VMValue aot_array_get_fast(VMValue arr_val, int64_t index) {
#if TULPAR_UNSAFE_ARRAYS
  // UNSAFE MODE: No type check, no bounds check - MAXIMUM SPEED
  ObjArray *arr = AS_ARRAY(arr_val);
  return arr_get(arr, index);
#else
  // SAFE MODE: Full checks
  if (!IS_ARRAY(arr_val)) {
    return VM_INT(0);
  }
  ObjArray *arr = AS_ARRAY(arr_val);
  if (index < 0 || index >= yayin_oku(&arr->count)) {
    return VM_INT(0);
  }
  return arr_get(arr, index);
#endif
}

// Fast array set - takes VMValue array, int index, VMValue value
void aot_array_set_fast(VMValue arr_val, int64_t index, VMValue value) {
  if (IS_OBJ(arr_val))
    value = wb_persist_escape(AS_OBJ(arr_val), value);
#if TULPAR_UNSAFE_ARRAYS
  // UNSAFE MODE: No type check, no bounds check
  ObjArray *arr = AS_ARRAY(arr_val);
  arr_items(arr)[index] = value;
#else
  // SAFE MODE: Full checks
  if (!IS_ARRAY(arr_val)) {
    return;
  }
  ObjArray *arr = AS_ARRAY(arr_val);
  if (index < 0 || index >= arr->count) {
    return;
  }
  if (kap_paylasimli((Obj *)arr)) { arr_yaz_paylasimli(arr, (int)index, value); return; }
  arr_items(arr)[index] = value;
#endif
}

// ============================================================
// UNSAFE ARRAY ACCESS - NO BOUNDS CHECK (for benchmarking)
// WARNING: Use only when you're 100% sure indices are valid!
// ============================================================

// Unsafe array get - NO type check, NO bounds check
// Assumes arr_val is definitely an array and index is in range
TULPAR_INLINE static VMValue
aot_array_get_unsafe(VMValue arr_val, int64_t index) {
  ObjArray *arr = AS_ARRAY(arr_val); // Direct cast, no check
  return arr_get(arr, index);
}

// Unsafe array set - NO type check, NO bounds check
TULPAR_INLINE static void
aot_array_set_unsafe(VMValue arr_val, int64_t index, VMValue value) {
  ObjArray *arr = AS_ARRAY(arr_val); // Direct cast, no check
  arr_items(arr)[index] = value;
}

// ============================================================
// RAW POINTER ARRAY ACCESS - Maximum performance
// Works directly with ObjArray pointer, skips VMValue wrapper
// ============================================================

// Get raw array pointer from VMValue (one-time conversion)
ObjArray *aot_array_get_raw(VMValue arr_val) {
  if (!IS_ARRAY(arr_val))
    return nullptr;
  return AS_ARRAY(arr_val);
}

// Direct array element access via raw pointer - FASTEST!
TULPAR_INLINE static VMValue
aot_raw_get(ObjArray *arr, int64_t index) {
  return arr_get(arr, index);
}

TULPAR_INLINE static void
aot_raw_set(ObjArray *arr, int64_t index, VMValue value) {
  arr_items(arr)[index] = value;
}

// Public versions for LLVM to call (non-inline)
VMValue aot_array_get_raw_fast(ObjArray *arr, int64_t index) {
  return arr_get(arr, index);
}

void aot_array_set_raw_fast(ObjArray *arr, int64_t index, VMValue value) {
  value = wb_persist_escape((Obj *)arr, value);
  if (kap_paylasimli((Obj *)arr)) { arr_yaz_paylasimli(arr, (int)index, value); return; }
  arr_items(arr)[index] = value;
}

// --- json nesnesi hash indeksi (2026-10-01) ------------------------------
//
// NEDEN: `json` nesnesi her eklemede ve aramada anahtarlari bastan sona strcmp
// ile tariyordu, yani N anahtarli bir sozluk kurmak O(N^2) idi. Olculdu
// (hiz karnesi, benchmarks/fair/hashmap, Ryzen 7 9800X3D, 2026-09-29):
// 12 500 anahtar 0,25 s, 25 000 0,95 s, 50 000 3,8 s — iki kat anahtar, dort
// kat sure; 1M anahtar 60 s'lik sinirda bitmedi (oteki diller 0,07–0,41 s).
//
// TASARIM:
//   * Acik adresleme, FNV-1a; yuva = (hash, konum). Konum keys[] icindeki
//     indis — keys/values dizileri buyuyup tasinsa da gecerli kalir. Nesneden
//     anahtar SILINMIYOR (boyle bir yol yok), konumlar kararli.
//   * Yalniz count >= kObjIndexMin iken: kucuk nesneler (Wings istek/yanit,
//     kayit satirlari) eskisi gibi dogrusal tarar, ek bellek ve ek is yok.
//   * Indeks YALNIZ YAZMA yollarinda kurulur ve guncellenir (obj_index_note).
//     Okuma (obj_find) indeksi yalniz okur: paylasilan json'u thread'lerin
//     eszamanli okumasi guvenli kalir (FINDINGS T7, vm_object_get'teki not).
//   * Indeksin kapsamadigi kuyruk (covered..count) okumada dogrusal taranir:
//     indeksi guncellemeyen bir ekleme yolu kalsa bile sonuc YANLIS olmaz,
//     yalniz yavas olur.
//   * Ayni anahtar iki kez eklenmisse (JSON metninde yinelenen anahtar)
//     indeks ILKINI tutar — dogrusal taramanin ilk eslesmeyi dondurmesiyle ayni.
//   * Sahiplik: indeks `owner` tasir; nesneyi alan alan kopyalayan bir yol
//     isaretciyi paylasirsa kopya onu yok sayar, yalniz sahibi degistirir ve
//     birakir. Arena nesnesinin indeksi arenadan (arena ile gider), digerleri
//     malloc'tan (obj_index_release).
//   * Kalipli nesnelerin (vm.hpp NesneKalip) indeksi KALIBA aittir: `owner`
//     anahtar tablosunun adresi, ilk nesnede bir kez kurulur, hic birakilmaz.
struct ObjIndex {
  const void *owner;
  int32_t cap;      // 2'nin kuvveti
  int32_t covered;  // keys[0..covered) indekste
  uint8_t heap;     // 1: malloc, 0: arena
  struct Slot {
    uint32_t hash;
    int32_t pos1;   // konum + 1; 0: bos (sifirli bellek = bos tablo, calloc)
  } slots[1];
};
static const int kObjIndexMin = 16;
static const int32_t kObjIndexBig = 1 << 20; // yuva (8 MB): ustunde x2 buyume

// Anahtar karmasi: 8 baytlik adim (2026-12-29; eskiden bayt bayt FNV-1a, 11 harfli anahtarda
// ~45 cevrim). `*len` girerken dizginin boyu, cikarken anahtarin boyu: gomulu NUL'dan sonrasi
// anahtarin parcasi degil (arama strcmp anlamli). s[*len] == 0 olmali.
// a * K'nin 128 bitlik carpimi, iki yarisi XOR'lu: anahtarin HER bayti alt bitlere ulasir.
// Yalniz alt yariyi `h >> 32` ile katlamak yetmedi: 5-8. harfler tablo indeksine girmiyordu,
// "g1234" gibi anahtarlarda arama FNV'den uzun yokluyordu (171'e 123 komut).
static inline uint64_t obj_karistir(uint64_t a) {
  const uint64_t K = 0x9E3779B97F4A7C15ull;
#ifdef __SIZEOF_INT128__
  const unsigned __int128 c = (unsigned __int128)a * K;
  return (uint64_t)c ^ (uint64_t)(c >> 64);
#else
  a *= K;
  a ^= a >> 32;
  a *= K;
  return a ^ (a >> 29);
#endif
}
// TAMSAYI ANAHTAR (2026-12-29): kurallı ondalik yazilmis 0..2^31-1 (`toString(i)`) anahtarin
// karmasi 31 bitlik BIREBIR eslemedir ve ust biti 1; oteki anahtarlarinki 0. Ust biti 1 olan iki
// karma esitse anahtarlar ESIT: `keys[]` ve dizgi okunmaz (buyuk tabloda aramanin dort onbellek
// iskasindan ikisi). Alt uc bit oldugu gibi kalir: ardisik sayilar ayni onbellek satirinda.
static const uint32_t kIntKarma = 1u << 31;
// Pozitif kontrol (tests/sozluk_sayi_rastgele.py): esleme birebir olmaktan cikar.
static const int g_int_karma_bozuk = getenv("TULPAR_SAYI_ANAHTAR_SINAMA") != nullptr;
static inline uint32_t obj_int_karma(uint32_t v) {
  uint32_t x = v >> 3;  // 28 bit
  x ^= x >> 14;
  x = (x * 0x9E3779B1u) & 0x0fffffffu;
  x ^= x >> 13;
  return ((x << 3 | (v & 7)) & ~(uint32_t)g_int_karma_bozuk) | kIntKarma;
}
// `s`, kIntKarma uzayindan bir sayi metni mi? (bastaki sifir, eksi, 2^31 ustu: hayir)
// Satir disi: ilk harfi rakam olmayan anahtarin yolu buyumesin (`kelimesay` %16 yavaslamisti).
static __attribute__((noinline)) bool obj_int_anahtar(const char *s, size_t n, uint32_t *v) {
  if (n > 10 || (s[0] == '0' && n > 1)) return false;
  uint64_t x = 0;
  for (size_t i = 0; i < n; i++) {
    const unsigned c = (unsigned char)(s[i] - '0');
    if (c > 9) return false;
    x = x * 10 + c;
  }
  *v = (uint32_t)x;
  return x < kIntKarma;
}
// Son harf ayri: `k1230..k1239` gibi ardisik anahtarlar tabloda ayni sayfaya duser (FNV'nin son
// adimi). Son harf de karistirilinca 1M ardisik anahtarda arama %10 yavasladi (TLB).
static inline uint32_t obj_key_hash(const char *s, size_t *len) {
  const uint64_t BIR = 0x0101010101010101ull, UST = 0x8080808080808080ull;
  for (;;) {
    if (*len == 0) return 0;
    uint32_t sayi;
    if (__builtin_expect((unsigned char)(s[0] - '0') <= 9, 0) && obj_int_anahtar(s, *len, &sayi))
      return obj_int_karma(sayi);
    const size_t n = *len - 1;
    const unsigned char son = (unsigned char)s[n];
    uint64_t h = (uint64_t)n << 56, x, sifir = son == 0;
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
      memcpy(&x, s + i, 8);
      sifir |= (x - BIR) & ~x & UST;
      h = obj_karistir(h ^ x);
    }
    if (const size_t r = n - i) {  // 1..7 bayt
      if (r >= 4) {
        uint32_t a, b;
        memcpy(&a, s + i, 4);
        memcpy(&b, s + n - 4, 4);
        x = a | (uint64_t)b << 32;
        sifir |= (x - BIR) & ~x & UST;
      } else {
        const unsigned char a = (unsigned char)s[i], b = (unsigned char)s[i + (r >> 1)],
                            c = (unsigned char)s[n - 1];
        x = a | (uint64_t)b << 8 | (uint64_t)c << 16;
        sifir |= (uint64_t)(!a | !b | !c);
      }
      h = obj_karistir(h ^ x);
    }
    if (__builtin_expect(sifir == 0, 1)) return (((uint32_t)h ^ son) * 16777619u) & ~kIntKarma;
    *len = strlen(s);  // gomulu NUL: anahtar orada biter
  }
}

static inline uint32_t obj_string_hash(const ObjString *k) {
  size_t n = (size_t)k->length;
  return obj_key_hash(k->chars, &n);
}

// strcmp(k->chars, key) == 0 ile AYNI sonuc; `len` = strlen(key), hash
// dongusunden bedava geliyor. NUL dahil len + 1 bayt karsilastirilir, yani
// gomulu NUL'lu sakli anahtar da strcmp'teki gibi ilk NUL'a kadar eslesir.
// Kisa anahtarda kutuphane cagrisi karsilastirmanin kendisinden pahali.
static inline bool obj_key_eq(const ObjString *k, const char *key, size_t len) {
  if ((size_t)k->length < len) return false;
  const char *a = k->chars;
  const size_t n = len + 1;
  if (n < 8) {
    for (size_t i = 0; i < n; i++)
      if (a[i] != key[i]) return false;
    return true;
  }
  if (n > 32) return memcmp(a, key, n) == 0;
  uint64_t x, y;
  for (size_t i = 0; i + 8 < n; i += 8) {
    memcpy(&x, a + i, 8);
    memcpy(&y, key + i, 8);
    if (x != y) return false;
  }
  memcpy(&x, a + n - 8, 8); // son 8 bayt (oncekiyle ortusebilir)
  memcpy(&y, key + n - 8, 8);
  return x == y;
}

static inline bool obj_index_gecerli(const ObjObject *o, const ObjIndex *ix) {
  return ix && (ix->owner == o || ix->owner == (const void *)o->keys) && ix->covered <= o->count;
}

void obj_index_release(ObjObject *o) {
  if (!o || !o->index) return;
  ObjIndex *ix = o->index;
  o->index = nullptr;
  if (ix->owner == o && ix->heap) free(ix);
}

static ObjIndex *obj_index_alloc(ObjObject *o, int32_t cap) {
  size_t bytes = sizeof(ObjIndex) + sizeof(ObjIndex::Slot) * (size_t)(cap - 1);
  ObjIndex *ix;
  uint8_t heap;
  // Bos yuva = sifir: malloc'lu indeks calloc'tan gelir — buyuk tabloda
  // isletim sisteminin sifir sayfalari, ayrica bir doldurma gecisi yok (eski
  // `pos = -1` dongusu buyumede butun tabloyu bir kez daha yaziyordu).
  // Kilitli yazim: tampon thread'in arenasindan gelemez (kap ondan uzun yasar).
  if (o->obj.arena_allocated && !g_tutulan_kilit) {
    ix = (ObjIndex *)kap_tamponu_al((Obj *)o, bytes);
    if (ix) memset(ix, 0, bytes);
    heap = 0;
  } else {
    ix = (ObjIndex *)calloc(1, bytes);
    tulpar_buyuk_sayfa_iste(ix, bytes);
    heap = 1;
  }
  if (!ix) return nullptr;
  ix->owner = o;
  ix->cap = cap;
  ix->covered = 0;
  ix->heap = heap;
  return ix;
}

// Yuvaya (hash, konum) yerlestirir. `h` cagiranin hesapladigi hash (anahtar
// dizgisine yeniden dokunmamak icin, 2026-10-02).
static void obj_index_insert_h(ObjIndex *ix, const ObjObject *o, int32_t pos,
                               uint32_t h) {
  const char *kc = o->keys[pos]->chars;
  uint32_t m = (uint32_t)ix->cap - 1;
  for (uint32_t i = h & m;; i = (i + 1) & m) {
    ObjIndex::Slot &sl = ix->slots[i];
    if (sl.pos1 == 0) { sl.hash = h; yayinla(&sl.pos1, pos + 1); return; }
    if (sl.hash == h && ((h & kIntKarma) || strcmp(o->keys[sl.pos1 - 1]->chars, kc) == 0))
      return; // ilki kalir
  }
}

// YAZMA yolu: nesneye anahtar eklendikten sonra cagrilir. Esigin altinda bir
// sey yapmaz; esik asilinca indeksi kurar, sonra yeni eklenenleri isler.
// `last_h`: son eklenen anahtarin (konum count-1) hash'i biliniyorsa
// (`has_last`) yeniden hesaplanmaz.
//
// BUYUME (2026-10-02). Eskiden her buyume (a) kapasiteyi anahtar sayisinin
// DORT katina cikariyordu — 1M anahtarda 4M yuva = 32 MB, doluluk 0,24 — ve
// (b) butun anahtarlari BASTAN hash'liyordu: her anahtar icin keys[p] ->
// ObjString -> chars isaretci kovalamasi + FNV. Simdi:
//   * kapasite = anahtarin en az 2 kati (doluluk <= 0,5; C kiyasindaki
//     tabloyla ayni). Kucuk tabloda (kObjIndexBig = 1M yuva = 8 MB altinda)
//     eskisi gibi 4 kat: orada bellek onemsiz, seyrek buyume onemli —
//     her buyume taze bellek ister ve 300k anahtarda x2 buyume eklemeyi
//     %26 YAVASLATTI (olculdu, sayfa hatalari + iki kat yeniden kurma).
//   * eski indeksin yuvalari (hash'leriyle) yeni tabloya TASINIYOR: anahtar
//     dizgisine dokunulmuyor, esitlik karsilastirmasi yok (eski indekste her
//     anahtar zaten tekti, "ilki kalir" kurali korunuyor).
// 1M anahtarda indeks 32 -> 16 MB. Olcum: docs/mindmap/Performance.md
// "hashmap ... 2026-10-02". Tani: TULPAR_OBJ_TANI=1 (tests/sozluk_indeksi.sh).
static std::atomic<int> g_obj_tani{-1};
static std::atomic<long long> g_obj_tani_buyume{0}, g_obj_tani_tasinan{0},
    g_obj_tani_hash{0}, g_obj_tani_enbuyuk{0};
static void obj_tani_bas(void) {
  std::fprintf(stderr, "obj-tani: buyume=%lld tasinan=%lld yeniden_hash=%lld enbuyuk_yuva=%lld\n",
               g_obj_tani_buyume.load(), g_obj_tani_tasinan.load(),
               g_obj_tani_hash.load(), g_obj_tani_enbuyuk.load());
}
// Yalniz YENIDEN KURMADA (soguk yol) sorulur; sicak eklemeye maliyeti yok.
static int obj_tani_acik(void) {
  int t = g_obj_tani.load(std::memory_order_relaxed);
  if (UNLIKELY(t < 0)) {
    const char *e = getenv("TULPAR_OBJ_TANI");
    t = (e && *e && strcmp(e, "0") != 0) ? 1 : 0;
    int beklenen = -1;
    if (g_obj_tani.compare_exchange_strong(beklenen, t) && t) atexit(obj_tani_bas);
  }
  return t;
}
// Eski buyume kurali (her boyda x4) — YALNIZ kapinin pozitif kontrolu ve A/B
// olcumu icin: TULPAR_OBJ_INDEKS_X4=1. Soguk yolda sorulur.
static int obj_index_x4(void) {
  static std::atomic<int> x4{-1};
  int t = x4.load(std::memory_order_relaxed);
  if (UNLIKELY(t < 0)) {
    const char *e = getenv("TULPAR_OBJ_INDEKS_X4");
    t = (e && *e && strcmp(e, "0") != 0) ? 1 : 0;
    x4.store(t, std::memory_order_relaxed);
  }
  return t;
}
static void obj_index_note_h(ObjObject *o, uint32_t last_h, bool has_last) {
  if (!o || o->count < kObjIndexMin) return;
  ObjIndex *ix = o->index;
  bool own = ix && ix->owner == o && ix->covered <= o->count;
  if (!own || (int64_t)o->count * 2 > ix->cap) {
    int32_t cap = own ? ix->cap : 32;
    while ((int64_t)cap < (int64_t)o->count * 2) cap <<= 1;
    if (cap < kObjIndexBig || UNLIKELY(obj_index_x4()))
      while ((int64_t)cap < (int64_t)o->count * 4) cap <<= 1;
    ObjIndex *nx = obj_index_alloc(o, cap);
    if (!nx) return; // bellek yok: dogrusal taramaya dus (dogru, yavas)
    long long tasinan = 0;
    if (own) {
      uint32_t m = (uint32_t)cap - 1;
      for (int32_t j = 0; j < ix->cap; j++) {
        const ObjIndex::Slot &os = ix->slots[j];
        if (os.pos1 == 0) continue;
        uint32_t i = os.hash & m;
        while (nx->slots[i].pos1 != 0) i = (i + 1) & m;
        nx->slots[i] = os;
        tasinan++;
      }
      nx->covered = ix->covered;
    }
    if (UNLIKELY(obj_tani_acik())) {
      g_obj_tani_buyume.fetch_add(1);
      g_obj_tani_tasinan.fetch_add(tasinan);
      long long hs = (long long)(o->count - nx->covered) - (has_last ? 1 : 0);
      g_obj_tani_hash.fetch_add(hs > 0 ? hs : 0);
      long long eb = g_obj_tani_enbuyuk.load();
      while (cap > eb && !g_obj_tani_enbuyuk.compare_exchange_weak(eb, cap)) {
      }
    }
    // Kilitli yazimda eski indeks okuyucular icin durur.
    if (o->index && o->index->owner == o && !g_tutulan_kilit) obj_index_release(o);
    yayinla(&o->index, nx);
    ix = nx;
  }
  int32_t last = o->count - 1;
  for (int32_t p = ix->covered; p < o->count; p++) {
    ObjString *k = o->keys[p];
    if (!k) continue;
    obj_index_insert_h(ix, o, p,
                       (has_last && p == last) ? last_h : obj_string_hash(k));
  }
  yayinla(&ix->covered, o->count);
}

static void obj_index_note(ObjObject *o) { obj_index_note_h(o, 0, false); }

// Kalibin indeksi: gecici bir nesneyle kurulur, sahibi anahtar tablosu olur.
// Iki thread ayni anda kurarsa ikisi de gecerli; kaybeden kendininkini birakir.
TULPAR_NOINLINE static ObjIndex *kalip_indeksi(ObjString **keys, int n, ObjIndex **yuva) {
  ObjObject g = {};
  g.count = g.capacity = n;
  g.keys = keys;
  obj_index_note(&g);
  ObjIndex *ix = g.index, *eski = nullptr;
  if (!ix) return nullptr;
  ix->owner = keys;
  if (__atomic_compare_exchange_n(yuva, &eski, ix, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
    return ix;
  free(ix);
  return eski;
}

// OKUMA yolu: hicbir sey yazmaz. -1 = yok. `*h_out` verilirse indeks varken
// hesaplanan hash oraya yazilir (`*h_ok` = 1) — yazma yolu eklemede onu
// yeniden kullanir. Ikisi de cagiranin YIGIN degiskeni; nesneye yazilmaz.
struct ObjIpucu { const ObjIndex *ix; const char *key; uint32_t yuva; };
static thread_local ObjIpucu g_obj_ipucu;  // nesneye YAZILMAZ: okuma yolu saf kalir
// `boy`: anahtar dizgisinin boyu; bilinmiyorsa kBoyYok (indeks varsa strlen).
static const size_t kBoyYok = (size_t)-1;
static int obj_find_h(const ObjObject *o, const char *key, size_t boy, uint32_t *h_out,
                      bool *h_ok) {
  const ObjIndex *ix = o->index;
  int start = 0;
  if (obj_index_gecerli(o, ix)) {
    size_t len = boy == kBoyYok ? strlen(key) : boy;
    // Ayni anahtar NESNESIYLE art arda arama (`contains(d, k)`, `d[k]`, `d[k] = ..`): son
    // bulunan yuva once denenir, karma yeniden hesaplanmaz. Ipucu bayat olabilir (nesne ya da
    // anahtar bellegi yeniden kullanildi): anahtar METNI her seferinde karsilastirilir, ve
    // indeks yinelenen anahtarin yalniz ilkini tuttugu icin eslesen yuva dogru cevaptir.
    ObjIpucu &ip = g_obj_ipucu;
    if (ip.ix == ix && ip.key == key && ip.yuva < (uint32_t)ix->cap) {
      const int32_t p1 = ix->slots[ip.yuva].pos1;
      if (p1 != 0 && obj_key_eq(o->keys[p1 - 1], key, len)) return p1 - 1;
    }
    uint32_t h = obj_key_hash(key, &len);
    if (h_out) { *h_out = h; *h_ok = true; }
    uint32_t m = (uint32_t)ix->cap - 1;
    for (uint32_t i = h & m;; i = (i + 1) & m) {
      const ObjIndex::Slot &sl = ix->slots[i];
      if (sl.pos1 == 0) break;
      if (sl.hash == h && ((h & kIntKarma) || obj_key_eq(o->keys[sl.pos1 - 1], key, len))) {
        ip.ix = ix; ip.key = key; ip.yuva = i;
        return sl.pos1 - 1;
      }
    }
    start = ix->covered; // indeksin gormedigi kuyruk
  }
  // Ilk harf elemesi: kucuk nesnede (Wings istegi, 7-11 anahtar) aramanin
  // cogu tutmayan anahtarlar icin strcmp cagrisiydi.
  const char c0 = key[0];
  for (int i = start; i < o->count; i++) {
    const ObjString *k = o->keys[i];
    if (!k) continue;
    if (k->chars == key) return i;  // sabit anahtar: programda tek nesne
    if (k->chars[0] == c0 && strcmp(k->chars, key) == 0) return i;
  }
  return -1;
}

static inline int aot_itoa(long long v, char *out);
// toString(v) anahtarinin yeri, metni KURMADAN. -1: yok.
static int obj_find_sayi(const ObjObject *o, uint32_t v) {
  const ObjIndex *ix = o->index;
  if (obj_index_gecerli(o, ix)) {
    const uint32_t h = obj_int_karma(v), m = (uint32_t)ix->cap - 1;
    for (uint32_t i = h & m;; i = (i + 1) & m) {
      const ObjIndex::Slot &sl = ix->slots[i];
      if (sl.pos1 == 0) break;
      if (sl.hash == h) return sl.pos1 - 1;
    }
    if (ix->covered == o->count) return -1;
  }
  char b[24];
  const int n = aot_itoa((long long)v, b);
  return obj_find_h(o, b, (size_t)n, nullptr, nullptr);
}

static inline int obj_find(const ObjObject *o, const char *key) {
  return obj_find_h(o, key, kBoyYok, nullptr, nullptr);
}
static inline int obj_find_str(const ObjObject *o, const ObjString *key) {
  return obj_find_h(o, key->chars, (size_t)key->length, nullptr, nullptr);
}

// obj_find'in, nesne baska bir thread'de BUYURKEN de guvenli bicimi: once
// uzunluk / yuva, sonra anahtar tablosu ("PAYLASILAN KAPLAR").
static int obj_find_paylasimli(const ObjObject *o, const char *key, size_t boy) {
  const int n = yayin_oku(&o->count);
  int i = 0;
  const ObjIndex *ix = yayin_oku(&o->index);
  if (ix && (ix->owner == o || ix->owner == (const void *)yayin_oku(&o->keys))) {
    size_t len = boy == kBoyYok ? strlen(key) : boy;
    const uint32_t h = obj_key_hash(key, &len), m = (uint32_t)ix->cap - 1;
    i = yayin_oku(&ix->covered);
    for (uint32_t j = h & m;; j = (j + 1) & m) {
      const int32_t p = yayin_oku(&ix->slots[j].pos1);
      if (p == 0) break;
      if (ix->slots[j].hash == h && obj_key_eq(yayin_oku(&o->keys)[p - 1], key, len)) return p - 1;
    }
  }
  ObjString *const *ks = yayin_oku(&o->keys);
  const char c0 = key[0];
  for (; i < n; i++) {
    const ObjString *k = ks[i];
    if (!k) continue;
    if (k->chars == key || (k->chars[0] == c0 && strcmp(k->chars, key) == 0)) return i;
  }
  return -1;
}
static inline int obj_ara(const ObjObject *o, const char *key) {
  return isci_var() ? obj_find_paylasimli(o, key, kBoyYok) : obj_find(o, key);
}
static inline int obj_ara_str(const ObjObject *o, const ObjString *k) {
  return isci_var() ? obj_find_paylasimli(o, k->chars, (size_t)k->length) : obj_find_str(o, k);
}

// Object Wrappers
//
// ANAHTAR KOPYASI (2026-10-01). Eskiden her `vm_object_set` anahtari ONCE
// arenaya kopyaliyor, kap kaliciysa bir de malloc'a — ve bunu anahtar ZATEN
// VARKEN de yapiyordu (arama kopyadan SONRA). 1M ekleme + 1M arama yapan
// hashmap kiyasinda (benchmarks/fair) ekleme basina iki, mevcut anahtara
// yazma basina bir bosa kopya. Simdi:
//   * once ARA: anahtar varsa yalniz deger yazilir, hicbir sey ayrilmaz;
//   * yoksa TEK kopya, kabin omrune gore yerinde: gecici kap -> arena;
//     kalici kap + acik checkpoint yok -> arena (arena_yerlesmis: o dizgi
//     artik geri alinamaz); kalici kap + checkpoint icinde -> dogrudan malloc
//     (eskiden arena + malloc);
//   * dizgi NESNESI anahtar olarak verildiyse (vm_object_set_key) ve
//     paylasilabilirse kopya HIC yok — asagiya bak.
// Yazma bariyerinin degismezi ayni: kalici kap yalniz geri alinamayacak
// anahtar tutar.

// Karakterlerden kalici (malloc) dizgi — aot_persist_string_obj'un govdesi.
static ObjString *persist_string_chars(const char *chars, int length) {
  ObjString *p = (ObjString *)malloc(sizeof(ObjString) + (size_t)length + 1);
  if (!p) return nullptr;
  p->obj.type = OBJ_STRING;
  p->obj.arena_allocated = 0;
  p->obj.ref_count = 1;
  p->obj.is_moved = 0;
  p->length = length;
  memcpy(p->chars, chars, (size_t)length);
  p->chars[length] = '\0';
  p->hash = 0;
  return p;
}

// D3: dis noktadaki (sig) kabin yeni anahtari kabin derinliginde yasamali;
// arenaya o anki (derin) noktada yazilirsa ic drop onu birakir.
static ObjString *derin_anahtar(const char *key, int len, int dk) {
  ObjString *p = persist_string_chars(key, len);
  if (!p) return aot_allocate_string(key, len);
  if (dk >= 1) derinlige_kaydet((Obj *)p, dk);
  else if (g_arena_isci) thread_region_track((Obj *)p);
  return p;
}

static ObjString *obj_key_alloc(ObjObject *obj, const char *key, int len) {
  if (obj_is_transient((Obj *)obj)) {
    if (derinlik_sorulmali((Obj *)obj)) {
      const int dk = nesne_derinligi((Obj *)obj);
      if (dk < g_arena_checkpoint_top) return derin_anahtar(key, len, dk);
    }
    return aot_allocate_string(key, len);
  }
  // Iscide (THREAD YASAM KATMANI): THREAD kap + nokta yok -> arena (THREAD
  // omurlu, kapla birlikte gider); THREAD kap + nokta icinde -> malloc,
  // bolgeye kayitli; SUREC kap -> HER ZAMAN malloc (iscinin arenasi thread
  // bitince birakilir — eskiden `g_nesne["k"] = v` anahtari oraya yaziyordu).
  if (g_arena_isci) {
    const bool thr = obj_thread_owned((Obj *)obj);
    if (thr && g_arena_checkpoint_top == 0) return aot_allocate_string(key, len);
    ObjString *p = persist_string_chars(key, len);
    if (!p) return aot_allocate_string(key, len);
    if (thr) thread_region_track((Obj *)p);
    return p;
  }
  if (g_arena_checkpoint_top == 0)
    return aot_allocate_string(key, len);
  ObjString *p = persist_string_chars(key, len);
  return p ? p : aot_allocate_string(key, len);
}

// Kalipli nesneye yeni anahtar: tamponlar malloc'a, nesne siradanlasir.
static bool nesne_bellek_hatasi() {
  aot_runtime_error(tulpar::i18n::tr_en(
      "Calisma Zamani Hatasi: json nesnesi buyutulemedi (bellek yetmiyor)",
      "Runtime Error: cannot grow the json object (out of memory)"));
  return false;
}
// Bellek yoksa hata firlatir ve false; nesne degismez.
TULPAR_NOINLINE static bool nesne_kaliptan_cik(ObjObject *o, int cap) {
  ObjString **k = (ObjString **)malloc(sizeof(ObjString *) * (size_t)cap);
  VMValue *d = (VMValue *)malloc(sizeof(VMValue) * (size_t)cap);
  if (!k || !d) { free(k); free(d); return nesne_bellek_hatasi(); }
  memcpy(k, o->keys, sizeof(ObjString *) * (size_t)o->count);
  memcpy(d, o->values, sizeof(VMValue) * (size_t)o->count);
  o->keys = k;
  o->values = d;
  o->obj.is_moved = 0;
  return true;
}
// Malloc'lu nesnenin tamponlarini buyutur; kosullar ayni.
static bool obj_tamponu_buyut(ObjObject *obj, int cap) {
  ObjString **k = (ObjString **)realloc(obj->keys, sizeof(ObjString *) * (size_t)cap);
  if (k) obj->keys = k;
  VMValue *v = k ? static_cast<VMValue *>(realloc(obj->values, sizeof(VMValue) * (size_t)cap)) : nullptr;
  if (!v) return nesne_bellek_hatasi();
  obj->values = v;
  return true;
}

// Paylasilan nesneye yazma: `at` >= 0 varolan anahtar. Kilit tutulu cagrilir.
// false: bellek yok. Kalipli nesne de buraya gelince siradanlasir: ic
// degerleri 16 bayta hizali degil, tek komutla yazilamaz.
static bool obj_yaz_kilitli(ObjObject *o, int at, ObjString *k, VMValue v) {
  const int n = o->count;
  if ((at < 0 && n >= o->capacity) || nesne_kalipli(o)) {
    int cap = o->capacity;
    if (at < 0 && n >= cap) cap = kap_ikile(cap);
    if (cap <= n) cap = n + 1;
    ObjString **yk = (ObjString **)calloc((size_t)cap, sizeof(ObjString *));
    VMValue *yv = (VMValue *)malloc(sizeof(VMValue) * (size_t)cap);
    if (!yk || !yv) { free(yk); free(yv); return false; }
    if (n > 0) memcpy(yk, o->keys, sizeof(ObjString *) * (size_t)n);
    if (n > 0) degerleri_kopyala(yv, o->values, (size_t)n);
    // Okuyan anahtari bulduktan SONRA degere bakar: once degerler.
    yayinla(&o->values, yv);
    yayinla(&o->keys, yk);
    if (o->obj.is_moved == NESNE_KALIPLI) yayinla(&o->obj.is_moved, 0);
    o->capacity = cap;
  }
  if (at >= 0) { deger_yaz(&o->values[at], v); return true; }
  deger_yaz(&o->values[n], v);
  yayinla(&o->keys[n], k);
  yayinla(&o->count, n + 1);
  obj_index_note(o);
  return true;
}
// Anahtar dizgisi kilit DISINDA ayrilir (ayirma hata firlatabilir). Donus:
// tabloya yeni konan anahtar, yoksa nullptr.
static ObjString *obj_yaz_paylasimli(ObjObject *o, const char *key, VMValue v) {
  ObjString *k = nullptr;
  if (obj_find_paylasimli(o, key, kBoyYok) < 0)
    k = g_arena_isci ? persist_string_chars(key, (int)strlen(key))
                     : obj_key_alloc(o, key, (int)strlen(key));
  KapKilidi kilit(o);
  const int at = obj_find_paylasimli(o, key, kBoyYok);
  if (at < 0 && !k) { dizi_bellek_hatasi(); return nullptr; }
  if (!obj_yaz_kilitli(o, at, k, v)) { dizi_bellek_hatasi(); return nullptr; }
  return at < 0 ? k : nullptr;
}

static void obj_append(ObjObject *obj, ObjString *keyObj, VMValue value,
                       uint32_t h = 0, bool has_h = false) {
  if (obj->count >= obj->capacity) {
    const int old_capacity = obj->capacity, cap = kap_ikile(old_capacity);
    if (obj->obj.arena_allocated) {
      ObjString **new_keys = (ObjString **)kap_tamponu_al((Obj *)obj, sizeof(ObjString *) * (size_t)cap);
      VMValue *new_values = (VMValue *)kap_tamponu_al((Obj *)obj, sizeof(VMValue) * (size_t)cap);
      if (!new_keys || !new_values) { nesne_bellek_hatasi(); return; }
      if (old_capacity > 0) {
        memcpy(new_keys, obj->keys, sizeof(ObjString *) * obj->count);
        memcpy(new_values, obj->values, sizeof(VMValue) * obj->count);
      }
      obj->keys = new_keys;
      obj->values = new_values;
    } else if (nesne_kalipli(obj)) {
      if (!nesne_kaliptan_cik(obj, cap)) return;
    } else {
      if (!obj_tamponu_buyut(obj, cap)) return;
      tulpar_buyuk_sayfa_iste(obj->keys, sizeof(ObjString *) * (size_t)cap);
      tulpar_buyuk_sayfa_iste(obj->values, sizeof(VMValue) * (size_t)cap);
    }
    obj->capacity = cap;
  }

  obj->keys[obj->count] = keyObj;
  obj->values[obj->count] = value;
  obj->count++;
  obj_index_note_h(obj, h, has_h);
}

void vm_object_set(VM *vm, ObjObject *obj, char *key, VMValue value) {
  if (!obj || !key)
    return;

  // Write barrier: a transient value stored into a persistent object must be
  // deep-copied so it survives the per-request arena_restore.
  value = wb_persist_escape((Obj *)obj, value);

  if (kap_paylasimli((Obj *)obj)) { obj_yaz_paylasimli(obj, key, value); return; }

  // Anahtar varsa yalniz deger (16+ anahtarda hash indeksi; bkz. yukarisi).
  uint32_t h = 0;
  bool has_h = false;
  int at = obj_find_h(obj, key, kBoyYok, &h, &has_h);
  if (at >= 0) {
    obj->values[at] = value;
    return;
  }

  int len = strlen(key);
  ObjString *keyObj;
  if (vm) {
    keyObj = vm_alloc_string(vm, key, len);
    // Write barrier for the KEY (mirrors the value barrier above): storing a
    // transient key into a persistent container would leave a dangling key
    // pointer once the per-request arena is rewound by arena_restore (a
    // global session/token dict `_t[token] = uid` lost its keys).
    if (!obj_is_transient((Obj *)obj) && obj_is_transient((Obj *)keyObj))
      keyObj = aot_persist_string_obj(keyObj);
  } else {
    keyObj = obj_key_alloc(obj, key, len);
  }
  obj_append(obj, keyObj, value, h, has_h);
}

// Dizgi NESNESIYLE yazma (vm_set_element ve codegen'in gecici anahtar yolu).
// Anahtar yeniyse ve PAYLASILABILIRSE nesnenin kendisi anahtar olur, kopya
// yok. Paylasilabilir = ARC'nin hic serbest birakmayacagi bir dizgi: arena
// dizgisi (arc_release arena'yi atlar) ya da olumsuz kalici (interned literal,
// fonksiyon referansi: ref_count sentinel). Siradan malloc dizgisi (ref_count
// 1, ornegin persist kopyasi) kopyalanir: async'in arc_free_object'i
// anahtarlari birakiyor, paylasilan bir anahtar orada serbest kalirdi.
// Gomulu NUL'lu dizgi de kopyalanir: eski yol strlen ile KIRPIYORDU, anahtarin
// uzunlugu degismesin.
//
// Donus: anahtar dizisine YENI yazilan dizgi; anahtar zaten varsa nullptr.
// Cagiran (aot_set_element_tmpkey) arena isaretini buna gore geri birakir.
ObjString *vm_object_set_key(ObjObject *obj, ObjString *key, VMValue value) {
  if (!obj || !key)
    return nullptr;
  value = wb_persist_escape((Obj *)obj, value);
  if (kap_paylasimli((Obj *)obj))
    return obj_yaz_paylasimli(obj, key->chars, value);
  uint32_t h = 0;
  bool has_h = false;
  int at = obj_find_h(obj, key->chars, (size_t)key->length, &h, &has_h);
  if (at >= 0) {
    obj->values[at] = value;
    return nullptr;
  }
  int clen = (int)strlen(key->chars);
  bool shareable = (key->obj.arena_allocated || key->obj.ref_count >= (1 << 28)) &&
                   clen == key->length;
  ObjString *k = (shareable && !deger_kaptan_kisa((Obj *)obj, (Obj *)key))
                     ? key
                     : obj_key_alloc(obj, key->chars, clen);
  obj_append(obj, k, value, h, has_h);
  return k;
}

// ⚠ GUVENLIK SOZLESMESI (FINDINGS T7 / P15, 2026-09-10): BU SAF BIR OKUMA
// YOLUDUR. Paylasilan bir `json`, thread'ler arasinda ESZAMANLI OKUNUYOR ve
// bunun guvenli olmasinin TEK sebebi burada hicbir yazma olmamasi —
// `ObjObject`te tembel/onbellek alani yok, ilk erisimde kurulan bir hash
// indeksi yok, memoizasyon yok.
//
// Dizilerin karsit ornegi ogretici: `arr_items()` -> `arr_debox()` bir OKUMA
// yolundan tetiklenip dizi basligina YAZIYOR, ve tam bu yuzden orasi kilit
// altina alinmak zorunda kaldi.
//
// BURAYA memoizasyon / lazy hash / erisim sayaci EKLEMEYIN. Eklenecekse bu,
// eszamanlilik sozlesmesinin degismesi demektir: T7 ve derin kopya tasarimi
// yeniden degerlendirilmelidir (S6). Kalicilik fikstur ile de gozleniyor:
// tests/shared_json_read.test.tpr.
//
// Hash indeksi (2026-10-01) bu sozlesmeye UYAR: indeks yalniz YAZMA
// yollarinda (vm_object_set, kopya ve ayristirma) kurulur; burada obj_find onu
// yalniz OKUR, hicbir alan yazilmaz.
VMValue vm_object_get(ObjObject *obj, char *key) {
  if (!obj || !key)
    return VM_INT(0);
  if (isci_var()) {
    const int at = obj_find_paylasimli(obj, key, kBoyYok);
    return at >= 0 ? nesne_deger(obj, at) : VM_INT(0);
  }
  int at = obj_find(obj, key);
  return at >= 0 ? obj->values[at] : VM_INT(0); // Undefined property
}

// Forward declarations
VMValue vm_get_element(VMValue target, VMValue index);
void vm_set_element(VM *vm, VMValue target, VMValue index, VMValue value);

// Pointer-based version for ABI compatibility with LLVM
VMValue vm_get_element_ptr(VMValue *target, VMValue *index) {
  if (!target || !index)
    return VM_INT(0);
  return vm_get_element(*target, *index);
}

// Pointer-based version for ABI compatibility with LLVM
void vm_set_element_ptr(VM *vm, VMValue *target, VMValue *index,
                        VMValue *value) {
  if (!target || !index || !value) {
    aot_runtime_error(tulpar::i18n::tr_en("Calisma Zamani Hatasi: set element icin gecersiz pointer",
                               "Runtime Error: nullptr pointer in set element"));
    return;
  }
  vm_set_element(vm, *target, *index, *value);
}

// Sabit anahtarli erisimin yavas yolu (codegen emit_nesne_oku / _yaz).
// Hedef etiketi + yuku ayri gelir: derleyici `nesne`yi nocapture isaretliyor
// (isaretci cagridan sonra SAKLANMAZ), bellekteki bir VMValue ile bu soylenemez.
static VMValue nesne_hedef(int32_t tur, int64_t yuk, void *nesne) {
  VMValue h = VM_INT(yuk);
  h.type = (VMValueType)tur;
  if (tur == (int32_t)VM_VAL_OBJ) AS_OBJ(h) = (Obj *)nesne;
  return h;
}
extern "C" void aot_nesne_al(VMValue *sonuc, int32_t tur, int64_t yuk, void *nesne,
                             ObjString *ad) {
  *sonuc = vm_get_element(nesne_hedef(tur, yuk, nesne), VM_OBJ((Obj *)ad));
}
extern "C" void aot_nesne_koy(int32_t tur, int64_t yuk, void *nesne, ObjString *ad,
                              VMValue *deger) {
  vm_set_element(nullptr, nesne_hedef(tur, yuk, nesne), VM_OBJ((Obj *)ad), *deger);
}

// Asagidaki struct dizisi yedegi icin (tanimlari daha asagida).
ObjObject *vm_allocate_object_aot_wrapper(void *vm);
extern "C" uint8_t aot_struct_tag_of(const char *type_name);  // kutulu struct ad etiketi (asagida)
void vm_object_set_aot_wrapper(void *vm, ObjObject *obj, char *key, VMValue value);

// ONDALIK DIZIN -> TAMSAYI (tulpar-engine OYUN_GERI_BILDIRIM #28, 2026-10-18).
// `min`/`max` int argumanda bile FLOAT donduruyor (typeinfer.cpp'de olculmus
// imza), yani `A[min(i, j)]` dizine FLOAT etiketli bir deger getiriyor.
// Satir ici hizli yol yalniz INT etiketini aliyor, digeri buraya dusuyor ve
// dizi dali "int olmayan anahtar" gorup SESSIZCE 0 donduruyordu: hata yok,
// uyari yok, oyunda iki tablo okumasi hep 0 cikti. Yazma ayni
// yoldan "gecersiz indeks" hatasina dusuyordu (okuma ile yazma tutarsizdi).
// Kural, `int k = 2.7` bildiriminin ve struct dizisi yolunun
// (llvm_vm_val_to_int_payload: fptosi) aynisi: sifira dogru kesme. Kesilemeyen
// (NaN / sonsuz) dizin SESSIZ GECMEZ, calisma zamani hatasi verir.
// Yalniz konumsal hedeflerde (dizi, dizgi, struct dizisi); json nesnesinin
// anahtari dizgi, orada ondalik anahtar eskisi gibi gecersiz.
static inline bool dizin_ondalik_mi(VMValue target, VMValue index) {
  return IS_FLOAT(index) &&
         (IS_ARRAY(target) || IS_STRING(target) || IS_STRUCT_ARRAY(target) ||
          IS_DILIM(target));
}
// false: dizin kesilemedi, hata bildirildi — cagiran erisimi YAPMAZ.
static bool dizin_tamsayiya(VMValue *index) {
  double d = AS_FLOAT(*index);
  if (!__builtin_isfinite(d)) {
    aot_runtime_error(tulpar::i18n::tr_en(
        "Calisma Zamani Hatasi: dizi indeksi sayi degil (NaN/sonsuz)",
        "Runtime Error: array index is not a number (NaN/infinity)"));
    return false;
  }
  // Doyurma kesmeden ONCE: 2^63'u asan double'in int64'e cevrimi tanimsiz.
  if (d > 4.0e18) d = 4.0e18;
  if (d < -4.0e18) d = -4.0e18;
  *index = VM_INT((long long)d);
  return true;
}

VMValue vm_get_element(VMValue target, VMValue index) {
  if (dizin_ondalik_mi(target, index) && !dizin_tamsayiya(&index))
    return VM_INT(0);
  if (IS_ARRAY(target)) {
    if (IS_INT(index)) {
      return vm_array_get(AS_ARRAY(target), idx_doyur(AS_INT(index)));
    }
    // `_` ile baslayan anahtar ic isarettir: ham liste donduren bir Wings
    // isleyicisinde gonderici result["_stream"] / ["_status"] yoklar; bu
    // sessiz "yok"tur. Baska her ad hatadir: `xs.length` 2026-12-28'e kadar
    // sessizce 0 okunuyor, `i < xs.length` dongusu hic donmuyordu.
    if (IS_STRING(index)) {
      const char *k = AS_STRING(index)->chars;
      if (k[0] == '_') return VM_INT(0);
      char m[256];
      const bool uzunluk = !strcmp(k, "length") || !strcmp(k, "size") ||
                           !strcmp(k, "count") || !strcmp(k, "len");
      snprintf(m, sizeof m,
               tulpar::i18n::tr_en(
                   "Calisma Zamani Hatasi: dizinin '%.80s' adli alani yok%s",
                   "Runtime Error: an array has no field '%.80s'%s"),
               k,
               uzunluk ? tulpar::i18n::tr_en(" (uzunluk icin len(x))",
                                             " (use len(x) for the length)")
                       : "");
      aot_runtime_error(m);
      return VM_INT(0);
    }
    // bool/null dizin: asagidaki genel hataya duser.
  } else if (IS_DILIM(target)) {
    return IS_INT(index) ? dilim_dizgi(AS_DILIM(target), AS_INT(index)) : VM_INT(0);
  } else if (IS_OBJECT(target)) {
    if (IS_STRING(index)) {
      const ObjObject *o = AS_OBJECT(target);
      const int at = obj_ara_str(o, AS_STRING(index));
      return at >= 0 ? nesne_deger(o, at) : VM_INT(0);
    }
  } else if (IS_STRING(target)) {
    if (IS_INT(index)) {
      ObjString *str = AS_STRING(target);
      int idx = idx_doyur(AS_INT(index));
      if (idx < 0 || idx >= str->length)
        return VM_OBJ((Obj *)&aot_tek_harf.d[256]);
      return VM_OBJ((Obj *)tek_karakter_dizgisi((unsigned char)str->chars[idx]));
    }
  } else if (IS_STRUCT_ARRAY(target)) {
    // Tipli struct dizisi TIPSIZ baglamdan okunuyor (P1.1): `array` parametre,
    // `var`/`json` yerel, `call()` uzerinden gelen deger. Eleman string
    // anahtarli VM_OBJECT olarak KOPYALANIR — codegen'in tipli yolu (isaretci
    // + GEP) bu fonksiyona hic ugramaz; burasi yalniz dogruluk yedegi.
    // Yazma (`obj.x = v`) kopyayi degistirir, diziyi degil.
    if (IS_INT(index)) {
      ObjStructArray *a = AS_STRUCT_ARRAY(target);
      long long idx = AS_INT(index);
      if (idx < 0 || idx >= a->count) {
        char b[192];
        snprintf(b, sizeof b,
                 tulpar::i18n::tr_en(
                     "Calisma Zamani Hatasi: struct dizisi indeksi sinir disinda: %lld (uzunluk %d)",
                     "Runtime Error: struct array index out of bounds: %lld (length %d)"),
                 idx, a->count);
        aot_runtime_error(b);
        return VM_INT(0);
      }
      ObjObject *o = vm_allocate_object_aot_wrapper(nullptr);
      // Kopya KUTULU STRUCT: ad etiketi (Obj::struct_tag) tasir — `print`
      // `Q { x: 1 }` yazar, `match e { Q{x} => .. }` eslesir (2026-10-06;
      // eskiden etiketsiz json'du).
      if (o) o->obj.struct_tag = aot_struct_tag_of(a->type_name);
      const char *e = sarr_elem_at(a, idx);
      for (int f = 0; f < a->field_count; f++) {
        const char *fn = (a->field_names && a->field_names[f]) ? a->field_names[f] : "_";
        vm_object_set_aot_wrapper(nullptr, o, const_cast<char *>(fn), sarr_field_value(a, e, f));
      }
      return VM_OBJ((Obj *)o);
    }
  }
  aot_runtime_error(tulpar::i18n::tr_en(
      "Calisma Zamani Hatasi: get islemi icin gecersiz hedef veya indeks",
      "Runtime Error: Invalid index or target for get access"));
  return VM_INT(0);
}

void vm_set_element(VM *vm, VMValue target, VMValue index, VMValue value) {
  // Okuma ile ayni kural (yukarida, vm_get_element).
  if (dizin_ondalik_mi(target, index) && !dizin_tamsayiya(&index))
    return;
  if (IS_ARRAY(target)) {
    if (IS_INT(index)) {
      vm_array_set(AS_ARRAY(target), idx_doyur(AS_INT(index)), value);
      return;
    }
  } else if (IS_OBJECT(target)) {
    if (IS_STRING(index)) {
      if (vm)
        vm_object_set(vm, AS_OBJECT(target), AS_STRING(index)->chars, value);
      else
        vm_object_set_key(AS_OBJECT(target), AS_STRING(index), value);
      return;
    }
  }
  aot_runtime_error(tulpar::i18n::tr_en(
      "Calisma Zamani Hatasi: set islemi icin gecersiz hedef veya indeks",
      "Runtime Error: Invalid index or target for set access"));
}

// GECICI ANAHTARLI ERISIM (codegen'in ic yardimcilari, 2026-10-01; bkz.
// aot_arena_mark). Codegen bunlari yalniz anahtar ifadesi SAF ve statik
// olarak DIZGI iken uretir; `blk/used` anahtar ifadesinden HEMEN ONCE alinan
// arena isareti. Erisimin anlami vm_get_element / vm_set_element ile AYNI;
// tek fark isaretin geri birakilmasi — o da yalniz erisim isaretten sonraki
// hicbir ayirmayi TUTMADIYSA:
//   * okuma: json/dizi dizgi anahtarla okunurken hicbir sey ayrilmiyor
//     (deger kaptan geliyor). Diger hedefler (hata yolu) birakmaz.
//   * yazma: anahtar zaten varsa hicbir sey ayrilmadi -> birak. Yeni anahtar
//     anahtar NESNESININ kendisiyse (paylasildi) ya da arenaya kopyalandiysa
//     ya da kap arenadaysa (anahtar/deger dizileri, indeks arenadan) TUTULUR
//     -> birakma. Kalici kabin malloc kopyasi -> birak.
VMValue aot_get_element_tmpkey(VMValue *target, VMValue *index, void *blk,
                               long long used) {
  if (!target || !index)
    return VM_INT(0);
  VMValue r = vm_get_element(*target, *index);
  if (IS_STRING(*index) && (IS_OBJECT(*target) || IS_ARRAY(*target)))
    aot_arena_release(blk, used);
  return r;
}

void aot_set_element_tmpkey(VMValue *target, VMValue *index, VMValue *value,
                            void *blk, long long used) {
  if (!target || !index || !value)
    return;
  if (IS_OBJECT(*target) && IS_STRING(*index)) {
    ObjObject *o = AS_OBJECT(*target);
    ObjString *k = vm_object_set_key(o, AS_STRING(*index), *value);
    if (!k || (!k->obj.arena_allocated && !o->obj.arena_allocated))
      aot_arena_release(blk, used);
    return;
  }
  vm_set_element(nullptr, *target, *index, *value);
}

// SAYIDAN URETILEN ANAHTAR (2026-12-29): `d[toString(v)]`, `d["" + v]`,
// `contains(d, toString(v))`. `v` indeks ifadesinin toString'den ONCEKI degeri.
// Nesnede ve 0..2^31-1'de anahtar metni kurulmaz; oteki her durum metni kurup
// siradan yola girer. Yeni anahtarda metin bir kez (vm_object_set_key).
// Isci calisirken de siradan yol: kilit ve okuma sirasi orada ("PAYLASILAN KAPLAR").
VMValue aot_to_string(VMValue value);
static inline bool sayi_anahtari_mi(const VMValue *hedef, const VMValue *v) {
  return IS_OBJECT(*hedef) && IS_INT(*v) && (uint64_t)AS_INT(*v) < kIntKarma && !isci_var();
}
VMValue aot_get_element_sayi_ptr(VMValue *hedef, VMValue *v) {
  if (sayi_anahtari_mi(hedef, v)) {
    const ObjObject *o = AS_OBJECT(*hedef);
    const int at = obj_find_sayi(o, (uint32_t)AS_INT(*v));
    return at >= 0 ? o->values[at] : VM_INT(0);
  }
  long long dolu = 0;
  void *blk = aot_arena_mark(&dolu);
  VMValue k = aot_to_string(*v);
  return aot_get_element_tmpkey(hedef, &k, blk, dolu);
}
void aot_set_element_sayi(VMValue *hedef, VMValue *v, VMValue *deger) {
  if (sayi_anahtari_mi(hedef, v)) {
    ObjObject *o = AS_OBJECT(*hedef);
    const int at = obj_find_sayi(o, (uint32_t)AS_INT(*v));
    if (at >= 0) {
      VMValue d = wb_persist_escape((Obj *)o, *deger);
      o->values[at] = d;
      return;
    }
  }
  long long dolu = 0;
  void *blk = aot_arena_mark(&dolu);
  VMValue k = aot_to_string(*v);
  aot_set_element_tmpkey(hedef, &k, deger, blk, dolu);
}
VMValue aot_string_contains(VMValue haystack, VMValue needle);
VMValue aot_contains_sayi_ptr(VMValue *hedef, VMValue *v) {
  if (sayi_anahtari_mi(hedef, v))
    return VM_BOOL(obj_find_sayi(AS_OBJECT(*hedef), (uint32_t)AS_INT(*v)) >= 0);
  long long dolu = 0;
  void *blk = aot_arena_mark(&dolu);
  VMValue r = aot_string_contains(*hedef, aot_to_string(*v));
  aot_arena_release(blk, dolu);
  return r;
}

// ============================================================================
// DEGERIN OKUNABILIR METNI — print, toString ve dizgi birlestirme ORTAK
// ============================================================================
//
// 2026-10-02'ye kadar yollar ayri seyler yaziyordu ve dizi/nesne icin
// HICBIRI icerik vermiyordu: `print(dizi)` "<array>", `print(struct dizisi)`
// "<obj>", `print(json nesnesi)` "<object>", `toString(<herhangi dizi>)`
// "<object>". Sessiz sonuc: `assert_eq_str(dizi, dizi)` (lib/test.tpr, iki
// tarafi toString ile karsilastirir) iki diziyi icerikten bagimsiz HER ZAMAN
// esit sayiyordu (Tuzaklar 7j). Simdi tek bicimleyici var, print, toString ve
// `"..." + x` birlestirmesi onu cagiriyor — biri digerinden ayrisamaz.
//
// Bicim (Python/Rust/JS'nin ortak kalibi):
//   dizi          [1, 2.5, "a", true, null, [3]]
//   json nesnesi  {"ad": "x", "n": 2}            (anahtar sirasi ekleme sirasi)
//   struct dizisi [P { x: 1, y: 2.5 }, ...]      (print(<struct>) ile ayni)
//   tuple         (3, 1.5)
// Ust duzeydeki dizgi CIPLAK basilir (`print("a")` -> a); KAP ICINDEKI dizgi
// tirnakli ve kacisli — `["a, b"]` ile `["a", "b"]` ayrissin. Sayi/bool
// metni HER YERDE print(<sayi>) ile ayni (aot_format_float / true / false):
// kap elemani, struct ALANI ve tuple elemani dahil (2026-10-02'ye kadar
// struct alani `%g` ve bool 0/1 idi). print(<struct>) (aot_struct_print) ve
// toString(<struct>) (aot_struct_format) da buradan geciyor.
//
// Kutusuz dizi (idata: i32/i64/double) OKUNURKEN KUTUYA CEVRILMEZ —
// arr_items() burada kullanilmaz: print(dizi) diziyi 8'den 16 bayta cikarip
// hizli yolu kalici olarak kapatirdi.
//
// Dongu: kendini iceren kap (`push(a, a)`) "[...]" / "{...}" yazar; derinlik
// kReprMaxDepth'te kesilir.

// Cikti hedefi: toString / sb_append icin std::string, print icin dogrudan
// stdout (yigindaki 256 baytlik tamponla, HEAP AYIRMADAN — motorun kare
// ici ayirma sayaci print(dizi) yuzunden kirmizi olmasin).
struct ReprOut {
  std::string *s;
  FILE *f;
  size_t n;
  char buf[256];
  explicit ReprOut(std::string *str) : s(str), f(nullptr), n(0) {}
  explicit ReprOut(FILE *fp) : s(nullptr), f(fp), n(0) {}
  ~ReprOut() { flush(); }
  void flush() {
    if (f && n) fwrite(buf, 1, n, f);
    n = 0;
  }
  void put(const char *p, size_t k) {
    if (s) { s->append(p, k); return; }
    while (k) {
      size_t c = sizeof buf - n;
      if (c > k) c = k;
      memcpy(buf + n, p, c);
      n += c; p += c; k -= c;
      if (n == sizeof buf) flush();
    }
  }
  void put(const char *z) { put(z, strlen(z)); }
  void put(char c) { put(&c, 1); }
};

static const int kReprMaxDepth = 64;
struct ReprCtx {
  const Obj *stack[kReprMaxDepth];
  int depth;
};

static void repr_quoted(ReprOut &out, const char *s, int n) {
  out.put('"');
  for (int i = 0; i < n; i++) {
    const unsigned char c = (unsigned char)s[i];
    switch (c) {
    case '"': out.put("\\\""); break;
    case '\\': out.put("\\\\"); break;
    case '\n': out.put("\\n"); break;
    case '\r': out.put("\\r"); break;
    case '\t': out.put("\\t"); break;
    default:
      if (c < 0x20) {
        char b[8];
        snprintf(b, sizeof b, "\\u%04x", (unsigned)c);
        out.put(b);
      } else {
        out.put((char)c);
      }
    }
  }
  out.put('"');
}

// Struct ALANININ metni: TEKIL DEGERIN KURALI — alan `print(p.alan)` neyse o
// yazilir (int ondalik, float aot_format_float'in en kisa geri donen
// gosterimi, bool true/false). Struct dizisi, tuple, aot_struct_format ve
// print(<struct>) (aot_struct_print) bunu paylasir.
//
// 2026-10-02'ye kadar alan kendi bicimindeydi: float `%g` (6 anlamli hane),
// bool 0/1. Yani `print(p)` "y: 0.3" derken `print(p.y)` 0.30000000000000004
// basiyordu — struct, tuttugundan BASKA bir sayi gosteriyordu (tekil float'in
// 2026-09-05'te duzeltilen hatasinin aynisi) ve `b: 1` bir bool'u int gibi
// gosteriyordu (Tuzaklar 7j).
//
// f32 alan double'a genisletilmis haliyle yazilir: `f32 a = 0.1` ->
// 0.10000000149011612. Bilerek: Tulpar'da f32 skaler tip yok, `q.a` OKUNUNCA
// zaten bu double ve `q.a == 0.1` false — struct metni "0.1" deseydi program
// gordugunden baska bir sey gosterirdi. Kural tek: alan, okundugu degerin
// metniyle yazilir.
static void repr_struct_field(ReprOut &out, VMValue fv) {
  char num[64];
  if (IS_FLOAT(fv))
    out.put(num, (size_t)aot_format_float(num, sizeof num, AS_FLOAT(fv)));
  else if (IS_BOOL(fv))
    out.put(AS_BOOL(fv) ? "true" : "false");
  else
    out.put(num, (size_t)aot_itoa((long long)AS_INT(fv), num));
}

// Coklu donusun sentezlenmis struct'i (parser: `__tup_<tip>_<tip>`). Ic adi
// kullaniciya gostermek yerine degerler `(a, b)` diye yazilir.
static inline bool repr_is_tuple(const char *type_name) {
  return type_name && strncmp(type_name, "__tup_", 6) == 0;
}
static void repr_struct_open(ReprOut &out, const char *type_name) {
  if (repr_is_tuple(type_name)) { out.put('('); return; }
  out.put(type_name ? type_name : "struct");
  out.put(" { ");
}
static void repr_struct_field_head(ReprOut &out, const char *type_name, int f,
                                   const char *name) {
  if (f > 0) out.put(", ");
  if (repr_is_tuple(type_name)) return;
  out.put(name ? name : "_");
  out.put(": ");
}
static void repr_struct_close(ReprOut &out, const char *type_name) {
  out.put(repr_is_tuple(type_name) ? ")" : " }");
}

// ---- VERI TASIYAN ENUM (2026-12-28) ----------------------------------------
// `enum Sekil { Daire(float r), Nokta }` bir struct'tir; ilk alaninin ADI
// betimlemenin kendisidir: `$Sekil;Daire r $float0;Nokta` (uye, sonra alan adi
// + yuva ciftleri), degeri uyenin sirasi. `$` ve `;` bir tanimlayicida
// olamadigi icin kullanici struct'iyla karismaz. Ureten: Parser::enum_tag_field.
struct EnumUye {
  const char *ad = nullptr;
  size_t ad_n = 0;
  const char *p = nullptr;    // kalan `alan yuva` ciftleri
  const char *son = nullptr;  // uyenin sonu
  // Siradaki alan; yoksa false.
  bool alan(const char **a, size_t *an, const char **y, size_t *yn) {
    if (p >= son) return false;
    const char *b1 = (const char *)memchr(p, ' ', (size_t)(son - p));
    if (!b1) return false;
    const char *b2 = (const char *)memchr(b1 + 1, ' ', (size_t)(son - b1 - 1));
    if (!b2) b2 = son;
    *a = p; *an = (size_t)(b1 - p);
    *y = b1 + 1; *yn = (size_t)(b2 - b1 - 1);
    p = b2 < son ? b2 + 1 : son;
    return true;
  }
};
static bool enum_uye_bul(const char *betim, long long sira, EnumUye *u) {
  if (!betim || betim[0] != '$' || sira < 0) return false;
  const char *q = strchr(betim, ';');
  for (; q && sira > 0; sira--) q = strchr(q + 1, ';');
  if (!q) return false;
  q++;
  const char *son = strchr(q, ';');
  u->son = son ? son : q + strlen(q);
  const char *b = (const char *)memchr(q, ' ', (size_t)(u->son - q));
  u->ad = q;
  u->ad_n = (size_t)((b ? b : u->son) - q);
  u->p = b ? b + 1 : u->son;
  return true;
}
// Kutulu enum nesnesi mi (struct etiketli, ilk alani betimleme)?
static bool enum_nesne_uye(const ObjObject *o, EnumUye *u) {
  return o->obj.struct_tag && o->count > 0 && o->keys[0] && IS_INT(nesne_deger(o, 0)) &&
         enum_uye_bul(o->keys[0]->chars, AS_INT(nesne_deger(o, 0)), u);
}
static VMValue enum_nesne_yuva(const ObjObject *o, const char *y, size_t yn) {
  for (int i = 1; i < yayin_oku(&o->count); i++)
    if (o->keys[i] && (size_t)o->keys[i]->length == yn && memcmp(o->keys[i]->chars, y, yn) == 0)
      return nesne_deger(o, i);
  return VM_INT(0);
}
static VMValue sarr_ad_deger(const ObjStructArray *a, const char *e, const char *y, size_t yn) {
  for (int f = 1; f < a->field_count; f++)
    if (strlen(a->field_names[f]) == yn && memcmp(a->field_names[f], y, yn) == 0)
      return sarr_field_value(a, e, f);
  return VM_INT(0);
}
// `Sekil.Daire(2)` — kaynaktaki yazim.
extern "C++" {
template <typename Yuva, typename Yaz>
static void repr_enum(ReprOut &out, const char *type_name, EnumUye u, Yuva yuva, Yaz yaz) {
  out.put(type_name ? type_name : "enum");
  out.put('.');
  out.put(u.ad, u.ad_n);
  const char *a, *y;
  size_t an, yn;
  bool ilk = true;
  while (u.alan(&a, &an, &y, &yn)) {
    out.put(ilk ? "(" : ", ");
    ilk = false;
    yaz(yuva(y, yn));
  }
  if (!ilk) out.put(')');
}
}

// Kodgen (match): kutulu deger bu enum'un degeriyse uyenin sirasi, degilse -1.
// Salt okunur: ardisik kollarin sinavi tek cagriya iner.
extern "C" int64_t aot_enum_uye(const Obj *o, const char *betim) {
  if (!o || o->type != OBJ_OBJECT) return -1;
  const ObjObject *ob = (const ObjObject *)o;
  if (ob->count < 1 || !ob->keys[0] || !IS_INT(nesne_deger(ob, 0)) ||
      strcmp(ob->keys[0]->chars, betim) != 0)
    return -1;
  return (int64_t)AS_INT(nesne_deger(ob, 0));
}
// Tam (`_`siz) enum match'inde hicbir kol tutmadi: ozne bu enum'un degeri degil.
extern "C" void aot_enum_match_disi(const char *type_name) {
  char b[256];
  snprintf(b, sizeof b,
           tulpar::i18n::tr_en("Calisma Zamani Hatasi: match oznesi bir '%s' degeri degil",
                               "Runtime Error: match subject is not a '%s' value"),
           type_name);
  aot_runtime_error(b);
}

static void repr_value(ReprOut &out, VMValue v, ReprCtx &cx, bool nested) {
  char num[64];
  switch (v.type) {
  case VM_VAL_INT:
    out.put(num, (size_t)aot_itoa(AS_INT(v), num));
    return;
  case VM_VAL_FLOAT:
    out.put(num, (size_t)aot_format_float(num, sizeof num, AS_FLOAT(v)));
    return;
  case VM_VAL_BOOL:
    out.put(AS_BOOL(v) ? "true" : "false");
    return;
  case VM_VAL_VOID:
    out.put("null");
    return;
  case VM_VAL_OBJ:
    break;
  default:
    out.put("<unknown>");
    return;
  }
  const Obj *o = AS_OBJ(v);
  if (!o) { out.put("null"); return; }
  if (o->type == OBJ_STRING) {
    const ObjString *s = (const ObjString *)o;
    if (nested) repr_quoted(out, s->chars, s->length);
    else out.put(s->chars, (size_t)s->length);
    return;
  }
  const bool container = o->type == OBJ_ARRAY || o->type == OBJ_OBJECT ||
                         o->type == OBJ_STRUCT_ARRAY;
  if (container) {
    bool cyc = cx.depth >= kReprMaxDepth;
    for (int i = 0; !cyc && i < cx.depth; i++) cyc = cx.stack[i] == o;
    if (cyc) {
      out.put(o->type == OBJ_OBJECT ? "{...}" : "[...]");
      return;
    }
    cx.stack[cx.depth++] = o;
  }
  switch (o->type) {
  case OBJ_ARRAY: {
    const ObjArray *a = (const ObjArray *)o;
    out.put('[');
    for (int i = 0; i < yayin_oku(&a->count); i++) {
      if (i > 0) out.put(", ");
      repr_value(out, arr_get(a, i), cx, true);
    }
    out.put(']');
    break;
  }
  case OBJ_OBJECT: {
    const ObjObject *ob = (const ObjObject *)o;
    // Kutulu struct (Obj::struct_tag): `print(p)` ile ayni bicim —
    // `P { x: 1, ad: "z" }`. Alan degeri ic deger kuraliyla (dizgi tirnakli).
    if (const char *tn = o->struct_tag ? aot_struct_tag_name(o->struct_tag) : nullptr) {
      if (ob->count == 0) {  // `S s;` — alan yazilmamis: `S {}`
        out.put(tn);
        out.put(" {}");
        break;
      }
      EnumUye u;
      if (enum_nesne_uye(ob, &u)) {
        repr_enum(out, tn, u, [&](const char *y, size_t yn) { return enum_nesne_yuva(ob, y, yn); },
                  [&](VMValue fv) { repr_value(out, fv, cx, true); });
        break;
      }
      repr_struct_open(out, tn);
      int f = 0;
      for (int i = 0; i < yayin_oku(&ob->count); i++) {
        const ObjString *k = ob->keys[i];
        if (!k) continue;
        repr_struct_field_head(out, tn, f++, k->chars);
        repr_value(out, nesne_deger(ob, i), cx, true);
      }
      repr_struct_close(out, tn);
      break;
    }
    out.put('{');
    bool first = true;
    for (int i = 0; i < yayin_oku(&ob->count); i++) {
      const ObjString *k = ob->keys[i];
      if (!k) continue;
      if (!first) out.put(", ");
      first = false;
      repr_quoted(out, k->chars, k->length);
      out.put(": ");
      repr_value(out, nesne_deger(ob, i), cx, true);
    }
    out.put('}');
    break;
  }
  case OBJ_STRUCT_ARRAY: {
    const ObjStructArray *a = (const ObjStructArray *)o;
    out.put('[');
    for (int i = 0; i < a->count; i++) {
      if (i > 0) out.put(", ");
      const char *e = sarr_elem_at(a, i);
      EnumUye u;
      if (a->field_names && enum_uye_bul(a->field_names[0], AS_INT(sarr_field_value(a, e, 0)), &u)) {
        repr_enum(out, a->type_name, u,
                  [&](const char *y, size_t yn) { return sarr_ad_deger(a, e, y, yn); },
                  [&](VMValue fv) { repr_struct_field(out, fv); });
        continue;
      }
      repr_struct_open(out, a->type_name);
      for (int f = 0; f < a->field_count; f++) {
        repr_struct_field_head(out, a->type_name, f,
                               a->field_names ? a->field_names[f] : nullptr);
        repr_struct_field(out, sarr_field_value(a, e, f));
      }
      repr_struct_close(out, a->type_name);
    }
    out.put(']');
    break;
  }
  case OBJ_STRUCT: {
    // Heap'e cikmis struct alan ADLARINI tasimiyor (yalniz tip adi): konuma
    // gore yazilir. Yuvalar int/bool (Plan 04 v2 faz 1).
    const ObjStruct *s = (const ObjStruct *)o;
    repr_struct_open(out, s->type_name);
    for (int i = 0; i < s->field_count; i++) {
      if (i > 0) out.put(", ");
      out.put(num, (size_t)aot_itoa((long long)s->fields[i], num));
    }
    repr_struct_close(out, s->type_name);
    break;
  }
  case OBJ_FUNCTION: {
    const ObjFunction *fn = (const ObjFunction *)o;
    if (fn->name) {
      out.put("<fn ");
      out.put(fn->name->chars, (size_t)fn->name->length);
      out.put('>');
    } else {
      out.put("<script>");
    }
    break;
  }
  case OBJ_CLOSURE: out.put("<closure>"); break;
  case OBJ_PROMISE: out.put("<promise>"); break;
  default: out.put("<object>"); break;
  }
  if (container) cx.depth--;
}

// Ust duzey metin (dizgi ciplak). print / toString / birlestirme buradan.
// noinline: ReprCtx (512 B yigin) cagiranin cercevesine GIRMESIN. Satir ici
// acildiginda sb_append'in sicak int yolunun cercevesi 0x98'den 0x2c8 bayta
// cikiyordu (objdump, 2026-10-02) — strcat'in her eklemesi o cerceveyle.
static void __attribute__((noinline)) aot_value_repr(std::string &out, VMValue v) {
  ReprCtx cx;
  cx.depth = 0;
  ReprOut o(&out);
  repr_value(o, v, cx, false);
}

// vm.cpp'deki vm_print_value dizgi DISI nesneyi buraya verir (print).
void aot_repr_print(VMValue value) {
  ReprCtx cx;
  cx.depth = 0;
  ReprOut o(stdout);
  repr_value(o, value, cx, false);
}

// Eski ad (silinmis VM'in OP_PRINT'inden kalma, artik cagirani yok); print
// ile AYNI seyi yazsin diye vm_print_value'ya devreder.
void print_vm_value(VMValue value) { vm_print_value(value); }

// Alias for LLVM AOT - prints with newline (takes pointer for ABI
// compatibility)
void print_value(VMValue *value_ptr) {
  if (value_ptr) {
    print_vm_value(*value_ptr);
  }
  printf("\n");
}

// Print without newline - used for inline printing (takes pointer for ABI
// compatibility)
void print_value_inline(VMValue *value_ptr) {
  if (value_ptr) {
    print_vm_value(*value_ptr);
  }
}

// Print newline only
void print_newline(void) {
  printf("\n");
  fflush(stdout);
}

// ============================================================================
// AOT Builtin Functions
// ============================================================================

// toString(VMValue) -> VMValue (String Object)
// MUST be thread_local: under a multi-threaded listener (listen_pool /
// listen_async) two workers calling toString() concurrently would otherwise
// clobber each other's formatted bytes in this scratch buffer. The classic
// symptom was a wings handler building `"... id = " + toString(id)` getting an
// EMPTY toString() result (~1% under load) → malformed SQL → 0 rows → a
// spurious 404. Per-thread storage makes toString() race-free.
static thread_local char aot_string_buffer[1024];

// toString metni (SKALER deger: int/float/bool/null). aot_to_string ve dizgi
// birlestirmenin zorlamasi AYNI fonksiyonu kullanir: ikisi asla ayrismaz. `n`
// en az 64: int64 en fazla 20 hane + isaret, aot_format_float en fazla ~24
// karakter. NESNE (dizi, json, struct dizisi...) buraya GELMEZ: iki cagiran da
// onu aot_value_repr'e (print'in bicimleyicisi) yonlendiriyor — metni sinirsiz
// uzun olabilir. Gelirse (yeni bir cagiran) "<object>" yazar.
//
// null: print "null" basarken toString "nullptr" donduruyordu (2026-10-02'ye
// kadar) — iki yol ayni degeri farkli yaziyordu.
static int aot_value_text(VMValue value, char *buf, size_t n) {
  switch (value.type) {
  case VM_VAL_INT:
    return aot_itoa(AS_INT(value), buf);
  case VM_VAL_FLOAT:
    aot_format_float(buf, n, AS_FLOAT(value));
    return (int)strlen(buf);
  case VM_VAL_BOOL:
    if (AS_BOOL(value)) { memcpy(buf, "true", 5); return 4; }
    memcpy(buf, "false", 6);
    return 5;
  case VM_VAL_OBJ:
    memcpy(buf, "<object>", 9);
    return 8;
  default:
    memcpy(buf, "null", 5);
    return 4;
  }
}

// Nesnenin toString'i: print ile ayni metin, arenada yeni dizgi.
static VMValue __attribute__((noinline, cold)) aot_obj_to_string(VMValue value) {
  std::string s;
  aot_value_repr(s, value);
  return VM_OBJ((Obj *)aot_allocate_string(s.data(), dizgi_boyu(s.size())));
}

// Birlestirmenin nesne kolu (soguk): nesne operandi once toString'e
// cevrilir, sonra dizgi + dizgi olarak hizli yola geri doner.
static VMValue __attribute__((noinline, cold)) aot_concat_obj(VMValue a, VMValue b) {
  if (IS_OBJ(a) && !IS_STRING(a)) a = aot_obj_to_string(a);
  if (IS_OBJ(b) && !IS_STRING(b)) b = aot_obj_to_string(b);
  return aot_string_concat_fast(a, b);
}

VMValue aot_to_string(VMValue value) {
  if (IS_STRING(value))
    return value;
  if (IS_OBJ(value))
    return aot_obj_to_string(value);
  int len = aot_value_text(value, aot_string_buffer, sizeof(aot_string_buffer));
  ObjString *str = aot_allocate_string(aot_string_buffer, len);
  return VM_OBJ((Obj *)str);
}

// Pointer ABI wrappers for AOT (Windows-friendly)
VMValue aot_to_string_ptr(VMValue *value_ptr) {
  if (!value_ptr)
    return VM_INT(0);
  return aot_to_string(*value_ptr);
}

// Duz ondalik dizgi hizli yolu: TAMAMI `[+-]?[0-9]{1,18}` olan dizgi. Bu
// bicimde atoll ile bayt bayt AYNI sonuc (18 hane int64'e tasmadan sigar);
// bosluk, kuyruk, 19+ hane, bos dizgi gibi her baska bicim atoll'a duser.
// Niye: atoll -> strtoll yerel ayar/taban/tasma denetimi yapiyor; CSV/log
// ayristirmanin (benchmarks/fair/parse, 5M `toInt(parca)`) sicak yolu.
static inline bool to_int_plain_dec(const char *p, int n, int64_t *out) {
  bool neg = false;
  if (n > 0 && (*p == '-' || *p == '+')) { neg = (*p == '-'); p++; n--; }
  if (n < 1 || n > 18) return false;
  int64_t v = 0;
  for (int i = 0; i < n; i++) {
    unsigned d = (unsigned)(unsigned char)p[i] - '0';
    if (d > 9) return false;
    v = v * 10 + (int64_t)d;
  }
  *out = neg ? -v : v;
  return true;
}

// toInt(VMValue) -> int64
int64_t aot_to_int(VMValue value) {
  switch (value.type) {
  case VM_VAL_INT:
    return AS_INT(value);
  case VM_VAL_FLOAT:
    return (int64_t)AS_FLOAT(value);
  case VM_VAL_BOOL:
    return AS_BOOL(value) ? 1 : 0;
  case VM_VAL_OBJ:
    if (IS_STRING(value)) {
      int64_t v;
      if (to_int_plain_dec(AS_STRING(value)->chars, AS_STRING(value)->length, &v)) return v;
      return atoll(AS_STRING(value)->chars);
    }
    return 0;
  default:
    return 0;
  }
}

int64_t aot_to_int_ptr(VMValue *value_ptr) {
  if (!value_ptr)
    return 0;
  return aot_to_int(*value_ptr);
}

// atof, siradan ondaliklar icin hizli (Clinger): hane dizisi 2^53'e, kesir 22
// haneye kadarsa m ve 10^k tam temsil edilir, tek bolme DOGRU yuvarlanir —
// strtod ile bit bit ayni. Ustel, onaltilik, inf/nan, uzun sayi: atof.
static double metin_float(const char *p) {
  const char *s = p;
  while (*s == ' ') s++;
  const bool eksi = *s == '-';
  if (*s == '-' || *s == '+') s++;
  uint64_t m = 0;
  const char *bas = s;
  while ((unsigned)(*s - '0') < 10u && s - bas < 19) m = m * 10 + (uint64_t)(*s++ - '0');
  ptrdiff_t hane = s - bas;
  int k = 0;
  if (*s == '.') {
    const char *nb = ++s;
    while ((unsigned)(*s - '0') < 10u && hane + (s - nb) < 19)
      m = m * 10 + (uint64_t)(*s++ - '0');
    k = (int)(s - nb);
    hane += k;
  }
  const char c = *s;
  if (hane == 0 || (unsigned)(c - '0') < 10u || c == 'e' || c == 'E' || c == 'x' || c == 'X' ||
      m > (1ull << 53))
    return atof(p);
  const double d = (double)m / k_on_us[k];
  return eksi ? -d : d;
}

// toFloat(VMValue) -> double
double aot_to_float(VMValue value) {
  switch (value.type) {
  case VM_VAL_INT:
    return (double)AS_INT(value);
  case VM_VAL_FLOAT:
    return AS_FLOAT(value);
  case VM_VAL_BOOL:
    return AS_BOOL(value) ? 1.0 : 0.0;
  case VM_VAL_OBJ:
    if (IS_STRING(value)) {
      return metin_float(AS_STRING(value)->chars);
    }
    return 0.0;
  default:
    return 0.0;
  }
}

double aot_to_float_ptr(VMValue *value_ptr) {
  if (!value_ptr)
    return 0.0;
  return aot_to_float(*value_ptr);
}

// len(VMValue) -> int
//
// Strings: byte length (matches String.length).
// Arrays:  element count.
// Objects: key count — `length({a:1, b:2})` returns 2. Used to be 0;
//          changed because every dogfood backend reached for
//          `length(query)` to detect an empty query string and got
//          surprised. Mirrors Python's `len({})`, JS's
//          `Object.keys(o).length`, etc.
// Anything else (int, bool, float, nil): 0.
int64_t aot_len(VMValue value) {
  if (IS_STRING(value)) {
    return AS_STRING(value)->length;
  } else if (IS_ARRAY(value)) {
    return AS_ARRAY(value)->count;
  } else if (IS_OBJECT(value)) {
    return ((ObjObject *)AS_OBJECT(value))->count;
  } else if (IS_STRUCT_ARRAY(value)) {
    return AS_STRUCT_ARRAY(value)->count;  // P1.1
  } else if (IS_DILIM(value)) {
    return AS_DILIM(value)->count;
  }
  return 0;
}

int64_t aot_len_ptr(VMValue *value_ptr) {
  if (!value_ptr)
    return 0;
  return aot_len(*value_ptr);
}

// push(array, value) - wrapper for AOT (pointer ABI for Windows)
void aot_array_push(VMValue *arr_ptr, VMValue *item_ptr) {
  VMValue arr_val = *arr_ptr;
  VMValue item = *item_ptr;
  if (IS_ARRAY(arr_val)) {
    ObjArray *arr = AS_ARRAY(arr_val);
    // Write barrier: a transient item pushed into a persistent array is
    // deep-copied so it outlives the per-request arena_restore.
    item = wb_persist_escape((Obj *)arr, item);
    arr_ekle(arr, item);
    return;
  }
  // Eskiden sessizce kayboluyordu (`json j; push(j, 1);` -> j hala 0).
  char m[192];
  snprintf(m, sizeof m,
           tulpar::i18n::tr_en("Calisma Zamani Hatasi: push() dizi bekler, %s geldi",
                               "Runtime Error: push() expects an array, got %s"),
           deger_tur_adi(arr_val));
  aot_runtime_error(m);
}

// pop(array) -> VMValue
extern "C" VMValue aot_sarr_pop_boxed(VMValue arr);  // K033: struct dizisi
VMValue aot_array_pop(VMValue arr_val) {
  if (IS_STRUCT_ARRAY(arr_val)) return aot_sarr_pop_boxed(arr_val);
  if (IS_ARRAY(arr_val) && AS_ARRAY(arr_val)->count > 0) {
    ObjArray *arr = AS_ARRAY(arr_val);
    if (kap_paylasimli((Obj *)arr)) {
      VMValue v = VM_INT(0);
      arr_cikar_paylasimli(arr, -1, &v);
      return v;
    }
    // Kutusuz depo (int/double/dizgi) yerinde: pop diziyi kutuya cevirmez.
    if (arr->idata) return arr_unboxed_get(arr, --arr->count);
    return arr_items(arr)[--arr->count];
  }
  return VM_INT(0);
}

// ============================================================================
// ObjStruct heap-promoted typed structs (Plan 04 v2)
//
// Stack-typed structs (PR3..PR6) live as scalarized LLVM allocas. That's
// the fastest path but the values can't escape — `push(arr, p)` and
// `obj["k"] = p` need a heap pointer. The escape sites in llvm_backend.cpp
// call `aot_struct_alloc` / `aot_struct_alloc_from_fields` to lift the
// stack contents into a heap `ObjStruct` and pass the boxed VMValue
// downstream. Field reads on a struct VMValue go through
// `aot_struct_get_field`.
// ============================================================================

// Allocate an empty heap struct. `field_count` slots, all zero-initialised.
// Type name is interned by the AOT module, lifetime ≥ struct.
extern "C" VMValue aot_struct_alloc(const char *type_name, int field_count) {
  if (field_count < 0) field_count = 0;
  // ObjStruct already reserves one i64 slot via the flexible-array
  // member, so allocate `(N-1)` extra slots (0 when N <= 1).
  size_t extra =
      (field_count > 1) ? (size_t)(field_count - 1) * sizeof(int64_t) : 0;
  // Arena-allocate so a 1M-iter `push(arr, struct)` loop becomes 1M
  // bump-pointer increments instead of 1M mallocs. Two correctness
  // notes:
  //   * The previous malloc path had no free site (no GC sweep, no
  //     ref_count drop wired up for ObjStruct), so every push leaked a
  //     ~40-byte block until process exit. Arena alloc preserves that
  //     "live until program ends" behaviour for non-arena-scoped code
  //     and ADDS proper cleanup at request boundaries in wings (which
  //     calls aot_arena_restore between requests).
  //   * `arena_allocated = 1` flags downstream paths (any future free)
  //     to skip libc free() — arena memory must not be passed to free.
  ObjStruct *s = static_cast<ObjStruct *>(aot_arena_alloc(sizeof(ObjStruct) + extra));
  if (!s) return VM_INT(0);
  s->obj.type = OBJ_STRUCT;
  s->obj.arena_allocated = 1;
  s->obj.ref_count = 1;
  s->obj.is_moved = 0;
  s->type_name = type_name;
  s->field_count = field_count;
  for (int i = 0; i < field_count; i++) s->fields[i] = 0;
  return VM_OBJ(s);
}

// Allocate + bulk-fill from a contiguous int64 array. The AOT side has
// the stack alloca whose layout matches `ObjStruct::fields`, so the
// promotion site can pass &alloca + memcpy through this single helper.
extern "C" VMValue aot_struct_alloc_from_fields(const char *type_name,
                                                int field_count,
                                                const int64_t *src) {
  VMValue v = aot_struct_alloc(type_name, field_count);
  if (!IS_STRUCT(v) || !src) return v;
  ObjStruct *s = AS_STRUCT(v);
  for (int i = 0; i < field_count; i++) s->fields[i] = src[i];
  return v;
}

// Read field `idx` from a heap struct. Returns 0 on type/range errors so
// callers don't crash on a misuse — typeinfer + AOT type check should
// already prevent the bad cases.
//
// Pointer ABI: VMValue is 16 bytes which the LLVM-C / Windows x64 ABI
// passes via implicit indirection in some configurations. Taking a
// pointer here keeps the call shape stable across platforms — the
// caller alloca-stores the boxed value and hands us the pointer.
extern "C" long long aot_struct_get_field_ptr(VMValue *vp, int idx) {
  if (!vp) return 0;
  VMValue v = *vp;
  if (!IS_STRUCT(v)) return 0;
  ObjStruct *s = AS_STRUCT(v);
  if (idx < 0 || idx >= s->field_count) return 0;
  return s->fields[idx];
}

extern "C" void aot_struct_set_field_ptr(VMValue *vp, int idx, long long val) {
  if (!vp) return;
  VMValue v = *vp;
  if (!IS_STRUCT(v)) return;
  ObjStruct *s = AS_STRUCT(v);
  if (idx < 0 || idx >= s->field_count) return;
  s->fields[idx] = val;
}

// 1 if *vp is a heap struct whose type_name equals `name`. Used by the
// `TypeName{...}` match pattern to discriminate struct variants at runtime.
//
// KUTULU STRUCT DA (2026-10-06): ad etiketli json nesnesi (Obj::struct_tag —
// dinamik dizideki `[p]`, struct dizisinin tipsiz okunan elemani, str alanli
// struct) ayni tipin degeridir. Eskiden yalniz OBJ_STRUCT (match'in kendi
// kutusu) sayiliyordu: `match arr[0] { Q{x} => x }` HIC eslesmiyordu.
extern "C" const char *aot_struct_tag_name(uint8_t tag);
extern "C" long long aot_struct_type_is_ptr(VMValue *vp, const char *name) {
  if (!vp || !name) return 0;
  if (IS_OBJECT(*vp)) {
    const uint8_t t = AS_OBJ(*vp)->struct_tag;
    const char *tn = t ? aot_struct_tag_name(t) : nullptr;
    return (tn && strcmp(tn, name) == 0) ? 1 : 0;
  }
  if (!IS_STRUCT(*vp)) return 0;
  ObjStruct *s = AS_STRUCT(*vp);
  return (s->type_name && strcmp(s->type_name, name) == 0) ? 1 : 0;
}

// Unpack heap struct fields into a caller-supplied i64 buffer. Used when
// a typed-struct VAR_DECL takes its RHS from a generic VMValue source
// (`V3 p = points[0];`). The destination matches the stack-alloca
// layout of trivially-unboxable structs, so subsequent `.x`/`.y`
// reads use the existing GEP+load path with zero changes.
//
// `field_count` is the declared struct's field count; we copy
// min(field_count, src->field_count) slots and zero the tail. Mismatch
// is silently truncated/padded — typeinfer is the right place to flag
// it. If `v` isn't a struct, dst is zeroed (matches the "missing
// field returns 0" convention used elsewhere in the codebase).
extern "C" void aot_struct_unpack_to(VMValue *vp, int field_count,
                                     long long *dst) {
  if (!dst || field_count <= 0) return;
  if (vp && IS_STRUCT(*vp)) {
    ObjStruct *s = AS_STRUCT(*vp);
    int n = field_count < s->field_count ? field_count : s->field_count;
    for (int i = 0; i < n; i++) dst[i] = s->fields[i];
    for (int i = n; i < field_count; i++) dst[i] = 0;
  } else {
    for (int i = 0; i < field_count; i++) dst[i] = 0;
  }
}

// ============================================================================
// TIPLI STRUCT DIZISI (P1.1, 2026-09-21) — bkz. vm.hpp ObjStructArray.
// Uc yardimci: kur / ekle / eleman isaretcisi. Alan okuma-yazma runtime'da
// DEGIL codegen'de (isaretci + GEP + tipli yuk); runtime yalniz sinir
// denetimi ve buyume yapar. Isaretci ABI'si: dizi tutamaci VMValue* ile
// (aot_struct_* ailesiyle ayni, Windows x64 by-value struct tuzagi).
// ============================================================================
// AOT'de VM yok: basligi vm_allocate_array_aot_wrapper gibi malloc ile kur ve
// istek-yerel bolgeye kaydet (wings'te arena_restore'da serbest kalir; oyun
// kodunda restore olmadigi icin program boyunca yasar). allocate_object
// vm->arena'ya dokunur — null VM ile cagrilinca SIGSEGV (olculdu 2026-09-21).
extern "C" VMValue aot_sarr_new(const char *type_name, int field_count,
                                const char *const *names, const int *types) {
  ObjStructArray *a = static_cast<ObjStructArray *>(malloc(sizeof(ObjStructArray)));
  if (!a) return VM_INT(0);
  a->obj.type = OBJ_STRUCT_ARRAY;
  a->obj.arena_allocated = 0;
  a->obj.ref_count = 1;
  a->obj.is_moved = 0;
  a->count = 0;
  a->capacity = 0;
  a->elem_size = 0;
  a->data = nullptr;
  region_track((Obj *)a);
  a->type_name = type_name;
  a->field_names = names;
  a->field_types = types;
  a->field_count = field_count < 0 ? 0 : field_count;
  return VM_OBJ(a);
}

// Kucuk alanli (f32 / i32) struct'in dizisi (K037/K035): eleman C
// yerlesiminde, `elem_size` bayt (hedefin sizeof'u, codegen sabit ifadeyle
// verir); `types` kodlar + ofsetler (2*field_count). Eleman boyu 8*alan'i
// asamaz (her alan en fazla 8 bayt + dolgu); asiyorsa tablo bozuk — eski
// yerlesime dusmek cop okurdu, hata ver.
extern "C" VMValue aot_sarr_new_layout(const char *type_name, int field_count,
                                       const char *const *names, const int *types,
                                       int elem_size) {
  VMValue v = aot_sarr_new(type_name, field_count, names, types);
  if (!IS_STRUCT_ARRAY(v)) return v;
  ObjStructArray *a = AS_STRUCT_ARRAY(v);
  if (elem_size <= 0 || elem_size > a->field_count * 8) {
    aot_runtime_error("Calisma Zamani Hatasi: struct dizisi eleman boyu gecersiz");
    elem_size = a->field_count * 8;
  }
  a->elem_size = elem_size;
  return v;
}

extern "C" void aot_sarr_push_ptr(VMValue *arr, const int64_t *src) {
  if (!arr || !IS_STRUCT_ARRAY(*arr) || !src) {
    aot_runtime_error(tulpar::i18n::tr_en(
        "Calisma Zamani Hatasi: push hedefi bir struct dizisi degil",
        "Runtime Error: push target is not a struct array"));
    return;
  }
  ObjStructArray *a = AS_STRUCT_ARRAY(*arr);
  const size_t esz = sarr_esz(a);
  if (kap_paylasimli((Obj *)a)) {
    KapKilidi kilit(a);
    const int n = a->count;
    if (n == INT32_MAX) { dizi_boy_hatasi(); return; }
    if (n >= a->capacity) {
      const int nc = kap_ikile(a->capacity);
      char *y = (char *)calloc((size_t)nc, esz);
      if (!y) { dizi_bellek_hatasi(); return; }
      if (n > 0) memcpy(y, a->data, esz * (size_t)n);
      yayinla(&a->data, (int64_t *)y);
      a->capacity = nc;
    }
    memcpy(sarr_elem_at(a, n), src, esz);
    yayinla(&a->count, n + 1);
    return;
  }
  if (a->count >= a->capacity) {
    if (a->count == INT32_MAX) { dizi_boy_hatasi(); return; }
    const int nc = kap_ikile(a->capacity);
    int64_t *yeni = static_cast<int64_t *>(realloc(a->data, (size_t)nc * esz));
    if (!yeni) { dizi_bellek_hatasi(); return; }
    a->data = yeni;
    a->capacity = nc;
  }
  memcpy(sarr_elem_at(a, a->count), src, esz);
  a->count++;
}

// Eleman isaretcisi (sinir denetimli). Hata yolunda (yumusak kip: hata
// basildi ama surec suruyor) sifirlanmis bir karalama alani doner ki codegen'in
// GEP'i cop okumasin/yazmasin. 256 yuva: struct alan sayisi bunu asarsa
// karalama tasar — ayristiricida sinir yok, bu yuzden burada kirpiyoruz.
extern "C" int64_t *aot_sarr_elem_ptr(VMValue *arr, long long idx) {
  static thread_local int64_t scratch[256];
  if (!arr || !IS_STRUCT_ARRAY(*arr)) {
    aot_runtime_error(tulpar::i18n::tr_en(
        "Calisma Zamani Hatasi: indeksleme hedefi bir struct dizisi degil",
        "Runtime Error: index target is not a struct array"));
    memset(scratch, 0, sizeof scratch);
    return scratch;
  }
  ObjStructArray *a = AS_STRUCT_ARRAY(*arr);
  if (idx < 0 || idx >= a->count) {
    char b[192];
    snprintf(b, sizeof b,
             tulpar::i18n::tr_en(
                 "Calisma Zamani Hatasi: struct dizisi indeksi sinir disinda: %lld (uzunluk %d)",
                 "Runtime Error: struct array index out of bounds: %lld (length %d)"),
             idx, a->count);
    aot_runtime_error(b);
    memset(scratch, 0, sizeof scratch);
    return scratch;
  }
  return reinterpret_cast<int64_t *>(sarr_elem_at(a, idx));
}

// pop / remove_at (K033, 2026-09-27). `idx`teki elemani `dst`ye kopyalar
// (nullptr = deger kullanilmiyor, `pop(d);` deyimi) ve diziden cikarir;
// arkadakiler bir sola kayar — SIRA KORUNUR (takas-cikar degil). Bos dizi /
// sinir disi (negatif dahil): calisma zamani hatasi, `dst` sifirlanir, dizi
// degismez; donus 0. Basari 1. `pop` ayni yol, indeks = son.
//
// Neden var: `pop(d)` eskiden genel aot_array_pop'a dusuyordu; o yalniz
// OBJ_ARRAY'e bakip OBJ_STRUCT_ARRAY'i gormeden VM_INT(0) donduruyordu —
// uzunluk degismiyor, deger 0, tani yok (sessiz).
static int sarr_remove(VMValue *arr, long long idx, int64_t *dst, bool is_pop) {
  if (!arr || !IS_STRUCT_ARRAY(*arr)) {
    aot_runtime_error(tulpar::i18n::tr_en(
        "Calisma Zamani Hatasi: pop/remove_at hedefi bir struct dizisi degil",
        "Runtime Error: pop/remove_at target is not a struct array"));
    return 0;
  }
  ObjStructArray *a = AS_STRUCT_ARRAY(*arr);
  const size_t esz = sarr_esz(a);   // bayt (K037: kucuk alanli struct C yerlesimi)
  std::optional<KapKilidi> kilit;
  if (kap_paylasimli((Obj *)a)) kilit.emplace(a);
  if (is_pop) idx = (long long)a->count - 1;
  if (idx < 0 || idx >= a->count) {
    char b[192];
    if (is_pop)
      snprintf(b, sizeof b, "%s",
               tulpar::i18n::tr_en("Calisma Zamani Hatasi: bos struct dizisinden pop",
                                   "Runtime Error: pop from an empty struct array"));
    else
      snprintf(b, sizeof b,
               tulpar::i18n::tr_en(
                   "Calisma Zamani Hatasi: remove_at indeksi sinir disinda: %lld (uzunluk %d)",
                   "Runtime Error: remove_at index out of bounds: %lld (length %d)"),
               idx, a->count);
    aot_runtime_error(b);
    if (dst && esz) memset(dst, 0, esz);
    return 0;
  }
  char *e = sarr_elem_at(a, idx);
  if (dst && esz) memcpy(dst, e, esz);
  const size_t tail = (size_t)(a->count - 1 - idx);
  if (tail && esz) memmove(e, e + esz, tail * esz);
  a->count--;
  return 1;
}
extern "C" int aot_sarr_remove_at(VMValue *arr, long long idx, int64_t *dst) {
  return sarr_remove(arr, idx, dst, false);
}
extern "C" int aot_sarr_pop(VMValue *arr, int64_t *dst) {
  return sarr_remove(arr, -1, dst, true);
}

// Tipsiz baglamin (`var`/`json`/`array` parametre uzerinden gelen dizi)
// yedegi: cikarilan eleman vm_get_element'in `d[i]` okumasiyla AYNI bicimde
// (string anahtarli VM_OBJECT) kutulanir. Tipli yol (`Dusman e = pop(d)`)
// buraya ugramaz — kutulamadan kopyalar.
static VMValue sarr_remove_boxed(VMValue arr, long long idx, bool is_pop) {
  if (!IS_STRUCT_ARRAY(arr)) return VM_INT(0);
  ObjStructArray *a = AS_STRUCT_ARRAY(arr);
  // Yuva sayisi siniri aot_sarr_elem_ptr'in karalamasiyla ayni (256).
  int64_t tmp[256];
  if (a->field_count > 256) return VM_INT(0);
  const int fc = a->field_count;
  if (!sarr_remove(&arr, idx, tmp, is_pop)) return VM_INT(0);
  ObjObject *o = vm_allocate_object_aot_wrapper(nullptr);
  if (o) o->obj.struct_tag = aot_struct_tag_of(a->type_name);  // kutulu struct (yukaridaki not)
  for (int f = 0; f < fc; f++) {
    const char *fn = (a->field_names && a->field_names[f]) ? a->field_names[f] : "_";
    vm_object_set_aot_wrapper(nullptr, o, const_cast<char *>(fn),
                              sarr_field_value(a, reinterpret_cast<const char *>(tmp), f));
  }
  return VM_OBJ((Obj *)o);
}
extern "C" VMValue aot_sarr_pop_boxed(VMValue arr) { return sarr_remove_boxed(arr, -1, true); }

// remove_at(dizi, i) — duz dizi icin de (dil kendiyle celismesin: struct
// dizisinde olup duz dizide olmayan bir yerlesik olmasin). Sira korunur,
// cikarilan eleman doner. Kutusuz depolama (`idata`, 32/64 bit) yerinde
// kaydirilir — diziyi kutuluya CEVIRMEZ.
extern "C" VMValue aot_array_remove_at(VMValue arr, VMValue index) {
  if (!IS_INT(index)) {
    aot_runtime_error(tulpar::i18n::tr_en(
        "Calisma Zamani Hatasi: remove_at indeksi int olmali",
        "Runtime Error: remove_at index must be an int"));
    return VM_INT(0);
  }
  const long long idx = AS_INT(index);
  const bool is_sarr = IS_STRUCT_ARRAY(arr);
  if (!is_sarr && !IS_ARRAY(arr)) {
    aot_runtime_error(tulpar::i18n::tr_en(
        "Calisma Zamani Hatasi: remove_at hedefi bir dizi degil",
        "Runtime Error: remove_at target is not an array"));
    return VM_INT(0);
  }
  const int count = is_sarr ? AS_STRUCT_ARRAY(arr)->count : AS_ARRAY(arr)->count;
  // Negatif indeks HATA — "sondan say" anlami yok; -1 sessizce "son" olmasin.
  if (idx < 0 || idx >= count) {
    char b[192];
    snprintf(b, sizeof b,
             tulpar::i18n::tr_en(
                 "Calisma Zamani Hatasi: remove_at indeksi sinir disinda: %lld (uzunluk %d)",
                 "Runtime Error: remove_at index out of bounds: %lld (length %d)"),
             idx, count);
    aot_runtime_error(b);
    return VM_INT(0);
  }
  if (is_sarr) return sarr_remove_boxed(arr, idx, false);
  ObjArray *a = AS_ARRAY(arr);
  if (kap_paylasimli((Obj *)a)) {
    VMValue v = VM_INT(0);
    if (!arr_cikar_paylasimli(a, idx, &v))
      aot_runtime_error(tulpar::i18n::tr_en("Calisma Zamani Hatasi: Dizi indeksi sinir disinda",
                                 "Runtime Error: Array index out of bounds"));
    return v;
  }
  const size_t tail = (size_t)(a->count - 1 - idx);
  if (a->idata) {
    if (a->elem_bits == 32) {
      int32_t *d = reinterpret_cast<int32_t *>(a->idata);
      VMValue out = VM_INT((long long)d[idx]);
      if (tail) memmove(d + idx, d + idx + 1, tail * sizeof(int32_t));
      a->count--;
      return out;
    }
    if (a->elem_bits == ARR_ELEM_F64) {
      double *d = reinterpret_cast<double *>(a->idata);
      VMValue out = VM_FLOAT(d[idx]);
      if (tail) memmove(d + idx, d + idx + 1, tail * sizeof(double));
      a->count--;
      return out;
    }
    // i64 ve dizgi isaretcisi (ARR_ELEM_STR; wasm32'de isaretci 4 bayt —
    // eleman boyu arr_unboxed_esz'den).
    VMValue out = arr_unboxed_get(a, idx);
    const size_t esz = arr_unboxed_esz(a);
    char *d = reinterpret_cast<char *>(a->idata);
    if (tail) memmove(d + idx * esz, d + (idx + 1) * esz, tail * esz);
    a->count--;
    return out;
  }
  VMValue *items = a->items_;
  VMValue out = items[idx];
  if (tail) memmove(items + idx, items + idx + 1, tail * sizeof(VMValue));
  a->count--;
  return out;
}

// Kutusuz struct'in YUVA bicimindeki metni (`Ad { a: 1, b: 2.5, c: true }`,
// tuple `(3, 1.5)`). `data` field_count adet 8 baytlik yuva (compact / f32 /
// i32 struct'i codegen once struct_native_to_slots ile yuvaya acar), `types`
// 0 int / 1 float / 2 bool. Alan metni repr_struct_field: tekil degerin
// kurali.
static void repr_struct_slots(ReprOut &o, const char *type_name, int field_count,
                              const char *const *names, const int *types,
                              const int64_t *data) {
  auto deger = [&](int f) -> VMValue {
    const int t = types ? types[f] : 0;
    if (t == 1) {
      double d;
      memcpy(&d, &data[f], sizeof d);
      return VM_FLOAT(d);
    }
    if (t == 2) return VM_BOOL(data[f] != 0);
    return VM_INT((long long)data[f]);
  };
  EnumUye u;
  if (names && field_count > 0 && enum_uye_bul(names[0], (long long)data[0], &u)) {
    repr_enum(o, type_name, u,
              [&](const char *y, size_t yn) {
                for (int f = 1; f < field_count; f++)
                  if (strlen(names[f]) == yn && memcmp(names[f], y, yn) == 0) return deger(f);
                return VM_INT(0);
              },
              [&](VMValue fv) { repr_struct_field(o, fv); });
    return;
  }
  repr_struct_open(o, type_name);
  for (int f = 0; f < field_count; f++) {
    repr_struct_field_head(o, type_name, f, names ? names[f] : nullptr);
    repr_struct_field(o, deger(f));
  }
  repr_struct_close(o, type_name);
}

// toString(<kutusuz struct>) (K198, 2026-09-27): print(<struct>) ile AYNI
// metin. Eskiden toString tipli struct'i genel kutulu yoldan geciriyordu:
// yerel "<object>", struct donduren cagri "0" (Eylul 22 ikilisinde
// "1e-323") — sessiz yanlis sonuc. `"..." + p`, t"{p}" ve sb_append(sb, p)
// de buraya iner (2026-10-02; once struct'i kutulayip `{"x": 1}` diye
// yaziyorlardi).
extern "C" VMValue aot_struct_format(const char *type_name, int field_count,
                                     const char *const *names, const int *types,
                                     const int64_t *data) {
  std::string s;
  {
    ReprOut o(&s);
    repr_struct_slots(o, type_name, field_count, names, types, data);
  }
  return VM_OBJ((Obj *)aot_allocate_string(s.c_str(), dizgi_boyu(s.size())));
}

// print(<kutusuz struct>) (2026-10-02): aot_struct_format'in AYNI metni,
// dogrudan stdout'a ve HEAP'E DOKUNMADAN (yigindaki tampon). Eskiden codegen
// alan basina bir printf uretiyordu — kendi bicimiyle (float `%g`, bool 0/1),
// yani toString / struct dizisi / tekil alan ile ayrisabilen ucuncu bir yol.
// Artik tek cagri, tek kural.
extern "C" void aot_struct_print(const char *type_name, int field_count,
                                 const char *const *names, const int *types,
                                 const int64_t *data) {
  ReprOut o(stdout);
  repr_struct_slots(o, type_name, field_count, names, types, data);
}

// P0.3 (2026-09-21): aot_struct_unpack_named'in ALAN TIPLI hali. `types[i]`
// 0 int, 1 float, 2 bool. Yuva 8 bayt: float alan icin double'in bit deseni
// dst[i]'ye memcpy ile girer (codegen alan tipini bildigi icin geri bitcast
// eder); VM_OBJECT'te alanin tipiyle uyusmayan bir deger duruyorsa (int
// alana float yazilmis ya da tersi) ham bit kopyasi degil DONUSUM yapilir —
// eski yardimci float'i hic tanimadigi icin float alan 0 okunuyordu.
// Eski `aot_struct_unpack_named` imzasiyla duruyor; codegen artik bunu
// cagiriyor.
extern "C" void aot_struct_unpack_typed(VMValue *vp, int field_count,
                                        const char *const *names,
                                        const int *types, long long *dst) {
  if (!dst || field_count <= 0) return;
  if (vp && IS_STRUCT(*vp)) {
    // Int-indeksli ObjStruct tipli bir alloca'dan bit-kopyayla dogdu:
    // yuvalar zaten alanin kendi bit deseni, konuma gore kopyala.
    ObjStruct *s = AS_STRUCT(*vp);
    int n = field_count < s->field_count ? field_count : s->field_count;
    for (int i = 0; i < n; i++) dst[i] = s->fields[i];
    for (int i = n; i < field_count; i++) dst[i] = 0;
    return;
  }
  if (vp && IS_OBJECT(*vp) && names) {
    ObjObject *o = AS_OBJECT(*vp);
    for (int i = 0; i < field_count; i++) {
      long long v = 0;
      const int t = types ? types[i] : 0;
      if (names[i]) {
        VMValue fv = vm_object_get(o, const_cast<char *>(names[i]));
        if (t == 1) {
          double d = 0.0;
          if (IS_FLOAT(fv)) d = AS_FLOAT(fv);
          else if (IS_INT(fv)) d = (double)AS_INT(fv);
          else if (IS_BOOL(fv)) d = AS_BOOL(fv) ? 1.0 : 0.0;
          memcpy(&v, &d, sizeof v);
        } else {
          if (IS_INT(fv)) v = AS_INT(fv);
          else if (IS_BOOL(fv)) v = AS_BOOL(fv) ? 1 : 0;
          else if (IS_FLOAT(fv)) {
            // fptosi'nin C'deki karsiligi tanimsiz davranisa dusmesin:
            // NaN -> 0, aralik disi -> uc deger (codegen'in kirpmasiyla ayni).
            double d = AS_FLOAT(fv);
            if (d != d) v = 0;
            else if (d >= 9223372036854775807.0) v = 9223372036854775807LL;
            else if (d <= -9223372036854775808.0) v = (-9223372036854775807LL - 1);
            else v = (long long)d;
          }
        }
      }
      dst[i] = v;
    }
    return;
  }
  for (int i = 0; i < field_count; i++) dst[i] = 0;
}

// Unpack a boxed struct into a native `{i64,...}` aggregate, resolving fields
// BY NAME when the source is a string-keyed VM_OBJECT — the representation a
// struct now takes once it enters a dynamically-typed array (see
// box_native_struct_as_object). This is what makes `Ent e = ents[i]` read the
// stored fields instead of zeros. Two source shapes are handled:
//   * int-indexed ObjStruct (still produced for a `match` subject) → copy by
//     position, exactly like aot_struct_unpack_to;
//   * key-value VM_OBJECT → look each declared field name up in the object.
// `names[i]` is the i-th field's name (declaration order == aggregate order);
// int/bool payloads land in dst[i] (bool as 0/1). Anything else → 0.
extern "C" void aot_struct_unpack_named(VMValue *vp, int field_count,
                                        const char *const *names,
                                        long long *dst) {
  if (!dst || field_count <= 0) return;
  if (vp && IS_STRUCT(*vp)) {
    ObjStruct *s = AS_STRUCT(*vp);
    int n = field_count < s->field_count ? field_count : s->field_count;
    for (int i = 0; i < n; i++) dst[i] = s->fields[i];
    for (int i = n; i < field_count; i++) dst[i] = 0;
    return;
  }
  if (vp && IS_OBJECT(*vp) && names) {
    ObjObject *o = AS_OBJECT(*vp);
    for (int i = 0; i < field_count; i++) {
      long long v = 0;
      if (names[i]) {
        VMValue fv = vm_object_get(o, const_cast<char *>(names[i]));
        if (IS_INT(fv)) v = AS_INT(fv);
        else if (IS_BOOL(fv)) v = AS_BOOL(fv) ? 1 : 0;
      }
      dst[i] = v;
    }
    return;
  }
  for (int i = 0; i < field_count; i++) dst[i] = 0;
}

// K133 (2026-09-28): `to_struct(json, "Ad")` — ACIK ve DENETIMLI donusum.
// Ortuk yol (`Nokta p = j;` -> aot_struct_unpack_typed) eksik ya da yanlis
// tipli alani SESSIZCE 0 yapar; to_struct ise yakalanabilir hata firlatir.
// Sonuc YENI bir nesne: yalniz bildirilen alanlar, alanin kendi tipinde
// (float alana gelen int -> float). Fazla alanlar yok sayilir (JSON'da
// olagan). Tip kodlari: 0 int, 1 float, 2 bool, 3 str, 4 dizi, 5 nesne
// (ic ice struct), 6 herhangi (json/var).
static const char *to_struct_kind_name(VMValue v) {
  if (IS_INT(v)) return "int";
  if (IS_FLOAT(v)) return "float";
  if (IS_BOOL(v)) return "bool";
  if (IS_VOID(v)) return "null";
  if (IS_STRING(v)) return "str";
  if (IS_ARRAY(v) || IS_STRUCT_ARRAY(v)) return "array";
  if (IS_OBJECT(v) || IS_STRUCT(v)) return "object";
  return "?";
}

[[noreturn]] static void to_struct_fail(const char *msg) {
  aot_throw(aot_string_from_cstr(msg));
  abort();   // aot_throw geri donmez (longjmp); derleyici icin
}

extern "C" VMValue aot_struct_from_json(VMValue *vp, const char *type_name, int field_count,
                                        const char *const *names, const int *types) {
  char msg[512];
  const char *tn = type_name ? type_name : "?";
  if (!vp || !IS_OBJECT(*vp)) {
    snprintf(msg, sizeof msg,
             "to_struct: '%s' icin bir json NESNESI bekleniyordu, %s geldi", tn,
             vp ? to_struct_kind_name(*vp) : "null");
    to_struct_fail(msg);
  }
  ObjObject *src = AS_OBJECT(*vp);
  ObjObject *out = vm_allocate_object_aot_wrapper(nullptr);
  for (int i = 0; i < field_count; i++) {
    const char *fname = names ? names[i] : nullptr;
    if (!fname) continue;
    VMValue fv = VM_VOID();
    bool found = false;
    for (int k = 0; k < yayin_oku(&src->count); k++) {
      if (strcmp(src->keys[k]->chars, fname) == 0) {
        fv = nesne_deger(src, k);
        found = true;
        break;
      }
    }
    if (!found || IS_VOID(fv)) {
      snprintf(msg, sizeof msg, "to_struct: '%s' alani '%s' eksik%s", tn, fname,
               found ? " (null)" : "");
      to_struct_fail(msg);
    }
    const int t = types ? types[i] : 6;
    bool ok = true;
    const char *want = "any";
    switch (t) {
    case 0: want = "int"; ok = IS_INT(fv); break;
    case 1:
      want = "float";
      ok = IS_FLOAT(fv) || IS_INT(fv);
      if (ok && IS_INT(fv)) fv = VM_FLOAT((double)AS_INT(fv));
      break;
    case 2: want = "bool"; ok = IS_BOOL(fv); break;
    case 3: want = "str"; ok = IS_STRING(fv); break;
    case 4: want = "array"; ok = IS_ARRAY(fv) || IS_STRUCT_ARRAY(fv); break;
    case 5: want = "object"; ok = IS_OBJECT(fv) || IS_STRUCT(fv); break;
    default: break;
    }
    if (!ok) {
      snprintf(msg, sizeof msg, "to_struct: '%s.%s' %s bekliyordu, %s geldi", tn, fname, want,
               to_struct_kind_name(fv));
      to_struct_fail(msg);
    }
    vm_object_set(nullptr, out, const_cast<char *>(fname), fv);
  }
  return VM_OBJ((Obj *)out);
}

// ============================================================================
// JSON Serialization - Optimized for Performance
// ============================================================================

// 20 kattan derin deger sessizce "<max_depth>" dizgisine donusuyordu
// (2026-12-29): simdi 512 kata kadar yazilir, fazlasi ve kendini iceren deger
// hatadir. Dongu sinavi yalniz derinde: siradan json bedel odemez, dongu ise
// derinlige zaten hemen iner.
static const int JS_EN_DERIN = 512, JS_YOL_BAS = 24;
typedef struct {
  char *data;
  size_t len;
  size_t cap;
  const char *hata;  // dolduysa yazim birakilir, cagiran firlatir
  const Obj *yol[JS_EN_DERIN + 1];  // acik kaplar (yalniz JS_YOL_BAS'tan derinde dolu)
} JSBuilder;

// Thread-local storage
#define TULPAR_TLS TULPAR_THREAD_LOCAL

// Pre-allocated buffer for small JSON (avoids malloc for simple cases)
static TULPAR_TLS char js_small_buffer[4096];
static TULPAR_TLS int js_small_buffer_in_use = 0;

static void js_init(JSBuilder *b) {
  b->hata = nullptr;
  // Use thread-local buffer if available (avoids malloc)
  if (!js_small_buffer_in_use) {
    js_small_buffer_in_use = 1;
    b->data = js_small_buffer;
    b->cap = sizeof(js_small_buffer);
    b->len = 0;
    b->data[0] = '\0';
  } else {
    b->cap = 1024;
    b->len = 0;
    b->data = static_cast<char*>(malloc(b->cap));
    if (b->data)
      b->data[0] = '\0';
  }
}

static void js_free(JSBuilder *b) {
  if (b->data == js_small_buffer) {
    js_small_buffer_in_use = 0;
  } else if (b->data) {
    free(b->data);
  }
  b->data = nullptr;
}

static TULPAR_NOINLINE void js_buyut(JSBuilder *b, size_t extra) {
  size_t new_cap = (b->cap + extra + 256) * 2;
  if (b->data == js_small_buffer) {
    // Migrate from small buffer to heap
    char *new_data = static_cast<char*>(malloc(new_cap));
    if (!new_data) { bellek_hatasi(new_cap); return; }
    memcpy(new_data, b->data, b->len + 1);
    b->data = new_data;
    b->cap = new_cap;
    js_small_buffer_in_use = 0;
  } else {
    char *yeni = static_cast<char *>(realloc(b->data, new_cap));
    if (!yeni) { free(b->data); b->data = nullptr; bellek_hatasi(new_cap); return; }
    b->data = yeni;
    b->cap = new_cap;
  }
}

// Ensure capacity - inline for speed
static inline __attribute__((always_inline)) void js_ensure(JSBuilder *b, size_t extra) {
  if (__builtin_expect(b->len + extra + 1 >= b->cap, 0)) js_buyut(b, extra);
}

// Append single character - ultra fast path
static inline void js_append_char(JSBuilder *b, char c) {
  js_ensure(b, 1);
  if (b->data) {
    b->data[b->len++] = c;
    b->data[b->len] = '\0';
  }
}

// Append known-length string - no strlen needed
static inline void js_append_n(JSBuilder *b, const char *str, size_t len) {
  js_ensure(b, len);
  if (b->data) {
    memcpy(b->data + b->len, str, len);
    b->len += len;
    b->data[b->len] = '\0';
  }
}

// Append nullptr-terminated string
static void js_append(JSBuilder *b, const char *str) {
  js_append_n(b, str, strlen(str));
}

// Quick check if string needs escaping (common case: no escaping needed)
static inline int js_needs_escape(const char *str, int len) {
  for (int i = 0; i < len; i++) {
    unsigned char c = (unsigned char)str[i];
    if (c < 32 || c == '"' || c == '\\')
      return 1;
  }
  return 0;
}

// Fast path for simple strings (no escaping needed)
static inline void js_append_simple_string(JSBuilder *b, const char *str,
                                           int len) {
  js_ensure(b, len + 2);
  if (b->data) {
    b->data[b->len++] = '"';
    memcpy(b->data + b->len, str, len);
    b->len += len;
    b->data[b->len++] = '"';
    b->data[b->len] = '\0';
  }
}

// Optimized string escaping - batch copy non-escape chars
static void js_escape_string(JSBuilder *b, const char *str, int len) {
  // Fast path: most strings don't need escaping (especially keys)
  if (!js_needs_escape(str, len)) {
    js_append_simple_string(b, str, len);
    return;
  }

  js_append_char(b, '"');

  // Fast path: find runs of non-escape characters
  int start = 0;
  for (int i = 0; i < len; i++) {
    unsigned char c = (unsigned char)str[i];
    const char *escape = nullptr;
    int escape_len = 0;

    // Check if char needs escaping
    switch (c) {
    case '"':
      escape = "\\\"";
      escape_len = 2;
      break;
    case '\\':
      escape = "\\\\";
      escape_len = 2;
      break;
    case '\b':
      escape = "\\b";
      escape_len = 2;
      break;
    case '\f':
      escape = "\\f";
      escape_len = 2;
      break;
    case '\n':
      escape = "\\n";
      escape_len = 2;
      break;
    case '\r':
      escape = "\\r";
      escape_len = 2;
      break;
    case '\t':
      escape = "\\t";
      escape_len = 2;
      break;
    default:
      if (c < 32) {
        // Flush pending chars first
        if (i > start) {
          js_append_n(b, str + start, i - start);
        }
        char hex[7];
        snprintf(hex, sizeof(hex), "\\u%04x", c);
        js_append_n(b, hex, 6);
        start = i + 1;
      }
      continue; // No escape needed for this char
    }

    // Flush pending non-escaped chars
    if (i > start) {
      js_append_n(b, str + start, i - start);
    }
    js_append_n(b, escape, escape_len);
    start = i + 1;
  }

  // Flush remaining chars
  if (len > start) {
    js_append_n(b, str + start, len - start);
  }

  js_append_char(b, '"');
}

// Fast integer to string conversion (faster than snprintf)
static inline int js_int_to_str(char *buf, long long val) {
  if (val == 0) {
    buf[0] = '0';
    buf[1] = '\0';
    return 1;
  }

  char tmp[24];
  int i = 0;
  int neg = 0;
  unsigned long long uval;

  if (val < 0) {
    neg = 1;
    uval = (unsigned long long)(-val);
  } else {
    uval = (unsigned long long)val;
  }

  while (uval > 0) {
    tmp[i++] = '0' + (uval % 10);
    uval /= 10;
  }

  int len = 0;
  if (neg)
    buf[len++] = '-';
  while (i > 0)
    buf[len++] = tmp[--i];
  buf[len] = '\0';
  return len;
}

static void js_serialize(JSBuilder *b, VMValue v, int depth);
// Enum degeri: `{"Daire":{"r":2}}`, yuksuz uye `"Nokta"` (serde'nin varsayilani).
extern "C++" {
template <typename Yuva>
static void js_enum(JSBuilder *b, EnumUye u, Yuva yuva, int depth) {
  const char *a, *y;
  size_t an, yn;
  bool ilk = true;
  const char *ad = u.ad;
  const size_t ad_n = u.ad_n;
  while (u.alan(&a, &an, &y, &yn)) {
    if (ilk) {
      js_append_char(b, '{');
      js_escape_string(b, ad, (int)ad_n);
      js_append_n(b, ":{", 2);
    } else {
      js_append_char(b, ',');
    }
    ilk = false;
    js_escape_string(b, a, (int)an);
    js_append_char(b, ':');
    js_serialize(b, yuva(y, yn), depth + 1);
  }
  if (ilk) js_escape_string(b, ad, (int)ad_n);
  else js_append_n(b, "}}", 2);
}
}

static bool __attribute__((noinline, cold)) js_derin(JSBuilder *b, const Obj *o, int depth) {
  if (b->hata) return false;
  if (!o || o->type == OBJ_STRING) return true;
  if (depth > JS_EN_DERIN)
    b->hata = tulpar::i18n::tr_en(
        "Calisma Zamani Hatasi: toJson: deger cok derin (512 kat)",
        "Runtime Error: toJson: value is nested too deeply (512 levels)");
  for (int i = JS_YOL_BAS; i < depth && !b->hata; i++)
    if (b->yol[i] == o)
      b->hata = tulpar::i18n::tr_en(
          "Calisma Zamani Hatasi: toJson: deger kendini iceriyor",
          "Runtime Error: toJson: value contains itself");
  if (b->hata) return false;
  b->yol[depth] = o;
  return true;
}

static void js_serialize(JSBuilder *b, VMValue v, int depth) {
  if (__builtin_expect(depth >= JS_YOL_BAS, 0) && IS_OBJ(v) && !js_derin(b, AS_OBJ(v), depth))
    return;

  if (IS_INT(v)) {
    char tmp[24];
    int len = js_int_to_str(tmp, AS_INT(v));
    js_append_n(b, tmp, len);
  } else if (IS_FLOAT(v)) {
    // JSON'da NaN / sonsuz YOK (RFC 8259 §6). print'in "nan" / "inf"i buraya
    // yazilirsa cikti JSON olmaktan cikar: fromJson(toJson(x)) duser, bir
    // tarayici JSON.parse'i reddeder. 2026-10-02'ye kadar tam bu oluyordu
    // (`[nan,inf]`). JS'nin JSON.stringify'i gibi null (Tuzaklar 7j).
    double d = AS_FLOAT(v);
    if (!__builtin_isfinite(d)) {
      js_append_n(b, "null", 4);
      return;
    }
    char tmp[64];
    int len = aot_format_float(tmp, sizeof(tmp), d);
    js_append_n(b, tmp, len);
  } else if (IS_BOOL(v)) {
    if (AS_BOOL(v)) {
      js_append_n(b, "true", 4);
    } else {
      js_append_n(b, "false", 5);
    }
  } else if (IS_STRING(v)) {
    ObjString *s = AS_STRING(v);
    js_escape_string(b, s->chars, s->length);
  } else if (IS_ARRAY(v)) {
    ObjArray *arr = AS_ARRAY(v);
    js_append_char(b, '[');
    for (int i = 0; i < yayin_oku(&arr->count); i++) {
      if (i > 0)
        js_append_char(b, ',');
      js_serialize(b, arr_get(arr, i), depth + 1);
    }
    js_append_char(b, ']');
  } else if (IS_OBJECT(v)) {
    ObjObject *obj = AS_OBJECT(v);
    EnumUye u;
    if (enum_nesne_uye(obj, &u)) {
      js_enum(b, u, [&](const char *y, size_t yn) { return enum_nesne_yuva(obj, y, yn); }, depth);
      return;
    }
    js_append_char(b, '{');
    for (int i = 0; i < yayin_oku(&obj->count); i++) {
      if (i > 0)
        js_append_char(b, ',');
      js_escape_string(b, obj->keys[i]->chars, obj->keys[i]->length);
      js_append_char(b, ':');
      js_serialize(b, nesne_deger(obj, i), depth + 1);
    }
    js_append_char(b, '}');
  } else if (IS_STRUCT_ARRAY(v)) {
    // P1.1: nesne dizisi olarak — alan adlari codegen tablosundan.
    ObjStructArray *a = AS_STRUCT_ARRAY(v);
    js_append_char(b, '[');
    for (int i = 0; i < a->count; i++) {
      if (i > 0) js_append_char(b, ',');
      const char *e = sarr_elem_at(a, i);
      EnumUye u;
      if (a->field_names && enum_uye_bul(a->field_names[0], AS_INT(sarr_field_value(a, e, 0)), &u)) {
        js_enum(b, u, [&](const char *y, size_t yn) { return sarr_ad_deger(a, e, y, yn); }, depth);
        continue;
      }
      js_append_char(b, '{');
      for (int f = 0; f < a->field_count; f++) {
        if (f > 0) js_append_char(b, ',');
        const char *fn = (a->field_names && a->field_names[f]) ? a->field_names[f] : "_";
        js_escape_string(b, fn, strlen(fn));
        js_append_char(b, ':');
        js_serialize(b, sarr_field_value(a, e, f), depth + 1);
      }
      js_append_char(b, '}');
    }
    js_append_char(b, ']');
  } else {
    js_append_n(b, "nullptr", 4);
  }
}

// ============================================================
// cJSON-based Fast JSON Serializer
// ============================================================

// Convert VMValue to cJSON object
static cJSON *vmvalue_to_cjson(VMValue v, int depth) {
  if (depth > 20)
    return cJSON_CreateString("<max_depth>");

  if (IS_INT(v)) {
    return cJSON_CreateNumber((double)AS_INT(v));
  } else if (IS_FLOAT(v)) {
    return cJSON_CreateNumber(AS_FLOAT(v));
  } else if (IS_BOOL(v)) {
    return cJSON_CreateBool(AS_BOOL(v));
  } else if (IS_STRING(v)) {
    ObjString *s = AS_STRING(v);
    return cJSON_CreateString(s->chars);
  } else if (IS_ARRAY(v)) {
    ObjArray *arr = AS_ARRAY(v);
    cJSON *json_arr = cJSON_CreateArray();
    for (int i = 0; i < yayin_oku(&arr->count); i++) {
      cJSON_AddItemToArray(json_arr,
                           vmvalue_to_cjson(arr_get(arr, i), depth + 1));
    }
    return json_arr;
  } else if (IS_OBJECT(v)) {
    ObjObject *obj = AS_OBJECT(v);
    cJSON *json_obj = cJSON_CreateObject();
    for (int i = 0; i < yayin_oku(&obj->count); i++) {
      cJSON_AddItemToObject(json_obj, obj->keys[i]->chars,
                            vmvalue_to_cjson(nesne_deger(obj, i), depth + 1));
    }
    return json_obj;
  }
  return cJSON_CreateNull();
}

// toJson using cJSON (faster than manual implementation)
VMValue aot_to_json_cjson(VMValue value) {
  cJSON *json = vmvalue_to_cjson(value, 0);
  if (!json)
    return VM_INT(0);

  // Use unformatted print for speed (no pretty printing)
  char *str = cJSON_PrintUnformatted(json);
  cJSON_Delete(json);

  if (!str)
    return VM_INT(0);

  int len = strlen(str);
  ObjString *res = aot_allocate_string(str, len);
  free(str); // cJSON allocates with malloc

  return VM_OBJ((Obj *)res);
}

// toJson(VMValue) -> VMValue (String)
// Uses our optimized JSBuilder implementation
VMValue aot_to_json(VMValue value) {
  JSBuilder b;
  js_init(&b);
  if (!b.data)
    return VM_INT(0); // Alloc failed

  js_serialize(&b, value, 0);

  if (__builtin_expect(b.hata != nullptr || b.len > (size_t)DIZGI_EN_COK, 0)) {
    js_free(&b);
    if (b.hata) aot_runtime_error(b.hata);
    else dizgi_boy_hatasi();
    return VM_INT(0);
  }
  ObjString *res = aot_allocate_string(b.data, (int)b.len);
  js_free(&b);
  return VM_OBJ((Obj *)res);
}

VMValue aot_to_json_ptr(VMValue *value_ptr) {
  if (!value_ptr)
    return VM_INT(0);
  return aot_to_json(*value_ptr);
}

// AOT Wrappers for Allocations
ObjArray *vm_allocate_array_aot_wrapper(void *vm) {
  if (vm)
    return vm_allocate_array(static_cast<VM *>(vm));
  ObjArray *arr = static_cast<ObjArray*>(havuz_al(sizeof(ObjArray)));
  arr->obj.type = OBJ_ARRAY;
  arr->idata = nullptr;
  arr->obj.arena_allocated = 0;
  arr->obj.ref_count = 1;
  arr->obj.is_moved = 0;
  arr->count = 0;
  arr->capacity = 0;
  arr->items_ = nullptr;
  region_track((Obj *)arr); // request-local literal → freed at arena_restore
  return arr;
}

ObjObject *vm_allocate_object_aot_wrapper(void *vm) {
  if (vm)
    return vm_allocate_object(static_cast<VM *>(vm));
  ObjObject *obj = static_cast<ObjObject*>(havuz_al(sizeof(ObjObject)));
  obj->obj.type = OBJ_OBJECT;
  obj->obj.arena_allocated = 0;
  obj->obj.struct_tag = 0;
  obj->obj.ref_count = 1;
  obj->obj.is_moved = 0;
  obj->count = 0;
  obj->capacity = 0;
  obj->keys = nullptr;
  obj->values = nullptr;
  obj->index = nullptr;
  region_track((Obj *)obj); // request-local literal → freed at arena_restore
  return obj;
}

// ---- KUTULU STRUCT ETIKETI (2026-10-02) -------------------------------------
// Kutulanan struct (dinamik dizideki `[p]`, `str` alanli struct) bir json
// nesnesine (OBJ_OBJECT, alan adlari anahtar) donusuyor ve tip adi orada
// kayboluyordu: `print([p])` `[{"x": 1}]` basiyordu, `print(p)` ise
// `P { x: 1 }`. Ad, Obj basligindaki kullanilmayan dolgu baytina
// (`Obj::struct_tag`) 1..255 kimligi olarak yaziliyor — nesne basina 0 bayt.
// Alternatif ObjObject'e `const char *type_name` eklemekti: her json
// nesnesine +8 B (40 -> 48), #449/#454'un baslik kazanimini geri alirdi.
//
// Tablo yalniz BUYUR (bir struct adi bir kez kaydolur, kimligi sabit). Okuma
// kilitsiz (sayac acquire ile; kayit yuvayi yazip SONRA sayaci artirir),
// yazma kilitli. Ayni ad farkli isaretciyle gelirse (baska modul sabiti)
// strcmp ile ayni kimlige baglanir. 255'ten fazla struct tipi kutulanirsa
// fazlasi 0 alir: o nesneler eski bicimde (json gibi) yazilir — ad kaybolur,
// deger kaybolmaz.
static const char *g_struct_tag_names[256];
static std::atomic<int> g_struct_tag_count{0};
static std::mutex g_struct_tag_mu;

extern "C" uint8_t aot_struct_tag_of(const char *type_name) {
  if (!type_name || !*type_name) return 0;
  int n = g_struct_tag_count.load(std::memory_order_acquire);
  // Hizli yol: codegen her struct adi icin TEK modul sabiti kullanir, yani
  // isaretci esitligi neredeyse her zaman tutar.
  for (int i = 1; i <= n; i++)
    if (g_struct_tag_names[i] == type_name) return (uint8_t)i;
  for (int i = 1; i <= n; i++)
    if (strcmp(g_struct_tag_names[i], type_name) == 0) return (uint8_t)i;
  std::lock_guard<std::mutex> guard(g_struct_tag_mu);
  n = g_struct_tag_count.load(std::memory_order_relaxed);
  for (int i = 1; i <= n; i++)
    if (strcmp(g_struct_tag_names[i], type_name) == 0) return (uint8_t)i;
  if (n >= 255) return 0;
  g_struct_tag_names[n + 1] = type_name;
  g_struct_tag_count.store(n + 1, std::memory_order_release);
  return (uint8_t)(n + 1);
}

extern "C" const char *aot_struct_tag_name(uint8_t tag) {
  if (tag == 0 || (int)tag > g_struct_tag_count.load(std::memory_order_acquire))
    return nullptr;
  return g_struct_tag_names[tag];
}

// Kutulu struct nesnesi: vm_allocate_object_aot_wrapper + ad etiketi. Codegen
// (box_native_struct_as_object) bos nesne yerine bunu cagirir.
extern "C" ObjObject *aot_struct_obj_new(const char *type_name) {
  ObjObject *obj = vm_allocate_object_aot_wrapper(nullptr);
  if (obj) obj->obj.struct_tag = aot_struct_tag_of(type_name);
  return obj;
}

// Var olan bir nesneye ad etiketi (str alanli struct'in literali tipli bir
// yuvaya yazilinca). Nesne degilse dokunmaz.
extern "C" void aot_struct_obj_tag(VMValue *vp, const char *type_name) {
  if (!vp || !IS_OBJECT(*vp)) return;
  AS_OBJ(*vp)->struct_tag = aot_struct_tag_of(type_name);
}

void vm_array_push_aot_wrapper(void *vm, ObjArray *array, VMValue value) {
  if (vm) {
    // Since we don't have vm_array_push_wrapper symbol available (it's
    // vm_array_push) We call vm_array_push. Assuming vm_array_push is available
    // (linked from vm.c).
    vm_array_push(static_cast<VM *>(vm), array, value);
    return;
  }
  // Kapanis ORTAMI da buradan kuruluyor ve codegen yuvalarini kutulu okuyor:
  // yuva 0 her zaman ust ortam (nesne), yani depo hep kutulu baslar.
  arr_ekle(array, value);
}

void vm_array_push_aot_ptr_wrapper(void *vm, ObjArray *array,
                                   VMValue *value_ptr) {
  if (!value_ptr)
    return;
  vm_array_push_aot_wrapper(vm, array, *value_ptr);
}

void vm_object_set_aot_wrapper(void *vm, ObjObject *obj, char *key,
                               VMValue value) {
  if (vm) {
    vm_object_set(static_cast<VM *>(vm), obj, key, value);
    return;
  }
  // AOT Logic
  if (obj->count >= obj->capacity) {
    int old_capacity = obj->capacity;
    const int new_cap = kap_ikile(old_capacity);
    if (obj->obj.arena_allocated) {
      ObjString **new_keys = (ObjString **)kap_tamponu_al((Obj *)obj, sizeof(ObjString *) * (size_t)new_cap);
      VMValue *new_values = (VMValue *)kap_tamponu_al((Obj *)obj, sizeof(VMValue) * (size_t)new_cap);
      if (!new_keys || !new_values) { nesne_bellek_hatasi(); return; }
      if (old_capacity > 0) {
        memcpy(new_keys, obj->keys, sizeof(ObjString *) * obj->count);
        memcpy(new_values, obj->values, sizeof(VMValue) * obj->count);
      }
      obj->keys = new_keys;
      obj->values = new_values;
    } else if (nesne_kalipli(obj)) {
      if (!nesne_kaliptan_cik(obj, new_cap)) return;
    } else if (!obj_tamponu_buyut(obj, new_cap)) {
      return;
    }
    obj->capacity = new_cap;
  }

  // Create string object for key.
  // aot_allocate_string copies the chars.
  obj->keys[obj->count] = aot_allocate_string(key, strlen(key));
  obj->values[obj->count] = value;
  obj->count++;
  obj_index_note(obj);
}

void vm_object_set_aot_ptr_wrapper(void *vm, ObjObject *obj, char *key,
                                   VMValue *value_ptr) {
  if (!value_ptr)
    return;
  vm_object_set_aot_wrapper(vm, obj, key, *value_ptr);
}

// ---------------------------------------------------------------------------
// mem_stats() -> json — bellek sizintisini RSS grafiginden degil programdan
// gorunur kilar (RFC C4, 2026-11-26; Bellek Sozlesmesi D1/D2/D6). Alanlar
// (arena/bolge/checkpoint/sayaclar BU IPLIGIN; heap_in_use surec geneli):
//   arena_used        arenada su an kullanimdaki bayt (geri sarma dusurur)
//   arena_reserved    arenanin ayirdigi bloklarin toplami — isletim sistemine
//                     HIC geri verilmez (D6), tepe RSS'i bu tutar
//   arena_blocks      blok sayisi (1 MB'lik, buyuk istekte daha buyuk)
//   region_objects    bolgede izlenen gecici obje/dizi (sonraki geri sarmada
//                     serbest kalir)
//   checkpoint_depth  acik arena_save sayisi (sinir checkpoint_max = 32)
//   untracked_objects checkpoint ACIK DEGILKEN kurulan obje/dizi basliklari
//                     (kalici; checkpoint'siz dongude tirmanir — D2)
//   persist_bytes     persist() / yazma bariyerinin kaliciya kopyaladigi bayt
//                     (hic serbest kalmaz; kare basina yeniden atanan global
//                     tirmandirir — D1)
//   heap_in_use       ayiricinin kullanimdaki bayti (glibc >= 2.33 mallinfo2,
//                     macOS malloc_zone_statistics, Android/web mallinfo);
//                     bilinmiyorsa -1 (Windows, musl)
// Sayaclar cagridan ONCEKI durumu verir: donen nesnenin kendi ayirmasi o
// cagriya dahil degil (checkpoint disinda cagrilirsa sonraki cagrilarda 1
// untracked olarak gorunur). Donen nesne siradan bir json: checkpoint icinde
// cagrildiysa GECICI — drop'tan sonra okumak sarkan isaretci (Kural 2.1);
// sayilari drop'tan once int'e al.
static long long mem_heap_in_use(void) {
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33))
  // Zayif: 2.33'ten eski glibc'ye baglanan program link'te dusmesin.
  if (&mallinfo2 != nullptr) {
    struct mallinfo2 m = mallinfo2();
    return (long long)(m.uordblks + m.hblkhd);
  }
  return -1;
#elif defined(__APPLE__)
  malloc_statistics_t st;
  malloc_zone_statistics(nullptr, &st);
  return (long long)st.size_in_use;
#elif defined(__ANDROID__) || defined(__EMSCRIPTEN__)
  struct mallinfo m = mallinfo();
  return (long long)m.uordblks;
#else
  return -1;
#endif
}

VMValue aot_mem_stats_ptr(void) {
  long long used = 0, reserved = 0, blocks = 0;
  if (g_aot_string_arena) {
    for (AOTArenaBlock *b = g_aot_string_arena->head; b; b = b->next) {
      used += (long long)b->used;
      reserved += (long long)b->size;
      blocks++;
    }
  }
  const long long region = (long long)g_region.size();
  const long long depth = (long long)g_arena_checkpoint_top;
  const long long untracked = (long long)g_mem_untracked;
  const long long pbytes = (long long)g_mem_persist_bytes;
  const long long heap = mem_heap_in_use();

  ObjObject *o = vm_allocate_object_aot_wrapper(nullptr);
  struct { const char *k; long long v; } rows[] = {
      {"arena_used", used},          {"arena_reserved", reserved},
      {"arena_blocks", blocks},      {"region_objects", region},
      {"checkpoint_depth", depth},   {"checkpoint_max", AOT_ARENA_CHECKPOINT_MAX},
      {"untracked_objects", untracked}, {"persist_bytes", pbytes},
      {"heap_in_use", heap},         {"promoted_promises", (long long)g_mem_promise_promoted},
  };
  for (auto &r : rows)
    vm_object_set_aot_wrapper(nullptr, o, const_cast<char *>(r.k), VM_INT(r.v));
  return VM_OBJ((Obj *)o);
}

// --- AOT Builtin Logic for Input and Strings ---

// AOT Builtin: now_iso8601() -> str
//
// Returns the current UTC time as a 20-byte ISO 8601 string
// `YYYY-MM-DDTHH:MM:SSZ`. Common API need (request timestamps, log
// lines) and trivial to do in C without dragging in user-space
// strftime calls every request.
VMValue aot_now_iso8601(void) {
  time_t t = time(nullptr);
#if defined(_WIN32)
  struct tm tm;
  gmtime_s(&tm, &t);
  struct tm *tmp = &tm;
#else
  struct tm tmbuf;
  struct tm *tmp = gmtime_r(&t, &tmbuf);
#endif
  char buf[24];
  if (!tmp) {
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  }
  int n = (int)strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", tmp);
  return VM_OBJ((Obj *)aot_allocate_string(buf, n));
}

// ---------------------------------------------------------------------------
// Regex builtins (ECMAScript syntax, std::regex).
//
// Surface:
//   regex_match(pattern, str)   -> 1 if full-string match else 0
//   regex_search(pattern, str)  -> 1 if substring match else 0
//   regex_capture(pattern, str) -> array of capture groups
//                                  ([] when no match; [whole, g1, g2, ...] otherwise)
//   regex_replace(pattern, str, replacement) -> new string with all matches
//                                  replaced (replacement supports `$1` etc.)
//
// Patterns are compiled per-call. A compiled-regex cache is on the
// roadmap; benchmark first.
// ---------------------------------------------------------------------------

namespace {
// Helper: compile or return null on failure (so callers can early-out
// without exceptions reaching Tulpar).
std::regex *try_compile_regex(const char *pattern) {
    try {
        return new std::regex(pattern, std::regex::ECMAScript);
    } catch (...) {
        return nullptr;
    }
}
}  // namespace

VMValue aot_regex_match(VMValue patVal, VMValue strVal) {
    if (!IS_STRING(patVal) || !IS_STRING(strVal)) return VM_INT(0);
    std::regex *re = try_compile_regex(AS_STRING(patVal)->chars);
    if (!re) return VM_INT(0);
    bool ok;
    try {
        ok = std::regex_match(AS_STRING(strVal)->chars, *re);
    } catch (...) {
        ok = false;
    }
    delete re;
    return VM_INT(ok ? 1 : 0);
}

VMValue aot_regex_search(VMValue patVal, VMValue strVal) {
    if (!IS_STRING(patVal) || !IS_STRING(strVal)) return VM_INT(0);
    std::regex *re = try_compile_regex(AS_STRING(patVal)->chars);
    if (!re) return VM_INT(0);
    bool ok;
    try {
        ok = std::regex_search(AS_STRING(strVal)->chars, *re);
    } catch (...) {
        ok = false;
    }
    delete re;
    return VM_INT(ok ? 1 : 0);
}

VMValue aot_regex_capture(VMValue patVal, VMValue strVal) {
    // Empty array on failure / no-match.
    auto empty = []() -> VMValue {
        ObjArray *a = (ObjArray *)aot_arena_alloc(sizeof(ObjArray));
        a->obj.type = OBJ_ARRAY;
        a->idata = nullptr;
        a->obj.arena_allocated = 1;
        a->obj.ref_count = 1;
        a->obj.is_moved = 0;
        a->capacity = 0;
        a->count = 0;
        a->items_ = nullptr;
        return VM_OBJ((Obj *)a);
    };
    if (!IS_STRING(patVal) || !IS_STRING(strVal)) return empty();
    std::regex *re = try_compile_regex(AS_STRING(patVal)->chars);
    if (!re) return empty();
    std::cmatch m;
    bool ok = false;
    try {
        ok = std::regex_search(AS_STRING(strVal)->chars, m, *re);
    } catch (...) {
        ok = false;
    }
    delete re;
    if (!ok) return empty();
    int n = (int)m.size();
    ObjArray *a = (ObjArray *)aot_arena_alloc(sizeof(ObjArray));
    a->obj.type = OBJ_ARRAY;
    a->idata = nullptr;
    a->obj.arena_allocated = 1;
    a->obj.ref_count = 1;
    a->obj.is_moved = 0;
    a->capacity = n;
    a->count = n;
    a->items_ = (VMValue *)aot_arena_alloc(sizeof(VMValue) * n);
    for (int i = 0; i < n; i++) {
        std::string s = m[i].str();
        arr_items(a)[i] = VM_OBJ((Obj *)aot_allocate_string(s.data(), dizgi_boyu(s.size())));
    }
    return VM_OBJ((Obj *)a);
}

VMValue aot_regex_replace(VMValue patVal, VMValue strVal, VMValue replVal) {
    if (!IS_STRING(patVal) || !IS_STRING(strVal) || !IS_STRING(replVal)) {
        return strVal;  // pass through on bad args
    }
    std::regex *re = try_compile_regex(AS_STRING(patVal)->chars);
    if (!re) return strVal;
    std::string out;
    try {
        out = std::regex_replace(std::string(AS_STRING(strVal)->chars,
                                              AS_STRING(strVal)->length),
                                  *re, AS_STRING(replVal)->chars);
    } catch (...) {
        delete re;
        return strVal;
    }
    delete re;
    return VM_OBJ((Obj *)aot_allocate_string(out.data(), dizgi_boyu(out.size())));
}

// AOT Builtin: parse_iso8601(str) -> int (unix seconds, -1 on failure)
//
// Accepts the canonical `YYYY-MM-DDTHH:MM:SSZ` Z-form that
// `now_iso8601` / `format_iso8601` produce, plus the lenient
// `YYYY-MM-DD HH:MM:SS` (space separator, no Z) for SQLite-shaped
// timestamps. No timezone offsets, no fractional seconds — those are
// rare in API payloads and would balloon the parser.
VMValue aot_parse_iso8601(VMValue strVal) {
  if (!IS_STRING(strVal)) return VM_INT(-1);
  ObjString *s = AS_STRING(strVal);
  const char *c = s->chars;
  int len = s->length;
  if (len < 19) return VM_INT(-1);

  auto digit = [](char ch) -> int {
    return (ch >= '0' && ch <= '9') ? (ch - '0') : -1;
  };
  auto two = [&](int off) -> int {
    int a = digit(c[off]);
    int b = digit(c[off + 1]);
    if (a < 0 || b < 0) return -1;
    return a * 10 + b;
  };
  auto four = [&](int off) -> int {
    int a = digit(c[off]);
    int b = digit(c[off + 1]);
    int d = digit(c[off + 2]);
    int e = digit(c[off + 3]);
    if (a < 0 || b < 0 || d < 0 || e < 0) return -1;
    return a * 1000 + b * 100 + d * 10 + e;
  };

  int year = four(0);
  if (year < 0 || c[4] != '-') return VM_INT(-1);
  int month = two(5);
  if (month < 1 || month > 12 || c[7] != '-') return VM_INT(-1);
  int day = two(8);
  if (day < 1 || day > 31 || (c[10] != 'T' && c[10] != ' ')) return VM_INT(-1);
  int hour = two(11);
  if (hour < 0 || hour > 23 || c[13] != ':') return VM_INT(-1);
  int min = two(14);
  if (min < 0 || min > 59 || c[16] != ':') return VM_INT(-1);
  int sec = two(17);
  if (sec < 0 || sec > 60) return VM_INT(-1);

  // Reject days the month doesn't have (Feb 30, Apr 31, Feb 29 outside a
  // leap year). Without this the days-from-civil formula below silently
  // normalises them into the next month — "2026-02-30" parsed as Mar 2,
  // which is a data-corruption trap for a parser that returns -1 for every
  // other malformed input.
  static const int mdays[12] = {31, 28, 31, 30, 31, 30,
                                31, 31, 30, 31, 30, 31};
  int dim = mdays[month - 1];
  if (month == 2 &&
      (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0)))
    dim = 29;
  if (day > dim) return VM_INT(-1);

  // Convert to UTC unix seconds without depending on `timegm` (not on
  // Windows' standard CRT) — formula adapted from POSIX/Howard Hinnant's
  // days-from-civil. Handles 1970..9999 safely.
  int y = (month <= 2) ? year - 1 : year;
  int era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153u * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  long long days = (long long)era * 146097 + (long long)doe - 719468;
  long long secs = days * 86400 + (long long)hour * 3600 +
                   (long long)min * 60 + sec;
  return VM_INT(secs);
}

// ---------------------------------------------------------------------------
// File glob: `file_glob(pattern) -> array<str>`
//
// Shell-style: `*` matches any run of chars (no `/`), `?` matches one
// char (no `/`), everything else is literal. Returns an alphabetised
// list of matching paths under the pattern's directory part. Used by
// scripts that want to enumerate `.tpr` files, log files etc.
// ---------------------------------------------------------------------------

namespace {

bool glob_match_segment(const char *pat, int plen, const char *str, int slen) {
    // Two-pointer regex-lite for `*` `?`. Recursive on `*`.
    int pi = 0, si = 0, star = -1, sstar = 0;
    while (si < slen) {
        if (pi < plen && (pat[pi] == str[si] || pat[pi] == '?')) {
            pi++; si++;
        } else if (pi < plen && pat[pi] == '*') {
            star = pi++;
            sstar = si;
        } else if (star != -1) {
            pi = star + 1;
            si = ++sstar;
        } else {
            return false;
        }
    }
    while (pi < plen && pat[pi] == '*') pi++;
    return pi == plen;
}

}  // namespace

VMValue aot_file_glob(VMValue patVal) {
    auto empty = []() -> VMValue {
        ObjArray *a = (ObjArray *)aot_arena_alloc(sizeof(ObjArray));
        a->obj.type = OBJ_ARRAY;
        a->idata = nullptr;
        a->obj.arena_allocated = 1;
        a->obj.ref_count = 1;
        a->obj.is_moved = 0;
        a->capacity = 0;
        a->count = 0;
        a->items_ = nullptr;
        return VM_OBJ((Obj *)a);
    };
    if (!IS_STRING(patVal)) return empty();
    const char *pattern = AS_STRING(patVal)->chars;

    // Split into directory + filename pattern (last `/` or `\`).
    std::string dir = ".";
    std::string fpat = pattern;
    size_t slash = fpat.find_last_of("/\\");
    if (slash != std::string::npos) {
        dir = fpat.substr(0, slash);
        if (dir.empty()) dir = "/";
        fpat = fpat.substr(slash + 1);
    }

    std::vector<std::string> matches;
#if defined(_WIN32)
    // Use FindFirstFile via std::filesystem — portable and avoids
    // dragging Win32 API surface into the file.
    try {
        for (const auto &entry : std::filesystem::directory_iterator(dir)) {
            std::string name = entry.path().filename().string();
            if (glob_match_segment(fpat.data(), (int)fpat.size(),
                                    name.data(), (int)name.size())) {
                matches.push_back(entry.path().string());
            }
        }
    } catch (...) { /* missing dir -> empty match */ }
#else
    try {
        for (const auto &entry : std::filesystem::directory_iterator(dir)) {
            std::string name = entry.path().filename().string();
            if (glob_match_segment(fpat.data(), (int)fpat.size(),
                                    name.data(), (int)name.size())) {
                matches.push_back(entry.path().string());
            }
        }
    } catch (...) {}
#endif
    std::sort(matches.begin(), matches.end());

    ObjArray *a = (ObjArray *)aot_arena_alloc(sizeof(ObjArray));
    a->obj.type = OBJ_ARRAY;
    a->idata = nullptr;
    a->obj.arena_allocated = 1;
    a->obj.ref_count = 1;
    a->obj.is_moved = 0;
    int n = (int)matches.size();
    a->capacity = n;
    a->count = n;
    a->items_ = n ? (VMValue *)aot_arena_alloc(sizeof(VMValue) * n) : nullptr;
    for (int i = 0; i < n; i++) {
        arr_items(a)[i] = VM_OBJ(
            (Obj *)aot_allocate_string(matches[i].data(), dizgi_boyu(matches[i].size())));
    }
    return VM_OBJ((Obj *)a);
}

// ---------------------------------------------------------------------------
// CSV: `csv_parse(str) -> array<array<str>>`, `csv_emit(rows) -> str`
//
// RFC 4180 minimal: comma delimiter, `\r\n` row separator on emit
// (parse accepts `\n` too), `"…"` quoted fields with `""` escaping a
// literal quote. No type inference (everything stays a string) — call
// sites can `toInt` / `toFloat` if they need numeric values.
// ---------------------------------------------------------------------------

VMValue aot_csv_parse(VMValue strVal) {
    auto empty = []() -> VMValue {
        ObjArray *a = (ObjArray *)aot_arena_alloc(sizeof(ObjArray));
        a->obj.type = OBJ_ARRAY;
        a->idata = nullptr;
        a->obj.arena_allocated = 1;
        a->obj.ref_count = 1;
        a->obj.is_moved = 0;
        a->capacity = 0;
        a->count = 0;
        a->items_ = nullptr;
        return VM_OBJ((Obj *)a);
    };
    if (!IS_STRING(strVal)) return empty();
    const char *s = AS_STRING(strVal)->chars;
    int len = AS_STRING(strVal)->length;

    std::vector<std::vector<std::string>> rows;
    std::vector<std::string> cur_row;
    std::string cur_field;
    bool in_quote = false;
    bool field_started = false;

    auto flush_field = [&]() {
        cur_row.push_back(std::move(cur_field));
        cur_field.clear();
        field_started = false;
    };
    auto flush_row = [&]() {
        flush_field();
        rows.push_back(std::move(cur_row));
        cur_row.clear();
    };

    for (int i = 0; i < len; i++) {
        char c = s[i];
        if (in_quote) {
            if (c == '"') {
                if (i + 1 < len && s[i + 1] == '"') {
                    cur_field.push_back('"');
                    i++;
                } else {
                    in_quote = false;
                }
            } else {
                cur_field.push_back(c);
            }
            continue;
        }
        if (c == '"' && !field_started) {
            in_quote = true;
            field_started = true;
            continue;
        }
        if (c == ',') { flush_field(); continue; }
        if (c == '\r') continue;  // tolerate stray CR
        if (c == '\n') { flush_row(); continue; }
        field_started = true;
        cur_field.push_back(c);
    }
    if (!cur_field.empty() || !cur_row.empty()) flush_row();

    int rn = (int)rows.size();
    ObjArray *outer = (ObjArray *)aot_arena_alloc(sizeof(ObjArray));
    outer->obj.type = OBJ_ARRAY;
    outer->idata = nullptr;
    outer->obj.arena_allocated = 1;
    outer->obj.ref_count = 1;
    outer->obj.is_moved = 0;
    outer->capacity = rn;
    outer->count = rn;
    outer->items_ = rn ? (VMValue *)aot_arena_alloc(sizeof(VMValue) * rn) : nullptr;
    for (int r = 0; r < rn; r++) {
        int cn = (int)rows[r].size();
        ObjArray *inner = (ObjArray *)aot_arena_alloc(sizeof(ObjArray));
        inner->obj.type = OBJ_ARRAY;
        inner->idata = nullptr;
        inner->obj.arena_allocated = 1;
        inner->obj.ref_count = 1;
        inner->obj.is_moved = 0;
        inner->capacity = cn;
        inner->count = cn;
        inner->items_ = cn ? (VMValue *)aot_arena_alloc(sizeof(VMValue) * cn) : nullptr;
        for (int c = 0; c < cn; c++) {
            arr_items(inner)[c] = VM_OBJ(
                (Obj *)aot_allocate_string(rows[r][c].data(), dizgi_boyu(rows[r][c].size())));
        }
        arr_items(outer)[r] = VM_OBJ((Obj *)inner);
    }
    return VM_OBJ((Obj *)outer);
}

VMValue aot_csv_emit(VMValue rowsVal) {
    if (!IS_ARRAY(rowsVal)) return VM_OBJ((Obj *)aot_allocate_string("", 0));
    ObjArray *rows = (ObjArray *)AS_OBJECT(rowsVal);
    std::string out;
    out.reserve(rows->count * 32);

    auto needs_quote = [](const char *s, int n) {
        for (int i = 0; i < n; i++) {
            char c = s[i];
            if (c == ',' || c == '"' || c == '\n' || c == '\r') return true;
        }
        return false;
    };

    for (int r = 0; r < rows->count; r++) {
        VMValue rv = arr_get(rows, r);
        if (!IS_ARRAY(rv)) continue;
        ObjArray *row = (ObjArray *)AS_OBJECT(rv);
        for (int c = 0; c < row->count; c++) {
            if (c > 0) out.push_back(',');
            VMValue fv = arr_get(row, c);
            if (!IS_STRING(fv)) continue;
            ObjString *fs = AS_STRING(fv);
            if (needs_quote(fs->chars, fs->length)) {
                out.push_back('"');
                for (int k = 0; k < fs->length; k++) {
                    if (fs->chars[k] == '"') out.push_back('"');
                    out.push_back(fs->chars[k]);
                }
                out.push_back('"');
            } else {
                out.append(fs->chars, fs->length);
            }
        }
        out.append("\r\n");
    }
    return VM_OBJ((Obj *)aot_allocate_string(out.data(), dizgi_boyu(out.size())));
}

// AOT Builtin: keys(obj) -> array<str>
//
// Returns the keys of a JSON-like object in their original insertion
// order. The returned array shares no string objects with the original
// (each key is re-allocated in the arena), so the caller may keep the
// result around even after the source object is mutated.
// AOT Builtin: args() -> str[]  (komut satırı argümanları)
//
// Üretilen `main` artık (argc, argv) alıyor ve girişte bunları buraya
// veriyor. Dilde argv erişimi HİÇ yoktu: Tulpar ile yazılmış bir CLI aracı
// (editör dahil) hangi dosyayla açıldığını öğrenemiyordu.
//
// args()[0] programın kendi yolu — C'nin argv sözleşmesiyle aynı, çünkü
// başka bir sözleşme uydurmak "neden kaydı?" sorusunu doğurur.
static int aot_g_argc = 0;
static char **aot_g_argv = nullptr;

#if defined(TULPAR_RUNTIME_ONLY) && defined(__MINGW32__)
// UTF-8 manifesti (cmake/windows/utf8.manifest) arsivde ayri bir nesnede; bu
// basvuru onu her programa cektirir. Olmazsa argv ve env() sistemin ANSI
// sayfasindan gelir, Tulpar dizgileri ise UTF-8 (Tuzaklar 7af).
extern "C" const char tulpar_utf8_manifest[];
extern "C" const void *const volatile tulpar_utf8_manifest_kok = tulpar_utf8_manifest;
#endif

extern "C" void aot_set_args(int argc, char **argv) {
  aot_g_argc = argc;
  aot_g_argv = argv;
}

extern "C" VMValue aot_args(void) {
  int n = aot_g_argc > 0 ? aot_g_argc : 0;
  ObjArray *a = (ObjArray *)aot_arena_alloc(sizeof(ObjArray));
  a->obj.type = OBJ_ARRAY;
  a->idata = nullptr;
  a->obj.arena_allocated = 1;
  a->obj.ref_count = 1;
  a->obj.is_moved = 0;
  a->capacity = n;
  a->count = n;
  a->items_ = n ? (VMValue *)aot_arena_alloc(sizeof(VMValue) * n) : nullptr;
  for (int i = 0; i < n; i++) {
    const char *sv = (aot_g_argv && aot_g_argv[i]) ? aot_g_argv[i] : "";
    arr_items(a)[i] = VM_OBJ((Obj *)aot_allocate_string(sv, (int)strlen(sv)));
  }
  return VM_OBJ((Obj *)a);
}

// values(obj) -> array. `keys`in ikizi. İkisi AYNI sırayı veriyor (ObjObject
// ekleme sırasını koruyor), yani `keys(o)[i]` ile `values(o)[i]` eşleşiyor —
// bu olmasaydı ikisini birlikte gezmek mümkün olmazdı.
//
// Tabloda VARDI ama codegen'de yoktu: çağıran "'values' adında bir fonksiyon
// bulunamadı" alıyordu. Kırık vaat, imzasızlıktan kötü.
VMValue aot_values(VMValue objVal) {
    ObjArray *a = (ObjArray *)aot_arena_alloc(sizeof(ObjArray));
    a->obj.type = OBJ_ARRAY;
    a->idata = nullptr;
    a->obj.arena_allocated = 1;
    a->obj.ref_count = 1;
    a->obj.is_moved = 0;
    if (!IS_OBJECT(objVal)) {
        a->capacity = 0;
        a->count = 0;
        a->items_ = nullptr;
        return VM_OBJ((Obj *)a);
    }
    ObjObject *o = (ObjObject *)AS_OBJECT(objVal);
    int n = yayin_oku(&o->count);
    a->capacity = n;
    a->count = n;
    a->items_ = n ? (VMValue *)aot_arena_alloc(sizeof(VMValue) * n) : nullptr;
    for (int i = 0; i < n; i++) {
        arr_items(a)[i] = nesne_deger(o, i);
    }
    return VM_OBJ((Obj *)a);
}

// toBool(v) -> bool. toInt/toFloat/toString ailesinin eksik üyesiydi.
// Doğruluk kuralı dilin geri kalanıyla AYNI (`if` koşulunun kullandığı
// truthiness): 0 / 0.0 / "" / false yanlış, gerisi doğru. Ayrı bir kural
// uydurmak `toBool(x)` ile `if (x)` arasında sessiz bir ayrışma yaratırdı.
VMValue aot_to_bool(VMValue v) {
    switch (v.type) {
    case VM_VAL_BOOL: return VM_BOOL(AS_BOOL(v));
    case VM_VAL_INT: return VM_BOOL(AS_INT(v) != 0);
    case VM_VAL_FLOAT: return VM_BOOL(AS_FLOAT(v) != 0.0);
    case VM_VAL_VOID: return VM_BOOL(false);
    default: break;
    }
    if (IS_STRING(v)) {
        ObjString *s = (ObjString *)AS_OBJECT(v);
        return VM_BOOL(s && s->length > 0);
    }
    return VM_BOOL(true);
}

VMValue aot_keys(VMValue objVal) {
    auto empty = []() -> VMValue {
        ObjArray *a = (ObjArray *)aot_arena_alloc(sizeof(ObjArray));
        a->obj.type = OBJ_ARRAY;
        a->idata = nullptr;
        a->obj.arena_allocated = 1;
        a->obj.ref_count = 1;
        a->obj.is_moved = 0;
        a->capacity = 0;
        a->count = 0;
        a->items_ = nullptr;
        return VM_OBJ((Obj *)a);
    };
    if (!IS_OBJECT(objVal)) return empty();
    ObjObject *o = (ObjObject *)AS_OBJECT(objVal);
    int n = o->count;
    ObjArray *a = (ObjArray *)aot_arena_alloc(sizeof(ObjArray));
    a->obj.type = OBJ_ARRAY;
    a->idata = nullptr;
    a->obj.arena_allocated = 1;
    a->obj.ref_count = 1;
    a->obj.is_moved = 0;
    a->capacity = n;
    a->count = n;
    a->items_ = n ? (VMValue *)aot_arena_alloc(sizeof(VMValue) * n) : nullptr;
    for (int i = 0; i < n; i++) {
        ObjString *k = o->keys[i];
        if (!k) {
            arr_items(a)[i] = VM_OBJ((Obj *)aot_allocate_string("", 0));
        } else {
            arr_items(a)[i] = VM_OBJ(
                (Obj *)aot_allocate_string(k->chars, k->length));
        }
    }
    return VM_OBJ((Obj *)a);
}

// AOT Builtin: clone(v) -> v'nin DERIN kopyasi (2026-12-29).
//
// Eskiden yalniz json nesnesinin en dis kati kopyalaniyordu: `clone(dizi)` ayni
// diziyi donduruyor, ic dizi/nesne kaynakla paylasiliyordu (`b = clone(a);
// b[0] = 99` a'yi da degistiriyordu). LSP belgesi hep "derin kopya" diyordu.
//
// Kopya, literal gibi istek-yerel bolgeye girer (aot_persist'ten farki: orada
// kalici). Dizgiler degismez, paylasilir; kapanis ve promise'in kimligi
// kendisidir, oldugu gibi kalir. Ozyineleme yok — is yigini: uzun bagli liste
// coroutine yiginini (128 KB) tasirmaz. Ayni ic kap iki yerden gorunuyorsa
// kopyada da TEK kaptir; kendini iceren deger de boyle biter.
// Kabin kutulu yuvalari (ic kap tasiyabilecek tek yer).
static VMValue *klon_yuvalari(Obj *o, int *n) {
  *n = 0;
  if (o->type == OBJ_OBJECT) {
    *n = ((ObjObject *)o)->count;
    return ((ObjObject *)o)->values;
  }
  if (o->type == OBJ_ARRAY && !((ObjArray *)o)->idata) {
    *n = ((ObjArray *)o)->count;
    return ((ObjArray *)o)->items_;
  }
  return nullptr;
}

// Tek katin kopyasi; kap degilse nullptr (deger oldugu gibi kullanilir).
static Obj *klon_kat(Obj *o) {
  if (o->type == OBJ_ARRAY) {
    ObjArray *src = (ObjArray *)o;
    const int n = src->count;
    const bool kutusuz = src->idata != nullptr;
    const size_t nb = (kutusuz ? arr_unboxed_esz(src) : sizeof(VMValue)) * (size_t)n;
    void *d = nullptr;
    if (n > 0) {
      d = malloc(nb);
      if (!d) return nullptr;
      memcpy(d, kutusuz ? (const void *)src->idata : (const void *)src->items_, nb);
    }
    ObjArray *dst = vm_allocate_array_aot_wrapper(nullptr);
    dst->count = dst->capacity = n;
    if (kutusuz && n > 0) {
      dst->idata = (long long *)d;
      dst->elem_bits = src->elem_bits;
    } else {
      dst->items_ = (VMValue *)d;
    }
    return (Obj *)dst;
  }
  if (o->type == OBJ_OBJECT) {
    ObjObject *src = (ObjObject *)o, *dst;
    const int n = src->count;
    if (nesne_kalipli(src)) {
      dst = nesne_kalip_ayir(src->keys, n, src->index, false);
      if (!dst) return nullptr;
      if (n > 0) memcpy(dst->values, src->values, sizeof(VMValue) * (size_t)n);
      region_track((Obj *)dst);
    } else {
      dst = vm_allocate_object_aot_wrapper(nullptr);
      if (n > 0) {
        dst->keys = (ObjString **)malloc(sizeof(ObjString *) * (size_t)n);
        dst->values = (VMValue *)malloc(sizeof(VMValue) * (size_t)n);
        memcpy(dst->keys, src->keys, sizeof(ObjString *) * (size_t)n);
        memcpy(dst->values, src->values, sizeof(VMValue) * (size_t)n);
        dst->count = dst->capacity = n;
      }
      obj_index_note(dst);
    }
    dst->obj.struct_tag = src->obj.struct_tag;  // kutulu struct adi tasinir
    return (Obj *)dst;
  }
  if (o->type == OBJ_STRUCT_ARRAY) {  // elemanlar ardisik ve skaler
    const ObjStructArray *src = (const ObjStructArray *)o;
    ObjStructArray *dst = (ObjStructArray *)malloc(sizeof(ObjStructArray));
    if (!dst) return nullptr;
    *dst = *src;
    dst->obj.arena_allocated = 0;
    dst->obj.ref_count = 1;
    dst->obj.is_moved = 0;
    dst->capacity = src->count;
    dst->data = nullptr;
    if (const size_t nb = (size_t)src->count * sarr_esz(src)) {
      dst->data = (int64_t *)malloc(nb);
      if (!dst->data) { free(dst); return nullptr; }
      memcpy(dst->data, src->data, nb);
    }
    region_track((Obj *)dst);
    return (Obj *)dst;
  }
  if (o->type == OBJ_STRUCT) {
    const ObjStruct *src = (const ObjStruct *)o;
    const size_t nb = sizeof(ObjStruct) +
                      (src->field_count > 1 ? (size_t)(src->field_count - 1) * sizeof(int64_t) : 0);
    ObjStruct *dst = (ObjStruct *)malloc(nb);
    if (!dst) return nullptr;
    memcpy(dst, src, nb);
    dst->obj.arena_allocated = 0;
    dst->obj.ref_count = 1;
    dst->obj.is_moved = 0;
    region_track((Obj *)dst);
    return (Obj *)dst;
  }
  return nullptr;
}

VMValue aot_object_clone(VMValue val) {
  if (!IS_OBJ(val) || !AS_OBJ(val)) return val;
  if (IS_DILIM(val)) return dilim_dizi(AS_DILIM(val));
  Obj *kok = klon_kat(AS_OBJ(val));
  if (!kok) return val;
  KlonHarita harita;
  std::vector<Obj *> yigin{kok};
  while (!yigin.empty()) {
    Obj *o = yigin.back();
    yigin.pop_back();
    int n;
    VMValue *y = klon_yuvalari(o, &n);
    for (int i = 0; i < n; i++) {
      if (!IS_OBJ(y[i]) || !AS_OBJ(y[i]) || IS_STRING(y[i])) continue;
      if (IS_DILIM(y[i])) { y[i] = dilim_dizi(AS_DILIM(y[i])); continue; }
      Obj *ic = AS_OBJ(y[i]);
      if (harita.t.empty()) harita.koy(AS_OBJ(val), kok);
      Obj *k = harita.bul(ic);
      if (!k) {
        k = klon_kat(ic);
        if (!k) continue;  // kapanis, promise
        harita.koy(ic, k);
        int m;
        if (klon_yuvalari(k, &m) && m > 0) yigin.push_back(k);
      }
      y[i] = VM_OBJ(k);
    }
  }
  return VM_OBJ(kok);
}

// AOT Builtin: weekday(unix_seconds) -> int  (0=Sunday … 6=Saturday)
//
// Matches the POSIX `tm_wday` convention. Most apps want this for
// scheduling ("only run on Monday") and for friendly date rendering.
VMValue aot_weekday(VMValue secsVal) {
  time_t t;
  if (IS_INT(secsVal))        t = (time_t)AS_INT(secsVal);
  else if (IS_FLOAT(secsVal)) t = (time_t)AS_FLOAT(secsVal);
  else                         return VM_INT(-1);
#if defined(_WIN32)
  struct tm tm; gmtime_s(&tm, &t);
  return VM_INT(tm.tm_wday);
#else
  struct tm tm; gmtime_r(&t, &tm);
  return VM_INT(tm.tm_wday);
#endif
}

// AOT Builtin: date_add_seconds(unix_seconds, delta) -> int
//
// Trivially `a + b`; exposed as a builtin so user code reads as
// `t = date_add_seconds(now, 3600)` instead of an opaque integer add
// — and so we have a stable name when we later add date-aware
// arithmetic (e.g. add_months that rolls month boundaries).
VMValue aot_date_add_seconds(VMValue baseVal, VMValue deltaVal) {
  long long base = 0, delta = 0;
  if (IS_INT(baseVal))        base = AS_INT(baseVal);
  else if (IS_FLOAT(baseVal)) base = (long long)AS_FLOAT(baseVal);
  if (IS_INT(deltaVal))        delta = AS_INT(deltaVal);
  else if (IS_FLOAT(deltaVal)) delta = (long long)AS_FLOAT(deltaVal);
  return VM_INT(base + delta);
}

// AOT Builtin: format_iso8601(unix_seconds) -> str
VMValue aot_format_iso8601(VMValue secsVal) {
  time_t t;
  if (IS_INT(secsVal))         t = (time_t)AS_INT(secsVal);
  else if (IS_FLOAT(secsVal))  t = (time_t)AS_FLOAT(secsVal);
  else                          return VM_OBJ((Obj *)aot_allocate_string("", 0));
#if defined(_WIN32)
  struct tm tm;
  gmtime_s(&tm, &t);
  struct tm *tmp = &tm;
#else
  struct tm tmbuf;
  struct tm *tmp = gmtime_r(&t, &tmbuf);
#endif
  char buf[24];
  if (!tmp) return VM_OBJ((Obj *)aot_allocate_string("", 0));
  int n = (int)strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", tmp);
  return VM_OBJ((Obj *)aot_allocate_string(buf, n));
}

// AOT Builtin: env(name) -> str
// Reads a process environment variable. Returns "" when unset, so user
// code can do `if (env("DEBUG") != "") { ... }` without a separate
// "is set" predicate. Used by stdlib to gate behavior (HTTP access logs,
// debug traces) without baking switches into the runtime.
VMValue aot_env(VMValue nameVal) {
  if (!IS_STRING(nameVal)) {
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  }
  const char *name = AS_STRING(nameVal)->chars;
  const char *val = std::getenv(name);
  if (!val) {
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  }
  return VM_OBJ((Obj *)aot_allocate_string(val, (int)strlen(val)));
}

// AOT Input: istemi (varsa) basar, sonra stdin'den bir satir okur.
//
// ISTEM PARAMETRESI (2026-09-16): once `aot_input` SIFIR argumanliydi ve
// codegen cagridaki argumani hic okumadan atiyordu, yani `input("You: ")`
// yazan program istemi EKRANA HIC BASMIYOR, kullanici bos ekrana yaziyordu.
// Aile de tutarsizdi: aot_input_int / aot_input_float istemi ZATEN VMValue
// olarak alip basiyor. Buraya onlarin BIREBIR ayni kalibi uygulandi.
//
// GERIYE UYUM: argumansiz `input()` cagrisinda codegen VM_VAL_VOID gecirir;
// IS_STRING false olur ve fonksiyon sessizce okumaya gecer.
//
// fflush(stdout) SART: istem satir sonu tasimaz, satir tamponlu stdout onu
// tutar ve istem ancak ilk `print`ten sonra gorunurdu.
VMValue aot_input(VMValue promptVal) {
  if (IS_STRING(promptVal)) {
    printf("%s", AS_STRING(promptVal)->chars);
    fflush(stdout);
  }

  // Satirin TAMAMI: tek 1024 baytlik fgets uzun satiri sessizce kesiyor, kalani
  // sonraki input()'a satir diye veriyordu (2026-12-27).
  char buffer[4096];
  std::string satir;
  bool okundu = false;
  while (fgets(buffer, sizeof(buffer), stdin)) {
    okundu = true;
    satir.append(buffer);
    if (satir.empty() || satir.back() == '\n') break;
  }
  if (okundu) {
    if (!satir.empty() && satir.back() == '\n') satir.pop_back();
    if (!satir.empty() && satir.back() == '\r') satir.pop_back();
    ObjString *str = aot_allocate_string(satir.c_str(), dizgi_boyu(satir.size()));
    return VM_OBJ((Obj *)str);
  }
  ObjString *empty = aot_allocate_string("", 0);
  return VM_OBJ((Obj *)empty);
}

// AOT Trim: Removes whitespace from start/end
VMValue aot_trim(VMValue val) {
  if (!IS_STRING(val))
    return val;
  ObjString *s = AS_STRING(val);

  int start = 0;
  while (start < s->length &&
         (s->chars[start] == ' ' || s->chars[start] == '\t' ||
          s->chars[start] == '\n' || s->chars[start] == '\r')) {
    start++;
  }

  int end = s->length - 1;
  while (end > start && (s->chars[end] == ' ' || s->chars[end] == '\t' ||
                         s->chars[end] == '\n' || s->chars[end] == '\r')) {
    end--;
  }

  int new_len = end - start + 1;
  if (new_len < 0)
    new_len = 0;

  char *buf = static_cast<char*>(malloc(new_len + 1));
  if (new_len > 0) {
    memcpy(buf, s->chars + start, new_len);
  }
  buf[new_len] = '\0';

  ObjString *res = aot_allocate_string(buf, new_len);
  free(buf);
  return VM_OBJ((Obj *)res);
}

VMValue aot_trim_ptr(VMValue *val_ptr) {
  if (!val_ptr)
    return VM_INT(0);
  return aot_trim(*val_ptr);
}

// AOT Replace
// `n` metninin [p, uc) icindeki ilk yeri; yoksa uc. `n` bos olmamali.
static inline const char *bayt_bul(const char *p, const char *uc, const ObjString *n) {
  if (memchr(n->chars, 0, (size_t)n->length))
    return std::search(p, uc, n->chars, n->chars + n->length);
  for (;;) {
    if (const char *y = strstr(p, n->chars)) return y;
    p += strlen(p) + 1;  // NUL baytindan sonra surdur
    if (p > uc) return uc;
  }
}

VMValue aot_replace(VMValue strVal, VMValue oldVal, VMValue newVal) {
  if (!IS_STRING(strVal) || !IS_STRING(oldVal) || !IS_STRING(newVal))
    return strVal;

  ObjString *s = AS_STRING(strVal);
  ObjString *oldS = AS_STRING(oldVal);
  ObjString *newS = AS_STRING(newVal);

  if (oldS->length == 0)
    return strVal;

  // Uzunlukla ara: strstr/strcpy ilk NUL baytinda duruyor, ayrilan sonucun
  // kalani ilklenmemis yigin baytlariyla donuyordu.
  const char *const uc = s->chars + s->length;
  int64_t count = 0;
  for (const char *p = s->chars; (p = bayt_bul(p, uc, oldS)) != uc; p += oldS->length) count++;
  if (count == 0) return strVal;

  const int64_t new_len = s->length + count * ((int64_t)newS->length - oldS->length);
  if (new_len > DIZGI_EN_COK) {
    dizgi_boy_hatasi();
    return strVal;
  }
  ObjString *resObj = aot_dizgi_yeri((int)new_len);
  if (!resObj) return strVal;
  char *ptr = resObj->chars;
  const char *src = s->chars, *found;
  while ((found = bayt_bul(src, uc, oldS)) != uc) {
    memcpy(ptr, src, (size_t)(found - src));
    ptr += found - src;
    memcpy(ptr, newS->chars, (size_t)newS->length);
    ptr += newS->length;
    src = found + oldS->length;
  }
  memcpy(ptr, src, (size_t)(uc - src));
  return VM_OBJ((Obj *)resObj);
}

VMValue aot_replace_ptr(VMValue *str_ptr, VMValue *old_ptr, VMValue *new_ptr) {
  if (!str_ptr || !old_ptr || !new_ptr)
    return VM_INT(0);
  return aot_replace(*str_ptr, *old_ptr, *new_ptr);
}

// AOT Split
//
// IKI GECIS, TEK AYIRMA (2026-10-01). Eski yol parca basina: strstr, gecici
// bir malloc + strncpy + free (yalniz NUL sonlandirmak icin — aot_allocate_
// string zaten uzunlukla kopyalayip NUL koyuyor), ayri bir arena ayirmasi ve
// buyuyen diziye push (kapasite 8, 16, ... ikiye katlanarak realloc).
// Olculdu (benchmarks/fair/parse, 5M parca, Ryzen 7 9800X3D): split tek
// basina 112 ms, parca basina ~22 ns.
//
// Simdi: 1. gecis parcalari SAYAR ve hepsinin arena boyutunu toplar;
// 2. gecis eleman deposunu TAM boyda bir kez, butun parca nesnelerini TEK bir
// arena ayirmasinda kurar. Buyuk bir split'te o ayirma kendi arena blogunu
// aliyor (aot_arena_new_block) — 1 MB'lik bloklara bolunmus degil, tek
// surekli bolge; Linux'ta THP onu 2 MB sayfalarla doldurabiliyor ve sayfa
// hatasi sayisi duser. Her parca yine ayri, tam bir ObjString (baslik + NUL
// sonlu karakterler, 8 bayt hizali) — okuyan, saklayan, kalicilastiran hicbir
// yol farki goremez; yalniz komsulari bitisik.
//
// Bayt uzunlugu anlambilimi: arama s->length / d->length uzerinden. Eski
// strstr yolu ilk NUL'da duruyordu (gomulu NUL'lu dizgi kirpiliyordu, NUL ile
// baslayan ayirici ise sonsuz donguye girip tamponun disina yuruyordu); NUL
// icermeyen dizgilerde iki yol bayt bayt ayni sonucu verir.
static inline const char *split_find(const char *p, const char *end,
                                     const char *d, int dlen) {
  if (dlen == 1)
    return (const char *)memchr(p, (unsigned char)d[0], (size_t)(end - p));
  while (end - p >= dlen) {
    const char *q = (const char *)memchr(p, (unsigned char)d[0],
                                         (size_t)(end - p - dlen + 1));
    if (!q) return nullptr;
    if (memcmp(q + 1, d + 1, (size_t)(dlen - 1)) == 0) return q;
    p = q + 1;
  }
  return nullptr;
}

// TEK BAYTLIK AYIRICI (2026-10-02): kisa parcada memchr cagrisi isin kendisinden
// pahali. benchmarks/fair/parse'in 5M parcasi ~6 bayt; iki gecis x 5M memchr
// cagrisi split'in ~25 ms'siydi (izole C duzenegi, Ryzen 7 9800X3D: 50 -> 26
// ms, cogu artik sayfa sifirlama + 240 MB yazma). Ilk 32 bayt 8'er baytlik
// kelimelerle (SWAR) taranir, parca daha uzunsa kalan memchr'a gider — uzun
// satirli CSV'de vektorlu memchr'in hizi korunur.
//
// SWAR: x = w ^ (d x 8); (x - 0x01..) & ~x & 0x80.. EN DUSUK isaretli bayt
// her zaman gercek esleme (ust baytlarda borc yuzunden yanlis pozitif
// olabilir, ama ctz en dusugu aliyor). Little-endian varsayimi: butun
// hedeflerimiz (x86_64, AArch64, wasm32) LE; degilse duz memchr.
static inline const char *split_find1(const char *p, const char *end, char d) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
  const uint64_t ones = 0x0101010101010101ull;
  const uint64_t pat = ones * (uint8_t)d;
  for (int k = 0; k < 4 && end - p >= 8; k++, p += 8) {
    uint64_t w;
    memcpy(&w, p, 8);
    const uint64_t x = w ^ pat;
    const uint64_t m = (x - ones) & ~x & 0x8080808080808080ull;
    if (m) return p + (__builtin_ctzll(m) >> 3);
  }
#endif
  return (const char *)memchr(p, (unsigned char)d, (size_t)(end - p));
}

static inline size_t split_piece_bytes(size_t len) {
  return (sizeof(ObjString) + len + 1 + AOT_ARENA_ALIGNMENT - 1) &
         ~(size_t)(AOT_ARENA_ALIGNMENT - 1);
}

// Son arena ayirmasinin kullanilmayan kuyrugunu geri ver. Tek baytlik
// ayiricili split parca sayisini sayar ama parca boylarini toplamaz (o, parca
// basina bir arama daha demek); ayirmayi UST SINIRLA yapar
// (sayi * (sizeof(ObjString) + 8) + karakterler) ve kurduktan sonra artani
// burada iade eder. Arena thread_local; ayirma blogun SON ayirmasiysa (araya
// baska ayirma girmediyse) `used` geri cekilir, degilse hicbir sey yapilmaz
// (artan bayt ayirma omru boyunca bos kalir — dogru, yalniz israf).
static void aot_arena_trim_last(void *ptr, size_t reserved, size_t used) {
  AOTArena *a = g_aot_string_arena;
  if (!a || !a->current || !ptr || used > reserved) return;
  reserved = (reserved + AOT_ARENA_ALIGNMENT - 1) & ~(size_t)(AOT_ARENA_ALIGNMENT - 1);
  used = (used + AOT_ARENA_ALIGNMENT - 1) & ~(size_t)(AOT_ARENA_ALIGNMENT - 1);
  AOTArenaBlock *b = a->current;
  if (b->used < reserved || b->memory + (b->used - reserved) != (char *)ptr) return;
  b->used -= reserved - used;
  a->total_allocated -= reserved - used;
}

static bool split_tani_acik() {
  static std::atomic<int> tani{-1};
  int t = tani.load(std::memory_order_relaxed);
  if (t < 0) {
    const char *e = getenv("TULPAR_SPLIT_TANI");
    t = (e && *e && strcmp(e, "0") != 0) ? 1 : 0;
    tani.store(t, std::memory_order_relaxed);
  }
  return t != 0;
}

static inline ObjString *split_emit(char *at, const char *src, int len) {
  ObjString *str = (ObjString *)at;
  str->obj.type = OBJ_STRING;
  str->obj.arena_allocated = 1;
  str->obj.ref_count = 1;
  str->obj.is_moved = 0;
  str->length = len;
  if (len > 0) memcpy(str->chars, src, (size_t)len);
  str->chars[len] = '\0';
  str->hash = 0;
  return str;
}

VMValue aot_split(VMValue strVal, VMValue delVal) {
  ObjArray *arr = vm_allocate_array_aot_wrapper(nullptr);
  if (!IS_STRING(strVal) || !IS_STRING(delVal))
    return VM_OBJ((Obj *)arr);

  ObjString *s = AS_STRING(strVal);
  ObjString *d = AS_STRING(delVal);
  if (s->length <= 0)
    return VM_OBJ((Obj *)arr);

  const char *base = s->chars;
  const char *end = base + s->length;
  const int dlen = d->length;

  // 1. gecis: parca sayisi + arena boyutu. Tek baytlik ayiricida yalniz
  // SAYILIR (dallanmasiz, derleyici vektorlestiriyor) ve boy ust sinirla
  // ayrilir; artan kuyruk 2. gecisten sonra iade edilir (aot_arena_trim_last).
  // Sonuc: ayirma yine TEK ve TAM boyda, parca basina arama bire indi.
  size_t count = 0, bytes = 0;
  const bool tek = (dlen == 1);
  if (dlen <= 0) {
    count = (size_t)s->length;               // her bayt bir parca
    bytes = count * split_piece_bytes(1);
  } else if (tek) {
    const char dc = d->chars[0];
    size_t delims = 0;
    for (const char *p = base; p < end; p++) delims += (*p == dc);
    count = delims + 1;
    // Her parca icin split_piece_bytes(len) <= sizeof(ObjString) + len + 8.
    bytes = count * (sizeof(ObjString) + AOT_ARENA_ALIGNMENT) +
            ((size_t)s->length - delims);
  } else {
    const char *p = base, *q;
    while ((q = split_find(p, end, d->chars, dlen)) != nullptr) {
      bytes += split_piece_bytes((size_t)(q - p));
      count++;
      p = q + dlen;
    }
    bytes += split_piece_bytes((size_t)(end - p));
    count++;
  }

  // KUTUSUZ DIZGI DEPOSU (ARR_ELEM_STR, 2026-10-06): parca tablosu
  // `ObjString *` (eleman basina 8 bayt; kutulu VMValue 16). benchmarks/fair
  // parse'in 5M parcasi: tepe bellek 223,4 -> 184 MB (Ryzen 7 9800X3D).
  // Kapatma anahtari TULPAR_NO_STRARR=1 (A/B olcumu ve tests/split_toplu.sh
  // pozitif kontrolu: kapaliyken parca basina 8 bayt fazla olculmeli).
  static std::atomic<int> no_str{-1};
  int ns = no_str.load(std::memory_order_relaxed);
  if (ns < 0) {
    const char *e = getenv("TULPAR_NO_STRARR");
    ns = (e && *e && strcmp(e, "0") != 0) ? 1 : 0;
    no_str.store(ns, std::memory_order_relaxed);
  }
  void *items = malloc((ns ? sizeof(VMValue) : sizeof(ObjString *)) * count);
  char *const block0 = items ? (char *)aot_arena_alloc(bytes) : nullptr;
  if (!items || !block0) {
    free(items);
    return VM_OBJ((Obj *)arr); // bellek yok: bos dizi (eski yol da cokerdi)
  }
  char *block = block0;
  auto put = [&](size_t k, ObjString *o) {
    if (ns) ((VMValue *)items)[k] = VM_OBJ((Obj *)o);
    else ((ObjString **)items)[k] = o;
  };

  // 2. gecis: parcalari bitisik kur.
  size_t n = 0;
  if (dlen <= 0) {
    for (const char *p = base; p < end; p++) {
      put(n++, split_emit(block, p, 1));
      block += split_piece_bytes(1);
    }
  } else {
    const char *p = base, *q;
    while ((q = tek ? split_find1(p, end, d->chars[0])
                    : split_find(p, end, d->chars, dlen)) != nullptr) {
      int len = (int)(q - p);
      put(n++, split_emit(block, p, len));
      block += split_piece_bytes((size_t)len);
      p = q + dlen;
    }
    int len = (int)(end - p);
    put(n++, split_emit(block, p, len));
    block += split_piece_bytes((size_t)len);
  }
  const size_t used = (size_t)(block - block0);
  if (used < bytes) aot_arena_trim_last(block0, bytes, used);

  // POZITIF KONTROL (tests/split_toplu.sh): TULPAR_SPLIT_TANI=1 iken her
  // cagri, parca sayisini ve TEK arena ayirmasinin (iadeden sonraki) bayt
  // boyunu stderr'e basar. Kapi bu boyu kendisi hesaplayip karsilastiriyor —
  // toplu yol devreden cikarsa (parca basina ayirmaya donulurse) satir
  // kaybolur ya da boy tutmaz ve kapi kirmiziya doner. `kuyruk iade`: ust
  // sinirla ayrilan blogun artani gercekten geri verildi mi — bir sonraki
  // arena ayirmasi tam parcalarin bittigi yere dusmeli. Iade tutmazsa
  // (aot_arena_trim_last devre disi / bozuk) "hayir" basilir. (Sonda
  // ayirmasi yalniz tani acikken yapilir; 8 bayt.)
  if (split_tani_acik()) {
    char *probe = (char *)aot_arena_alloc(8);
    std::fprintf(stderr,
                 "split-tani: %zu parca, tek arena ayirmasi %zu bayt "
                 "(ust sinir %zu, kuyruk iade %s, depo %s)\n",
                 count, used, bytes, probe == block0 + used ? "evet" : "hayir",
                 ns ? "kutulu" : "dizgi");
  }

  if (ns) {
    arr->items_ = (VMValue *)items;
  } else {
    arr->items_ = nullptr;
    arr->idata = (long long *)items;
    arr->elem_bits = ARR_ELEM_STR;
  }
  arr->capacity = (int)count;
  arr->count = (int)n;
  return VM_OBJ((Obj *)arr);
}


// array_fill(n, deger) -> n elemanli, hepsi `deger` olan dizi.
//
// NIYE VAR: n elemanli bir diziyi kurmanin tek yolu n kez `push` cagirmakti.
// Olculdu (2026-09-03): push basina ~4.5 ns, yani 5M elemanlik bir elek
// dizisi 22 ms'yi cagri ek maliyetine harciyordu — is yapmadan once.
// Rakiplerin hepsinde bunun tek cagrilik karsiligi var (`vec![0; n]`,
// `make([]int32, n)`, `[0]*n`, `new Int32Array(n)`); adil kiyaslamada
// Tulpar donguye mahkumdu cunku karsiligi yoktu.
//
// Kapasite BIR KEZ ayriliyor ve doldurma siki bir C dongusu: cagri basina
// maliyet n'e degil 1'e dusuyor.
VMValue aot_array_fill_ptr(VMValue *n_ptr, VMValue *val_ptr) {
  long long n = 0;
  if (n_ptr) {
    if (IS_INT(*n_ptr)) n = AS_INT(*n_ptr);
    else if (IS_FLOAT(*n_ptr)) n = (long long)AS_FLOAT(*n_ptr);
  }
  // Negatif n icin ayri bir kelepceye gerek yok: asagidaki `n > 0` zaten
  // eliyor ve bos dizi donuyor. (Ignelemeyle olculdu: kelepceyi sokmek
  // hicbir testi kirmadi — koruma gereksizdi, test zayif degildi.)
  if (n > INT32_MAX) {
    dizi_boy_hatasi();
    return VM_INT(0);
  }
  ObjArray *arr = vm_allocate_array_aot_wrapper(nullptr);
  if (!arr) return VM_VOID();
  if (n > 0) {
    // Yazma bariyeri BIR KEZ: doldurulan deger hep ayni, yani kalici bir
    // kaba kacip kacmadigi tek seferde belirleniyor.
    VMValue item = val_ptr ? wb_persist_escape((Obj *)arr, *val_ptr) : VM_VOID();
    // Kutulanmamis hizli yol: int dolgu, eleman basina 16 yerine 8 bayt.
    // Bellek bant genisligine bagli is yukleri (elek vb.) burada iki katina
    // cikiyor; rakiplerin sik dizi duzenine bu sekilde yaklasiyoruz.
    if (IS_INT(item)) {
      long long iv = AS_INT(item);
      // 32-BIT DEPO: dolgu degeri i32'ye siginca eleman basina 8 yerine 4
      // bayt. Bellek bant genisligine bagli is yuklerinde bu dogrudan yariya
      // iniyor. Kapatma anahtari: TULPAR_NO_I32=1 (A/B olcumu icin).
      static int no_i32 = -1;
      if (no_i32 < 0) {
        const char *e = getenv("TULPAR_NO_I32");
        no_i32 = (e && *e && strcmp(e, "0") != 0) ? 1 : 0;
      }
      int bits = (!no_i32 && (long long)(int32_t)iv == iv) ? 32 : 64;
      size_t esz = (bits == 32) ? sizeof(int32_t) : sizeof(long long);
      size_t ibytes = esz * (size_t)n;
      // SIFIR DOLGUSU: calloc. Buyuk istekte glibc mmap'e gidiyor ve
      // cekirdek sayfalari ZATEN sifir veriyor — yani 40 MB'lik bir dizide
      // yazma dongusu TAMAMEN gereksiz is. Olculdu (2026-09-05, n=5M):
      // dolgu 0,93 ms -> 0,07 ms.
      //
      // Arena yolu HARIC: arena yigin-ayirici, blok geri donusturulmus ve
      // KIRLI olabilir. Orada yazmak zorundayiz.
      bool zero_fill = (iv == 0 && !arr->obj.arena_allocated);
      long long *id = arr->obj.arena_allocated
                          ? (long long *)aot_arena_alloc(ibytes)
                          : (zero_fill ? (long long *)calloc((size_t)n, esz)
                                       : (long long *)malloc(ibytes));
      if (id) {
        if (!zero_fill) {
          if (bits == 32) {
            int32_t *i32 = (int32_t *)id;
            for (long long i = 0; i < n; i++) i32[i] = (int32_t)iv;
          } else {
            for (long long i = 0; i < n; i++) id[i] = iv;
          }
        }
        arr->elem_bits = bits;
        arr->idata = id;
        arr->items_ = nullptr;   // kutulu depo YOK: kacirilan her yol gurultuyle patlar
        arr->capacity = (int)n;
        arr->count = (int)n;
        return VM_OBJ((Obj *)arr);
      }
    }
    // KUTUSUZ DOUBLE DEPO (2026-10-01): float dolgu, eleman basina 16 yerine
    // 8 bayt ham double (ARR_ELEM_F64). matmul/nbody'nin depolama yarisi;
    // codegen'in float dongu surumu (llvm_backend.cpp, "FLOAT DIZI DONGU
    // SURUMU") bu depoyu sinar. Kapatma anahtari TULPAR_NO_F64=1 (A/B
    // olcumu ve pozitif kontrol: kapaliyken dizi kutulu kalir, surum hic
    // acilmaz — tests/float_dizi.sh iki yonu de olcer).
    if (IS_FLOAT(item)) {
      static int no_f64 = -1;
      if (no_f64 < 0) {
        const char *e = getenv("TULPAR_NO_F64");
        no_f64 = (e && *e && strcmp(e, "0") != 0) ? 1 : 0;
      }
      double fv = AS_FLOAT(item);
      size_t fbytes = sizeof(double) * (size_t)n;
      // +0.0 dolgusu bit deseni sifir: calloc yeter (int yolundaki not).
      // -0.0 bit deseni sifir DEGIL; o yuzden deger degil BIT sinaniyor.
      long long fbits;
      memcpy(&fbits, &fv, sizeof fbits);
      bool zero_fill = (fbits == 0 && !arr->obj.arena_allocated);
      double *fd = nullptr;
      if (!no_f64)
        fd = arr->obj.arena_allocated
                 ? (double *)aot_arena_alloc(fbytes)
                 : (zero_fill ? (double *)calloc((size_t)n, sizeof(double))
                              : (double *)malloc(fbytes));
      if (fd) {
        if (!zero_fill)
          for (long long i = 0; i < n; i++) fd[i] = fv;
        arr->elem_bits = ARR_ELEM_F64;
        arr->idata = (long long *)fd;
        arr->items_ = nullptr;
        arr->capacity = (int)n;
        arr->count = (int)n;
        return VM_OBJ((Obj *)arr);
      }
    }
    // KUTUSUZ BOOL DEPO: eleman basina 1 bayt; false dolgusu calloc.
    if (IS_BOOL(item) && sayi_dizi_acik() && bool_dizi_acik()) {
      const int bv = AS_BOOL(item) != 0;
      void *bd = arr->obj.arena_allocated ? aot_arena_alloc((size_t)n)
                 : bv                     ? malloc((size_t)n)
                                          : calloc((size_t)n, 1);
      if (bd) {
        if (bv || arr->obj.arena_allocated) memset(bd, bv, (size_t)n);
        arr->elem_bits = ARR_ELEM_BOOL;
        arr->idata = (long long *)bd;
        arr->items_ = nullptr;
        arr->capacity = (int)n;
        arr->count = (int)n;
        return VM_OBJ((Obj *)arr);
      }
    }
    size_t bytes = sizeof(VMValue) * (size_t)n;
    VMValue *items;
    if (arr->obj.arena_allocated) {
      items = (VMValue *)kap_tamponu_al((Obj *)arr, bytes);
    } else {
      items = (VMValue *)realloc(arr_items(arr), bytes);
    }
    if (!items) {
      dizi_bellek_hatasi();
      return VM_OBJ((Obj *)arr);
    }
    for (long long i = 0; i < n; i++) items[i] = item;
    arr->items_ = items;
    arr->capacity = (int)n;
    arr->count = (int)n;
  }
  return VM_OBJ((Obj *)arr);
}

// ---- SPLIT DILIMLERI (2026-12-26) — bkz. vm.hpp ObjDilim ---------------------
//
// Olculdu (benchmarks/fair/parse, 5M parca, Xeon 2.30 GHz): split 65 ms +
// toplama dongusu 40 ms, C'nin yerinde strtol yuruyusu ikisi yerine 55 ms.
// Maliyet 5M ayri dizgi: 160 MB yazma + sayfa hatasi, sonra ayni 160 MB'i
// okuma. Program parcalari yalniz sayiya cevirip karsilastiriyorsa dizgiler
// hic gerekmiyor.
//
// Kaynak dizginin omru: dilim nesnesi kaynaktan SONRA ayni thread'in arenasina
// ayrilir, dizgiler degismez ve tek tek birakilmaz (yalniz kontrol noktasi
// geri sarmasiyla); dilimi yasatan her nokta kaynagi da yasatir. Global'e
// kacis (aot_persist) dilimi once gercek diziye cevirir.

// Sinir disi / dizgi anahtar gibi sicak olmayan her durum genel yola gider:
// hata metni ve sonuc oradan.
static const long long kDilimYok = INT64_MIN;

static VMValue dilim_dizgi(const ObjDilim *d, long long i) {
  if (i < 0 || i >= d->count) {
    aot_runtime_error(tulpar::i18n::tr_en("Calisma Zamani Hatasi: Dizi indeksi sinir disinda",
                               "Runtime Error: Array index out of bounds"));
    return VM_INT(0);
  }
  return VM_OBJ((Obj *)aot_allocate_string(d->base + d->off[i],
                                           (int)(d->off[i + 1] - d->off[i]) - d->dlen));
}

static VMValue dilim_dizi(const ObjDilim *d) {
  ObjArray *arr = vm_allocate_array_aot_wrapper(nullptr);
  for (int i = 0; i < d->count; i++)
    vm_array_push_aot_wrapper(nullptr, arr, dilim_dizgi(d, i));
  return VM_OBJ((Obj *)arr);
}

VMValue aot_split_ptr(VMValue *str_ptr, VMValue *del_ptr);

VMValue aot_split_dilim_ptr(VMValue *str_ptr, VMValue *del_ptr) {
  if (!str_ptr || !del_ptr || !IS_STRING(*str_ptr) || !IS_STRING(*del_ptr) ||
      AS_STRING(*str_ptr)->length <= 0)
    return aot_split_ptr(str_ptr, del_ptr);
  const ObjString *s = AS_STRING(*str_ptr), *d = AS_STRING(*del_ptr);
  const char *base = s->chars, *end = base + s->length;
  const int dlen = d->length > 0 ? d->length : 0;

  size_t count = 1;
  if (dlen == 0) {
    count = (size_t)s->length;
  } else if (dlen == 1) {
    // 31 kelimelik demet: bayt basina en cok 31 sayilir, 8 baytin toplami
    // (<= 248) tek carpmayla. Bayt bayt sayan dongunun ucte biri kadar surer.
    const char dc = d->chars[0];
    const uint64_t ones = 0x0101010101010101ull, lo7 = ones * 0x7f;
    const uint64_t pat = ones * (uint8_t)dc;
    const char *p = base;
    while (end - p >= 8 * 31) {
      uint64_t acc = 0;
      for (int k = 0; k < 31; k++, p += 8) {
        uint64_t v;
        memcpy(&v, p, 8);
        const uint64_t x = v ^ pat;
        acc += ~(((x & lo7) + lo7) | x | lo7) >> 7;
      }
      count += (size_t)((acc * ones) >> 56);
    }
    for (; p < end; p++) count += (*p == dc);
  } else {
    for (const char *p = base, *q; (q = split_find(p, end, d->chars, dlen)); p = q + dlen)
      count++;
  }
  // + 1 bitis ofseti, + 2 asagidaki dallanmasiz yazmanin payi.
  ObjDilim *o = (ObjDilim *)aot_arena_alloc(sizeof(ObjDilim) + (count + 3) * sizeof(uint32_t));
  if (!o) return aot_split_ptr(str_ptr, del_ptr);
  o->obj.type = OBJ_DILIM;
  o->obj.arena_allocated = 1;
  o->obj.is_moved = 0;
  o->obj.struct_tag = 0;
  o->obj.ref_count = 1;
  o->count = (int)count;
  o->dlen = dlen;
  o->base = base;
  uint32_t *w = o->off;
  if (split_tani_acik())
    std::fprintf(stderr, "split-tani: %zu parca, dilim (parca basina 4 bayt)\n", count);
  if (dlen == 0) {
    for (size_t i = 0; i <= count; i++) w[i] = (uint32_t)i;
    return VM_OBJ((Obj *)o);
  }
  *w++ = 0;
  const char *p = base;
  if (dlen == 1) {
    const char dc = d->chars[0];
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    // Sekiz bayt birden: `m`nin her isaretli biti TAM bir ayirici (split_find1
    // yalniz en dusugu kullaniyordu; burada hepsi gerekli, o yuzden borcsuz
    // tam formul). Kelime basina ayirici sayisi veriye bagli (0..8): ilk ikisi
    // kosulsuz yazilir, `w` sayiyla ilerler — tahmin edilemeyen dal kalmaz.
    const uint64_t ones = 0x0101010101010101ull, lo7 = 0x7f7f7f7f7f7f7f7full;
    const uint64_t pat = ones * (uint8_t)dc;
    for (; end - p >= 8; p += 8) {
      uint64_t v;
      memcpy(&v, p, 8);
      const uint64_t x = v ^ pat;
      uint64_t m = ~(((x & lo7) + lo7) | x | lo7);
      const uint32_t at = (uint32_t)(p - base) + 1;
      const unsigned n = (unsigned)(((m >> 7) * ones) >> 56);
      const uint64_t m2 = m & (m - 1);
      w[0] = at + ((unsigned)__builtin_ctzll(m | (1ull << 63)) >> 3);
      w[1] = at + ((unsigned)__builtin_ctzll(m2 | (1ull << 63)) >> 3);
      if (__builtin_expect(n > 2, 0)) {
        m = m2 & (m2 - 1);
        for (unsigned k = 2; k < n; k++, m &= m - 1)
          w[k] = at + ((unsigned)__builtin_ctzll(m) >> 3);
      }
      w += n;
    }
#endif
    for (; p < end; p++)
      if (*p == dc) *w++ = (uint32_t)(p - base) + 1;
  } else {
    for (const char *q; (q = split_find(p, end, d->chars, dlen)); p = q + dlen)
      *w++ = (uint32_t)(q - base) + (uint32_t)dlen;
  }
  *w = (uint32_t)s->length + (uint32_t)dlen;
  return VM_OBJ((Obj *)o);
}

// Statik int olmayan dizin: genel okumanin kurallari (ondalik kesilir,
// dizgi anahtar "yok").
int64_t aot_dilim_index(VMValue *arr, VMValue *idx) {
  VMValue i = *idx;
  if (dizin_ondalik_mi(*arr, i) && !dizin_tamsayiya(&i)) return kDilimYok;
  return IS_INT(i) ? AS_INT(i) : kDilimYok;
}

static VMValue __attribute__((noinline, cold)) dilim_genel(VMValue *arr, int64_t i) {
  return i == kDilimYok ? VM_INT(0) : vm_get_element(*arr, VM_INT(i));
}

static inline bool dilim_parca(const VMValue *arr, int64_t i, const char **p, int *n) {
  if (UNLIKELY(!IS_DILIM(*arr))) return false;
  const ObjDilim *d = AS_DILIM(*arr);
  if (UNLIKELY((uint64_t)i >= (uint64_t)d->count)) return false;
  *p = d->base + d->off[i];
  *n = (int)(d->off[i + 1] - d->off[i]) - d->dlen;
  return true;
}

// atoll / atof NUL sonlu metin ister; parca kaynagin ortasinda.
struct DilimMetni {
  char t[64];
  std::string uzun;
  const char *c;
  DilimMetni(const char *p, int n) {
    if (n < (int)sizeof t) {
      memcpy(t, p, (size_t)n);
      t[n] = '\0';
      c = t;
    } else {
      uzun.assign(p, (size_t)n);
      c = uzun.c_str();
    }
  }
};
static int64_t __attribute__((noinline)) dilim_atoll(const char *p, int n) {
  return (int64_t)atoll(DilimMetni(p, n).c);
}

int64_t aot_dilim_to_int(VMValue *arr, int64_t i) {
  const char *p; int n;
  if (UNLIKELY(!dilim_parca(arr, i, &p, &n))) return aot_to_int(dilim_genel(arr, i));
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
  // 1..8 hane, dallanmasiz: haneler kelimenin ust baytlarina kaydirilir (bos
  // kalanlar 0), sonra ikiser ikiser birlestirilir. Hane sayisi veriye bagli
  // oldugu icin hane hane dongu parca basina bir yanlis tahmin demekti.
  // `off[count] - dlen` metnin sonu: 8 baytlik okuma onu asmamali.
  const ObjDilim *d = AS_DILIM(*arr);
  if (LIKELY((unsigned)(n - 1) < 8u &&
             d->off[i] + 8u <= d->off[d->count] - (uint32_t)d->dlen)) {
    uint64_t v;
    memcpy(&v, p, 8);
    v = (v ^ 0x3030303030303030ull) << (8 * (8 - n));
    if (LIKELY(((((v & 0x7f7f7f7f7f7f7f7full) + 0x7676767676767676ull) | v) &
                0x8080808080808080ull) == 0)) {
      v = (v * 10 + (v >> 8)) & 0x00ff00ff00ff00ffull;
      v = (v * 100 + (v >> 16)) & 0x0000ffff0000ffffull;
      return (int64_t)((v * 10000 + (v >> 32)) & 0xffffffffull);
    }
  }
#endif
  int64_t r;
  if (to_int_plain_dec(p, n, &r)) return r;
  return dilim_atoll(p, n);
}

double aot_dilim_to_float(VMValue *arr, int64_t i) {
  const char *p; int n;
  if (UNLIKELY(!dilim_parca(arr, i, &p, &n))) return aot_to_float(dilim_genel(arr, i));
  return metin_float(DilimMetni(p, n).c);
}

int64_t aot_dilim_len(VMValue *arr, int64_t i) {
  const char *p; int n;
  if (UNLIKELY(!dilim_parca(arr, i, &p, &n))) return aot_len(dilim_genel(arr, i));
  return n;
}

// `p[i] == "<literal>"`. Dizgi `==`i strcmp: ilk NUL'da biter, burada da oyle.
int64_t aot_dilim_eq(VMValue *arr, int64_t i, const char *lit, int64_t llen) {
  const char *p; int n;
  if (UNLIKELY(!dilim_parca(arr, i, &p, &n))) {
    VMValue v = dilim_genel(arr, i);
    return IS_STRING(v) && strcmp(AS_STRING(v)->chars, lit) == 0;
  }
  return n >= llen && memcmp(p, lit, (size_t)llen) == 0 && (n == llen || p[llen] == '\0');
}

VMValue aot_split_ptr(VMValue *str_ptr, VMValue *del_ptr) {
  if (!str_ptr || !del_ptr)
    return VM_INT(0);
  return aot_split(*str_ptr, *del_ptr);
}

// Return a new array holding elements [start, end) of *arr_ptr. Used by the
// `[head, ..rest]` match destructuring pattern to bind the tail. A non-array
// input or out-of-range start yields an empty array (matches the codebase's
// "misuse is silent" convention).
VMValue aot_array_slice_ptr(VMValue *arr_ptr, long long start) {
  ObjArray *out = vm_allocate_array_aot_wrapper(nullptr);
  if (arr_ptr && IS_ARRAY(*arr_ptr)) {
    ObjArray *src = AS_ARRAY(*arr_ptr);
    if (start < 0) start = 0;
    for (int i = (int)start; i < src->count; i++)
      vm_array_push_aot_wrapper(nullptr, out, arr_get(src, i));
  }
  return VM_OBJ((Obj *)out);
}
// ============================================================================
// File I/O Builtins
// ============================================================================

// read_file(path) -> str (ya da acilamazsa VOID).
//
// EOF'A KADAR okunur; boyut yalniz ilk tamponun ipucu. Eskiden
// fseek(SEEK_END)/ftell ile alinan boyut kadar okunuyordu: /proc ve /sys
// dosyalari boyutu 0 bildiriyor, yani `read_file("/proc/self/status")` bos
// donuyordu (olculdu 2026-09-27, K143 — tulpar-engine RSS olcusunu bu yuzden
// disaridan yapiyordu). Boruda (fifo) ftell -1; kisa okumada da uzunluk
// boyuttan aliniyordu, yani tamponun ilklenmemis kuyrugu dizgiye giriyordu.
//
// Ikili guvenli: NUL iceren icerik oldugu gibi gelir (uzunluk fread'in
// saydigi, strlen degil) — tests/file_io.test.tpr kilitliyor (K142).
VMValue aot_read_file(VMValue path_val) {
  if (!IS_STRING(path_val))
    return VM_VOID();
  const char *path = AS_STRING(path_val)->chars;

  FILE *f = fopen(path, "rb");
  if (!f)
    return VM_VOID();

  // Boyut IPUCU: duzenli dosyada tek okuma yeter (tampon boyut+1, kisa okuma
  // = EOF). 0 ya da -1 (proc, boru) -> 4 KB'tan buyuyerek.
  long hint = -1;
  if (fseek(f, 0, SEEK_END) == 0) {
    hint = ftell(f);
    fseek(f, 0, SEEK_SET);
  }
  size_t cap = (hint > 0) ? (size_t)hint + 1 : 4096;
  size_t len = 0;
  char *buf = static_cast<char *>(malloc(cap));
  while (buf) {
    size_t want = cap - len;
    size_t n = fread(buf + len, 1, want, f);
    len += n;
    if (n < want)
      break; // EOF ya da hata
    size_t ncap = cap * 2;
    char *nb = static_cast<char *>(realloc(buf, ncap));
    if (!nb) {
      free(buf);
      buf = nullptr;
      break;
    }
    buf = nb;
    cap = ncap;
  }
  const bool failed = !buf || ferror(f);
  fclose(f);
  if (failed) {
    free(buf);
    return VM_VOID(); // okuma hatasi (or. dizin): acilamamakla ayni sozlesme
  }

  // Create ObjString (copies char*)
  ObjString *ostr = vm_alloc_string_aot(nullptr, buf, (int)len);
  free(buf);

  return VM_OBJ(ostr);
}

VMValue aot_read_file_ptr(VMValue *path_ptr) {
  if (!path_ptr)
    return VM_VOID();
  return aot_read_file(*path_ptr);
}

// aot_sys_run(cmd) -> int : run a shell command, stream its output live to the
// inherited stdio, and return the process exit code (0 = success, -1 on
// launch failure). Backs the `sys_run(cmd: str): int` builtin (drives winget).
VMValue aot_sys_run(VMValue cmd_val) {
  if (!IS_STRING(cmd_val))
    return VM_INT(-1);
  const char *cmd = AS_STRING(cmd_val)->chars;
  int rc = system(cmd);
  if (rc == -1)
    return VM_INT(-1);
#ifdef _WIN32
  // system() already yields the command's exit code on Windows.
  return VM_INT(rc);
#else
  // POSIX: unwrap the wait-status into the plain exit code.
  return VM_INT(WEXITSTATUS(rc));
#endif
}

VMValue aot_sys_run_ptr(VMValue *cmd_ptr) {
  if (!cmd_ptr)
    return VM_INT(-1);
  return aot_sys_run(*cmd_ptr);
}

// aot_sys_lang() -> str : the OS UI language as a lowercase ISO-639 code
// ("tr", "en", "de", ...). Backs sys_lang(), used for app localization.
// Returns "" if it can't be determined.
VMValue aot_sys_lang(void) {
  char code[16];
  code[0] = '\0';
#ifdef _WIN32
  LANGID lid = GetUserDefaultUILanguage();
  wchar_t wbuf[16];
  if (GetLocaleInfoW(MAKELCID(lid, SORT_DEFAULT), LOCALE_SISO639LANGNAME, wbuf,
                     16) > 0) {
    int k = 0;
    while (wbuf[k] && k < 15) { code[k] = (char)wbuf[k]; k++; }
    code[k] = '\0';
  }
#else
  const char *l = getenv("LC_ALL");
  if (!l || !*l) l = getenv("LC_MESSAGES");
  if (!l || !*l) l = getenv("LANG");
  if (l && *l) {
    int k = 0;
    while (l[k] && l[k] != '_' && l[k] != '.' && k < 15) { code[k] = l[k]; k++; }
    code[k] = '\0';
  }
#endif
  for (int k = 0; code[k]; k++) {
    if (code[k] >= 'A' && code[k] <= 'Z') code[k] = (char)(code[k] + 32);
  }
  ObjString *s = aot_allocate_string(code, (int)strlen(code));
  return VM_OBJ((Obj *)s);
}

// aot_read_key() -> str : block for a single keypress (no Enter, no echo) and
// return its name. Arrow keys -> "up"/"down"/"left"/"right"; other specials ->
// "enter"/"esc"/"backspace"/"tab"/"space"; printable keys -> the character
// itself. Backs the `read_key(): str` builtin used to build interactive TUIs.
VMValue aot_read_key() {
  char name[16];
  name[0] = '\0';

#ifdef _WIN32
  int c = _getch();
  if (c == 0 || c == 0xE0) {
    // Extended key: a second _getch() carries the scan code.
    int c2 = _getch();
    switch (c2) {
      case 72: strcpy(name, "up");    break;
      case 80: strcpy(name, "down");  break;
      case 75: strcpy(name, "left");  break;
      case 77: strcpy(name, "right"); break;
      default: name[0] = '\0';        break;
    }
  } else if (c == 13) strcpy(name, "enter");
  else if (c == 27)   strcpy(name, "esc");
  else if (c == 8)    strcpy(name, "backspace");
  else if (c == 9)    strcpy(name, "tab");
  else if (c == 32)   strcpy(name, "space");
  else if (c == 3)    strcpy(name, "esc");   // Ctrl-C -> treat as quit signal
  else { name[0] = (char)c; name[1] = '\0'; }
#else
  struct termios oldt, newt;
  if (tcgetattr(STDIN_FILENO, &oldt) != 0) {
    // Not a TTY (e.g. piped stdin): fall back to a plain byte read.
    int ch = getchar();
    if (ch == EOF) { ObjString *e = aot_allocate_string("", 0); return VM_OBJ((Obj *)e); }
    if (ch == '\n' || ch == '\r') strcpy(name, "enter");
    else if (ch == 32) strcpy(name, "space");
    else { name[0] = (char)ch; name[1] = '\0'; }
    ObjString *s0 = aot_allocate_string(name, (int)strlen(name));
    return VM_OBJ((Obj *)s0);
  }
  newt = oldt;
  newt.c_lflag &= ~(ICANON | ECHO);
  newt.c_cc[VMIN] = 1;
  newt.c_cc[VTIME] = 0;
  tcsetattr(STDIN_FILENO, TCSANOW, &newt);

  unsigned char c = 0;
  if (read(STDIN_FILENO, &c, 1) != 1) {
    tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
    ObjString *e = aot_allocate_string("", 0);
    return VM_OBJ((Obj *)e);
  }

  if (c == 27) {
    // Escape: maybe an arrow-key CSI sequence (ESC [ A/B/C/D). Read the rest
    // with a short timeout so a bare ESC still resolves to "esc".
    newt.c_cc[VMIN] = 0;
    newt.c_cc[VTIME] = 1;  // 100ms
    tcsetattr(STDIN_FILENO, TCSANOW, &newt);
    unsigned char seq0 = 0, seq1 = 0;
    int n0 = read(STDIN_FILENO, &seq0, 1);
    int n1 = (n0 == 1) ? read(STDIN_FILENO, &seq1, 1) : 0;
    if (n0 == 1 && n1 == 1 && seq0 == '[') {
      switch (seq1) {
        case 'A': strcpy(name, "up");    break;
        case 'B': strcpy(name, "down");  break;
        case 'C': strcpy(name, "right"); break;
        case 'D': strcpy(name, "left");  break;
        default:  strcpy(name, "esc");   break;
      }
    } else {
      strcpy(name, "esc");
    }
  } else if (c == '\n' || c == '\r') strcpy(name, "enter");
  else if (c == 127 || c == 8)       strcpy(name, "backspace");
  else if (c == 9)                   strcpy(name, "tab");
  else if (c == 32)                  strcpy(name, "space");
  else { name[0] = (char)c; name[1] = '\0'; }

  tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
#endif

  ObjString *str = aot_allocate_string(name, (int)strlen(name));
  return VM_OBJ((Obj *)str);
}

// aot_term_width() -> int : column count of the controlling terminal. Backs the
// `term_width(): int` builtin used for responsive TUI layout. Returns 80 when
// the size can't be queried (piped/non-TTY, redirected output).
VMValue aot_term_width(void) {
#ifdef _WIN32
  CONSOLE_SCREEN_BUFFER_INFO csbi;
  if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &csbi)) {
    int w = csbi.srWindow.Right - csbi.srWindow.Left + 1;
    if (w > 0) return VM_INT((int64_t)w);
  }
  return VM_INT(80);
#else
  struct winsize ws;
  if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0)
    return VM_INT((int64_t)ws.ws_col);
  return VM_INT(80);
#endif
}

// aot_term_height() -> int : row count of the controlling terminal. Backs the
// `term_height(): int` builtin. Returns 24 when the size can't be queried.
VMValue aot_term_height(void) {
#ifdef _WIN32
  CONSOLE_SCREEN_BUFFER_INFO csbi;
  if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &csbi)) {
    int h = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
    if (h > 0) return VM_INT((int64_t)h);
  }
  return VM_INT(24);
#else
  struct winsize ws;
  if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0)
    return VM_INT((int64_t)ws.ws_row);
  return VM_INT(24);
#endif
}

// aot_read_key_timeout(ms) -> str : like aot_read_key(), but waits at most `ms`
// milliseconds for a keypress. Returns "" (empty string) if the timeout elapses
// with no key. Backs `read_key_timeout(ms: int): str`, which turns a blocking
// menu loop into a live/animated render loop (spinners, progress, auto-refresh).
VMValue aot_read_key_timeout(VMValue ms_val) {
  int ms = IS_INT(ms_val) ? (int)AS_INT(ms_val) : 0;
  if (ms < 0) ms = 0;
  char name[16];
  name[0] = '\0';

#ifdef _WIN32
  // Poll _kbhit() in small slices until a key is waiting or the budget runs out.
  int waited = 0;
  while (!_kbhit()) {
    if (waited >= ms) {
      ObjString *e = aot_allocate_string("", 0);
      return VM_OBJ((Obj *)e);
    }
    int step = (ms - waited < 10) ? (ms - waited) : 10;
    if (step <= 0) step = 1;
    Sleep((DWORD)step);
    waited += step;
  }
  int c = _getch();
  if (c == 0 || c == 0xE0) {
    int c2 = _getch();
    switch (c2) {
      case 72: strcpy(name, "up");    break;
      case 80: strcpy(name, "down");  break;
      case 75: strcpy(name, "left");  break;
      case 77: strcpy(name, "right"); break;
      default: name[0] = '\0';        break;
    }
  } else if (c == 13) strcpy(name, "enter");
  else if (c == 27)   strcpy(name, "esc");
  else if (c == 8)    strcpy(name, "backspace");
  else if (c == 9)    strcpy(name, "tab");
  else if (c == 32)   strcpy(name, "space");
  else if (c == 3)    strcpy(name, "esc");   // Ctrl-C -> quit signal
  else { name[0] = (char)c; name[1] = '\0'; }
#else
  struct termios oldt, newt;
  if (tcgetattr(STDIN_FILENO, &oldt) != 0) {
    // Not a TTY: timed single-key input isn't meaningful; report empty.
    ObjString *e = aot_allocate_string("", 0);
    return VM_OBJ((Obj *)e);
  }
  newt = oldt;
  newt.c_lflag &= ~(ICANON | ECHO);
  newt.c_cc[VMIN] = 0;
  newt.c_cc[VTIME] = 0;
  tcsetattr(STDIN_FILENO, TCSANOW, &newt);

  fd_set fds;
  FD_ZERO(&fds);
  FD_SET(STDIN_FILENO, &fds);
  struct timeval tv;
  tv.tv_sec = ms / 1000;
  tv.tv_usec = (ms % 1000) * 1000;
  int r = select(STDIN_FILENO + 1, &fds, nullptr, nullptr, &tv);
  if (r <= 0) {
    tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
    ObjString *e = aot_allocate_string("", 0);
    return VM_OBJ((Obj *)e);
  }

  unsigned char c = 0;
  if (read(STDIN_FILENO, &c, 1) != 1) {
    tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
    ObjString *e = aot_allocate_string("", 0);
    return VM_OBJ((Obj *)e);
  }

  if (c == 27) {
    // Possible arrow-key CSI (ESC [ A/B/C/D); gather the tail with a short wait.
    newt.c_cc[VMIN] = 0;
    newt.c_cc[VTIME] = 1;  // 100ms
    tcsetattr(STDIN_FILENO, TCSANOW, &newt);
    unsigned char seq0 = 0, seq1 = 0;
    int n0 = read(STDIN_FILENO, &seq0, 1);
    int n1 = (n0 == 1) ? read(STDIN_FILENO, &seq1, 1) : 0;
    if (n0 == 1 && n1 == 1 && seq0 == '[') {
      switch (seq1) {
        case 'A': strcpy(name, "up");    break;
        case 'B': strcpy(name, "down");  break;
        case 'C': strcpy(name, "right"); break;
        case 'D': strcpy(name, "left");  break;
        default:  strcpy(name, "esc");   break;
      }
    } else {
      strcpy(name, "esc");
    }
  } else if (c == '\n' || c == '\r') strcpy(name, "enter");
  else if (c == 127 || c == 8)       strcpy(name, "backspace");
  else if (c == 9)                   strcpy(name, "tab");
  else if (c == 32)                  strcpy(name, "space");
  else { name[0] = (char)c; name[1] = '\0'; }

  tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
#endif

  ObjString *str = aot_allocate_string(name, (int)strlen(name));
  return VM_OBJ((Obj *)str);
}

VMValue aot_read_key_timeout_ptr(VMValue *ms_ptr) {
  if (!ms_ptr) {
    ObjString *e = aot_allocate_string("", 0);
    return VM_OBJ((Obj *)e);
  }
  return aot_read_key_timeout(*ms_ptr);
}

// ---------------------------------------------------------------------------
// Terminal display-width helpers (wcwidth-like). TulparLang strings are raw
// UTF-8 bytes, so length()/substring() are byte-oriented and can't be used to
// align columns that contain non-ASCII text, box-drawing glyphs, emoji, or
// ANSI colour escapes. These back display_width()/fit_width(), the building
// blocks for correct TUI layout.
// ---------------------------------------------------------------------------

// Column width of a single Unicode code point (0 for combining/zero-width,
// 2 for East-Asian-Wide & most emoji, 1 otherwise).
static int tulpar_cp_width(unsigned int cp) {
  if (cp == 0)
    return 0;
  if ((cp >= 0x0300 && cp <= 0x036F) || // combining diacritical marks
      (cp >= 0x0483 && cp <= 0x0489) || (cp >= 0x1AB0 && cp <= 0x1AFF) ||
      (cp >= 0x1DC0 && cp <= 0x1DFF) || (cp >= 0x20D0 && cp <= 0x20FF) ||
      (cp >= 0xFE20 && cp <= 0xFE2F) || cp == 0x200B || cp == 0x200C ||
      cp == 0x200D || cp == 0xFEFF)
    return 0;
  if ((cp >= 0x1100 && cp <= 0x115F) || // Hangul Jamo
      (cp >= 0x2E80 && cp <= 0x303E) || // CJK radicals .. symbols
      (cp >= 0x3041 && cp <= 0x33FF) || // Hiragana .. CJK compat
      (cp >= 0x3400 && cp <= 0x4DBF) || // CJK Ext A
      (cp >= 0x4E00 && cp <= 0x9FFF) || // CJK Unified
      (cp >= 0xA000 && cp <= 0xA4CF) || // Yi
      (cp >= 0xAC00 && cp <= 0xD7A3) || // Hangul syllables
      (cp >= 0xF900 && cp <= 0xFAFF) || // CJK compat ideographs
      (cp >= 0xFE30 && cp <= 0xFE4F) || // CJK compat forms
      (cp >= 0xFF00 && cp <= 0xFF60) || // Fullwidth forms
      (cp >= 0xFFE0 && cp <= 0xFFE6) ||
      (cp >= 0x1F000 && cp <= 0x1FAFF) || // emoji, symbols, pictographs
      (cp >= 0x20000 && cp <= 0x3FFFD))   // CJK Ext B+
    return 2;
  return 1;
}

// Decode one UTF-8 code point at s[i]; returns bytes consumed, writes *cp.
static int tulpar_utf8_decode(const char *s, int len, int i, unsigned int *cp) {
  unsigned char c = (unsigned char)s[i];
  if (c < 0x80) {
    *cp = c;
    return 1;
  }
  if ((c >> 5) == 0x6 && i + 1 < len) {
    *cp = ((c & 0x1F) << 6) | ((unsigned char)s[i + 1] & 0x3F);
    return 2;
  }
  if ((c >> 4) == 0xE && i + 2 < len) {
    *cp = ((c & 0x0F) << 12) | (((unsigned char)s[i + 1] & 0x3F) << 6) |
          ((unsigned char)s[i + 2] & 0x3F);
    return 3;
  }
  if ((c >> 3) == 0x1E && i + 3 < len) {
    *cp = ((c & 0x07) << 18) | (((unsigned char)s[i + 1] & 0x3F) << 12) |
          (((unsigned char)s[i + 2] & 0x3F) << 6) |
          ((unsigned char)s[i + 3] & 0x3F);
    return 4;
  }
  *cp = c; // invalid lead byte: treat as one width-1 unit
  return 1;
}

// If s[i] begins an ANSI escape (ESC or ESC [ ... final), return its byte
// length; otherwise 0. Escapes contribute 0 display columns.
static int tulpar_ansi_len(const char *s, int len, int i) {
  if ((unsigned char)s[i] != 0x1b)
    return 0;
  int j = i + 1;
  if (j < len && s[j] == '[') {
    j++;
    while (j < len &&
           !((unsigned char)s[j] >= 0x40 && (unsigned char)s[j] <= 0x7E))
      j++;
    if (j < len)
      j++; // consume final byte
  } else if (j < len) {
    j++; // lone ESC + next byte
  }
  return j - i;
}

static int tulpar_display_width_impl(const char *s, int len) {
  int w = 0, i = 0;
  while (i < len) {
    int a = tulpar_ansi_len(s, len, i);
    if (a > 0) {
      i += a;
      continue;
    }
    unsigned int cp = 0;
    int n = tulpar_utf8_decode(s, len, i, &cp);
    w += tulpar_cp_width(cp);
    i += n;
  }
  return w;
}

// aot_display_width(s) -> int : terminal column width of s (ANSI-aware,
// UTF-8/wide-char-aware). Backs `display_width(s: str): int`.
VMValue aot_display_width(VMValue s_val) {
  if (!IS_STRING(s_val))
    return VM_INT(0);
  ObjString *s = AS_STRING(s_val);
  return VM_INT((int64_t)tulpar_display_width_impl(s->chars, s->length));
}

VMValue aot_display_width_ptr(VMValue *p) {
  if (!p)
    return VM_INT(0);
  return aot_display_width(*p);
}

// aot_fit_width(s, width) -> str : return s fitted to exactly `width` display
// columns — truncated at a code-point boundary with a trailing "…" if too
// long, or right-padded with spaces if too short. ANSI escapes pass through
// and count as 0. Backs `fit_width(s: str, width: int): str`.
VMValue aot_fit_width(VMValue s_val, VMValue w_val) {
  if (!IS_STRING(s_val))
    return s_val;
  int width = IS_INT(w_val) && AS_INT(w_val) > 0 ? dizgi_boyu((size_t)AS_INT(w_val)) : 0;
  ObjString *s = AS_STRING(s_val);
  const char *p = s->chars;
  int len = s->length;
  int total = tulpar_display_width_impl(p, len);

  if (total <= width) {
    ObjString *y = aot_dizgi_yeri(dizgi_boyu((size_t)len + (size_t)(width - total)));
    if (!y) return s_val;
    memcpy(y->chars, p, (size_t)len);
    memset(y->chars + len, ' ', (size_t)(y->length - len));
    return VM_OBJ((Obj *)y);
  }
  std::string out;
  {
    int budget = width > 0 ? width - 1 : 0; // reserve 1 col for the ellipsis
    int w = 0, i = 0;
    while (i < len) {
      int a = tulpar_ansi_len(p, len, i);
      if (a > 0) {
        out.append(p + i, (size_t)a);
        i += a;
        continue;
      }
      unsigned int cp = 0;
      int n = tulpar_utf8_decode(p, len, i, &cp);
      int cw = tulpar_cp_width(cp);
      if (w + cw > budget)
        break;
      out.append(p + i, (size_t)n);
      w += cw;
      i += n;
    }
    if (width > 0) {
      out.append("\xE2\x80\xA6"); // U+2026 HORIZONTAL ELLIPSIS
      w += 1;
    }
    for (int k = w; k < width; k++)
      out.push_back(' ');
  }

  ObjString *res = aot_allocate_string(out.c_str(), dizgi_boyu(out.size()));
  return VM_OBJ((Obj *)res);
}

VMValue aot_fit_width_ptr(VMValue *a, VMValue *b) {
  if (!a || !b)
    return VM_VOID();
  return aot_fit_width(*a, *b);
}

// aot_ord(s, i) -> int : the unsigned byte value (0-255) at byte index i of s,
// or -1 if i is out of range. Byte-level access — TulparLang strings are UTF-8
// byte sequences and length()/substring() are byte-based, so `ord` is the
// missing primitive for hand-rolled UTF-8 handling (e.g. deleting a whole
// multi-byte code point: walk back over continuation bytes 0x80-0xBF).
// Backs `ord(s: str, i: int): int`.
VMValue aot_ord(VMValue s_val, VMValue i_val) {
  if (!IS_STRING(s_val))
    return VM_INT(-1);
  ObjString *s = AS_STRING(s_val);
  int idx = IS_INT(i_val) ? idx_doyur(AS_INT(i_val)) : -1;
  if (idx < 0 || idx >= s->length)
    return VM_INT(-1);
  return VM_INT((int64_t)(unsigned char)s->chars[idx]);
}

// aot_chr(c) -> str : tek baytlık dize. `ord`un tersi ve dilin bir
// asimetrisiydi: kod → karakter dönüşümü yoktu, bu yüzden metin girişi yazan
// kod (sahne editörünün metin alanı) Tulpar tarafında bir ASCII tablosu
// taşımak zorunda kalıyordu.
//
// Bayt düzeyinde: TulparLang dizeleri UTF-8 bayt dizisi ve length()/substring()
// bayt tabanlı, yani `ord` ile birebir eş. Aralık dışı (0-255 değilse) boş
// dize — sessizce çöp bayt üretmek metni bozardı.
VMValue aot_chr(VMValue c_val) {
  if (!IS_INT(c_val)) return VM_OBJ((Obj *)aot_allocate_string("", 0));
  int64_t c = AS_INT(c_val);
  if (c < 0 || c > 255) return VM_OBJ((Obj *)aot_allocate_string("", 0));
  return VM_OBJ((Obj *)tek_karakter_dizgisi((unsigned char)c));
}

VMValue aot_chr_ptr(VMValue *a) {
  if (!a) return VM_OBJ((Obj *)aot_allocate_string("", 0));
  return aot_chr(*a);
}

VMValue aot_ord_ptr(VMValue *a, VMValue *b) {
  if (!a || !b)
    return VM_INT(-1);
  return aot_ord(*a, *b);
}

// ---------------------------------------------------------------------------
// High-level terminal / TUI helpers. These hide all raw ANSI escape sequences
// behind clean builtins so TulparLang apps read like Python: screen_open(),
// screen_render(frame), screen_close(), style(text, "bold cyan"). The tricky
// flicker-free details (alternate screen, synchronized output, cursor home,
// no trailing newline, line-wrap off) live here in one place, not in user code.
// ---------------------------------------------------------------------------

// aot_screen_open() : enter the alternate screen buffer, disable line-wrap,
// clear it and hide the cursor — the correct setup for a full-screen TUI.
VMValue aot_screen_open(void) {
  fputs("\x1b[?1049h\x1b[?7l\x1b[2J\x1b[H\x1b[?25l", stdout);
  fflush(stdout);
  return VM_VOID();
}

// aot_screen_close() : restore line-wrap, leave the alternate screen and show
// the cursor again.
VMValue aot_screen_close(void) {
  fputs("\x1b[?7h\x1b[?1049l\x1b[?25h", stdout);
  fflush(stdout);
  return VM_VOID();
}

// aot_screen_render(frame) : draw one full frame with zero flicker. The frame
// is wrapped in a synchronized-output block (the terminal swaps it atomically,
// no tearing), the cursor is homed first (so the frame overwrites in place with
// no scroll), and anything left below is cleared. The frame is written verbatim
// with NO trailing newline, so it can never scroll the screen.
VMValue aot_screen_render(VMValue s_val) {
  if (!IS_STRING(s_val))
    return VM_VOID();
  ObjString *s = AS_STRING(s_val);
  fputs("\x1b[?2026h\x1b[H", stdout);
  fwrite(s->chars, 1, (size_t)s->length, stdout);
  fputs("\x1b[J\x1b[?2026l", stdout);
  fflush(stdout);
  return VM_VOID();
}

VMValue aot_screen_render_ptr(VMValue *p) {
  if (!p)
    return VM_VOID();
  return aot_screen_render(*p);
}

// Map a colour name to its SGR base code (foreground unless bg). -1 if unknown.
static int tulpar_sgr_color(const std::string &name, bool bg) {
  static const char *n8[] = {"black", "red",     "green", "yellow",
                             "blue",  "magenta", "cyan",  "white"};
  for (int i = 0; i < 8; i++)
    if (name == n8[i])
      return (bg ? 40 : 30) + i;
  if (name == "gray" || name == "grey")
    return bg ? 100 : 90;
  return -1;
}

// aot_style(text, spec) : wrap text in ANSI SGR attributes named by a
// space-separated spec, then reset. Recognised tokens: bold, dim, italic,
// underline, invert/reverse; colour names (black red green yellow blue magenta
// cyan white gray); bright-<colour> for the fg bright variant; on-<colour> for
// the background. Unknown tokens are ignored. Lets apps colour text without
// ever writing an escape sequence.
VMValue aot_style(VMValue s_val, VMValue spec_val) {
  if (!IS_STRING(s_val))
    return s_val;
  std::string spec = IS_STRING(spec_val) ? AS_STRING(spec_val)->chars : "";
  std::string codes;
  auto add = [&](const std::string &c) {
    if (!codes.empty())
      codes += ";";
    codes += c;
  };

  size_t i = 0, n = spec.size();
  while (i < n) {
    while (i < n && spec[i] == ' ')
      i++;
    size_t j = i;
    while (j < n && spec[j] != ' ')
      j++;
    std::string tok = spec.substr(i, j - i);
    i = j;
    if (tok.empty())
      continue;
    if (tok == "bold")
      add("1");
    else if (tok == "dim")
      add("2");
    else if (tok == "italic")
      add("3");
    else if (tok == "underline")
      add("4");
    else if (tok == "invert" || tok == "reverse")
      add("7");
    else if (tok.rfind("on-", 0) == 0) {
      int c = tulpar_sgr_color(tok.substr(3), true);
      if (c >= 0)
        add(std::to_string(c));
    } else if (tok.rfind("bright-", 0) == 0) {
      static const char *n8[] = {"black", "red",     "green", "yellow",
                                 "blue",  "magenta", "cyan",  "white"};
      std::string cn = tok.substr(7);
      for (int k = 0; k < 8; k++)
        if (cn == n8[k]) {
          add(std::to_string(90 + k));
          break;
        }
    } else {
      int c = tulpar_sgr_color(tok, false);
      if (c >= 0)
        add(std::to_string(c));
    }
  }

  std::string out;
  if (!codes.empty()) {
    out = "\x1b[";
    out += codes;
    out += "m";
  }
  out.append(AS_STRING(s_val)->chars, (size_t)AS_STRING(s_val)->length);
  if (!codes.empty())
    out += "\x1b[0m";

  ObjString *res = aot_allocate_string(out.c_str(), dizgi_boyu(out.size()));
  return VM_OBJ((Obj *)res);
}

VMValue aot_style_ptr(VMValue *a, VMValue *b) {
  if (!a || !b)
    return VM_VOID();
  return aot_style(*a, *b);
}

VMValue aot_write_file(VMValue path_val, VMValue content_val) {
  if (!IS_STRING(path_val) || !IS_STRING(content_val))
    return VM_BOOL(false);
  const char *path = AS_STRING(path_val)->chars;
  const char *content = AS_STRING(content_val)->chars;
  int len = AS_STRING(content_val)->length;

  // The documented contract (typeinfer + LSP) is `-> bool`; returning VOID
  // made a failed write (bad path, no permission, disk full) look identical
  // to success. True only when the file opened AND every byte landed.
  FILE *f = fopen(path, "wb");
  if (!f)
    return VM_BOOL(false);
  size_t wrote = fwrite(content, 1, len, f);
  int close_ok = (fclose(f) == 0);
  return VM_BOOL(wrote == (size_t)len && close_ok);
}

VMValue aot_write_file_ptr(VMValue *path_ptr, VMValue *content_ptr) {
  if (!path_ptr || !content_ptr)
    return VM_BOOL(false);
  return aot_write_file(*path_ptr, *content_ptr);
}

VMValue aot_append_file(VMValue path_val, VMValue content_val) {
  if (!IS_STRING(path_val) || !IS_STRING(content_val))
    return VM_BOOL(false);
  const char *path = AS_STRING(path_val)->chars;
  const char *content = AS_STRING(content_val)->chars;
  int len = AS_STRING(content_val)->length;

  FILE *f = fopen(path, "ab");
  if (!f)
    return VM_BOOL(false);
  size_t wrote = fwrite(content, 1, len, f);
  int close_ok = (fclose(f) == 0);
  return VM_BOOL(wrote == (size_t)len && close_ok);
}

VMValue aot_append_file_ptr(VMValue *path_ptr, VMValue *content_ptr) {
  if (!path_ptr || !content_ptr)
    return VM_BOOL(false);
  return aot_append_file(*path_ptr, *content_ptr);
}

// `file_exists(path)` — DOSYA YA DA DIZIN. Belgesi ("Dosya/dizin var mi?")
// bunu soyluyordu ama uygulama `fopen(path, "r")` ile bakiyordu ve fopen bir
// DIZINDE Windows'ta BASARISIZ olur (Linux/glibc'de basarili olur, okuma
// denenmedigi surece). Yani ayni cagri Linux'ta true, Windows'ta false
// donuyordu — sessiz bir platform ayrismasi. OLCULDU 2026-09-21: Windows CI
// icin yazilan `file_exists("C:/Windows")` kontrolu bu yuzden HIC
// tetiklenmedi ve onun korudugu dal sessizce atlandi.
//
// `stat` ikisini de dogru yanitliyor ve mevcut cagiranlari bozmuyor:
// duzenli dosya icin davranis aynen ayni kaliyor.
VMValue aot_file_exists(VMValue path_val) {
  if (!IS_STRING(path_val))
    return VM_BOOL(false);
  const char *path = AS_STRING(path_val)->chars;
  return VM_BOOL(tulpar_path_exists(path));
}

VMValue aot_file_exists_ptr(VMValue *path_ptr) {
  if (!path_ptr)
    return VM_BOOL(false);
  return aot_file_exists(*path_ptr);
}

// sha256(s: str) -> str — lowercase 64-char hex digest of the input
// bytes. Wraps the same `tulpar::sha256_hex` helper the package
// manager and update-cmd already use; the user-facing builtin lets
// .tpr code reach the digest directly (token fingerprints, content
// integrity checks, signed-cookie HMAC building blocks).
//
// Empty string → digest of zero bytes (`e3b0c44...`). Non-string
// argument → empty result; the typeinfer catalog rejects this at
// compile time anyway, so the runtime guard is just defense.
VMValue aot_sha256(VMValue v) {
  if (!IS_STRING(v))
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  ObjString *s = AS_STRING(v);
  std::string hex = tulpar::sha256_hex(s->chars, (size_t)s->length);
  return VM_OBJ((Obj *)aot_allocate_string(hex.data(), dizgi_boyu(hex.size())));
}

VMValue aot_sha256_ptr(VMValue *vp) {
  if (!vp)
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  return aot_sha256(*vp);
}

// gzip_compress(s: str) -> str — gzip (RFC 1952) stream of the input bytes,
// via the in-tree fixed-Huffman DEFLATE in runtime/tulpar_gzip.cpp (no zlib
// dependency, so AOT user binaries stay self-contained). Binary-safe both
// ways: the input is read length-tracked and the compressed bytes (which
// contain NULs) come back as a length-tracked runtime string. Empty result
// on allocation failure or non-string input. Primary consumer: wings
// response compression (Content-Encoding: gzip).
VMValue aot_gzip_compress(VMValue v) {
  if (!IS_STRING(v))
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  ObjString *s = AS_STRING(v);
  unsigned char *out = nullptr;
  size_t out_len = 0;
  if (tulpar_gzip_compress((const unsigned char *)s->chars, (size_t)s->length,
                           &out, &out_len) != 0)
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  VMValue r = VM_OBJ((Obj *)aot_allocate_string((const char *)out, (int)out_len));
  free(out);
  return r;
}

VMValue aot_gzip_compress_ptr(VMValue *vp) {
  if (!vp)
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  return aot_gzip_compress(*vp);
}

// ----- Password KDF: PBKDF2-HMAC-SHA256 -------------------------------------
// Real password hashing (not bare sha256). Self-describing string format:
//   pbkdf2_sha256$<iters>$<salt_hex>$<dk_hex>
// so verify() reads the salt + iteration count back out of the stored value.
// Built on the in-tree SHA-256 (no OpenSSL dependency) so it always works.

static const int kPwIters = 100000; // ~tens of ms; bump over time
static const int kPwSaltLen = 16;
static const int kPwDkLen = 32; // one HMAC-SHA256 block

static void hmac_sha256(const uint8_t *key, size_t keylen, const uint8_t *msg,
                        size_t msglen, uint8_t out[32]) {
  uint8_t k[64];
  memset(k, 0, sizeof(k));
  if (keylen > 64) {
    tulpar::sha256_raw(key, keylen, k); // key = H(key), rest stays 0-padded
  } else {
    memcpy(k, key, keylen);
  }
  uint8_t ipad[64], opad[64];
  for (int i = 0; i < 64; i++) {
    ipad[i] = k[i] ^ 0x36;
    opad[i] = k[i] ^ 0x5c;
  }
  // inner = H(ipad || msg)
  std::string inner_in;
  inner_in.reserve(64 + msglen);
  inner_in.append((const char *)ipad, 64);
  inner_in.append((const char *)msg, msglen);
  uint8_t inner[32];
  tulpar::sha256_raw(inner_in.data(), inner_in.size(), inner);
  // out = H(opad || inner)
  uint8_t outer_in[64 + 32];
  memcpy(outer_in, opad, 64);
  memcpy(outer_in + 64, inner, 32);
  tulpar::sha256_raw(outer_in, 96, out);
}

// PBKDF2 with dkLen == 32 (single block, so T = U1 ^ U2 ^ ... ^ Uc).
static void pbkdf2_sha256(const uint8_t *pw, size_t pwlen, const uint8_t *salt,
                          size_t saltlen, int iters, uint8_t out[32]) {
  std::string blk;
  blk.reserve(saltlen + 4);
  blk.append((const char *)salt, saltlen);
  const uint8_t idx[4] = {0, 0, 0, 1}; // INT_32_BE(1)
  blk.append((const char *)idx, 4);
  uint8_t u[32];
  hmac_sha256(pw, pwlen, (const uint8_t *)blk.data(), blk.size(), u);
  uint8_t t[32];
  memcpy(t, u, 32);
  for (int i = 1; i < iters; i++) {
    hmac_sha256(pw, pwlen, u, 32, u);
    for (int j = 0; j < 32; j++)
      t[j] ^= u[j];
  }
  memcpy(out, t, 32);
}

static std::string to_hex(const uint8_t *b, size_t n) {
  static const char *h = "0123456789abcdef";
  std::string s;
  s.resize(n * 2);
  for (size_t i = 0; i < n; i++) {
    s[i * 2] = h[b[i] >> 4];
    s[i * 2 + 1] = h[b[i] & 0xf];
  }
  return s;
}

static bool from_hex(const std::string &s, std::vector<uint8_t> &out) {
  if (s.size() % 2 != 0)
    return false;
  out.resize(s.size() / 2);
  auto nib = [](char c) -> int {
    if (c >= '0' && c <= '9')
      return c - '0';
    if (c >= 'a' && c <= 'f')
      return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
      return c - 'A' + 10;
    return -1;
  };
  for (size_t i = 0; i < out.size(); i++) {
    int hi = nib(s[i * 2]), lo = nib(s[i * 2 + 1]);
    if (hi < 0 || lo < 0)
      return false;
    out[i] = (uint8_t)((hi << 4) | lo);
  }
  return true;
}

// password_hash(password: str) -> str  (pbkdf2_sha256$iters$salt$dk)
VMValue aot_password_hash(VMValue pwVal) {
  if (!IS_STRING(pwVal))
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  ObjString *pw = AS_STRING(pwVal);

  uint8_t salt[kPwSaltLen];
  std::random_device rd;
  for (int i = 0; i < kPwSaltLen; i++)
    salt[i] = (uint8_t)(rd() & 0xff);

  uint8_t dk[kPwDkLen];
  pbkdf2_sha256((const uint8_t *)pw->chars, (size_t)pw->length, salt, kPwSaltLen,
                kPwIters, dk);

  std::string out = "pbkdf2_sha256$" + std::to_string(kPwIters) + "$" +
                    to_hex(salt, kPwSaltLen) + "$" + to_hex(dk, kPwDkLen);
  return VM_OBJ((Obj *)aot_allocate_string(out.data(), dizgi_boyu(out.size())));
}

VMValue aot_password_hash_ptr(VMValue *vp) {
  if (!vp)
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  return aot_password_hash(*vp);
}

// password_verify(password: str, stored: str) -> bool. Constant-time compare.
VMValue aot_password_verify(VMValue pwVal, VMValue storedVal) {
  if (!IS_STRING(pwVal) || !IS_STRING(storedVal))
    return VM_BOOL(0);
  ObjString *pw = AS_STRING(pwVal);
  ObjString *stored = AS_STRING(storedVal);
  std::string s(stored->chars, (size_t)stored->length);

  // Parse pbkdf2_sha256$iters$salt_hex$dk_hex
  const std::string prefix = "pbkdf2_sha256$";
  if (s.size() < prefix.size() || s.compare(0, prefix.size(), prefix) != 0)
    return VM_BOOL(0);
  size_t p1 = s.find('$', prefix.size());
  if (p1 == std::string::npos)
    return VM_BOOL(0);
  size_t p2 = s.find('$', p1 + 1);
  if (p2 == std::string::npos)
    return VM_BOOL(0);
  int iters = atoi(s.substr(prefix.size(), p1 - prefix.size()).c_str());
  if (iters < 1 || iters > 10000000)
    return VM_BOOL(0);
  std::vector<uint8_t> salt, dk;
  if (!from_hex(s.substr(p1 + 1, p2 - p1 - 1), salt))
    return VM_BOOL(0);
  if (!from_hex(s.substr(p2 + 1), dk))
    return VM_BOOL(0);
  if (dk.size() != kPwDkLen || salt.empty())
    return VM_BOOL(0);

  uint8_t calc[kPwDkLen];
  pbkdf2_sha256((const uint8_t *)pw->chars, (size_t)pw->length, salt.data(),
                salt.size(), iters, calc);

  uint8_t diff = 0;
  for (int i = 0; i < kPwDkLen; i++)
    diff |= (uint8_t)(calc[i] ^ dk[i]);
  return VM_BOOL(diff == 0);
}

VMValue aot_password_verify_ptr(VMValue *pw_ptr, VMValue *stored_ptr) {
  if (!pw_ptr || !stored_ptr)
    return VM_BOOL(0);
  return aot_password_verify(*pw_ptr, *stored_ptr);
}

// hmac_sha256(key: str, msg: str) -> str (lowercase 64-char hex digest).
// Keyed message-authentication primitive (RFC 2104) on top of the in-tree
// SHA-256 — the building block for token signing (JWT HS256, webhook /
// signed-cookie signatures). Deterministic: same (key, msg) → same hex, so
// callers verify by recomputing and constant-time comparing. The raw HMAC
// already backs PBKDF2 above; this just exposes it to .tpr code.
VMValue aot_hmac_sha256(VMValue keyVal, VMValue msgVal) {
  if (!IS_STRING(keyVal) || !IS_STRING(msgVal))
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  ObjString *key = AS_STRING(keyVal);
  ObjString *msg = AS_STRING(msgVal);
  uint8_t mac[32];
  hmac_sha256((const uint8_t *)key->chars, (size_t)key->length,
              (const uint8_t *)msg->chars, (size_t)msg->length, mac);
  std::string hex = to_hex(mac, 32);
  return VM_OBJ((Obj *)aot_allocate_string(hex.data(), dizgi_boyu(hex.size())));
}

VMValue aot_hmac_sha256_ptr(VMValue *key_ptr, VMValue *msg_ptr) {
  if (!key_ptr || !msg_ptr)
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  return aot_hmac_sha256(*key_ptr, *msg_ptr);
}

// secure_token(n: int) -> str
// Cryptographically secure random base62 string of length n. Backed by
// std::random_device (CSPRNG / OS entropy: /dev/urandom etc.) — NOT the
// non-crypto rand()/randint path. Unbiased via rejection sampling (drop bytes
// >= 248 = 4*62 before the % 62). Use for session tokens, salts, etc.
VMValue aot_secure_token(VMValue nVal) {
  int64_t n = IS_INT(nVal) ? AS_INT(nVal)
                           : (IS_FLOAT(nVal) ? (int64_t)AS_FLOAT(nVal) : 32);
  if (n < 1) n = 1;
  if (n > 4096) n = 4096;
  static const char abc[] =
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
  std::random_device rd;
  std::string out;
  out.reserve((size_t)n);
  while ((int64_t)out.size() < n) {
    unsigned int v = rd();
    for (int b = 0; b < 4 && (int64_t)out.size() < n; b++) {
      unsigned char byte = (unsigned char)((v >> (b * 8)) & 0xff);
      if (byte < 248) // 4*62, discard the biased tail
        out += abc[byte % 62];
    }
  }
  return VM_OBJ((Obj *)aot_allocate_string(out.data(), dizgi_boyu(out.size())));
}

VMValue aot_secure_token_ptr(VMValue *n_ptr) {
  VMValue n = n_ptr ? *n_ptr : VM_INT(32);
  return aot_secure_token(n);
}

// ============================================================================
// Exception Handling Runtime (setjmp/longjmp based)
// ============================================================================
#include <setjmp.h>

#define EH_STACK_MAX 64

// Exception-handler context: one try-frame stack + the in-flight exception.
// Historically these were file-scope globals. They are now grouped so each
// async coroutine can carry its OWN handler stack: the async runtime swaps the
// active context on every resume/yield (aot_eh_context_swap) so a throw inside
// a suspended coroutine never longjmps into a sibling's stack frame, and an
// uncaught throw rejects that coroutine's promise instead of escaping. Plain
// (non-async) programs only ever use the default `eh_main` context, so their
// behaviour is unchanged.
//
// MUST be thread_local: under a multi-threaded listener (listen_pool /
// listen_async) each worker runs handlers that may use try/reject. With a
// single shared `eh_main`, two workers would push setjmp frames onto the same
// stack and one worker's aot_throw could longjmp into ANOTHER worker's stack
// frame — undefined behaviour / crash. Per-thread storage gives each worker its
// own try-frame stack. The async event loop runs coroutines on one thread, so
// aot_eh_context_swap still operates on that thread's eh_cur as before.
typedef struct EhContext {
  jmp_buf stack[EH_STACK_MAX];
  int depth;
  VMValue exception;
  int nokta[EH_STACK_MAX];       // try kuruldugunda acik kontrol noktasi sayisi
  int prof_depth[EH_STACK_MAX];  // profilleyici: try kuruldugundaki yigin derinligi
  // Eklenti tabani (RFC acik soru 3, `"on_throw": "exit"`): bu derinligin
  // ALTINDAKI try cerceveleri bir throw'a gorunmez — onlara varmak, istisnanin
  // "exit" isaretli bir C cercevesini asmasi demek. floor'a inen throw
  // yakalanmayan istisna gibi mesaj + exit(1). 0 = taban yok (eski davranis).
  int floor;
  const char *floor_name;  // tabani kuran eklenti fonksiyonu (mesaj icin)
} EhContext;
static int aot_prof_depth(void);          // profilleyici (dosya sonunda)
static void aot_prof_unwind_to(int depth);

static thread_local EhContext eh_main = {};
// Active handler context. nullptr = eh_main: `= &eh_main` (the address of
// another thread_local) is NOT a constant initializer, so the compiler put a
// TLS init guard on every eh_cur access — measured 2026-11-26 as ~0.4 ns on
// the ext-callback hot path (tulpar_ext_call_f64 reads the try depth). With a
// constant nullptr the access is a plain %fs-relative load.
static thread_local EhContext *eh_cur_ = nullptr;
static inline EhContext *eh_ctx() {
  EhContext *c = eh_cur_;
  return c ? c : &eh_main;
}

// Returns pointer to jmp_buf for direct setjmp call
jmp_buf *aot_try_push(void) {
  if (eh_ctx()->depth >= EH_STACK_MAX) {
    fprintf(stderr, "Exception handler stack overflow\n");
    return nullptr;
  }
  EhContext *c = eh_ctx();
  c->prof_depth[c->depth] = aot_prof_depth();
  c->nokta[c->depth] = g_arena_checkpoint_top;
  return &c->stack[c->depth++];
}

void aot_try_pop(void) {
  if (eh_ctx()->depth > 0)
    eh_ctx()->depth--;
}

// Yakalanmayan istisna kancasi: async calisma zamani (runtime/tulpar_async.cpp)
// hata bir await zincirinden geldiyse zinciri basmak icin kurar. Kanca yoksa
// (async hic kullanilmadiysa) davranis ayni.
static void (*g_uncaught_hook)(VMValue) = nullptr;
extern "C" void aot_set_uncaught_hook(void (*hook)(VMValue)) { g_uncaught_hook = hook; }

// Hata yeri ("dosya:satir"): kodgen, firlatabilen cagrinin hemen oncesinde
// yazar, donunce siler (llvm_backend.cpp hata_yeri_isaretle). Duz global: TLS
// macOS/Windows'ta pahali. Is parcacigi acildiysa yarisabilir — yanlis satir
// basmaktansa hic basilmaz.
extern "C" {
const char *aot_hata_yeri = nullptr;
int aot_is_parcacigi_acildi = 0;
}

void aot_throw(VMValue exception) {
  kap_kilidini_birak();
  const char *yer = aot_is_parcacigi_acildi ? nullptr : aot_hata_yeri;
  aot_hata_yeri = nullptr;
  if (eh_ctx()->depth <= eh_ctx()->floor) {
    fprintf(stderr, "Uncaught Exception: ");
    if (IS_STRING(exception)) {
      fprintf(stderr, "%s\n", AS_STRING(exception)->chars);
    } else if (IS_OBJECT(exception)) {
      fprintf(stderr, "<object type=%d>\n", AS_OBJ(exception)->type);
    } else {
      fprintf(stderr, "<value type=%d>\n", exception.type);
    }
    if (yer) fprintf(stderr, "  --> %s\n", yer);
    if (eh_ctx()->floor_name) {
      const char *n = eh_ctx()->floor_name;
      fprintf(stderr, "%s", tulpar::i18n::tr_en(
                                "  (istisna eklenti fonksiyonu '", "  (the exception would cross the C frame of extension function '"));
      fprintf(stderr, "%s%s\n", n, tulpar::i18n::tr_en(
                                      "' C cercevesini asacakti; bildirimde \"on_throw\": \"exit\")",
                                      "'; the manifest says \"on_throw\": \"exit\")"));
    }
    if (g_uncaught_hook) g_uncaught_hook(exception);
    exit(1);
  }
  int target_depth = eh_ctx()->depth - 1;
  eh_ctx()->exception = dongu_noktalarini_topla(exception, eh_ctx()->nokta[target_depth]);
  eh_ctx()->depth = target_depth;
  aot_prof_unwind_to(eh_ctx()->prof_depth[target_depth]);
  longjmp(eh_ctx()->stack[target_depth], 1);
}

// ---- Per-coroutine EH context management (used by runtime/tulpar_async.cpp) -
// A fresh context starts with an empty handler stack. swap() installs `ctx` as
// the active context and returns the previous one, so the async scheduler can
// bracket each coroutine's execution slice and restore the caller's context.
void *aot_eh_context_new(void) {
  EhContext *c = new EhContext();
  c->depth = 0;
  return c;
}
void aot_eh_context_free(void *ctx) { delete static_cast<EhContext *>(ctx); }
void *aot_eh_context_swap(void *ctx) {
  void *prev = eh_ctx();
  eh_cur_ = ctx ? static_cast<EhContext *>(ctx) : nullptr;
  return prev;
}

void aot_throw_ptr(VMValue *exception_ptr) {
  if (!exception_ptr)
    return;
  aot_throw(*exception_ptr);
}

VMValue aot_get_exception(void) { return eh_ctx()->exception; }

// Etkin derinlik: eklenti tabaninin USTUNDEKI try cerceveleri. Ext sinir
// korumasi (tulpar_ext_call_f64 / _cb_call) buna bakar: taban varken ve
// geri cagrinin icinde try yokken 0 — throw dogrudan aot_throw'un
// "yakalanmayan" yoluna gider, C'ye -1 donulmez.
static int aot_eh_depth(void) { return eh_ctx()->depth - eh_ctx()->floor; }

// `"on_throw": "exit"` eklenti cagrisinin cevresi (codegen yalniz bu
// isaretli fonksiyonlarda uretir; digerleri bir sey odemez). `save` cagiranin
// yigininda 16 baytlik yuva: onceki taban oraya, cagridan sonra geri. Ic ice
// cagri sinirsiz — yigin yok. Taban = cagri anindaki derinlik: geri cagrinin
// ICINDE kurulan try'lar normal calisir, disaridakiler gorunmez.
struct TulparExtFloorSave { int floor; const char *name; };
static_assert(sizeof(TulparExtFloorSave) <= 16, "codegen 16 baytlik yuva ayiriyor");
extern "C" void aot_ext_floor_enter(void *save, const char *name) {
  EhContext *c = eh_ctx();
  TulparExtFloorSave *s = static_cast<TulparExtFloorSave *>(save);
  s->floor = c->floor;
  s->name = c->floor_name;
  c->floor = c->depth;
  c->floor_name = name;
}
extern "C" void aot_ext_floor_leave(void *save) {
  EhContext *c = eh_ctx();
  const TulparExtFloorSave *s = static_cast<const TulparExtFloorSave *>(save);
  c->floor = s->floor;
  c->floor_name = s->name;
}

// Codegen her ext cagrisindan sonra tulpar_ext_pending_any sifir degilse
// cagirir: bu iplikte sinirda yakalanmis bir istisna varsa simdi — artik C
// cerceveleri bitmis, Tulpar cercevesindeyiz — yeniden firlatir.
extern "C" void aot_ext_rethrow_pending(void) {
  if (!g_ext_has_pending) return;
  VMValue ex = g_ext_pending;
  g_ext_has_pending = false;
  g_ext_pending = VM_VOID();
  __atomic_sub_fetch(&tulpar_ext_pending_any, 1, __ATOMIC_RELAXED);
  aot_throw(ex);
}

// ============================================
// Time Functions
// ============================================
#include <ctime>

VMValue aot_clock_ms(void) {
  return VM_FLOAT(tulpar_clock_ms());
}

// ============================================================================
// Socket Functions (AOT)
// ============================================================================
// platform_sockets.h already included at top - provides cross-platform socket API
#define tulpar_socket socket_t
#define tulpar_close tulpar_socket_close
#define tulpar_send send
#define tulpar_recv recv
#define tulpar_invalid_socket INVALID_SOCKET_VALUE

VMValue aot_socket_server(VMValue hostVal, VMValue portVal) {
  if (!IS_STRING(hostVal) || !IS_INT(portVal))
    return VM_INT(-1);

  int port = (int)AS_INT(portVal);

  tulpar_net_ignore_sigpipe();
  tulpar_socket server_fd = socket(AF_INET, SOCK_STREAM, 0);
  if (server_fd == tulpar_invalid_socket)
    return VM_INT(-1);

  int opt = 1;
#if defined(_WIN32)
  // Windows'ta SO_REUSEADDR POSIX'teki anlamda DEGIL: portu DINLEYEN baska
  // bir soket varken de bind'e izin veriyor (port "calma"). Asagidaki
  // SO_REUSEPORT notundaki iki Wings sozlesmesi ("acik port doluysa soyle",
  // "8484 doluysa bir sonrakine gec") Windows'ta bu yuzden calismiyordu, ve
  // `build.sh test`te ayni portu paylasan iki ornek ikisi de ayakta kalip
  // probe'u olen surece dusuruyordu (#393). Windows'un varsayilani ikinci
  // dinleyiciyi reddediyor; TIME_WAIT'ten yeniden baslamayi da engellemiyor.
  // Olculdu: tests/port_mesgul.test.tpr (Windows CI, 2026-09-28).
  (void)opt;
#else
  setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt,
             sizeof(opt));
#endif

  // NOTE: SO_REUSEPORT is deliberately NOT set. With it, two unrelated
  // processes could both bind the same port (kernel load-balances), so a
  // second `serve()` on a busy default port would silently *share* it instead
  // of failing — which defeats Wings' "default port busy → try port+1" and
  // "explicit port busy → tell the user" behaviour. No current path needs it:
  // `listen_pool` binds ONE socket and has its worker threads accept() that
  // shared fd, rather than re-binding per worker. SO_REUSEADDR (above) still
  // covers fast restart through TIME_WAIT.

  // Resolve the `host` argument. Previously this was *ignored* and
  // we always bound to `INADDR_ANY`, which is wrong in two ways:
  //
  //   1. A wings user calling `socket_server("127.0.0.1", port)` got
  //      a socket bound to every interface anyway. A dev-only call
  //      that should have stayed strictly local was reachable from
  //      the LAN — a small but real security smell.
  //
  //   2. On Windows, the first time a binary binds a non-loopback
  //      listener Windows Firewall pops "Allow this app to
  //      communicate?" and waits for a user click. Every test run
  //      that builds a fresh binary in a tempdir triggers a fresh
  //      prompt (firewall rules are keyed on the absolute exe path),
  //      which made iterating on benchmarks and smoke tests very
  //      painful. Loopback bindings are exempt from the prompt, so
  //      honouring "127.0.0.1" properly fixes the firewall pain
  //      without any allowlisting or signing.
  //
  // The parse is permissive: unknown / unparseable host strings
  // fall back to ANY rather than failing, so any existing user code
  // passing an odd value keeps the wildcard behaviour it used to get.
  struct sockaddr_in address;
  address.sin_family = AF_INET;
  const char *host_str = AS_STRING(hostVal)->chars;
  if (host_str && (strcmp(host_str, "127.0.0.1") == 0 ||
                   strcmp(host_str, "localhost") == 0)) {
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  } else if (!host_str || host_str[0] == '\0' ||
             strcmp(host_str, "0.0.0.0") == 0 ||
             strcmp(host_str, "::") == 0) {
    address.sin_addr.s_addr = INADDR_ANY;
  } else {
    struct in_addr parsed;
#if PLATFORM_WINDOWS
    if (InetPtonA(AF_INET, host_str, &parsed) == 1) {
#else
    if (inet_pton(AF_INET, host_str, &parsed) == 1) {
#endif
      address.sin_addr = parsed;
    } else {
      address.sin_addr.s_addr = INADDR_ANY;
    }
  }
  address.sin_port = htons((uint16_t)port);

  if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
    tulpar_close(server_fd);
    return VM_INT(-1);
  }

  // Backlog was 3. On any modern Linux with 4+ concurrent connections
  // (e.g. the benchmark harness's 4-worker parallel connect), the
  // accept queue overflows before the server's main thread can drain
  // it; the kernel silently drops the SYN-ACK on the overflow path
  // (default `tcp_abort_on_overflow=0`), the client's `connect()`
  // hangs or fails, and the bench's barrier-on-failure logic aborts
  // every worker — manifesting as 0 rps in the CI HTTP results table
  // for `listen_async` and `listen_pool` (caught the long way on
  // GitHub Actions). SOMAXCONN is the largest backlog the kernel
  // accepts; on Linux 4096+ on modern distros, on Windows it's
  // INT_MAX. Either way it's "as big as the kernel will allow," which
  // is what we want for a long-running server.
  if (listen(server_fd, SOMAXCONN) < 0) {
    tulpar_close(server_fd);
    return VM_INT(-1);
  }
  return VM_INT(server_fd);
}


// Kabul edilen baglantinin IPv4 adresi (ag bayt sirasi), fd ile dizinli.
// accept() adresi zaten veriyor; Wings her istekte `remote_addr` icin
// getpeername cagiriyordu (istek basina bir sistem cagrisi). 0 = bilinmiyor,
// getpeername'e dusulur. accept yazar, socket_close ve socket_client siler:
// yeniden kullanilan fd numarasi eski baglantinin adresini tasiyamaz.
#define PEER_IP_MAX 65536
static std::atomic<uint32_t> g_peer_ip4[PEER_IP_MAX];
static void peer_ip_set(int64_t fd, uint32_t ip) {
  if (fd >= 0 && fd < PEER_IP_MAX)
    g_peer_ip4[fd].store(ip, std::memory_order_relaxed);
}
static uint32_t peer_ip_get(int64_t fd) {
  return fd >= 0 && fd < PEER_IP_MAX
             ? g_peer_ip4[fd].load(std::memory_order_relaxed)
             : 0;
}

VMValue aot_socket_client(VMValue hostVal, VMValue portVal) {
  if (!IS_STRING(hostVal) || !IS_INT(portVal))
    return VM_INT(-1);

  const char *host = AS_STRING(hostVal)->chars;
  int port = (int)AS_INT(portVal);

  tulpar_net_ignore_sigpipe();
  tulpar_socket sock = socket(AF_INET, SOCK_STREAM, 0);
  if (sock == tulpar_invalid_socket)
    return VM_INT(-1);
  peer_ip_set((int64_t)sock, 0);

  struct sockaddr_in serv_addr;
  serv_addr.sin_family = AF_INET;
  serv_addr.sin_port = htons((uint16_t)port);

  if (inet_pton(AF_INET, host, &serv_addr.sin_addr) <= 0) {
    // IP degil: ad cozumle (smtp.example.com gibi). Eskiden burada -1
    // donuyordu, yani socket_client yalniz IP kabul ediyordu.
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo *res = nullptr;
    if (getaddrinfo(host, nullptr, &hints, &res) != 0 || !res) {
      tulpar_close(sock);
      return VM_INT(-1);
    }
    serv_addr.sin_addr = ((struct sockaddr_in *)res->ai_addr)->sin_addr;
    freeaddrinfo(res);
  }

  if (connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
    tulpar_close(sock);
    return VM_INT(-1);
  }
  return VM_INT(sock);
}

VMValue aot_socket_accept(VMValue serverFdVal) {
  if (!IS_INT(serverFdVal))
    return VM_INT(-1);
  tulpar_socket server_fd = (tulpar_socket)AS_INT(serverFdVal);

  struct sockaddr_in address;
  socklen_t addrlen = sizeof(address);
  tulpar_socket new_socket =
      accept(server_fd, (struct sockaddr *)&address, &addrlen);
  if (new_socket != tulpar_invalid_socket)
    peer_ip_set((int64_t)new_socket,
                address.sin_family == AF_INET ? address.sin_addr.s_addr : 0);

  // TCP_NODELAY on the accepted socket. Without it, Nagle's algorithm
  // batches small writes (typical for JSON API responses < 1KB) for up
  // to 40ms before flushing — a measurable hit on keep-alive throughput
  // and a latency cliff on request/response benchmarks. Cost: zero;
  // we only ever do one send() per response and don't write multi-byte
  // streams that would benefit from coalescing.
#if PLATFORM_WINDOWS
  if ((int64_t)new_socket != -1) {
    int one = 1;
    setsockopt(new_socket, IPPROTO_TCP, TCP_NODELAY,
               (const char *)&one, sizeof(one));
  }
#else
  if ((int64_t)new_socket >= 0) {
    int one = 1;
    setsockopt(new_socket, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
  }
#endif

  return VM_INT((int64_t)new_socket);
}

// socket_peer_ip(fd) -> str. Resolves the remote (client) address of an
// accepted connection via getpeername()+inet_ntop. Used by the wings /
// router dispatchers to populate `_request["remote_addr"]` so middleware
// (rate limiter, audit logging) can key on the real client instead of a
// hardcoded "127.0.0.1". Returns "" on any error (bad fd, unconnected
// socket, non-IPv4 family) so callers can fall back gracefully.
VMValue aot_socket_peer_ip(VMValue fdVal) {
  if (!IS_INT(fdVal))
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  tulpar_socket fd = (tulpar_socket)AS_INT(fdVal);

  struct sockaddr_in addr;
  addr.sin_addr.s_addr = peer_ip_get(AS_INT(fdVal));
  if (addr.sin_addr.s_addr == 0) {
    socklen_t alen = sizeof(addr);
    if (getpeername(fd, (struct sockaddr *)&addr, &alen) != 0)
      return VM_OBJ((Obj *)aot_allocate_string("", 0));
  }

  // Her istekte kosar: inet_ntop sprintf'ten geciyor (kullanici suresinin
  // ~%6'si idi), dort sekizli elle yazilir.
  char buf[INET_ADDRSTRLEN];
  unsigned char oct[4];
  memcpy(oct, &addr.sin_addr, 4);
  int n = 0;
  for (int i = 0; i < 4; i++) {
    const int o = oct[i];
    if (i) buf[n++] = '.';
    if (o >= 100) buf[n++] = (char)('0' + o / 100);
    if (o >= 10) buf[n++] = (char)('0' + o / 10 % 10);
    buf[n++] = (char)('0' + o % 10);
  }
  buf[n] = '\0';
  return VM_OBJ((Obj *)aot_allocate_string(buf, n));
}

VMValue aot_socket_send(VMValue fdVal, VMValue dataVal) {
  if (!IS_INT(fdVal) || !IS_STRING(dataVal))
    return VM_INT(-1);
  tulpar_socket fd = (tulpar_socket)AS_INT(fdVal);
  ObjString *s = AS_STRING(dataVal);

  ssize_t sent = (ssize_t)tulpar_send(fd, s->chars, s->length, 0);
  return VM_INT((int64_t)sent);
}

// http_poll'un onceden okudugu (http_recv_ready'nin tamponundaki) baytlar varsa
// once onlar; yoksa tulpar_recv. Asagida tanimli.
static ssize_t http_soket_oku(tulpar_socket fd, char *buf, int len);
static bool http_elde_bayt_var(int64_t fd);

VMValue aot_socket_receive(VMValue fdVal, VMValue sizeVal) {
  if (!IS_INT(fdVal) || !IS_INT(sizeVal))
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  tulpar_socket fd = (tulpar_socket)AS_INT(fdVal);
  int size = (int)AS_INT(sizeVal);

  char *buffer = static_cast<char*>(malloc(size + 1));
  if (!buffer)
    return VM_OBJ((Obj *)aot_allocate_string("", 0));

  ssize_t valread = http_soket_oku(fd, buffer, size);
  if (valread < 0)
    valread = 0;
  buffer[valread] = 0;

  ObjString *res = aot_allocate_string(buffer, valread);
  free(buffer);
  return VM_OBJ((Obj *)res);
}

// Returns VMValue rather than void: the AOT codegen calls this through
// an LLVM function pointer typed `(VMValue) -> VMValue`. On Windows
// MinGW64 the void-return / struct-arg variant trips a calling-convention
// mismatch (the SysV-shaped VMValue payload sits in registers the void
// caller expects to be scratch), which manifests as a crash on first
// invocation. Returning VMValue keeps the ABI uniform with every other
// builtin and incurs zero cost — `close()` still happens, we just hand
// back a sentinel zero.
static void http_pending_forget(int64_t fd);

VMValue aot_socket_close(VMValue fdVal) {
  if (IS_INT(fdVal)) {
    http_pending_forget(AS_INT(fdVal));
    peer_ip_set(AS_INT(fdVal), 0);
    tulpar_close((tulpar_socket)AS_INT(fdVal));
  }
  return VM_INT(0);
}

// Set a socket to non-blocking mode. Returns 1 on success, 0 on failure.
// Used by `listen_evented` so accept() and recv() don't park the entire
// event loop when the client hasn't filled its TCP buffers yet.
VMValue aot_socket_set_nonblocking(VMValue fdVal) {
  if (!IS_INT(fdVal))
    return VM_INT(0);
  tulpar_socket fd = (tulpar_socket)AS_INT(fdVal);
  return VM_INT(tulpar_socket_set_nonblocking(fd, 1) == 0 ? 1 : 0);
}

// Poll an array of fds for read-ready events. Input is a Tulpar `json`
// array of integer fds; output is a fresh `json` array of indices into
// the input that have POLLIN | POLLERR | POLLHUP set after the call.
//
// `timeout_ms` follows poll(2) semantics: 0 = non-blocking probe,
// negative = block forever, positive = block up to N ms.
//
// We watch POLLIN only (not POLLOUT) because the simple per-request
// model in `listen_evented` does send() blocking after handler dispatch
// — the trade-off is no partial-write resume, which would matter for
// streaming responses but doesn't for our typical < 64 KiB JSON
// payloads. POLLERR / POLLHUP go straight to "fire" so the loop can
// observe peer disconnect and clean up the slot.
VMValue aot_socket_poll(VMValue fdsVal, VMValue timeoutVal) {
  // Allocator helper: build an ObjArray with the given count of items
  // copied from `src` (or zeros if src is null). Arena-allocated so the
  // per-request reset reclaims memory automatically inside Wings.
  auto make_arr = [](int n, const VMValue *src) -> VMValue {
    ObjArray *a = (ObjArray *)aot_arena_alloc(sizeof(ObjArray));
    a->obj.type = OBJ_ARRAY;
    a->idata = nullptr;
    a->obj.arena_allocated = 1;
    a->obj.ref_count = 1;
    a->obj.is_moved = 0;
    a->capacity = n;
    a->count = n;
    if (n > 0) {
      a->items_ = (VMValue *)aot_arena_alloc(sizeof(VMValue) * (size_t)n);
      if (src) {
        for (int i = 0; i < n; i++) arr_items(a)[i] = src[i];
      }
    } else {
      a->items_ = nullptr;
    }
    return VM_OBJ((Obj *)a);
  };

  if (!IS_ARRAY(fdsVal)) {
    return make_arr(0, nullptr);
  }
  ObjArray *arr = AS_ARRAY(fdsVal);
  int nfds = (int)arr->count;
  if (nfds <= 0) {
    return make_arr(0, nullptr);
  }
  // Cap to a sane maximum; 4096 fds in one Tulpar process is well past
  // what `listen_evented` will ever reach and keeps stack usage bounded.
  if (nfds > 4096) nfds = 4096;

  // Stack buffer for small fd counts (the common case — a server with
  // < 256 concurrent conns) so we don't malloc/free per tick.
  tulpar_pollfd small_buf[256];
  tulpar_pollfd *pfds = (nfds <= 256)
                            ? small_buf
                            : (tulpar_pollfd *)malloc(sizeof(tulpar_pollfd) * (size_t)nfds);
  if (!pfds) {
    return make_arr(0, nullptr);
  }

  for (int i = 0; i < nfds; i++) {
    VMValue v = arr_get(arr, i);
    int64_t fd = IS_INT(v) ? AS_INT(v) : -1;
    pfds[i].fd = (tulpar_socket)fd;
    pfds[i].events = POLLIN;
    pfds[i].revents = 0;
  }

  int timeout_ms = IS_INT(timeoutVal) ? (int)AS_INT(timeoutVal) : 0;
  int rc = tulpar_socket_poll(pfds, (unsigned int)nfds, timeout_ms);

  // Walk results into a stack buffer first; sized to nfds so it always
  // fits even with everything firing at once.
  VMValue stack_ready[256];
  VMValue *ready_buf = (nfds <= 256)
                           ? stack_ready
                           : (VMValue *)malloc(sizeof(VMValue) * (size_t)nfds);
  int ready_count = 0;
  if (rc > 0 && ready_buf) {
    for (int i = 0; i < nfds; i++) {
      if (pfds[i].revents & (POLLIN | POLLERR | POLLHUP)) {
        ready_buf[ready_count++] = VM_INT((int64_t)i);
      }
    }
  }

  VMValue out = make_arr(ready_count, ready_buf);
  if (pfds != small_buf) free(pfds);
  if (ready_buf != stack_ready) free(ready_buf);
  return out;
}


// ============================================================================
// Threading Functions (AOT) - Cross-platform threading
// ============================================================================
#include "../common/platform_threads.h"

// cpu_count() -> int (logical CPUs as seen by the OS)
//
// Exposes `tulpar_get_cpu_count()` (sysconf(_SC_NPROCESSORS_ONLN) on
// POSIX, GetSystemInfo().dwNumberOfProcessors on Windows). Used by
// wings.tpr's `listen_pool` to default its worker count to the
// host's CPU count when the caller didn't explicitly pick one — a
// hardcoded `x8` over-subscribes on a 4-vCPU CI runner and was the
// difference between threading variants beating Node by 1.9× (low
// conc, no over-subscription) and barely 1.2× (high conc, 8 workers
// thrashing on 4 cores).
VMValue aot_cpu_count(void) {
  int n = tulpar_get_cpu_count();
  if (n < 1) n = 1;
  return VM_INT((int64_t)n);
}

// Thread kaydi — ARGUMAN VE SONUCUN EVI (derin kopya sozlesmesi, 2026-09-10)
//
// SOZLESME TEK CUMLE: **kopyayla girer, join'le cikar.**
//
// NEDEN: `thread_create` argumani ONCE dogrudan geciyordu, yani cagiran ile
// isci AYNI heap nesnesini paylasiyordu. Olculdu (FINDINGS T1/T2): korumasiz
// paylasilan durum ne atomik ne gorunur — 8 thread x bir artirma 7 veriyor ve
// spin-wait sonsuza doner. Paylasimi VARSAYILAN yapmak yerine PAHALI VE
// GORUNUR kilmak (C++ std::thread decay-copy, Rust move, Swift Sendable ayni
// cizgi): argumanlar KOPYA girer, paylasmak isteyen `mutex_*` kullanir.
//
// Kopyalanan kume `aot_persist`in kapsadigi kadar: dizgi, dizi, json (ic ice
// dahil — ozyinelemeli kopyalar). Tamsayi/float/bool zaten deger; fd ve
// handle gibi ILKELLER dokunulmadan gecer (examples/37_async_http.tpr
// server_fd'yi boyle gonderiyor ve etkilenmiyor).
//
// SONUC SLOTU: `aot_thread_entry` isciyi cagirirken donusu ZATEN hesapliyordu
// ama ATIYORDU (P20: `thread_join` hep 0 donuyordu). Artik kayda yaziliyor ve
// `thread_join` onu donduruyor — argumanla AYNI marshaling yolundan
// (aot_persist), yani cikan da kopyadir.
//
// HANDLE SOZLESMESI: **join handle'i TUKETIR; ikinci join hatadir; detach
// edilmis handle join edilemez.**
//
// Tutamac tabloda kapanir (tutamac.hpp): ikinci join/detach yakalanabilir
// hatadir, kayit da birakilabilir. Eskiden tutamac kaydin adresiydi; ikinci
// join serbest bellege bakmasin diye kayit hic birakilmiyordu.
typedef struct {
  void *func_ptr;          // Cagrilacak fonksiyon
  VMValue arg;             // KOPYALANMIS arguman
  // Arguman kopyasinin basliklari (cagiranda toplandi): isci baslarken kendi
  // THREAD bolgesine alir, thread bitince birakilir (THREAD YASAM KATMANI).
  std::vector<Obj *> *arg_nesneleri;
  VMValue result;          // Iscinin donusu (kopya)
  tulpar_thread_t thread;  // Isletim sistemi handle'i
  std::atomic<int> birakildi;  // detach ile thread sonu: ikinci gelen kaydi siler
  std::atomic<int> detached;  // YALNIZ detach kaldirir — bkz. entry'deki not
} AOTThreadRec;

// Thread entry point wrapper.
//
// Tulpar user functions are emitted by `codegen_func_def`
// (src/aot/llvm_backend.cpp) with the signature
// `void func(VMValue *result_ptr, VMValue *arg1_ptr, ...)` — every
// argument is a *pointer* to a VMValue, never a VMValue by value.
//
// Two historical bugs lived here:
//   1. The original typedef was `VMValue (*)(VMValue)` (return-by-
//      value). Fixed earlier to `void (*)(VMValue *, VMValue)`.
//   2. The earlier fix STILL passed the argument by value. On Windows
//      x64 MS-ABI, 16-byte VMValue structs are automatically passed
//      by hidden pointer, so the by-value call accidentally matched
//      the codegen'd pointer-taking ABI. On Linux/macOS SysV-ABI,
//      16-byte structs are split into two integer registers — the
//      callee then read those register contents as if they were a
//      pointer, dereferenced garbage, and segfaulted on first arg
//      access. Manifested as `listen_async` / `listen_pool` failing
//      with empty bodies / 0 rps on CI Linux (caught via WSL repro
//      with gdb pointing to `t.wings_pool_worker`'s first instruction).
//
// Fix: declare the typedef with `VMValue *` for the arg and pass
// `&targs->arg`. Now matches the codegen'd ABI on every platform.
// `targs` lives for the duration of this function (free()'d below),
// so taking its address is safe.
#if PLATFORM_WINDOWS
static unsigned __stdcall aot_thread_entry(void *arg) {
#else
static void *aot_thread_entry(void *arg) {
#endif
  AOTThreadRec *rec = (AOTThreadRec *)arg;
  void *yedek_yigin = yigin_koruma_ac(nullptr);
  g_arena_isci = true;  // THREAD omru acik (bkz. "THREAD YASAM KATMANI")
  // Bolge kaplarini thread'in KENDI ilk fiber'inda ilklendir: ilk erisim bir
  // coroutine'de olursa MinGW yikicisini o fiber'a bagliyor (obj_thread_owned
  // notu).
  g_thread_region.clear();
  g_thread_region_set.clear();
  g_region.clear();
  g_region_set.clear();
  g_region_ek.clear();
  if (rec->arg_nesneleri) {
    // Arguman kopyasi THREAD omurlu: global'e yazilirsa kopyalanir, thread
    // bitince birakilir.
    for (Obj *o : *rec->arg_nesneleri) thread_region_track(o);
    delete rec->arg_nesneleri;
    rec->arg_nesneleri = nullptr;
  }

  typedef void (*ThreadFunc)(VMValue *result, VMValue *arg);
  ThreadFunc func = (ThreadFunc)rec->func_ptr;

  if (func) {
    VMValue result = VM_VOID();
    func(&result, &rec->arg);
    // ⚠ `consumed` DEGIL `detached` bakiyoruz. Ilk yazimda `consumed`
    // kullanildi ve JOIN YOLUNU BOZDU: `thread_join` bayragi beklemeden ONCE
    // kaldiriyor, isci onu gorup sonucu atiyordu — join `void` donuyor ve
    // `r["n"]` "gecersiz hedef" hatasi veriyordu. Olcum yakaladi.
    // "Sonucu isteyen var mi" sorusunun dogru bayragi yalnizca detach'in
    // kaldirdigi olan.
    //
    // DETACH ATAR (S7'nin ucuncu cumlesi). Handle detach edilmisse sonucu
    // kimse okumayacak — o hâlde KOPYALAMIYORUZ da. Olculdu (P49): detach
    // edilen isciler join edilenlerden daha cok siziyordu (3,06x vs 2,85x)
    // cunku sonuc yine de kalici depoya kopyalaniyordu ve kimse istemiyordu.
    //
    // JOIN dali burada duzeltilemez: donen deger artik CAGIRANIN ve genel
    // kalici-deger omrune tabi (FINDINGS M2 — `arc_release` AOT yolunda hic
    // cagrilmiyor, deger-basi geri kazanim YOK). O, join'e ozgu bir sizinti
    // degil; genel geri kazanim isiyle birlikte kapanir.
    if (!rec->detached) {
      // Argumanla AYNI marshaling yolu: cikan da KOPYA. Iscinin arenasi
      // kapandiginda cagiran gecerli bir degere bakmali.
      rec->result = aot_persist(result);
    }
  }
  // Sonuc SUREC omurlu kopyada; THREAD omrunun hepsini birak.
  aot_isci_omrunu_bitir();
  yigin_koruma_kapat(yedek_yigin);
  isci_say(-1);
  // join bekliyorsa kaydi o siler; detach edildiyse sonuncu.
  if (rec->birakildi.exchange(1)) delete rec;
#if PLATFORM_WINDOWS
  return 0;
#else
  return nullptr;
#endif
}

// thread_create(func_ptr, arg) -> thread_id
VMValue aot_thread_create(void *func_ptr, VMValue arg) {
  aot_is_parcacigi_acildi = 1;
  tulpar_thread_t thread;

  AOTThreadRec *rec = new (std::nothrow) AOTThreadRec;
  if (!rec)
    return VM_INT(-1);

  rec->func_ptr = func_ptr;
  // DERIN KOPYA: isci kendi kopyasiyla calisir (bkz. AOTThreadRec notu).
  // Basliklar toplanir: kopya iscinin THREAD bolgesine gecer.
  rec->arg_nesneleri = nullptr;
  {
    std::vector<Obj *> *topla = new std::vector<Obj *>();
    std::vector<Obj *> *onceki = g_persist_toplayici;
    const bool onceki_hedef = g_persist_thread_hedef;
    g_persist_toplayici = topla;
    g_persist_thread_hedef = false;
    rec->arg = aot_persist(arg);
    g_persist_toplayici = onceki;
    g_persist_thread_hedef = onceki_hedef;
    if (topla->empty()) delete topla;
    else rec->arg_nesneleri = topla;
  }
  rec->result = VM_VOID();
  rec->birakildi = 0;
  rec->detached = 0;
  isci_say(1);

#if PLATFORM_WINDOWS
  int result = tulpar_thread_create(&thread, (tulpar_thread_func_t)aot_thread_entry, rec);
#else
  int result = tulpar_thread_create(&thread, aot_thread_entry, rec);
#endif
  if (result != 0) {
    isci_say(-1);
    delete rec->arg_nesneleri;
    delete rec;
    return VM_INT(-1);
  }
  rec->thread = thread;

  // Id kaydin TUTAMACI (tutamac.hpp); join/detach kaydi ondan bulur.
  return VM_INT(tutamac_ac(TUTAMAC_THREAD, rec));
}

// thread_join / thread_detach return VMValue (sentinel 0) instead of
// void to dodge the MinGW64 (VMValue) -> void calling-convention bug
// — same fix we applied to `aot_socket_close` earlier. Without this,
// `thread_detach(t)` crashes immediately on first call.
VMValue aot_thread_join(VMValue threadVal) {
  if (!IS_INT(threadVal)) return VM_INT(0);
  AOTThreadRec *rec = (AOTThreadRec *)tutamac_kapat(AS_INT(threadVal), TUTAMAC_THREAD);
  if (!rec) return VM_INT(0);
  tulpar_thread_join(rec->thread);
  // SOZLESMENIN IKINCI YARISI: kopyayla girer, JOIN'LE CIKAR.
  const VMValue sonuc = rec->result;
  delete rec;
  return sonuc;
}

VMValue aot_thread_detach(VMValue threadVal) {
  if (!IS_INT(threadVal)) return VM_INT(0);
  AOTThreadRec *rec = (AOTThreadRec *)tutamac_kapat(AS_INT(threadVal), TUTAMAC_THREAD);
  if (!rec) return VM_INT(0);
  rec->detached = 1;
  tulpar_thread_detach(rec->thread);
  if (rec->birakildi.exchange(1)) delete rec;
  return VM_INT(0);
}

// ============================================================================
// Mutex Functions (AOT) - Cross-platform mutex
// ============================================================================

// mutex_create() -> mutex_ptr (as int64)
// `mutex_destroy` depoyu BIRAKMAZ, yeniden kullanima ayirir: baska bir thread
// tutamaci az once cozmus, kilitlemek uzere olabilir.
static std::vector<tulpar_mutex_t *> &bos_muteksler() {
  static std::vector<tulpar_mutex_t *> *v = new std::vector<tulpar_mutex_t *>();
  return *v;
}
VMValue aot_mutex_create(void) {
  tulpar_mutex_t *mutex = nullptr;
  {
    std::lock_guard<std::mutex> g(tutamac_kilidi());
    if (!bos_muteksler().empty()) {
      mutex = bos_muteksler().back();
      bos_muteksler().pop_back();
    }
  }
  if (!mutex) {
    mutex = static_cast<tulpar_mutex_t *>(malloc(sizeof(tulpar_mutex_t)));
    if (!mutex) return VM_INT(0);
    tulpar_mutex_init(mutex);
  }
  return VM_INT(tutamac_ac(TUTAMAC_MUTEKS, mutex));
}

// VMValue-returning to dodge the same MinGW64 (VMValue) -> void ABI
// quirk that bit `aot_socket_close` and `aot_thread_join`. Returning
// a sentinel zero is free.
VMValue aot_mutex_lock(VMValue mutexVal) {
  if (!IS_INT(mutexVal)) return VM_INT(0);
  tulpar_mutex_t *mutex = (tulpar_mutex_t *)tutamac_coz(AS_INT(mutexVal), TUTAMAC_MUTEKS);
  if (mutex) tulpar_mutex_lock(mutex);
  return VM_INT(0);
}

VMValue aot_mutex_unlock(VMValue mutexVal) {
  if (!IS_INT(mutexVal)) return VM_INT(0);
  tulpar_mutex_t *mutex = (tulpar_mutex_t *)tutamac_coz(AS_INT(mutexVal), TUTAMAC_MUTEKS);
  if (mutex) tulpar_mutex_unlock(mutex);
  return VM_INT(0);
}

VMValue aot_mutex_destroy(VMValue mutexVal) {
  if (!IS_INT(mutexVal)) return VM_INT(0);
  tulpar_mutex_t *mutex = (tulpar_mutex_t *)tutamac_kapat(AS_INT(mutexVal), TUTAMAC_MUTEKS);
  if (mutex && tulpar_mutex_trylock(mutex) == 0) {  // kilitli kalmissa yeniden verilmez
    tulpar_mutex_unlock(mutex);
    std::lock_guard<std::mutex> g(tutamac_kilidi());
    bos_muteksler().push_back(mutex);
  }
  return VM_INT(0);
}

// ============================================================================
// HTTP Parsing Functions (AOT)
// ============================================================================

// Parse HTTP request: returns JSON object with method, path, headers, body
// ----------------------------------------------------------------------------
// Internal helpers for the native HTTP parser.
// ----------------------------------------------------------------------------
//
// Builds a JSON-style object in the AOT arena. Keeps allocation logic
// localised so future parse fields (cookies, multipart, ...) only touch one
// place. Key strings are copied by aot_allocate_string.
ObjObject *aot_http_make_obj(int initial_capacity) {
  ObjObject *o = (ObjObject *)aot_arena_alloc(sizeof(ObjObject));
  o->obj.type = OBJ_OBJECT;
  o->obj.arena_allocated = 1;
  o->obj.is_moved = 0;
  o->obj.struct_tag = 0;
  o->capacity = initial_capacity > 0 ? initial_capacity : 4;
  o->count = 0;
  o->index = nullptr;
  o->keys = (ObjString **)aot_arena_alloc(sizeof(ObjString *) * o->capacity);
  o->values = (VMValue *)aot_arena_alloc(sizeof(VMValue) * o->capacity);
  return o;
}

// Append a key/value to an arena-allocated object. Grows capacity by doubling
// using arena allocs (we cannot realloc arena pointers, so we copy on grow).
void aot_http_obj_set(ObjObject *o, const char *key, int key_len,
                             VMValue val) {
  if (o->count >= o->capacity) {
    int new_cap = o->capacity * 2;
    ObjString **new_keys =
        (ObjString **)kap_tamponu_al((Obj *)o, sizeof(ObjString *) * new_cap);
    VMValue *new_vals =
        (VMValue *)kap_tamponu_al((Obj *)o, sizeof(VMValue) * new_cap);
    memcpy(new_keys, o->keys, sizeof(ObjString *) * o->count);
    memcpy(new_vals, o->values, sizeof(VMValue) * o->count);
    o->keys = new_keys;
    o->values = new_vals;
    o->capacity = new_cap;
  }
  o->keys[o->count] = aot_allocate_string(key, key_len);
  o->values[o->count] = val;
  o->count++;
  obj_index_note(o);
}

void aot_http_obj_set_str(ObjObject *o, const char *key, int klen,
                                        const char *val, int vlen) {
  ObjString *s = aot_allocate_string(val, vlen);
  aot_http_obj_set(o, key, klen, VM_OBJ((Obj *)s));
}

// URL-decode a percent-escaped fragment in place; returns new length.
static int aot_http_url_decode(const char *src, int slen, char *dst) {
  int o = 0;
  for (int i = 0; i < slen; i++) {
    char c = src[i];
    if (c == '+') {
      dst[o++] = ' ';
    } else if (c == '%' && i + 2 < slen) {
      auto hexv = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
        if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
        return -1;
      };
      int hi = hexv(src[i + 1]);
      int lo = hexv(src[i + 2]);
      if (hi >= 0 && lo >= 0) {
        dst[o++] = (char)((hi << 4) | lo);
        i += 2;
      } else {
        dst[o++] = c;
      }
    } else {
      dst[o++] = c;
    }
  }
  return o;
}

// Parse a urlencoded `k1=v1&k2=v2` string into a JSON-style object. Returns a
// fresh ObjObject (always non-null; empty if input is empty/malformed).
static ObjObject *aot_http_parse_query(const char *qs, int qlen) {
  ObjObject *o = aot_http_make_obj(4);
  int i = 0;
  while (i < qlen) {
    int key_start = i;
    while (i < qlen && qs[i] != '=' && qs[i] != '&') i++;
    int key_end = i;
    int val_start = key_end;
    int val_end = key_end;
    if (i < qlen && qs[i] == '=') {
      val_start = i + 1;
      i = val_start;
      while (i < qlen && qs[i] != '&') i++;
      val_end = i;
    }
    if (key_end > key_start) {
      // url-decode key + value into temporary arena buffer.
      char *kbuf = (char *)aot_arena_alloc(key_end - key_start + 1);
      int klen = aot_http_url_decode(qs + key_start, key_end - key_start, kbuf);
      char *vbuf = (char *)aot_arena_alloc((val_end - val_start) + 1);
      int vlen = val_end > val_start
          ? aot_http_url_decode(qs + val_start, val_end - val_start, vbuf)
          : 0;
      aot_http_obj_set_str(o, kbuf, klen, vbuf, vlen);
    }
    if (i < qlen && qs[i] == '&') i++;
  }
  return o;
}

VMValue aot_http_parse_request(VMValue rawRequest) {
  if (!IS_STRING(rawRequest)) {
    return VM_INT(0);
  }

  ObjString *req = AS_STRING(rawRequest);
  const char *data = req->chars;
  int len = req->length;

  ObjObject *result = aot_http_make_obj(8);

  // Parse first line: METHOD PATH HTTP/1.1
  int line_end = 0;
  while (line_end < len && data[line_end] != '\r' && data[line_end] != '\n') {
    line_end++;
  }

  // Method (up to first space)
  int method_end = 0;
  while (method_end < line_end && data[method_end] != ' ') {
    method_end++;
  }
  aot_http_obj_set_str(result, "method", 6, data, method_end);

  // Path (without query)
  int path_start = method_end + 1;
  int path_end = path_start;
  while (path_end < line_end && data[path_end] != ' ' &&
         data[path_end] != '?') {
    path_end++;
  }
  aot_http_obj_set_str(result, "path", 4, data + path_start,
                       path_end - path_start);

  // raw_path (path + query, what the client actually sent)
  int raw_path_end = path_start;
  while (raw_path_end < line_end && data[raw_path_end] != ' ') {
    raw_path_end++;
  }
  aot_http_obj_set_str(result, "raw_path", 8, data + path_start,
                       raw_path_end - path_start);

  // Query: parse `?k=v&...` portion into an object (always present, may be
  // empty). Easier for handlers than asking "did the request have a query?".
  int query_start = path_end;
  int query_end = query_start;
  if (query_start < line_end && data[query_start] == '?') {
    query_start++;
    query_end = query_start;
    while (query_end < line_end && data[query_end] != ' ') {
      query_end++;
    }
  }
  ObjObject *query = aot_http_parse_query(
      data + query_start, query_end > query_start ? query_end - query_start : 0);
  aot_http_obj_set(result, "query", 5, VM_OBJ((Obj *)query));

  // Version (HTTP/1.1 / HTTP/1.0)
  int ver_start = raw_path_end + 1;
  if (ver_start < line_end) {
    aot_http_obj_set_str(result, "version", 7, data + ver_start,
                         line_end - ver_start);
  } else {
    aot_http_obj_set_str(result, "version", 7, "HTTP/1.1", 8);
  }

  // Skip the CR/LF after request line.
  int p = line_end;
  if (p < len && data[p] == '\r') p++;
  if (p < len && data[p] == '\n') p++;

  // Headers — parsed into a nested object. Header names are kept verbatim
  // (case-sensitive lookup mirrors the wire); to do a case-insensitive lookup
  // a wrapper helper can be added later.
  ObjObject *headers = aot_http_make_obj(8);
  int content_length = -1;
  while (p < len) {
    if (data[p] == '\r' || data[p] == '\n') break;
    int h_start = p;
    int colon = -1;
    while (p < len && data[p] != '\r' && data[p] != '\n') {
      if (colon < 0 && data[p] == ':') colon = p;
      p++;
    }
    int h_end = p;
    if (colon > h_start) {
      int key_start = h_start;
      int key_end = colon;
      int val_start = colon + 1;
      while (val_start < h_end && (data[val_start] == ' ' ||
                                   data[val_start] == '\t')) {
        val_start++;
      }
      aot_http_obj_set_str(headers, data + key_start, key_end - key_start,
                           data + val_start, h_end - val_start);
      // Cheap Content-Length capture for accurate body slicing.
      int klen = key_end - key_start;
      if (klen == 14) {
        const char *want = "Content-Length";
        bool ci_match = true;
        for (int j = 0; j < 14; j++) {
          char a = data[key_start + j];
          char b = want[j];
          if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
          if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
          if (a != b) { ci_match = false; break; }
        }
        if (ci_match) {
          char tmp[20];
          int tn = h_end - val_start;
          if (tn > 19) tn = 19;
          memcpy(tmp, data + val_start, tn);
          tmp[tn] = '\0';
          content_length = atoi(tmp);
        }
      }
    }
    if (p < len && data[p] == '\r') p++;
    if (p < len && data[p] == '\n') p++;
  }
  aot_http_obj_set(result, "headers", 7, VM_OBJ((Obj *)headers));

  // Skip the blank line separating headers/body.
  if (p < len && data[p] == '\r') p++;
  if (p < len && data[p] == '\n') p++;

  // Body — bounded by Content-Length when available, otherwise "rest of input".
  int body_len = len - p;
  if (content_length >= 0 && content_length < body_len) {
    body_len = content_length;
  }
  if (body_len > 0) {
    aot_http_obj_set_str(result, "body", 4, data + p, body_len);
  } else {
    aot_http_obj_set_str(result, "body", 4, "", 0);
  }

  return VM_OBJ((Obj *)result);
}

// Map a numeric HTTP status to its IANA reason phrase. Used by the response
// builder and exposed to user code as `http_status_text(N)`.
static const char *aot_http_status_text_cstr(int status) {
  switch (status) {
  case 100: return "Continue";
  case 101: return "Switching Protocols";
  case 200: return "OK";
  case 201: return "Created";
  case 202: return "Accepted";
  case 204: return "No Content";
  case 206: return "Partial Content";
  case 301: return "Moved Permanently";
  case 302: return "Found";
  case 303: return "See Other";
  case 304: return "Not Modified";
  case 307: return "Temporary Redirect";
  case 308: return "Permanent Redirect";
  case 400: return "Bad Request";
  case 401: return "Unauthorized";
  case 402: return "Payment Required";
  case 403: return "Forbidden";
  case 404: return "Not Found";
  case 405: return "Method Not Allowed";
  case 406: return "Not Acceptable";
  case 408: return "Request Timeout";
  case 409: return "Conflict";
  case 410: return "Gone";
  case 411: return "Length Required";
  case 413: return "Payload Too Large";
  case 414: return "URI Too Long";
  case 415: return "Unsupported Media Type";
  case 422: return "Unprocessable Entity";
  case 429: return "Too Many Requests";
  case 500: return "Internal Server Error";
  case 501: return "Not Implemented";
  case 502: return "Bad Gateway";
  case 503: return "Service Unavailable";
  case 504: return "Gateway Timeout";
  case 505: return "HTTP Version Not Supported";
  default:  return "OK";
  }
}

// Builtin: exit(int) -> never returns
// Terminates the process with the given exit code. The IR-side caller
// extracts the int payload from VMValue and passes it as a raw i32 so we
// avoid the VMValue ABI dance for a one-shot call. Required by
// lib/test.tpr's test_summary() to fail CI on test failure.
void aot_exit_i32(int code) {
  fflush(stdout);
  fflush(stderr);
  exit(code);
}

// Builtin: http_status_text(int) -> str
// Returns the IANA reason phrase for a numeric HTTP status (e.g. 404 ->
// "Not Found"). Used by API libraries that build responses by hand.
VMValue aot_http_status_text(VMValue statusVal) {
  int status = IS_INT(statusVal) ? (int)AS_INT(statusVal) : 200;
  const char *txt = aot_http_status_text_cstr(status);
  return VM_OBJ((Obj *)aot_allocate_string(txt, (int)strlen(txt)));
}

// Builtin: path_match(pattern, path) -> json
//   Pattern syntax (Express-style):
//     /users          - exact match
//     /users/:id      - capture-named segment ("id" -> "42" in params)
//     /static/*       - wildcard tail (everything after the prefix becomes
//                       params._wildcard; trailing slash optional)
//
//   Returns {"matched": <bool>, "params": <object>}. On no-match, params
//   is empty. The bool is a VMValue bool so user code can do
//   `if (m["matched"]) { ... }`.
//
// This replaces a 50-line Tulpar implementation that ran through the
// interpreter for every incoming request — the native version is ~20x
// faster on the hot path of router-based servers.
VMValue aot_path_match(VMValue patternVal, VMValue pathVal) {
  ObjObject *result = aot_http_make_obj(2);
  ObjObject *params = aot_http_make_obj(4);

  if (!IS_STRING(patternVal) || !IS_STRING(pathVal)) {
    aot_http_obj_set(result, "matched", 7, VM_INT(0));
    aot_http_obj_set(result, "params", 6, VM_OBJ((Obj *)params));
    return VM_OBJ((Obj *)result);
  }
  ObjString *patStr = AS_STRING(patternVal);
  ObjString *pthStr = AS_STRING(pathVal);
  const char *pat = patStr->chars;
  int patLen = patStr->length;
  const char *pth = pthStr->chars;
  int pthLen = pthStr->length;

  // Wildcard tail: pattern ends with "/*"
  if (patLen >= 2 && pat[patLen - 2] == '/' && pat[patLen - 1] == '*') {
    int prefix_len = patLen - 2;
    if (pthLen >= prefix_len && memcmp(pat, pth, prefix_len) == 0) {
      int wc_start = prefix_len;
      // skip leading '/' if present so user gets "foo/bar.css" not "/foo/bar.css"
      if (wc_start < pthLen && pth[wc_start] == '/') wc_start++;
      aot_http_obj_set_str(params, "_wildcard", 9, pth + wc_start,
                           pthLen - wc_start);
      aot_http_obj_set(result, "matched", 7, VM_INT(1));
      aot_http_obj_set(result, "params", 6, VM_OBJ((Obj *)params));
      return VM_OBJ((Obj *)result);
    }
    aot_http_obj_set(result, "matched", 7, VM_INT(0));
    aot_http_obj_set(result, "params", 6, VM_OBJ((Obj *)params));
    return VM_OBJ((Obj *)result);
  }

  // Walk both strings segment by segment. A segment is bounded by '/' or end.
  int pi = 0; // pattern cursor
  int hi = 0; // path cursor
  while (pi < patLen && hi < pthLen) {
    // Both must start a segment with '/' (or both at beginning without).
    if (pat[pi] == '/' && pth[hi] == '/') {
      pi++;
      hi++;
    } else if (pat[pi] == '/' || pth[hi] == '/') {
      // segment boundary mismatch
      aot_http_obj_set(result, "matched", 7, VM_INT(0));
      aot_http_obj_set(result, "params", 6, VM_OBJ((Obj *)params));
      return VM_OBJ((Obj *)result);
    }

    // Find segment ends.
    int p_end = pi;
    while (p_end < patLen && pat[p_end] != '/') p_end++;
    int h_end = hi;
    while (h_end < pthLen && pth[h_end] != '/') h_end++;

    if (p_end > pi && pat[pi] == ':') {
      // Capture: name = pattern[pi+1..p_end]
      if (h_end == hi) {
        // empty path segment, no value to capture
        aot_http_obj_set(result, "matched", 7, VM_INT(0));
        aot_http_obj_set(result, "params", 6, VM_OBJ((Obj *)params));
        return VM_OBJ((Obj *)result);
      }
      aot_http_obj_set_str(params, pat + pi + 1, p_end - pi - 1,
                           pth + hi, h_end - hi);
    } else {
      // Literal segment must match exactly.
      int p_len = p_end - pi;
      int h_len = h_end - hi;
      if (p_len != h_len || memcmp(pat + pi, pth + hi, p_len) != 0) {
        aot_http_obj_set(result, "matched", 7, VM_INT(0));
        aot_http_obj_set(result, "params", 6, VM_OBJ((Obj *)params));
        return VM_OBJ((Obj *)result);
      }
    }
    pi = p_end;
    hi = h_end;
  }

  // Both must be fully consumed (allowing a trailing '/' on either side).
  while (pi < patLen && pat[pi] == '/') pi++;
  while (hi < pthLen && pth[hi] == '/') hi++;
  bool matched = (pi == patLen) && (hi == pthLen);
  aot_http_obj_set(result, "matched", 7, VM_INT(matched ? 1 : 0));
  aot_http_obj_set(result, "params", 6, VM_OBJ((Obj *)params));
  return VM_OBJ((Obj *)result);
}

// wings_find_route(routes, method, path) -> {"index": <int>, "params": <obj>}
//
// Two-pass route lookup matching the prior lib/wings.tpr behaviour
// (`_find_route` + `_find_route_with_params`) but folded into one C
// function so the per-request serve path no longer pays for the
// Tulpar function dispatch + json["method"]/json["path"] hash lookups
// per route iteration.
//
// Pass 1 (exact match): walks every route, returns the first whose
// method AND path equal the request's. The vast majority of static
// routes hit here, never touching the pattern path.
//
// Pass 2 (pattern match): only enters routes whose path contains a
// ':' (param-bearing). Inlines the segment-walking logic that
// `aot_path_match` uses for a single pattern — collapses the
// "walk routes -> for each: walk segments" double loop into one
// function call rather than `routes × path_match()` Tulpar calls.
//
// Return shape mirrors `_find_route_with_params`:
//   {"index": <int>, "params": <obj>}
// `index >= 0` means matched; `params` holds captures from `:name`
// segments (empty object on exact match).
VMValue aot_wings_find_route(VMValue routesVal, VMValue methodVal,
                             VMValue pathVal) {
  ObjObject *result = aot_http_make_obj(2);
  ObjObject *params = aot_http_make_obj(0);

  auto bail = [&](int index_val) -> VMValue {
    aot_http_obj_set(result, "index", 5, VM_INT(index_val));
    aot_http_obj_set(result, "params", 6, VM_OBJ((Obj *)params));
    return VM_OBJ((Obj *)result);
  };

  if (!IS_ARRAY(routesVal) || !IS_STRING(methodVal) || !IS_STRING(pathVal)) {
    return bail(-1);
  }

  ObjArray *routes = (ObjArray *)AS_ARRAY(routesVal);
  ObjString *m = AS_STRING(methodVal);
  ObjString *p = AS_STRING(pathVal);
  const char *mchars = m->chars;
  int mlen = m->length;
  const char *pchars = p->chars;
  int plen = p->length;

  // Pass 1: exact match. Hot path — first route that matches wins.
  // Most production apps have a handful of static routes plus a few
  // `:name`-bearing ones; this loop short-circuits on the static hits.
  for (int i = 0; i < routes->count; i++) {
    VMValue rv = arr_get(routes, i);
    if (!IS_OBJECT(rv)) continue;
    ObjObject *r = (ObjObject *)AS_OBJECT(rv);
    VMValue rm = vm_object_get(r, (char *)"method");
    VMValue rp = vm_object_get(r, (char *)"path");
    if (!IS_STRING(rm) || !IS_STRING(rp)) continue;
    ObjString *rm_s = AS_STRING(rm);
    ObjString *rp_s = AS_STRING(rp);
    if (rm_s->length == mlen && rp_s->length == plen &&
        memcmp(rm_s->chars, mchars, mlen) == 0 &&
        memcmp(rp_s->chars, pchars, plen) == 0) {
      return bail(i);
    }
  }

  // Pass 2: pattern match. We only enter this loop if the exact pass
  // missed entirely, and we only consider routes whose path contains
  // a ':' — non-param routes are exact-only by construction.
  for (int i = 0; i < routes->count; i++) {
    VMValue rv = arr_get(routes, i);
    if (!IS_OBJECT(rv)) continue;
    ObjObject *r = (ObjObject *)AS_OBJECT(rv);
    VMValue rm = vm_object_get(r, (char *)"method");
    VMValue rp = vm_object_get(r, (char *)"path");
    if (!IS_STRING(rm) || !IS_STRING(rp)) continue;
    ObjString *rm_s = AS_STRING(rm);
    ObjString *rp_s = AS_STRING(rp);
    if (rm_s->length != mlen ||
        memcmp(rm_s->chars, mchars, mlen) != 0) continue;
    const char *pat = rp_s->chars;
    int patLen = rp_s->length;
    // Skip non-param routes — already considered above.
    bool has_param = false;
    for (int k = 0; k < patLen; k++) {
      if (pat[k] == ':') { has_param = true; break; }
    }
    if (!has_param) continue;

    // Reset params for this attempt — failed pattern matches must
    // not leak captures into the next route's try (was a real bug
    // when the Tulpar version was first written).
    params = aot_http_make_obj(2);

    // Segment-walk the request path against the pattern path. Same
    // shape as aot_path_match's non-wildcard branch — duplicated
    // here so we don't pay an extra function call per route AND so
    // the captures land in the local `params` object rather than
    // path_match's own allocation we'd have to deep-copy.
    int pi = 0; // pattern cursor
    int hi = 0; // request-path cursor
    bool matched = true;
    while (pi < patLen && hi < plen) {
      if (pat[pi] == '/' && pchars[hi] == '/') { pi++; hi++; continue; }
      if (pat[pi] == '/' || pchars[hi] == '/') { matched = false; break; }
      int p_end = pi;
      while (p_end < patLen && pat[p_end] != '/') p_end++;
      int h_end = hi;
      while (h_end < plen && pchars[h_end] != '/') h_end++;
      if (p_end > pi && pat[pi] == ':') {
        if (h_end == hi) { matched = false; break; }
        aot_http_obj_set_str(params, pat + pi + 1, p_end - pi - 1,
                             pchars + hi, h_end - hi);
      } else {
        int p_len = p_end - pi;
        int h_len = h_end - hi;
        if (p_len != h_len || memcmp(pat + pi, pchars + hi, p_len) != 0) {
          matched = false; break;
        }
      }
      pi = p_end;
      hi = h_end;
    }
    if (matched) {
      // Allow a trailing '/' on either side.
      while (pi < patLen && pat[pi] == '/') pi++;
      while (hi < plen && pchars[hi] == '/') hi++;
      matched = (pi == patLen) && (hi == plen);
    }
    if (matched) {
      return bail(i);
    }
  }

  // No match: return -1 with the (possibly stale-after-failed-pattern)
  // params object empty. Rebuilt for cleanliness.
  params = aot_http_make_obj(0);
  return bail(-1);
}

// Builtin: parse_cookies(str) -> json
// Parse an RFC 6265 Cookie header value (`a=1; b=2; c=hello`) into a
// JSON-style object. Pairs are split on `;`, leading whitespace on each
// pair is trimmed, and the first `=` separates name from value (so a
// value containing `=` round-trips intact). Empty names are skipped;
// duplicate names follow last-write-wins. No URL-decoding — cookies use
// quoted-pair / token grammar, not percent-encoding, and decoding here
// would corrupt quoted strings.
VMValue aot_parse_cookies(VMValue strVal) {
  if (!IS_STRING(strVal)) {
    return VM_OBJ((Obj *)aot_http_make_obj(0));
  }
  ObjString *s = AS_STRING(strVal);
  const char *data = s->chars;
  int len = s->length;
  ObjObject *o = aot_http_make_obj(4);
  int i = 0;
  while (i < len) {
    while (i < len && (data[i] == ' ' || data[i] == '\t')) i++;
    int key_start = i;
    while (i < len && data[i] != '=' && data[i] != ';') i++;
    int key_end = i;
    int val_start = key_end;
    int val_end = key_end;
    if (i < len && data[i] == '=') {
      val_start = i + 1;
      i = val_start;
      while (i < len && data[i] != ';') i++;
      val_end = i;
    }
    if (key_end > key_start) {
      aot_http_obj_set_str(o, data + key_start, key_end - key_start,
                           data + val_start, val_end - val_start);
    }
    if (i < len && data[i] == ';') i++;
  }
  return VM_OBJ((Obj *)o);
}

// Builtin: parse_query(str) -> json
// Parse a urlencoded `k1=v1&k2=v2` string (with or without a leading '?')
// into a JSON-style object. Same internals as the parser used for HTTP
// request query strings, exposed for user-space body parsing.
// ---------------------------------------------------------------------------
// Crypto / encoding utilities — sha1 + base64.
//
// Self-contained implementations (no OpenSSL dependency) so the helpers
// are always available, regardless of whether the build pulled OpenSSL
// in for HTTPS. Used by the WebSocket accept-key derivation
// (`wings_ws_accept_key`), but also broadly useful for cookies, JWT
// HMAC, ETags, content-addressed caches — anything that wants
// "give me a stable short hash of this blob" or "embed binary in a
// header line".
// ---------------------------------------------------------------------------

namespace {

void sha1_compute(const uint8_t *data, size_t len, uint8_t out[20]) {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE,
                    0x10325476, 0xC3D2E1F0};
    // Pad: append 0x80, zeros, then 64-bit big-endian length-in-bits.
    size_t padded_len = ((len + 9 + 63) / 64) * 64;
    std::vector<uint8_t> buf(padded_len, 0);
    std::memcpy(buf.data(), data, len);
    buf[len] = 0x80;
    uint64_t bits = (uint64_t)len * 8;
    for (int i = 0; i < 8; i++) {
        buf[padded_len - 1 - i] = (uint8_t)((bits >> (i * 8)) & 0xFF);
    }
    for (size_t off = 0; off < padded_len; off += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++) {
            w[i] = ((uint32_t)buf[off + i * 4 + 0] << 24) |
                   ((uint32_t)buf[off + i * 4 + 1] << 16) |
                   ((uint32_t)buf[off + i * 4 + 2] << 8)  |
                   ((uint32_t)buf[off + i * 4 + 3]);
        }
        for (int i = 16; i < 80; i++) {
            uint32_t v = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
            w[i] = (v << 1) | (v >> 31);
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6; }
            uint32_t t = ((a << 5) | (a >> 27)) + f + e + k + w[i];
            e = d; d = c; c = (b << 30) | (b >> 2); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    for (int i = 0; i < 5; i++) {
        out[i * 4 + 0] = (uint8_t)((h[i] >> 24) & 0xFF);
        out[i * 4 + 1] = (uint8_t)((h[i] >> 16) & 0xFF);
        out[i * 4 + 2] = (uint8_t)((h[i] >> 8)  & 0xFF);
        out[i * 4 + 3] = (uint8_t)(h[i]         & 0xFF);
    }
}

void base64_encode_buf(const uint8_t *src, size_t len, std::string &out) {
    static const char alpha[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    out.clear();
    out.reserve(((len + 2) / 3) * 4);
    size_t i = 0;
    while (i + 3 <= len) {
        uint32_t v = ((uint32_t)src[i] << 16) | ((uint32_t)src[i + 1] << 8) |
                     (uint32_t)src[i + 2];
        out.push_back(alpha[(v >> 18) & 63]);
        out.push_back(alpha[(v >> 12) & 63]);
        out.push_back(alpha[(v >> 6) & 63]);
        out.push_back(alpha[v & 63]);
        i += 3;
    }
    if (i < len) {
        uint32_t v = (uint32_t)src[i] << 16;
        int rem = (int)(len - i);
        if (rem == 2) v |= (uint32_t)src[i + 1] << 8;
        out.push_back(alpha[(v >> 18) & 63]);
        out.push_back(alpha[(v >> 12) & 63]);
        out.push_back(rem == 2 ? alpha[(v >> 6) & 63] : '=');
        out.push_back('=');
    }
}

bool base64_decode_buf(const char *src, size_t len, std::string &out) {
    static int8_t table[256];
    static bool table_inited = false;
    if (!table_inited) {
        for (int i = 0; i < 256; i++) table[i] = -1;
        const char *a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = 0; i < 64; i++) table[(uint8_t)a[i]] = (int8_t)i;
        table_inited = true;
    }
    out.clear();
    out.reserve((len * 3) / 4);
    uint32_t buf = 0;
    int bits = 0;
    for (size_t i = 0; i < len; i++) {
        uint8_t c = (uint8_t)src[i];
        if (c == '=' || c == '\n' || c == '\r' || c == ' ' || c == '\t') continue;
        int v = table[c];
        if (v < 0) return false;
        buf = (buf << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back((char)((buf >> bits) & 0xFF));
        }
    }
    return true;
}

}  // namespace

// sha1(str) -> 20-byte binary string (each byte is one char in the
// returned string). Useful as a building block; user code wanting a
// printable hash should call sha1_hex.
VMValue aot_sha1(VMValue strVal) {
    if (!IS_STRING(strVal)) return VM_OBJ((Obj *)aot_allocate_string("", 0));
    ObjString *s = AS_STRING(strVal);
    uint8_t digest[20];
    sha1_compute((const uint8_t *)s->chars, (size_t)s->length, digest);
    return VM_OBJ((Obj *)aot_allocate_string((const char *)digest, 20));
}

// sha1_hex(str) -> 40-char lowercase hex digest.
VMValue aot_sha1_hex(VMValue strVal) {
    if (!IS_STRING(strVal)) return VM_OBJ((Obj *)aot_allocate_string("", 0));
    ObjString *s = AS_STRING(strVal);
    uint8_t digest[20];
    sha1_compute((const uint8_t *)s->chars, (size_t)s->length, digest);
    char hex[41];
    for (int i = 0; i < 20; i++) {
        std::snprintf(hex + i * 2, 3, "%02x", digest[i]);
    }
    return VM_OBJ((Obj *)aot_allocate_string(hex, 40));
}

// base64_encode(str) -> base64 string. Handles arbitrary bytes (including
// the binary 20-byte form returned by sha1()); padding (`=`) is emitted
// when the input length isn't a multiple of 3.
VMValue aot_base64_encode(VMValue strVal) {
    if (!IS_STRING(strVal)) return VM_OBJ((Obj *)aot_allocate_string("", 0));
    ObjString *s = AS_STRING(strVal);
    std::string out;
    base64_encode_buf((const uint8_t *)s->chars, (size_t)s->length, out);
    return VM_OBJ((Obj *)aot_allocate_string(out.data(), dizgi_boyu(out.size())));
}

// base64_decode(str) -> decoded bytes as a string. Whitespace inside
// the input is skipped (so callers can pass pretty-printed base64).
// Returns empty string on malformed input.
VMValue aot_base64_decode(VMValue strVal) {
    if (!IS_STRING(strVal)) return VM_OBJ((Obj *)aot_allocate_string("", 0));
    ObjString *s = AS_STRING(strVal);
    std::string out;
    if (!base64_decode_buf(s->chars, (size_t)s->length, out)) {
        return VM_OBJ((Obj *)aot_allocate_string("", 0));
    }
    return VM_OBJ((Obj *)aot_allocate_string(out.data(), dizgi_boyu(out.size())));
}

// wings_ws_accept_key(client_key) -> base64(sha1(client_key + GUID))
//
// The WebSocket upgrade handshake (RFC 6455 §4.2.2 step 5) demands the
// server prove it parsed the Sec-WebSocket-Key header by returning
// `base64(sha1(<key> + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"))`. This
// helper is the only piece of the upgrade that benefits from a native:
// the rest (header parse, response build, frame masking) is pure
// string manipulation that's fine in Tulpar source.
// Per-thread current-request fd. Wings sets this on every incoming
// request before invoking the user's handler; streaming handlers
// (SSE / WS upgrade / long-poll) read it back via
// `wings_current_fd()` so they can write to the socket directly,
// then signal `{"_stream": 1}` to tell the dispatcher "I already
// owned the response; skip the envelope build".
//
// Stored as a C-level thread-local rather than a Tulpar
// `_request[k] = client` slot because the latter shape collides
// with the still-open wings cookies miscompile (a `_request[k] = …`
// write followed by another subscript write corrupts the object).
static TULPAR_TLS int64_t g_wings_current_fd = 0;

VMValue aot_wings_set_current_fd(VMValue fdVal) {
    if (IS_INT(fdVal)) g_wings_current_fd = AS_INT(fdVal);
    return VM_INT(0);
}

VMValue aot_wings_current_fd(void) {
    return VM_INT(g_wings_current_fd);
}

VMValue aot_wings_ws_accept_key(VMValue keyVal) {
    if (!IS_STRING(keyVal)) return VM_OBJ((Obj *)aot_allocate_string("", 0));
    ObjString *s = AS_STRING(keyVal);
    std::string combined;
    combined.assign(s->chars, (size_t)s->length);
    combined += "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    uint8_t digest[20];
    sha1_compute((const uint8_t *)combined.data(), combined.size(), digest);
    std::string out;
    base64_encode_buf(digest, 20, out);
    return VM_OBJ((Obj *)aot_allocate_string(out.data(), dizgi_boyu(out.size())));
}

// ---------------------------------------------------------------------------
// WebSocket frame I/O — `wings_ws_send_frame` + `wings_ws_recv_frame`.
//
// RFC 6455 §5.2 frame layout:
//
//   bit 0:    FIN (we always set: single-message frames only)
//   bit 1-3:  RSV1-3 (always 0)
//   bit 4-7:  opcode (1=text, 2=binary, 8=close, 9=ping, 10=pong)
//   bit 8:    MASK (server→client unmasked = 0; client→server = 1)
//   bit 9-15: payload-length
//     < 126:  this IS the length
//     126:    next 2 bytes big-endian unsigned length
//     127:    next 8 bytes big-endian unsigned length
//   masking-key (4 bytes) — only when MASK=1
//   payload (length bytes; XOR'd with masking-key when MASK=1)
//
// Both helpers do synchronous reads/writes via `recv`/`send`. Loops
// guard against short reads (TCP can split header + length + key
// across multiple TCP segments under load). Caller owns the fd; this
// helper just sees a connected socket.
// ---------------------------------------------------------------------------

namespace {

// recv exactly N bytes, looping past short reads. Returns false if
// the peer closed cleanly or errored before N bytes arrived.
bool ws_recv_exact(tulpar_socket fd, uint8_t *buf, size_t n) {
    size_t got = 0;
    while (got < n) {
        ssize_t r = http_soket_oku(fd, (char *)buf + got, (int)(n - got));
        if (r <= 0) return false;
        got += (size_t)r;
    }
    return true;
}

}  // namespace

// wings_ws_send_frame(fd, opcode, payload) -> int (bytes sent or -1)
//
// Server→client: always unmasked per RFC 6455 §5.1. We always set FIN
// (single-frame messages) — fragmented sends require multiple calls
// with opcode 0 for continuations and aren't useful for typical
// JSON-line / text-event traffic. Caller may construct any opcode
// (text=1, binary=2, close=8, ping=9, pong=10); we don't enforce
// "control frames must be ≤125 bytes" — that's the caller's job.
VMValue aot_wings_ws_send_frame(VMValue fdVal, VMValue opcodeVal,
                                VMValue payloadVal) {
    if (!IS_INT(fdVal) || !IS_INT(opcodeVal) || !IS_STRING(payloadVal)) {
        return VM_INT(-1);
    }
    tulpar_socket fd = (tulpar_socket)AS_INT(fdVal);
    int opcode = (int)AS_INT(opcodeVal) & 0x0F;
    ObjString *p = AS_STRING(payloadVal);
    // ObjString.length is int, so promotion to size_t can't go negative;
    // make that explicit so memcpy's bound-check doesn't warn.
    if (p->length < 0) return VM_INT(-1);
    size_t len = (size_t)p->length;

    // Pre-size a header buffer big enough for the worst case:
    // 1 (FIN|opcode) + 1 (mask|len-prefix) + 8 (64-bit ext length).
    uint8_t header[10];
    int hlen = 0;
    header[hlen++] = (uint8_t)(0x80 | opcode);  // FIN + opcode
    if (len < 126) {
        header[hlen++] = (uint8_t)len;
    } else if (len <= 0xFFFF) {
        header[hlen++] = 126;
        header[hlen++] = (uint8_t)((len >> 8) & 0xFF);
        header[hlen++] = (uint8_t)(len & 0xFF);
    } else {
        header[hlen++] = 127;
        uint64_t u64 = (uint64_t)len;
        for (int i = 7; i >= 0; i--) {
            header[hlen++] = (uint8_t)((u64 >> (i * 8)) & 0xFF);
        }
    }

    // Send header + payload as one contiguous buffer. Two separate
    // send() calls would also work in principle, but on Windows the
    // pair occasionally surfaces an ordering quirk where the second
    // segment doesn't reach the peer for an unusually long time —
    // most visible in tests that read back-to-back frames. Buffer
    // copy cost is negligible against the syscall savings.
    std::vector<uint8_t> wire((size_t)hlen + len);
    std::memcpy(wire.data(), header, (size_t)hlen);
    if (len > 0) {
        std::memcpy(wire.data() + hlen, p->chars, len);
    }
    size_t sent = 0;
    size_t total = wire.size();
    while (sent < total) {
        ssize_t s = (ssize_t)tulpar_send(fd, (const char *)wire.data() + sent,
                                         (int)(total - sent), 0);
        if (s < 0) return VM_INT(-1);
        sent += (size_t)s;
    }
    return VM_INT((int64_t)total);
}

// wings_ws_recv_frame(fd) -> json
//
// Returns an object:
//   { "ok": 1, "opcode": <int>, "fin": <int>, "payload": <str> }
// or on disconnect / malformed input:
//   { "ok": 0, "error": "<reason>" }
//
// Payload is unmasked when the client sets the MASK bit (which it
// must per RFC 6455 §5.3 — client→server frames are always masked).
// We accept unmasked frames too in case Tulpar ever does the
// non-standard "act as a WebSocket client" role; the wire is
// otherwise identical.
//
// Caps payload at 16 MiB to keep a hostile client from triggering
// unbounded malloc; that's well above the typical JSON-line / chat
// message size and matches `_wings_max_body_bytes`'s default ceiling.
VMValue aot_wings_ws_recv_frame(VMValue fdVal) {
    auto err = [](const char *msg) -> VMValue {
        ObjObject *r = aot_http_make_obj(2);
        aot_http_obj_set(r, "ok", 2, VM_INT(0));
        aot_http_obj_set_str(r, "error", 5, msg, (int)strlen(msg));
        return VM_OBJ((Obj *)r);
    };
    if (!IS_INT(fdVal)) return err("bad fd");
    tulpar_socket fd = (tulpar_socket)AS_INT(fdVal);

    uint8_t hdr[2];
    if (!ws_recv_exact(fd, hdr, 2)) return err("connection closed");
    int fin = (hdr[0] >> 7) & 1;
    int opcode = hdr[0] & 0x0F;
    int masked = (hdr[1] >> 7) & 1;
    uint64_t payload_len = hdr[1] & 0x7F;

    if (payload_len == 126) {
        uint8_t ext[2];
        if (!ws_recv_exact(fd, ext, 2)) return err("short read on 16-bit length");
        payload_len = ((uint64_t)ext[0] << 8) | (uint64_t)ext[1];
    } else if (payload_len == 127) {
        uint8_t ext[8];
        if (!ws_recv_exact(fd, ext, 8)) return err("short read on 64-bit length");
        payload_len = 0;
        for (int i = 0; i < 8; i++) {
            payload_len = (payload_len << 8) | (uint64_t)ext[i];
        }
    }

    if (payload_len > 16 * 1024 * 1024ULL) {
        return err("payload exceeds 16 MiB cap");
    }

    uint8_t mask_key[4] = {0, 0, 0, 0};
    if (masked) {
        if (!ws_recv_exact(fd, mask_key, 4)) return err("short read on mask key");
    }

    std::vector<char> payload((size_t)payload_len);
    if (payload_len > 0) {
        if (!ws_recv_exact(fd, (uint8_t *)payload.data(),
                           (size_t)payload_len)) {
            return err("short read on payload");
        }
        if (masked) {
            for (uint64_t i = 0; i < payload_len; i++) {
                payload[(size_t)i] ^= (char)mask_key[i & 3];
            }
        }
    }

    ObjObject *r = aot_http_make_obj(4);
    aot_http_obj_set(r, "ok", 2, VM_INT(1));
    aot_http_obj_set(r, "opcode", 6, VM_INT(opcode));
    aot_http_obj_set(r, "fin", 3, VM_INT(fin));
    aot_http_obj_set_str(r, "payload", 7, payload.data(), (int)payload_len);
    return VM_OBJ((Obj *)r);
}

VMValue aot_parse_query(VMValue strVal) {
  if (!IS_STRING(strVal)) {
    return VM_OBJ((Obj *)aot_http_make_obj(0));
  }
  ObjString *s = AS_STRING(strVal);
  const char *data = s->chars;
  int len = s->length;
  // Trim a leading '?' so callers can pass either the raw query string or
  // the same form `?k=v` they got from a URL.
  if (len > 0 && data[0] == '?') {
    data++;
    len--;
  }
  ObjObject *o = aot_http_parse_query(data, len);
  return VM_OBJ((Obj *)o);
}

// ---- multipart/form-data parsing ------------------------------------------
// Binary-safe substring search (bodies carry raw file bytes incl. NULs).
static const char *aot_memfind(const char *hay, int haylen, const char *needle,
                               int nlen) {
  if (nlen <= 0 || haylen < nlen)
    return nullptr;
  for (int i = 0; i + nlen <= haylen; i++) {
    if (memcmp(hay + i, needle, nlen) == 0)
      return hay + i;
  }
  return nullptr;
}

// Extract a `key="..."` attribute value from [buf, buf+len). `key` includes the
// trailing `="`. Copies up to cap-1 bytes into out (NUL-terminated), returns the
// length, or 0 if absent.
static int aot_mp_attr(const char *buf, int len, const char *key, int klen,
                       char *out, int cap) {
  const char *k = aot_memfind(buf, len, key, klen);
  if (!k)
    return 0;
  const char *v = k + klen;
  int rem = (int)(buf + len - v);
  int i = 0;
  while (i < rem && v[i] != '"' && i < cap - 1) {
    out[i] = v[i];
    i++;
  }
  out[i] = 0;
  return i;
}

// aot_parse_multipart(body, content_type) ->
//   { "fields": {name: value, ...},
//     "files":  [{name, filename, content_type, data, size}, ...] }
// Text parts land in `fields`; parts with a filename land in `files` with their
// raw bytes (binary-safe — arena strings are length-tracked, not strlen).
VMValue aot_parse_multipart(VMValue body_val, VMValue ct_val) {
  ObjObject *result = aot_http_make_obj(2);
  ObjObject *fields = aot_http_make_obj(4);
  ObjArray *files = vm_allocate_array_aot_wrapper(nullptr);
  aot_http_obj_set(result, "fields", 6, VM_OBJ((Obj *)fields));
  aot_http_obj_set(result, "files", 5, VM_OBJ((Obj *)files));

  if (!IS_STRING(body_val) || !IS_STRING(ct_val))
    return VM_OBJ((Obj *)result);

  const char *ct = AS_STRING(ct_val)->chars;
  int ctlen = AS_STRING(ct_val)->length;
  const char *body = AS_STRING(body_val)->chars;
  int blen = AS_STRING(body_val)->length;

  // boundary= from the content-type header (may be quoted / followed by ;).
  const char *bp = aot_memfind(ct, ctlen, "boundary=", 9);
  if (!bp)
    return VM_OBJ((Obj *)result);
  const char *bv = bp + 9;
  int bvlen = (int)(ct + ctlen - bv);
  if (bvlen > 0 && bv[0] == '"') {
    bv++;
    bvlen--;
  }
  int be = 0;
  while (be < bvlen && bv[be] != '"' && bv[be] != ';' && bv[be] != '\r' &&
         bv[be] != '\n' && bv[be] != ' ')
    be++;
  bvlen = be;
  if (bvlen <= 0 || bvlen > 250)
    return VM_OBJ((Obj *)result);

  // delimiter = "--" + boundary
  char delim[256];
  delim[0] = '-';
  delim[1] = '-';
  memcpy(delim + 2, bv, bvlen);
  int dlen = bvlen + 2;

  const char *p = aot_memfind(body, blen, delim, dlen);
  while (p) {
    p += dlen;
    int rem = (int)(body + blen - p);
    if (rem >= 2 && p[0] == '-' && p[1] == '-')
      break; // closing "--boundary--"
    if (rem >= 2 && p[0] == '\r' && p[1] == '\n')
      p += 2;
    else if (rem >= 1 && p[0] == '\n')
      p += 1;

    const char *next = aot_memfind(p, (int)(body + blen - p), delim, dlen);
    if (!next)
      break;
    int partlen = (int)(next - p);

    const char *he = aot_memfind(p, partlen, "\r\n\r\n", 4);
    if (he) {
      int headers_len = (int)(he - p);
      const char *content = he + 4;
      int content_len = (int)(next - content);
      if (content_len >= 2 && content[content_len - 2] == '\r' &&
          content[content_len - 1] == '\n')
        content_len -= 2; // strip the CRLF before the next delimiter

      char name[256];
      int namelen = aot_mp_attr(p, headers_len, "name=\"", 6, name, sizeof(name));
      char fname[256];
      int fnamelen =
          aot_mp_attr(p, headers_len, "filename=\"", 10, fname, sizeof(fname));

      // Optional per-part Content-Type.
      char pct[128];
      int pctlen = 0;
      const char *ctp = aot_memfind(p, headers_len, "Content-Type:", 13);
      if (ctp) {
        const char *cv = ctp + 13;
        int crem = (int)(p + headers_len - cv);
        while (crem > 0 && (*cv == ' ' || *cv == '\t')) {
          cv++;
          crem--;
        }
        while (pctlen < crem && cv[pctlen] != '\r' && cv[pctlen] != '\n' &&
               pctlen < (int)sizeof(pct) - 1) {
          pct[pctlen] = cv[pctlen];
          pctlen++;
        }
      }

      if (fnamelen > 0) {
        ObjObject *fo = aot_http_make_obj(5);
        aot_http_obj_set_str(fo, "name", 4, name, namelen);
        aot_http_obj_set_str(fo, "filename", 8, fname, fnamelen);
        aot_http_obj_set_str(fo, "content_type", 12, pct, pctlen);
        ObjString *data = aot_allocate_string(content, content_len);
        aot_http_obj_set(fo, "data", 4, VM_OBJ((Obj *)data));
        aot_http_obj_set(fo, "size", 4, VM_INT(content_len));
        vm_array_push_aot_wrapper(nullptr, files, VM_OBJ((Obj *)fo));
      } else if (namelen > 0) {
        aot_http_obj_set_str(fields, name, namelen, content, content_len);
      }
    }
    p = next;
  }
  return VM_OBJ((Obj *)result);
}

// Pointer-ABI wrapper (matches aot_split_ptr): the AOT backend passes VMValue
// struct args by pointer to dodge the SysV/MinGW struct-arg payload drop.
VMValue aot_parse_multipart_ptr(VMValue *body_ptr, VMValue *ct_ptr) {
  if (!body_ptr || !ct_ptr)
    return VM_VOID();
  return aot_parse_multipart(*body_ptr, *ct_ptr);
}

// Builtin: http_create_response_full(status, content_type, body, headers)
// Same as http_create_response but accepts a JSON object of extra headers
// (e.g. {"Access-Control-Allow-Origin": "*", "Set-Cookie": "..."}). Each
// key/value is emitted on its own header line. Required for any real-world
// API that needs CORS, cookies, cache directives, or auth challenges —
// without it the only way to set headers was string-concat by hand.
VMValue aot_http_create_response_full(VMValue statusVal, VMValue contentTypeVal,
                                      VMValue bodyVal, VMValue headersVal) {
  int status = IS_INT(statusVal) ? (int)AS_INT(statusVal) : 200;
  const char *content_type = IS_STRING(contentTypeVal)
                                 ? AS_STRING(contentTypeVal)->chars
                                 : "text/plain";
  const char *body = "";
  int body_len = 0;
  if (IS_STRING(bodyVal)) {
    body = AS_STRING(bodyVal)->chars;
    body_len = AS_STRING(bodyVal)->length;
  }
  const char *status_text = aot_http_status_text_cstr(status);

  // Compose extra headers (skip Content-Type / Content-Length / Connection
  // since we set those ourselves below; user-supplied versions would
  // duplicate and confuse clients).
  ObjObject *headers = nullptr;
  if (IS_OBJECT(headersVal)) {
    headers = (ObjObject *)AS_OBJECT(headersVal);
  }
  size_t extra_len = 0;
  if (headers) {
    for (int i = 0; i < headers->count; i++) {
      ObjString *k = headers->keys[i];
      ObjString *v = (IS_STRING(nesne_deger(headers, i)))
                         ? AS_STRING(nesne_deger(headers, i))
                         : nullptr;
      if (!k || !v) continue;
      const char *kn = k->chars;
      // Skip keys we own.
      auto eq_ci = [](const char *a, const char *b) {
        while (*a && *b) {
          char ca = *a++, cb = *b++;
          if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
          if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
          if (ca != cb) return false;
        }
        return *a == 0 && *b == 0;
      };
      if (eq_ci(kn, "Content-Type") || eq_ci(kn, "Content-Length") ||
          eq_ci(kn, "Connection")) continue;
      extra_len += k->length + 2 /*': '*/ + v->length + 2 /*\r\n*/;
    }
  }

  // Worst-case response size: status line + 4 standard headers + extras + body.
  size_t cap = 80 + strlen(content_type) + extra_len + body_len + 64;
  char *response = (char *)aot_arena_alloc(cap + 1);
  int p = snprintf(response, cap,
                   "HTTP/1.1 %d %s\r\n"
                   "Content-Type: %s\r\n"
                   "Content-Length: %d\r\n",
                   status, status_text, content_type, body_len);
  if (headers) {
    for (int i = 0; i < headers->count; i++) {
      ObjString *k = headers->keys[i];
      VMValue vv = nesne_deger(headers, i);
      if (!k || !IS_STRING(vv)) continue;
      ObjString *v = AS_STRING(vv);
      const char *kn = k->chars;
      auto eq_ci = [](const char *a, const char *b) {
        while (*a && *b) {
          char ca = *a++, cb = *b++;
          if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
          if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
          if (ca != cb) return false;
        }
        return *a == 0 && *b == 0;
      };
      if (eq_ci(kn, "Content-Type") || eq_ci(kn, "Content-Length") ||
          eq_ci(kn, "Connection")) continue;
      p += snprintf(response + p, cap - p, "%s: %.*s\r\n", kn, v->length,
                    v->chars);
    }
  }
  p += snprintf(response + p, cap - p, "Connection: close\r\n\r\n");
  if (body_len > 0 && (size_t)p + body_len < cap) {
    memcpy(response + p, body, body_len);
    p += body_len;
  }
  response[p] = '\0';
  return VM_OBJ((Obj *)aot_allocate_string(response, p));
}

// ----- Case-insensitive object key lookup -----
//
// Used by `http_should_keepalive` to find the request's `Connection`
// header without caring about wire-case ("connection" / "Connection" /
// "CONNECTION" all hit). `name_len` lets the caller pass a string
// literal length without strlen.
static VMValue aot_http_obj_get_ci(ObjObject *o, const char *name,
                                   int name_len) {
  if (!o) return VM_INT(0);
  for (int i = 0; i < yayin_oku(&o->count); i++) {
    ObjString *k = o->keys[i];
    if (!k || k->length != name_len) continue;
    bool eq = true;
    for (int j = 0; j < name_len; j++) {
      char a = k->chars[j];
      char b = name[j];
      if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
      if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
      if (a != b) { eq = false; break; }
    }
    if (eq) return nesne_deger(o, i);
  }
  return VM_INT(0);
}

// Builtin: http_header_ci(headers, name) -> str
//
// Oncelik eski Tulpar uygulamasiyla (lib/wings.tpr _hdr_ci) ayni: verilen
// yazim, sonra kucuk harfli yazim (ikisi de bos degilse), sonra harf
// duyarsiz ilk anahtar. Yoksa ya da degeri dizgi degilse "". Eskisi yok olan
// baslikta (cerezsiz her istek) butun anahtarlari kucuk harfe kopyaliyordu.
VMValue aot_http_header_ci_ptr(VMValue *headersv, VMValue *namev) {
  if (headersv && namev && IS_OBJECT(*headersv) && IS_STRING(*namev)) {
    const ObjObject *o = (const ObjObject *)AS_OBJECT(*headersv);
    const ObjString *name = AS_STRING(*namev);
    const int len = name->length;
    auto kucuk = [](char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; };
    int lower_at = -1, ci_at = -1;
    for (int i = 0; i < yayin_oku(&o->count); i++) {
      const ObjString *k = o->keys[i];
      if (!k || k->length != len) continue;
      bool ci = true, exact = true, lower = true;
      for (int j = 0; j < len && ci; j++) {
        const char a = k->chars[j], b = name->chars[j], bl = kucuk(b);
        exact &= a == b;
        lower &= a == bl;
        ci = kucuk(a) == bl;
      }
      if (!ci) continue;
      const bool dolu = IS_STRING(nesne_deger(o, i)) && AS_STRING(nesne_deger(o, i))->length > 0;
      if (exact && dolu) return nesne_deger(o, i);
      if (lower && dolu && lower_at < 0) lower_at = i;
      if (ci_at < 0) ci_at = i;
    }
    const int at = lower_at >= 0 ? lower_at : ci_at;
    if (at >= 0 && IS_STRING(nesne_deger(o, at))) return nesne_deger(o, at);
  }
  return VM_OBJ((Obj *)aot_allocate_string("", 0));
}

// Builtin: http_should_keepalive(parsed_request) -> int (0/1)
//
// Honors HTTP/1.1 default keep-alive and HTTP/1.0 default close, both
// overridable by an explicit `Connection:` header. Tulpar stdlib's
// listen() loop calls this once per request to decide whether to
// re-receive on the same fd or close it.
VMValue aot_http_should_keepalive(VMValue requestVal) {
  if (!IS_OBJECT(requestVal)) return VM_INT(0);
  ObjObject *req = (ObjObject *)AS_OBJECT(requestVal);

  bool http11 = true;
  VMValue v = aot_http_obj_get_ci(req, "version", 7);
  if (IS_STRING(v)) {
    ObjString *vs = AS_STRING(v);
    if (vs->length == 8 && memcmp(vs->chars, "HTTP/1.0", 8) == 0) {
      http11 = false;
    }
  }

  VMValue h = aot_http_obj_get_ci(req, "headers", 7);
  if (IS_OBJECT(h)) {
    VMValue conn = aot_http_obj_get_ci((ObjObject *)AS_OBJECT(h),
                                       "Connection", 10);
    if (IS_STRING(conn)) {
      ObjString *cs = AS_STRING(conn);
      auto contains_ci = [&](const char *needle) {
        int nlen = (int)strlen(needle);
        for (int i = 0; i + nlen <= cs->length; i++) {
          bool eq = true;
          for (int j = 0; j < nlen; j++) {
            char a = cs->chars[i + j], b = needle[j];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b) { eq = false; break; }
          }
          if (eq) return true;
        }
        return false;
      };
      if (contains_ci("close")) return VM_INT(0);
      if (contains_ci("keep-alive")) return VM_INT(1);
    }
  }
  return VM_INT(http11 ? 1 : 0);
}

// Builtin: http_recv_request(client_fd, max_bytes) -> str
//
// Reads exactly one HTTP/1.x request off `client_fd`. `max_bytes` is the
// **absolute upper bound** (DoS guard) — request size grows the receive
// buffer dynamically up to that ceiling, never beyond it. Returns ""
// on connection close, error, or if the announced Content-Length would
// exceed `max_bytes`.
//
// Algorithm:
//   1. Recv into a 64KB thread-local static buffer until `\r\n\r\n` is
//      seen — that block is plenty for the largest realistic header
//      block (browsers cap themselves around 8KB; we leave headroom).
//   2. Parse `Content-Length:` out of the headers.
//   3. If `needed = header_end + content_length` exceeds `max_bytes`,
//      reject (return ""). Otherwise, if `needed` exceeds the static
//      buffer's 64KB capacity, switch to a heap-allocated buffer
//      sized to `needed + 1` and copy across what we already read.
//   4. Continue receiving until total >= needed, then return.
//
// We deliberately don't consume bytes past `needed` so a future
// `http_recv_request` on the same fd starts cleanly.
//
// Reusing the static buffer across calls (when the request fits) saves
// a 64KB malloc + free on every keep-alive request — measurable on
// hot-path benchmarks. The heap fallback only kicks in for body
// payloads larger than 64KB (file uploads, big JSON, etc.), which is
// when the cost of the malloc is dwarfed by the bytes themselves.
// Neden reddedildi? http_recv_request "" dondugunde ayirt etmek icin:
// 0 = kapandi / hata / bosta sure doldu, 1 = http_recv_ready istegin devamini
// bekliyor, 408 = okuma suresi doldu, 413 = govde siniri asildi, 431 = baslik
// blogu sigmadi.
// Wings 413'te istemciye yanit yazip kapatiyor (eskiden SESSIZCE kapatiyordu).
static thread_local int g_http_recv_err = 0;

// Rota-onekli sinir tablosu: "varsayilan;onek=sinir;onek=sinir". Dizgi
// (dizi degil): tablo butun isciler arasinda ortak ve degismez; bir diziyi
// burada okumak arr_items() ile kutusunu ACIP diziyi degistirirdi — N
// iplikten ayni anda. En uzun eslesen onek kazanir.
static int http_recv_pick_limit(const char *spec, int spec_len,
                                const char *req, int req_len, int *out_default) {
  int i = 0;
  long long def = 0;
  while (i < spec_len && spec[i] >= '0' && spec[i] <= '9') {
    def = def * 10 + (spec[i] - '0');
    if (def > 0x7fffffffLL) def = 0x7fffffffLL;
    i++;
  }
  if (def < 1024) def = 1024;
  *out_default = (int)def;
  // Istek satirindan yol: "METHOD SP yol[?sorgu] SP ..."
  int p = 0;
  while (p < req_len && req[p] != ' ' && req[p] != '\r') p++;
  if (p >= req_len || req[p] != ' ') return (int)def;
  p++;
  int ps = p;
  while (p < req_len && req[p] != ' ' && req[p] != '?' && req[p] != '\r') p++;
  int path_len = p - ps;
  const char *path = req + ps;
  long long best = def;
  int best_len = -1;
  while (i < spec_len) {
    if (spec[i] == ';') { i++; continue; }
    int ks = i;
    while (i < spec_len && spec[i] != '=' && spec[i] != ';') i++;
    int klen = i - ks;
    if (i >= spec_len || spec[i] != '=') continue;
    i++;
    long long v = 0;
    while (i < spec_len && spec[i] >= '0' && spec[i] <= '9') {
      v = v * 10 + (spec[i] - '0');
      if (v > 0x7fffffffLL) v = 0x7fffffffLL;
      i++;
    }
    if (klen > 0 && klen <= path_len && klen > best_len &&
        memcmp(path, spec + ks, (size_t)klen) == 0) {
      best = v < 1024 ? 1024 : v;
      best_len = klen;
    }
  }
  return (int)best;
}

// ---------------------------------------------------------------------------
// Okuma suresi siniri — slowloris (2026-11-26).
//
// Eskiden okuyucu recv()'i SINIRSIZ bekliyordu: baslik baytlarini damla damla
// gonderen bir istemci isciyi sonsuza dek tutuyordu (listen_pool'da N yavas
// istemci = N iscinin hepsi; listen_evented'de TEK yavas istemci butun
// donguyu). `http_read_timeout(ms)` sureci kapsayan tek bir ayar koyar
// (varsayilan 0 = eski davranis; wings 10 000 ms veriyor):
//   * baslik evresi: cagrinin girisinden baslik blogunun sonuna kadar TOPLAM
//     sure (keep-alive bosta bekleme de buna dahil — yeni istegin ilk baytini
//     beklemek de bir okumadir);
//   * govde evresi: her recv arasinda en fazla `ms` (ilerleme varsa yavas
//     yukleme kesilmez).
// Sure dolarsa "" doner; o ana dek bayt geldiyse http_recv_error() == 408
// (wings 408 yaziyor), hic bayt gelmediyse 0 (bosta baglanti, sessizce kapanir).
static std::atomic<int> g_http_read_timeout_ms{0};

// http_recv_error() == 1: http_recv_ready istegin devamini bekliyor (fd poll
// kumesinde kalmali, yanit yazilmaz).
#define HTTP_RECV_PENDING 1

VMValue aot_http_read_timeout_ptr(VMValue *msv) {
  int prev = g_http_read_timeout_ms.load(std::memory_order_relaxed);
  if (msv && IS_INT(*msv) && AS_INT(*msv) >= 0) {
    int64_t ms = AS_INT(*msv);
    if (ms > 0x7fffffffLL) ms = 0x7fffffffLL;
    g_http_read_timeout_ms.store((int)ms, std::memory_order_relaxed);
  }
  return VM_INT(prev);
}

// "\r\n\r\n" arar; bulursa baslik blogunun bittigi ofseti (dahil), yoksa -1.
static int http_find_header_end(const char *buf, int from, int total) {
  if (from < 0) from = 0;
  for (int i = from; i + 3 < total; i++) {
    if (buf[i] == '\r' && buf[i + 1] == '\n' && buf[i + 2] == '\r' &&
        buf[i + 3] == '\n')
      return i + 4;
  }
  return -1;
}

// Baslik blogundan (buf[0..header_end)) Content-Length; yoksa 0.
static int http_content_length(const char *buf, int header_end) {
  const char *hdr_end = buf + header_end - 4;
  const char *line_start = buf;
  const char *prefix = "Content-Length:";
  const int plen = 15;
  while (line_start < hdr_end) {
    const char *line_end = line_start;
    while (line_end < hdr_end && *line_end != '\r' && *line_end != '\n')
      line_end++;
    if (line_end - line_start > plen) {
      bool m = true;
      for (int j = 0; j < plen; j++) {
        char a = line_start[j], b = prefix[j];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) { m = false; break; }
      }
      if (m) {
        const char *p = line_start + plen;
        while (p < line_end && (*p == ' ' || *p == '\t')) p++;
        long long val = 0;
        while (p < line_end && *p >= '0' && *p <= '9') {
          val = val * 10 + (*p - '0');
          // Clamp to int range so the cap math below stays safe.
          if (val > 0x7fffffffLL) val = 0x7fffffffLL;
          p++;
        }
        return (int)val;
      }
    }
    line_start = line_end;
    if (line_start < hdr_end && *line_start == '\r') line_start++;
    if (line_start < hdr_end && *line_start == '\n') line_start++;
  }
  return 0;
}

// max_bytes argumani: int (tek sinir) ya da rota-onekli tablo dizgisi.
struct HttpRecvLimits {
  int max_bytes;
  const char *spec;
  int spec_len;
};

static HttpRecvLimits http_recv_limits(VMValue maxVal) {
  HttpRecvLimits l;
  // Default cap: 16 MiB. Big enough for realistic API uploads (package
  // tarballs, multi-record JSON imports), small enough that a single
  // worker can't exhaust memory under attack.
  l.max_bytes = IS_INT(maxVal) ? (int)AS_INT(maxVal) : 16 * 1024 * 1024;
  l.spec = nullptr;
  l.spec_len = 0;
  if (IS_STRING(maxVal)) {
    l.spec = AS_STRING(maxVal)->chars;
    l.spec_len = AS_STRING(maxVal)->length;
    int d = 0;
    http_recv_pick_limit(l.spec, l.spec_len, "", 0, &d);
    l.max_bytes = d;
  }
  if (l.max_bytes < 1024) l.max_bytes = 1024;
  return l;
}

// Baslik bilindikten sonra gecerli sinir. Rota-onekli tablo verildiyse sinir
// istegin yoluna gore secilir (ornek: genel 1 MB, /api/upload 10 MB).
static int http_limit_for(const HttpRecvLimits &l, const char *buf,
                          int header_end) {
  if (!l.spec) return l.max_bytes;
  int d = 0;
  return http_recv_pick_limit(l.spec, l.spec_len, buf, header_end, &d);
}

static const int HTTP_HEADER_CAP = 65536;

VMValue aot_http_recv_request(VMValue fdVal, VMValue maxVal) {
  g_http_recv_err = 0;
  if (!IS_INT(fdVal))
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  tulpar_socket fd = (tulpar_socket)AS_INT(fdVal);
  HttpRecvLimits lim = http_recv_limits(maxVal);
  int max_bytes = lim.max_bytes;

  static const int STATIC_CAP = HTTP_HEADER_CAP;
  // Thread basina 64 KB baslik tamponu. Eskiden duz `thread_local char *`
  // idi ve thread bitince BIRAKILMIYORDU: listen_async her baglanti icin bir
  // thread aciyor, yani baglanti basina 64 KB (olculdu 2026-11-27: 3000 yeni
  // baglantida heap +192 MB, thread arenasi duzeltildikten sonra kalan tek
  // buyuk kalem). Tutucunun yikicisi thread cikisinda birakir.
  struct BaslikTamponu {
    char *p = nullptr;
    ~BaslikTamponu() { free(p); }
  };
  static thread_local BaslikTamponu static_buf;
  if (!static_buf.p) {
    static_buf.p = (char *)malloc(STATIC_CAP + 1);
  }
  char *buf = static_buf.p;
  int cap = static_buf.p ? STATIC_CAP : 0;
  bool buf_owned = false;
  if (!buf) {
    // First-call malloc failed — fall back to per-call alloc capped at
    // either max_bytes or STATIC_CAP, whichever is smaller, so we still
    // make progress on the header read.
    int initial = max_bytes < STATIC_CAP ? max_bytes : STATIC_CAP;
    buf = (char *)malloc(initial + 1);
    if (!buf) return VM_OBJ((Obj *)aot_allocate_string("", 0));
    cap = initial;
    buf_owned = true;
  }

  int total = 0;
  int header_end = -1;
  int needed = -1;

  // Okuma suresi (yukaridaki blok). 0 = kapali: recv eskisi gibi bekler ve
  // socket_timeout(fd, ms) yalniz recv'in kendi zaman asimi olarak isler.
  const int read_to = g_http_read_timeout_ms.load(std::memory_order_relaxed);
  int rcv_slice = 0;
  double hdr_deadline = 0.0;
  if (read_to > 0) {
    // poll "okunabilir" dedikten sonra recv beklemez; soketin SO_RCVTIMEO'su
    // (graceful listen() 2 s koyuyor) artik poll'a uygulanmali.
    rcv_slice = tulpar_socket_get_rcvtimeo_ms(fd);
    hdr_deadline = tulpar_clock_ms() + (double)read_to;
  }

  for (;;) {
    // Read window: until we know `needed`, fill up to `cap`. After that,
    // fill up to `needed`. Either way, `cap` is the hard physical bound.
    int target = (needed > 0) ? needed : cap;
    if (target > cap) target = cap; // belt-and-braces
    if (total >= target) break;

    if (read_to > 0 && !http_elde_bayt_var((int64_t)fd)) {
      int wait = read_to;
      if (header_end < 0) {
        double rem = hdr_deadline - tulpar_clock_ms();
        wait = rem <= 0.0 ? 0 : (int)rem + 1;
      }
      if (rcv_slice > 0 && rcv_slice < wait) wait = rcv_slice;
      int r = wait > 0 ? tulpar_socket_wait_readable(fd, wait) : 0;
      if (r <= 0) {
        if (r == 0 && total > 0) g_http_recv_err = 408;
        if (buf_owned) free(buf);
        return VM_OBJ((Obj *)aot_allocate_string("", 0));
      }
    }

    ssize_t n = http_soket_oku(fd, buf + total, target - total);
    if (n <= 0) {
      if (buf_owned) free(buf);
      return VM_OBJ((Obj *)aot_allocate_string("", 0));
    }
    total += (int)n;

    if (header_end < 0) {
      header_end = http_find_header_end(buf, total - (int)n - 3, total);
      if (header_end < 0) {
        // Header didn't fit in `cap` bytes — pathological client; reject.
        if (total >= cap) {
          if (buf_owned) free(buf);
          g_http_recv_err = 431;
          return VM_OBJ((Obj *)aot_allocate_string("", 0));
        }
        continue;
      }

      needed = header_end + http_content_length(buf, header_end);
      max_bytes = http_limit_for(lim, buf, header_end);

      // DoS guard: announced body would push us past max_bytes. Govde
      // OKUNMADAN reddedilir — yalniz Content-Length'e bakilir.
      if (needed > max_bytes || needed < header_end) {
        if (buf_owned) free(buf);
        g_http_recv_err = 413;
        return VM_OBJ((Obj *)aot_allocate_string("", 0));
      }

      // Body too big for the static buffer → grow into a private heap
      // allocation. Copy what we already received so the recv loop can
      // continue from `total` without restarting.
      if (needed > cap) {
        char *grown = (char *)malloc((size_t)needed + 1);
        if (!grown) {
          if (buf_owned) free(buf);
          return VM_OBJ((Obj *)aot_allocate_string("", 0));
        }
        memcpy(grown, buf, (size_t)total);
        if (buf_owned) free(buf);
        buf = grown;
        cap = needed;
        buf_owned = true;
      }
    }

    if (needed > 0 && total >= needed) break;
  }

  buf[total] = '\0';
  ObjString *res = aot_allocate_string(buf, total);
  if (buf_owned) free(buf);
  return VM_OBJ((Obj *)res);
}

// ---------------------------------------------------------------------------
// http_recv_ready(fd, max_bytes) -> str — BLOKLAMAYAN, kaldigi yerden devam
// eden okuyucu (listen_evented icin, 2026-11-26).
//
// Bloklayan okuyucu tek iplikli olay dongusunde kullanilamaz: yarim baslik
// gonderen tek istemci, bekledigi surece BUTUN baglantilari durdurur. Bu
// okuyucu yalniz o an sokette bekleyen baytlari alir, eksik istegi fd basina
// (iplige ozel) bir tamponda saklar ve doner:
//   * istek tamamsa: istegin metni (http_recv_request ile ayni bicim);
//   * eksikse: "" + http_recv_error() == 1 — fd poll kumesinde kalir;
//   * kapandi/hata: "" + 0; sinir asimi: "" + 413 / 431.
// Siniri ve tablo bicimi http_recv_request ile aynidir. Yarim kalmis istekler
// http_recv_expired() ile sure asiminda toplanir; socket_close durumu siler.
struct HttpPending {
  std::string buf;
  double started;
  double last;
  int header_end;
  int needed;
  // PIPELINING (2026-11-26): tamamlanan istegin ARDINDAN ayni okumada gelen
  // baytlar (istemcinin bir sonraki istegi) atilmaz, burada bekler. Yeni
  // bayt gelmeyecegi icin poll uyanmaz: http_poll bu fd'yi hemen "hazir"
  // sayar. Eskiden ikinci istek sessizce kayboluyordu (olculdu:
  // tests/wings_yazma_smoke.py).
  bool leftover = false;
};

// Isaretci: ipligin cikisinda yikici sirasina takilmamak icin (olay dongusu
// ana iplikte yasar, harita surec sonuna dek durur).
static thread_local std::unordered_map<int64_t, HttpPending> *g_http_pending =
    nullptr;

static std::unordered_map<int64_t, HttpPending> &http_pending_map() {
  if (!g_http_pending)
    g_http_pending = new std::unordered_map<int64_t, HttpPending>();
  return *g_http_pending;
}

// ---- BLOKLAMAYAN YAZMA (listen_evented, 2026-11-26) ------------------------
// Eskiden olay dongusu yaniti `socket_send` ile BLOKLU yaziyordu: yanitini
// okumayan tek bir istemci (buyuk yanit, kucuk alma penceresi) soket tamponu
// dolunca butun donguyu durduruyordu — slowloris'in yazma ikizi. Simdi:
//   http_send_queued(fd, veri, kapat) -> 0 hepsi gitti | 1 kuyrukta | -1 hata
// Kuyruktaki fd'nin cikti tamponu http_poll'da POLLOUT gelince bosaltilir;
// `kapat` = 1 ise (keep-alive yok) bosalinca runtime fd'yi KENDISI kapatir —
// cagiran onu poll kumesinden hemen cikarir ama kapatmaz. Ayni fd'ye ikinci
// yanit (pipelining) kuyrugun SONUNA eklenir: sira korunur. Harita iplige
// ozel: her olay dongusu kendi fd'lerinin sahibi (listen_evented coklu
// iscide de).
struct HttpOut {
  std::string data;
  size_t off = 0;
  bool close_after = false;
};
static thread_local std::unordered_map<int64_t, HttpOut> *g_http_out = nullptr;
static std::unordered_map<int64_t, HttpOut> &http_out_map() {
  if (!g_http_out) g_http_out = new std::unordered_map<int64_t, HttpOut>();
  return *g_http_out;
}
// 0 = bitti, 1 = bekliyor, -1 = hata
static int http_out_flush(int64_t fd, HttpOut &o) {
  while (o.off < o.data.size()) {
    long n = tulpar_socket_send_nb((tulpar_socket)fd, o.data.data() + o.off, o.data.size() - o.off);
    if (n < 0) return -1;
    if (n == 0) return 1;
    o.off += (size_t)n;
  }
  return 0;
}

// ---- TOPLU GONDERIM (2026-12-28) --------------------------------------------
// Keep-alive yanitlari turun sonuna (http_poll) kadar biriktirilir ve tek
// cekirdek gecisiyle gonderilir (platform_batch_send.h). Halka acilamiyorsa
// hicbir sey biriktirilmez. Hazir bir yaniti yavas bir handler'in arkasinda
// bekletmemek icin:
//   * bir istek HTTP_TOPLU_YAVAS_MS'den uzun surduyse sonraki
//     HTTP_TOPLU_SOGUMA istek biriktirilmez;
//   * ilk biriken yanit HTTP_TOPLU_YAVAS_MS'den uzun beklediyse ya da
//     HTTP_TOPLU_ADET / HTTP_TOPLU_BAYT dolduysa tur bitmeden gonderilir.
// Buyuk yanitlar biriktirilmez: kazanc gecis basina, kopya bayt basina.
#define HTTP_TOPLU_ADET 64
#define HTTP_TOPLU_BAYT (256 * 1024)
#define HTTP_TOPLU_TEK_BAYT (16 * 1024)
#define HTTP_TOPLU_YAVAS_MS 0.2
#define HTTP_TOPLU_SOGUMA 1024
struct HttpToplu {
  struct Oge {
    int64_t fd;
    size_t off, len;
  };
  std::vector<Oge> ogeler;
  std::string veri;
  double ilk = 0.0;         // ilk biriken yanitin ani
  double istek_basi = 0.0;  // islenen istegin okundugu an
  int soguma = 0;
};
// Isaretci (deger degil): exit() thread_local yikicilarini atexit'ten once
// kosar, son bosaltma gecerli bellege dokunmali.
static thread_local HttpToplu *g_http_toplu = nullptr;

static void http_toplu_bosalt() {
  HttpToplu *t = g_http_toplu;
  if (!t || t->ogeler.empty()) return;
  const size_t n = t->ogeler.size();
  TulparSendItem it[HTTP_TOPLU_ADET];
  for (size_t i = 0; i < n; i++) {
    it[i].fd = t->ogeler[i].fd;
    it[i].buf = t->veri.data() + t->ogeler[i].off;
    it[i].len = t->ogeler[i].len;
    it[i].sent = 0;
  }
  tulpar_socket_send_batch(it, n);
  for (size_t i = 0; i < n; i++) {
    if (it[i].sent < 0) {
      // Baglanti olmus: http_poll onu HUP ile bildirir, dongu kapatir.
      tulpar_socket_shutdown_both((tulpar_socket)it[i].fd);
    } else if ((size_t)it[i].sent < it[i].len) {
      HttpOut o;
      o.data.assign(it[i].buf + it[i].sent, it[i].len - (size_t)it[i].sent);
      http_out_map().emplace(it[i].fd, std::move(o));
    }
  }
  t->ogeler.clear();
  t->veri.clear();
}

// true: yanit biriktirildi (ya da birikenlerle birlikte gonderildi).
static bool http_toplu_ekle(int64_t fd, const char *p, size_t len) {
  HttpToplu *t = g_http_toplu;
  if (!t) return false;
  const double simdi = tulpar_clock_ms();
  if (simdi - t->istek_basi > HTTP_TOPLU_YAVAS_MS) t->soguma = HTTP_TOPLU_SOGUMA;
  if (t->soguma > 0 || len > HTTP_TOPLU_TEK_BAYT) {
    if (t->soguma > 0) t->soguma--;
    http_toplu_bosalt();
    return false;
  }
  if (t->ogeler.empty()) t->ilk = simdi;
  t->ogeler.push_back({fd, t->veri.size(), len});
  t->veri.append(p, len);
  if (t->ogeler.size() >= HTTP_TOPLU_ADET || t->veri.size() >= HTTP_TOPLU_BAYT ||
      simdi - t->ilk > HTTP_TOPLU_YAVAS_MS)
    http_toplu_bosalt();
  return true;
}

static bool http_has_leftover(int64_t fd);

// ---- TOPLU OKUMA (2026-12-28) -------------------------------------------------
// http_poll'un hazir dedigi baglantilarin istekleri tek cekirdek gecisiyle
// okunur; http_recv_ready soketten once buraya bakar. Yalniz bu iplikte
// http_recv_ready ile okunmus ve yarim istegi olmayan fd'ler: http_poll'u kendi
// okuyucusuyla kullanan bir dongunun bayti alinmaz, yarim istekte sinir
// denetimi (Content-Length) eski yolda kalir. Cagiran o turda okumazsa baytlar
// sonraki http_poll girisinde `leftover` olur (http_onoku_iade): cekirdek
// tamponu bosaldigi icin poll o fd'yi bir daha haber vermezdi.
#define HTTP_ONOKU_BAYT 4096
struct HttpOnOku {
  int dolu = 0;                           // it[0..dolu) bu turda okundu
  std::unordered_map<int64_t, int> yuva;  // fd -> yuva; -1: bu turda okunmadi
  TulparSendItem it[TULPAR_BATCH_MAX];
  std::vector<char> tampon = std::vector<char>((size_t)TULPAR_BATCH_MAX * HTTP_ONOKU_BAYT);
};
static thread_local HttpOnOku *g_http_onoku = nullptr;

static void http_onoku_doldur(const int64_t *fds, int n) {
  HttpOnOku *o = g_http_onoku;
  if (!o || n < 2) return;
  int k = 0;
  int *yerler[TULPAR_BATCH_MAX];
  for (int i = 0; i < n && k < TULPAR_BATCH_MAX; i++) {
    auto y = o->yuva.find(fds[i]);
    if (y == o->yuva.end() || y->second >= 0 ||
        (g_http_pending && g_http_pending->count(fds[i])))
      continue;
    o->it[k].fd = fds[i];
    o->it[k].buf = o->tampon.data() + (size_t)k * HTTP_ONOKU_BAYT;
    o->it[k].len = HTTP_ONOKU_BAYT;
    o->it[k].sent = 0;
    y->second = k;  // listede iki kez gecen fd bir kez okunsun
    yerler[k++] = &y->second;
  }
  if (k >= 2 && tulpar_socket_recv_batch(o->it, (size_t)k)) {
    o->dolu = k;
    return;
  }
  for (int i = 0; i < k; i++) *yerler[i] = -1;
}

static void http_onoku_iade() {
  HttpOnOku *o = g_http_onoku;
  if (!o) return;
  for (int i = 0; i < o->dolu; i++) {
    auto y = o->yuva.find(o->it[i].fd);
    if (y == o->yuva.end() || y->second != i) continue;
    y->second = -1;
    if (o->it[i].sent <= 0) continue;  // kapanis/hata: poll yine haber verir
    HttpPending st;
    st.buf.assign(o->it[i].buf, (size_t)o->it[i].sent);
    st.started = st.last = tulpar_clock_ms();
    st.header_end = st.needed = -1;
    st.leftover = true;
    http_pending_map()[o->it[i].fd] = std::move(st);
  }
  o->dolu = 0;
}

// tulpar_socket_recv_nb; varsa once on okunan baytlar. cap >= HTTP_ONOKU_BAYT
// yarim istegi olmayan fd'de her zaman saglanir.
static long http_onoku_al(int64_t fd, char *buf, size_t cap) {
  HttpOnOku *o = g_http_onoku;
  if (o) {
    auto y = o->yuva.emplace(fd, -1).first;
    if (y->second >= 0) {
      const TulparSendItem &it = o->it[y->second];
      y->second = -1;
      if (it.sent > 0 && (size_t)it.sent <= cap) memcpy(buf, it.buf, (size_t)it.sent);
      return it.sent;
    }
  }
  return tulpar_socket_recv_nb((tulpar_socket)fd, buf, cap);
}

static bool http_elde_bayt_var(int64_t fd) {
  if (g_http_onoku) {
    auto y = g_http_onoku->yuva.find(fd);
    if (y != g_http_onoku->yuva.end() && y->second >= 0) return true;
  }
  return http_has_leftover(fd);
}

// http_recv_ready disindaki okuyucular (socket_receive, WebSocket cercevesi,
// http_recv_request): baglanti el degistirdiyse elde bekleyen baytlar once.
static ssize_t http_soket_oku(tulpar_socket fd, char *buf, int len) {
  const int64_t key = (int64_t)fd;
  if (len > 0 && http_elde_bayt_var(key)) {
    if (g_http_onoku) {
      auto y = g_http_onoku->yuva.find(key);
      if (y != g_http_onoku->yuva.end() && y->second >= 0) {
        TulparSendItem &it = g_http_onoku->it[y->second];
        const long n = it.sent < len ? it.sent : len;
        if (n > 0) {
          memcpy(buf, it.buf, (size_t)n);
          it.buf += n;
          it.sent -= n;
        }
        if (n <= 0 || it.sent == 0) g_http_onoku->yuva.erase(y);
        if (n != 0) return n;
        return (ssize_t)tulpar_recv(fd, buf, len, 0);
      }
    }
    auto p = g_http_pending->find(key);
    const size_t n = p->second.buf.copy(buf, (size_t)len);
    p->second.buf.erase(0, n);
    if (p->second.buf.empty()) g_http_pending->erase(p);
    return (ssize_t)n;
  }
  return (ssize_t)tulpar_recv(fd, buf, len, 0);
}

// http_poll donen iplik biriktirebilir; ilk cagrida halka denenir.
static void http_toplu_baslat() {
  static thread_local bool denendi = false;
  if (denendi) return;
  denendi = true;
  if (!tulpar_socket_batch_available()) return;
  g_http_toplu = new HttpToplu();
  g_http_onoku = new HttpOnOku();
  // Handler exit() cagirirsa ayni turda hazirlanmis yanitlar kaybolmasin.
  static std::once_flag once;
  std::call_once(once, [] { atexit(http_toplu_bosalt); });
}

static void http_out_forget(int64_t fd) {
  if (g_http_onoku) g_http_onoku->yuva.erase(fd);
  if (g_http_toplu)
    for (const auto &o : g_http_toplu->ogeler)
      if (o.fd == fd) {
        http_toplu_bosalt();
        break;
      }
  if (g_http_out) g_http_out->erase(fd);
}

VMValue aot_http_send_queued_ptr(VMValue *fdv, VMValue *datav, VMValue *closev) {
  if (!fdv || !IS_INT(*fdv) || !datav || !IS_STRING(*datav)) return VM_INT(-1);
  int64_t fd = AS_INT(*fdv);
  ObjString *str = AS_STRING(*datav);
  const bool close_after = closev && ((IS_INT(*closev) && AS_INT(*closev)) ||
                                      (IS_BOOL(*closev) && AS_BOOL(*closev)));
  auto &map = http_out_map();
  auto it = map.find(fd);
  if (it != map.end()) {  // onceki yanit hala kuyrukta: sira korunur
    it->second.data.append(str->chars, (size_t)str->length);
    it->second.close_after = it->second.close_after || close_after;
    return VM_INT(1);
  }
  if (!close_after && http_toplu_ekle(fd, str->chars, (size_t)str->length))
    return VM_INT(0);
  HttpOut o;
  o.data.assign(str->chars, (size_t)str->length);
  int r = http_out_flush(fd, o);
  if (r == 0) return VM_INT(0);
  if (r < 0) return VM_INT(-1);
  o.close_after = close_after;
  map.emplace(fd, std::move(o));
  return VM_INT(1);
}

// Kuyrukta bekleyen cikti bayti (gozlem/test icin).
VMValue aot_http_send_pending_ptr(VMValue *fdv) {
  http_toplu_bosalt();
  if (!g_http_out) return VM_INT(0);
  if (fdv && IS_INT(*fdv)) {
    auto it = g_http_out->find(AS_INT(*fdv));
    return VM_INT(it == g_http_out->end() ? 0 : (int64_t)(it->second.data.size() - it->second.off));
  }
  int64_t t = 0;
  for (auto &kv : *g_http_out) t += (int64_t)(kv.second.data.size() - kv.second.off);
  return VM_INT(t);
}

// http_poll(fds, ms): socket_poll gibi okunabilir INDEKSLERI dondurur; ek
// olarak cikti kuyrugu olan fd'ler icin POLLOUT ister ve yazilabilir olanlari
// bosaltir. `kapat` isaretli ve bosalan (ya da hata veren) fd'ler kapatilir.
// Cagiranin listesinde olmayan (kapanmayi bekleyen) kuyruklu fd'ler de poll'a
// katilir — yoksa hic bosalmazlardi. Kuyruk varken bekleme suresi kisalmaz:
// POLLOUT kendisi uyandirir.
static void http_poll_flush_and_reap(tulpar_pollfd *p, int n) {
  if (!g_http_out) return;
  for (int i = 0; i < n; i++) {
    if (!(p[i].revents & (POLLOUT | POLLERR | POLLHUP))) continue;
    auto it = g_http_out->find((int64_t)p[i].fd);
    if (it == g_http_out->end()) continue;
    int r = (p[i].revents & POLLOUT) ? http_out_flush((int64_t)p[i].fd, it->second) : -1;
    if (r == 1) continue;
    bool kapat = it->second.close_after || r < 0;
    g_http_out->erase(it);
    if (kapat) {
      if (g_http_pending) g_http_pending->erase((int64_t)p[i].fd);
      peer_ip_set((int64_t)p[i].fd, 0);
      tulpar_socket_close((tulpar_socket)p[i].fd);
    }
  }
}

VMValue aot_socket_poll(VMValue fdsVal, VMValue timeoutVal);
static VMValue aot_http_poll(VMValue fdsVal, VMValue timeoutVal);
// ---- ERISIM LOGU -----------------------------------------------------------
// http_access_log(method, path, status, ms, bytes, renk, ertele)
//   [HH:MM:SS] METHOD STATUS /path  → 142µs  - 248B
// Eskiden satir lib/wings.tpr'de ~20 dizgi birlestirmesiyle kuruluyor ve
// print ile yaziliyordu: istek basina bir write(2) ve stdout kilidinde olay
// donguleri arasi cekisme (strace: istek basina 2 futex). Simdi satir tek
// fwrite; `ertele` = 1 (listen_evented) bosaltmayi http_poll'a birakir, yani
// bir turun satirlari tek write ile, dongu beklemeye gecmeden once cikar.
// Ayni stdio tamponu kullanildigi icin print() ciktisiyla sira korunur.
static thread_local bool g_log_dirty = false;

static const char *log_method_color(const char *m) {
  if (!strcmp(m, "GET")) return "1;32";
  if (!strcmp(m, "POST")) return "1;33";
  if (!strcmp(m, "PUT")) return "1;34";
  if (!strcmp(m, "DELETE")) return "1;31";
  if (!strcmp(m, "PATCH")) return "1;35";
  if (!strcmp(m, "HEAD")) return "1;36";
  if (!strcmp(m, "OPTIONS")) return "1;90";
  return "1;37";
}

VMValue aot_http_access_log_ptr(VMValue *methodv, VMValue *pathv,
                                VMValue *statusv, VMValue *msv,
                                VMValue *bytesv, VMValue *colorv,
                                VMValue *deferv) {
  auto as_i = [](VMValue *v) -> long long {
    return v && IS_INT(*v) ? (long long)AS_INT(*v) : 0;
  };
  const char *method = methodv && IS_STRING(*methodv) ? AS_STRING(*methodv)->chars : "";
  const long long status = as_i(statusv), bytes = as_i(bytesv);
  double ms = !msv ? 0.0 : IS_FLOAT(*msv) ? AS_FLOAT(*msv) : (double)as_i(msv);
  if (!(ms > 0.0)) ms = 0.0;
  const bool color = as_i(colorv) != 0;

  // Saat saniyede bir bicimlenir.
  static thread_local time_t hms_t = (time_t)-1;
  static thread_local char hms[16];
  time_t now = time(nullptr);
  if (now != hms_t) {
    int sod = (int)(now % 86400);  // UTC
    snprintf(hms, sizeof(hms), "%02d:%02d:%02d", sod / 3600, sod / 60 % 60, sod % 60);
    hms_t = now;
  }

  char num[64];
  static thread_local std::string line;
  line.clear();
  auto put = [&](const char *code, const char *text) {
    if (color) { line += "\x1b["; line += code; line += 'm'; }
    line += text;
    if (color) line += "\x1b[0m";
  };
  line += "  ";
  snprintf(num, sizeof(num), "[%s] ", hms);
  put("1;90", num);
  snprintf(num, sizeof(num), "%-7.40s", method);
  put(log_method_color(method), num);
  snprintf(num, sizeof(num), "%lld", status);
  put(status >= 500 ? "1;31" : status >= 400 ? "1;33" : status >= 300 ? "1;36"
      : status >= 200 ? "1;32" : "1;37", num);
  line += ' ';
  if (pathv && IS_STRING(*pathv))
    line.append(AS_STRING(*pathv)->chars, (size_t)AS_STRING(*pathv)->length);
  line += "  ";
  if (ms < 1.0) {
    snprintf(num, sizeof(num), "→ %lldµs", (long long)round(ms * 1000.0));
  } else {
    long long t = (long long)round(ms * 10.0);
    snprintf(num, sizeof(num), "→ %lld.%lldms", t / 10, t % 10);
  }
  put(ms >= 500.0 ? "1;31" : ms >= 50.0 ? "1;33" : "1;32", num);
  line += "  ";
  if (bytes < 1024) {
    snprintf(num, sizeof(num), "- %lldB", bytes);
  } else {
    const bool mb = bytes >= 1048576;
    long long t = bytes * 10 / (mb ? 1048576 : 1024);
    snprintf(num, sizeof(num), "- %lld.%lld%s", t / 10, t % 10, mb ? "MB" : "KB");
  }
  put("1;90", num);
  line += '\n';
  fwrite(line.data(), 1, line.size(), stdout);
  if (as_i(deferv) != 0)
    g_log_dirty = true;
  else
    fflush(stdout);
  return VM_INT(0);
}

// ---- KABUL DAGILIMI (evented_workers(n), 2026-12-27) ------------------------
// Donguler ayni dinleme soketini paylasir ve hepsi uyanir. Yeni kabul edilen
// baglantinin istegi henuz gelmediyse kabul eden dongu hemen poll'a doner ve
// ikinci, ucuncu baglantiyi da kazanabiliyordu; istekler o dongude seri
// islenirken digerleri bos duruyordu (olculdu: 4 CPU yogun istek 3-4x).
// Kural: elinde ILK ISTEGI GELMEMIS baglanti olan dongu, istek ISLEMEYEN ve
// boylesi daha az olan baska bir dongu varsa kabulu ona birakir. Toplam
// baglanti sayisina bakmak kisa baglantilarda gereksiz birakiyordu (olculdu:
// Connection: close 89k -> 70k RPS). Dinleme soketi okunabilir kaldigi icin o dongu zaten
// uyaniktir; istek isleyen dongu sayilmaz, yani kimse mesgul birini beklemez.
// Aday gene de almazsa (zamanlanmadi, stdout'ta takildi) KABUL_BEKLE_MS sonra
// baglanti alinir: sessiz ya da takili bir dongu kabulu durduramaz.
//
// TURDA KAC KABUL (2026-12-28): eskiden bir. Donguler doluyken tur ~10 ms
// suruyor, yani ayni anda gelen 1000 baglantinin sonuncusu kuyrukta 1,3 s
// bekliyordu (olculdu: /big, 4 dongu; 1/3'ten cok bekleyen 300'e kadar). Artik
// dongu o turda karsiladigi istek kadar alir: bos dongu yine BIR alir (agir
// istek yigilmaz), dolu dongu kuyrugu katlanarak eritir. Ilkinden sonrakiler,
// canli dongulerin en az baglantilisini KABUL_PAY'dan cok gecemez — sinirsiz
// hali baglantiyi 137/219/250/398 dagitiyor, p90'i 16 -> 23 ms yapiyordu.
// "Canli": son KABUL_CANLI_MS icinde tur donmus; takili dongu olcu degil.
#define KABUL_DONGU_MAX 256
#define KABUL_BEKLE_MS 1.0
#define KABUL_PAY 8
#define KABUL_CANLI_MS 100.0
struct alignas(64) KabulYuvasi {  // her tur yazilir: satir paylasma
  std::atomic<int> dolu{0};
  std::atomic<int> mesgul{0};
  std::atomic<int> bekleyen{0};  // kabul edildi, ilk istegi gelmedi
  std::atomic<int> bagli{0};     // dongunun tuttugu baglanti
  std::atomic<double> tur_ms{0.0};  // son tur basi
};
static KabulYuvasi g_kabul[KABUL_DONGU_MAX];
static std::atomic<int> g_kabul_ust{0};  // kullanilmis en buyuk yuva + 1
struct KabulKaydi {
  int i = -1;
  double birakma_basi = 0.0;
  int hazir = 0;   // bu turda istegi gelen baglanti
  int alinan = 0;  // bu turda kabul edilen
  std::unordered_set<int64_t> bekleyen;
  void yayinla() {
    if (i >= 0) g_kabul[i].bekleyen.store((int)bekleyen.size(), std::memory_order_relaxed);
  }
  void unut(int64_t fd) {  // istegi geldi ya da kapandi
    if (i >= 0 && bekleyen.erase(fd)) yayinla();
  }
  ~KabulKaydi() {
    if (i >= 0) g_kabul[i].dolu.store(0);
  }
};
static thread_local KabulKaydi g_kabul_ben;

static void kabul_mesgul(int m) {
  if (g_kabul_ben.i >= 0) g_kabul[g_kabul_ben.i].mesgul.store(m, std::memory_order_relaxed);
}

// http_poll'dan donuste: tur basladi.
static void kabul_tur(const VMValue *fdsv, VMValue hazir) {
  KabulKaydi &ben = g_kabul_ben;
  if (ben.i < 0 || !fdsv || !IS_ARRAY(*fdsv) || !IS_ARRAY(hazir)) return;
  ObjArray *h = AS_ARRAY(hazir);
  VMValue ilk = h->count > 0 ? arr_get(h, 0) : VM_INT(-1);
  ben.hazir = h->count - (IS_INT(ilk) && AS_INT(ilk) == 0 ? 1 : 0);  // 0: dinleme soketi
  ben.alinan = 0;
  g_kabul[ben.i].bagli.store(AS_ARRAY(*fdsv)->count - 1, std::memory_order_relaxed);
  g_kabul[ben.i].tur_ms.store(tulpar_clock_ms(), std::memory_order_relaxed);
}

// Turun ilkinden sonraki kabulu: hak bitti mi, dongu one mi gecti?
static bool kabul_hakki_var(const KabulKaydi &ben) {
  if (ben.alinan >= ben.hazir) return false;
  const int bagli = g_kabul[ben.i].bagli.load(std::memory_order_relaxed);
  const double simdi = tulpar_clock_ms();
  const int ust = g_kabul_ust.load(std::memory_order_relaxed);
  for (int k = 0; k < ust; k++)
    if (k != ben.i && g_kabul[k].dolu.load(std::memory_order_relaxed) &&
        g_kabul[k].bagli.load(std::memory_order_relaxed) + KABUL_PAY <= bagli &&
        simdi - g_kabul[k].tur_ms.load(std::memory_order_relaxed) < KABUL_CANLI_MS)
      return false;
  return true;
}

// http_accept_shared(server) -> fd | -1 (yok, bu turun hakki bitti ya da baska
// donguye birakildi). Dongu -1 gorene kadar cagirir.
VMValue aot_http_accept_shared_ptr(VMValue *serverv) {
  if (!serverv || !IS_INT(*serverv)) return VM_INT(-1);
  KabulKaydi &ben = g_kabul_ben;
  if (ben.i < 0) return aot_socket_accept(*serverv);
  kabul_mesgul(0);  // turun hazir istekleri bitti
  if (ben.alinan > 0 && !kabul_hakki_var(ben)) return VM_INT(-1);
  const int sayi = (int)ben.bekleyen.size();
  const int ust = g_kabul_ust.load(std::memory_order_relaxed);
  for (int k = 0; sayi > 0 && k < ust; k++) {
    if (k == ben.i || !g_kabul[k].dolu.load(std::memory_order_relaxed) ||
        g_kabul[k].mesgul.load(std::memory_order_relaxed) ||
        g_kabul[k].bekleyen.load(std::memory_order_relaxed) >= sayi)
      continue;
    if (ben.alinan > 0) return VM_INT(-1);
    const double simdi = tulpar_clock_ms();
    if (ben.birakma_basi == 0.0) ben.birakma_basi = simdi;
    if (simdi - ben.birakma_basi < KABUL_BEKLE_MS) {
      std::this_thread::yield();
      return VM_INT(-1);
    }
    break;
  }
  ben.birakma_basi = 0.0;
  VMValue fd = aot_socket_accept(*serverv);
  if (IS_INT(fd) && AS_INT(fd) >= 0) {
    ben.bekleyen.insert(AS_INT(fd));
    ben.yayinla();
    ben.alinan++;
    g_kabul[ben.i].bagli.fetch_add(1, std::memory_order_relaxed);
  }
  return fd;
}

// Dongunun ilk isi: yuva al. Yuva kalmazsa dongu eskisi gibi kabul eder.
// Linux'ta ayrica TCP_DEFER_ACCEPT: baglanti ilk bayti gelince kabul edilir,
// yani yukaridaki birakma kurali nadiren gerekir (kural tek basina Connection:
// close'da p99,9'u 8 -> 13 ms yapiyordu). macOS/Windows'ta is kuralda.
VMValue aot_http_loop_register_ptr(VMValue *serverv) {
  if (serverv && IS_INT(*serverv))
    tulpar_socket_defer_accept((tulpar_socket)AS_INT(*serverv), 1);
  if (g_kabul_ben.i >= 0) return VM_INT(g_kabul_ben.i);
  for (int k = 0; k < KABUL_DONGU_MAX; k++) {
    int bos = 0;
    if (g_kabul[k].dolu.load() == 0 && g_kabul[k].dolu.compare_exchange_strong(bos, 1)) {
      g_kabul[k].mesgul.store(0);
      g_kabul[k].bekleyen.store(0);
      g_kabul[k].bagli.store(0);
      g_kabul[k].tur_ms.store(0.0);
      g_kabul_ben.i = k;
      int u = g_kabul_ust.load();
      while (u < k + 1 && !g_kabul_ust.compare_exchange_weak(u, k + 1)) {}
      break;
    }
  }
  return VM_INT(g_kabul_ben.i);
}

VMValue aot_http_poll_ptr(VMValue *fdsv, VMValue *msv) {
  kabul_mesgul(0);
  http_toplu_baslat();
  http_toplu_bosalt();
  http_onoku_iade();
  if (g_log_dirty) {  // ertelenen erisim logu: beklemeden once bosalt
    g_log_dirty = false;
    fflush(stdout);
  }
  VMValue hazir = aot_http_poll(fdsv ? *fdsv : VM_VOID(), msv ? *msv : VM_INT(0));
  kabul_tur(fdsv, hazir);
  if (g_http_onoku && fdsv && IS_ARRAY(*fdsv) && IS_ARRAY(hazir)) {
    ObjArray *h = AS_ARRAY(hazir), *f = AS_ARRAY(*fdsv);
    int64_t fds[TULPAR_BATCH_MAX];
    int n = 0;
    for (int i = 0; i < (int)h->count && n < TULPAR_BATCH_MAX; i++) {
      VMValue fd = arr_get(f, (int)AS_INT(arr_get(h, i)));
      if (IS_INT(fd)) fds[n++] = AS_INT(fd);
    }
    http_onoku_doldur(fds, n);
  }
  return hazir;
}
static VMValue aot_http_poll(VMValue fdsVal, VMValue timeoutVal) {
  bool any_left = false;
  if (g_http_pending && IS_ARRAY(fdsVal)) {
    ObjArray *arr = AS_ARRAY(fdsVal);
    for (int i = 0; i < (int)arr->count && !any_left; i++) {
      VMValue v = arr_get(arr, i);
      if (IS_INT(v) && http_has_leftover(AS_INT(v))) any_left = true;
    }
  }
  if ((!g_http_out || g_http_out->empty()) && !any_left) return aot_socket_poll(fdsVal, timeoutVal);
  std::vector<tulpar_pollfd> p;
  std::unordered_map<int64_t, int> in_list;
  int nfds = 0;
  if (IS_ARRAY(fdsVal)) {
    ObjArray *arr = AS_ARRAY(fdsVal);
    nfds = (int)arr->count;
    for (int i = 0; i < nfds; i++) {
      VMValue v = arr_get(arr, i);
      tulpar_pollfd x;
      x.fd = (tulpar_socket)(IS_INT(v) ? AS_INT(v) : -1);
      x.events = POLLIN;
      if (IS_INT(v) && g_http_out && g_http_out->count(AS_INT(v))) x.events |= POLLOUT;
      x.revents = 0;
      p.push_back(x);
      if (IS_INT(v)) in_list[AS_INT(v)] = i;
    }
  }
  if (g_http_out) for (auto &kv : *g_http_out) {
    if (in_list.count(kv.first)) continue;
    tulpar_pollfd x;
    x.fd = (tulpar_socket)kv.first;
    x.events = POLLOUT;
    x.revents = 0;
    p.push_back(x);
  }
  int timeout_ms = IS_INT(timeoutVal) ? (int)AS_INT(timeoutVal) : 0;
  if (any_left) timeout_ms = 0;  // bekleyen pipelined istek: hemen don
  int rc = tulpar_socket_poll(p.data(), (unsigned int)p.size(), timeout_ms);
  std::vector<int> ready;
  for (int i = 0; i < nfds; i++) {
    const bool io = rc > 0 && (p[(size_t)i].revents & (POLLIN | POLLERR | POLLHUP));
    const bool left = any_left && http_has_leftover((int64_t)p[(size_t)i].fd);
    if (io || left) ready.push_back(i);
  }
  if (rc > 0) http_poll_flush_and_reap(p.data(), (int)p.size());
  ObjArray *a = (ObjArray *)aot_arena_alloc(sizeof(ObjArray));
  a->obj.type = OBJ_ARRAY;
  a->idata = nullptr;
  a->obj.arena_allocated = 1;
  a->obj.ref_count = 1;
  a->obj.is_moved = 0;
  a->capacity = (int)ready.size();
  a->count = (int)ready.size();
  a->items_ = ready.empty() ? nullptr : (VMValue *)aot_arena_alloc(sizeof(VMValue) * ready.size());
  for (size_t i = 0; i < ready.size(); i++) arr_items(a)[i] = VM_INT(ready[i]);
  return VM_OBJ((Obj *)a);
}

// socket_close cagirir: ayni fd numarasi yeni bir baglantiya verildiginde eski
// baglantinin yarim istegi ona karismasin.
static void http_pending_forget(int64_t fd) {
  if (g_http_pending) g_http_pending->erase(fd);
  g_kabul_ben.unut(fd);
  http_out_forget(fd);
}

VMValue aot_http_recv_ready_ptr(VMValue *fdv, VMValue *maxv) {
  g_http_recv_err = 0;
  if (!fdv || !IS_INT(*fdv))
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  int64_t key = AS_INT(*fdv);
  HttpRecvLimits lim = http_recv_limits(maxv ? *maxv : VM_VOID());

  auto &map = http_pending_map();
  auto it = map.find(key);
  bool ilk = false;
  if (it == map.end()) {
    HttpPending fresh;
    fresh.started = fresh.last = tulpar_clock_ms();
    fresh.header_end = -1;
    fresh.needed = -1;
    it = map.emplace(key, std::move(fresh)).first;
    ilk = true;
  }
  HttpPending &st = it->second;
  // Elde bekleyen baytlar (pipelined istek, okunmamis on okuma) yeni okunmus
  // gibi ayristirilir; yoksa govde siniri (413) onlarda denetlenmezdi.
  bool elde = st.leftover && !st.buf.empty();
  st.leftover = false;  // bu cagri tamponu isliyor; tekrar "hazir" saymaya gerek yok

  char tmp[16384];
  bool progressed = false;
  for (;;) {
    int size = (int)st.buf.size();
    int want = (int)sizeof(tmp);
    if (st.needed > 0) {
      int left = st.needed - size;
      if (left <= 0) break;
      if (left < want) want = left;
    } else {
      int room = HTTP_HEADER_CAP - size;
      if (room <= 0) break;
      if (room < want) want = room;
    }
    long n = size;
    if (elde) {
      elde = false;
    } else {
      n = http_onoku_al(key, tmp, (size_t)want);
      if (n == 0) break; // simdilik bu kadar
      if (n < 0) {
        map.erase(it);
        return VM_OBJ((Obj *)aot_allocate_string("", 0));
      }
      st.buf.append(tmp, (size_t)n);
      progressed = true;
      size = (int)st.buf.size();
    }

    if (st.header_end < 0) {
      st.header_end = http_find_header_end(st.buf.data(), size - (int)n - 3, size);
      if (st.header_end < 0) {
        if (size >= HTTP_HEADER_CAP) {
          map.erase(it);
          g_http_recv_err = 431;
          return VM_OBJ((Obj *)aot_allocate_string("", 0));
        }
        continue;
      }
      long long need = (long long)st.header_end +
                       http_content_length(st.buf.data(), st.header_end);
      if (need > http_limit_for(lim, st.buf.data(), st.header_end)) {
        map.erase(it);
        g_http_recv_err = 413;
        return VM_OBJ((Obj *)aot_allocate_string("", 0));
      }
      st.needed = (int)need;
    }
    if (st.needed > 0 && size >= st.needed) break;
  }
  // Tek okumada tamamlanan istek (olagan durum) saati bir kez sorar.
  if (progressed && !(ilk && st.needed > 0 && (int)st.buf.size() >= st.needed))
    st.last = tulpar_clock_ms();

  if (st.needed > 0 && (int)st.buf.size() >= st.needed) {
    g_kabul_ben.unut(key);
    if (g_http_toplu)
      g_http_toplu->istek_basi = progressed ? st.last : tulpar_clock_ms();
    kabul_mesgul(1);  // istek islenecek: bu dongu http_poll'a donene dek kabul adayi degil
    ObjString *res = aot_allocate_string(st.buf.data(), st.needed);
    if ((int)st.buf.size() > st.needed) {
      // Sonraki (pipelined) istegin baslangici: durum onunla yeniden kurulur.
      HttpPending next;
      next.buf = st.buf.substr((size_t)st.needed);
      next.started = next.last = tulpar_clock_ms();
      next.header_end = -1;
      next.needed = -1;
      next.leftover = true;
      it->second = std::move(next);
    } else {
      map.erase(it);
    }
    return VM_OBJ((Obj *)res);
  }
  g_http_recv_err = HTTP_RECV_PENDING;
  return VM_OBJ((Obj *)aot_allocate_string("", 0));
}

// http_poll icin: listedeki bir fd'nin tamponunda bekleyen (pipelined) istek var mi.
static bool http_has_leftover(int64_t fd) {
  if (!g_http_pending) return false;
  auto it = g_http_pending->find(fd);
  return it != g_http_pending->end() && it->second.leftover && !it->second.buf.empty();
}

// http_recv_expired() -> int[] — suresi dolan yarim isteklerin fd'leri (bu
// iplikte). Kural http_recv_request ile ayni: baslik evresinde ilk bayttan
// beri http_read_timeout, govde evresinde son ilerlemeden beri ayni sure.
// Donen fd'lerin durumu silinir; cagiran 408 yazip kapatir. Ayar 0 ise bos.
VMValue aot_http_recv_expired_ptr(void) {
  const int read_to = g_http_read_timeout_ms.load(std::memory_order_relaxed);
  std::vector<int64_t> gone;
  if (read_to > 0 && g_http_pending && !g_http_pending->empty()) {
    double now = tulpar_clock_ms();
    for (auto it = g_http_pending->begin(); it != g_http_pending->end();) {
      const HttpPending &st = it->second;
      double since = st.header_end < 0 ? st.started : st.last;
      if (now - since > (double)read_to) {
        gone.push_back(it->first);
        it = g_http_pending->erase(it);
      } else {
        ++it;
      }
    }
  }
  int n = (int)gone.size();
  ObjArray *a = (ObjArray *)aot_arena_alloc(sizeof(ObjArray));
  a->obj.type = OBJ_ARRAY;
  a->idata = nullptr;
  a->obj.arena_allocated = 1;
  a->obj.ref_count = 1;
  a->obj.is_moved = 0;
  a->capacity = n;
  a->count = n;
  a->items_ = nullptr;
  if (n > 0) {
    a->items_ = (VMValue *)aot_arena_alloc(sizeof(VMValue) * (size_t)n);
    for (int i = 0; i < n; i++) arr_items(a)[i] = VM_INT(gone[i]);
  }
  return VM_OBJ((Obj *)a);
}

// http_recv_error() -> int: bu iplikte son http_recv_request / http_recv_ready
// neden "" dondu (0 kapandi/hata/bosta sure doldu, 1 istek eksik — bekle,
// 408 okuma suresi doldu, 413 govde siniri, 431 baslik blogu). k_std_builtins.
VMValue aot_http_recv_error_ptr(void) { return VM_INT(g_http_recv_err); }

// Builtin: http_create_response_keepalive(status, ct, body, headers, keep)
//
// Identical to http_create_response_full(4-arg) except the Connection
// header follows the `keep` flag (1 -> "keep-alive", 0 -> "close")
// instead of being hardcoded. Existing 3- and 4-arg call sites stay
// unchanged for backwards compat; only stdlib (wings.tpr / router.tpr)
// upgrades to this 5-arg form.
// Fast unsigned int -> ASCII conversion. Hand-rolled because snprintf's
// format-string interpretation is measurably costly on a hot HTTP path
// (40-100ns per call × 4 calls per response). Returns the advanced
// write pointer.
static inline char *fast_u32_itoa(char *dst, uint32_t n) {
  if (n == 0) { *dst++ = '0'; return dst; }
  char tmp[12];
  int i = 0;
  while (n > 0) {
    tmp[i++] = (char)('0' + (n % 10));
    n /= 10;
  }
  while (i > 0) *dst++ = tmp[--i];
  return dst;
}

VMValue aot_http_create_response_keepalive(VMValue statusVal,
                                           VMValue contentTypeVal,
                                           VMValue bodyVal,
                                           VMValue headersVal,
                                           VMValue keepVal) {
  int status = IS_INT(statusVal) ? (int)AS_INT(statusVal) : 200;
  const char *content_type = IS_STRING(contentTypeVal)
                                 ? AS_STRING(contentTypeVal)->chars
                                 : "text/plain";
  size_t content_type_len = IS_STRING(contentTypeVal)
                                ? (size_t)AS_STRING(contentTypeVal)->length
                                : strlen("text/plain");
  const char *body = "";
  int body_len = 0;
  if (IS_STRING(bodyVal)) {
    body = AS_STRING(bodyVal)->chars;
    body_len = AS_STRING(bodyVal)->length;
  }
  bool keep = IS_INT(keepVal) ? (AS_INT(keepVal) != 0) : false;
  const char *status_text = aot_http_status_text_cstr(status);
  size_t status_text_len = strlen(status_text);

  ObjObject *headers = nullptr;
  if (IS_OBJECT(headersVal)) {
    headers = (ObjObject *)AS_OBJECT(headersVal);
  }
  size_t extra_len = 0;
  auto eq_ci = [](const char *a, const char *b) {
    while (*a && *b) {
      char ca = *a++, cb = *b++;
      if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
      if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
      if (ca != cb) return false;
    }
    return *a == 0 && *b == 0;
  };
  if (headers) {
    for (int i = 0; i < headers->count; i++) {
      ObjString *k = headers->keys[i];
      ObjString *v = (IS_STRING(nesne_deger(headers, i)))
                         ? AS_STRING(nesne_deger(headers, i)) : nullptr;
      if (!k || !v) continue;
      if (eq_ci(k->chars, "Content-Type") ||
          eq_ci(k->chars, "Content-Length") ||
          eq_ci(k->chars, "Connection")) continue;
      extra_len += k->length + 2 + v->length + 2;
    }
  }

  size_t cap = 80 + content_type_len + extra_len + body_len + 64;

  // Allocate ObjString header + payload buffer in ONE arena block.
  // Previously this ran a two-step:
  //   1. arena_alloc(cap+1)              -> scratch char buffer
  //   2. aot_allocate_string(scratch, n) -> ObjString + chars (copies scratch)
  // i.e. one arena alloc + one full memcpy of the response bytes,
  // every HTTP response. By writing directly into the ObjString's
  // co-located chars buffer we drop the second alloc and the trailing
  // memcpy entirely. The cap is a safe upper bound (matches the
  // previous scratch size), so over-allocation by a few bytes is the
  // worst case — same arena lifetime semantics either way.
  size_t total = sizeof(ObjString) + cap + 1;
  char *block = (char *)aot_arena_alloc(total);
  ObjString *str = (ObjString *)block;
  str->obj.type = OBJ_STRING;
  str->obj.arena_allocated = 1;
  str->obj.ref_count = 1;
  str->obj.is_moved = 0;
  str->hash = 0;
  char *w = str->chars;

  // "HTTP/1.1 <status> <status_text>\r\nContent-Type: <ct>\r\nContent-Length: <n>\r\n"
  // Hand-rolled because the snprintf equivalent re-parses the format
  // string and re-walks each %s/%d on every call — measurably costly
  // on a hot HTTP path. memcpy + fast_u32_itoa get the same bytes out
  // without the conversion-specifier machinery.
  memcpy(w, "HTTP/1.1 ", 9); w += 9;
  w = fast_u32_itoa(w, (uint32_t)status);
  *w++ = ' ';
  memcpy(w, status_text, status_text_len); w += status_text_len;
  memcpy(w, "\r\nContent-Type: ", 16); w += 16;
  memcpy(w, content_type, content_type_len); w += content_type_len;
  memcpy(w, "\r\nContent-Length: ", 18); w += 18;
  w = fast_u32_itoa(w, (uint32_t)body_len);
  *w++ = '\r'; *w++ = '\n';

  if (headers) {
    for (int i = 0; i < headers->count; i++) {
      ObjString *k = headers->keys[i];
      VMValue vv = nesne_deger(headers, i);
      if (!k || !IS_STRING(vv)) continue;
      ObjString *v = AS_STRING(vv);
      if (eq_ci(k->chars, "Content-Type") ||
          eq_ci(k->chars, "Content-Length") ||
          eq_ci(k->chars, "Connection")) continue;
      memcpy(w, k->chars, k->length); w += k->length;
      *w++ = ':'; *w++ = ' ';
      memcpy(w, v->chars, v->length); w += v->length;
      *w++ = '\r'; *w++ = '\n';
    }
  }

  if (keep) {
    memcpy(w, "Connection: keep-alive\r\n\r\n", 26); w += 26;
  } else {
    memcpy(w, "Connection: close\r\n\r\n", 21); w += 21;
  }
  if (body_len > 0) {
    memcpy(w, body, body_len); w += body_len;
  }
  *w = '\0';

  str->length = (int)(w - str->chars);
  return VM_OBJ((Obj *)str);
}

// Create HTTP response string
VMValue aot_http_create_response(VMValue statusVal, VMValue contentTypeVal,
                                 VMValue bodyVal) {
  int status = 200;
  if (IS_INT(statusVal)) {
    status = (int)AS_INT(statusVal);
  }

  const char *content_type = "text/plain";
  if (IS_STRING(contentTypeVal)) {
    content_type = AS_STRING(contentTypeVal)->chars;
  }

  const char *body = "";
  int body_len = 0;
  if (IS_STRING(bodyVal)) {
    body = AS_STRING(bodyVal)->chars;
    body_len = AS_STRING(bodyVal)->length;
  }

  // Status text — see aot_http_status_text below for the full mapping.
  const char *status_text = aot_http_status_text_cstr(status);

  // Build response
  char header[512];
  int header_len = snprintf(header, sizeof(header),
                            "HTTP/1.1 %d %s\r\n"
                            "Content-Type: %s\r\n"
                            "Content-Length: %d\r\n"
                            "Connection: close\r\n"
                            "\r\n",
                            status, status_text, content_type, body_len);

  // Allocate full response
  int total_len = header_len + body_len;
  char *response = static_cast<char *>(aot_arena_alloc(total_len + 1));
  memcpy(response, header, header_len);
  memcpy(response + header_len, body, body_len);
  response[total_len] = '\0';

  return VM_OBJ((Obj *)aot_allocate_string(response, total_len));
}

// wings_build_response(result, default_headers, keep) -> wire-string
//
// One-stop native replacement for the lib/wings.tpr `_wings_build_response`
// helper. Previously each request went through this Tulpar code:
//
//   func _wings_build_response(json result, int keep) {
//       int status = _wings_status_or(result, 200);   // tulpar fn call
//       if (_wings_has_raw(result)) { ... }           // tulpar fn call
//       return http_create_response(status, "application/json",
//           toJson(result), _default_headers, keep);  // 2 allocs
//   }
//
// Three Tulpar function calls + two arena allocations (toJson string +
// response string) per request. This builtin folds the envelope check,
// JSON serialisation, and response framing into a single C call with
// one arena allocation for the final wire bytes (toJson writes into a
// scratch buffer that's then memcpy'd into the response; we'll inline
// that further in a follow-up if needed).
//
// Recognises the same response envelope as the Tulpar code:
//   * `_status`       — override 200 default
//   * `_raw`          — body string is `_raw` verbatim (skip toJson)
//   * `_content_type` — Content-Type when `_raw` is set
//                       (defaults to "text/plain; charset=utf-8")
// True for the Wings response-envelope meta keys. These are read to build the
// HTTP envelope (status, raw body, content-type) but must NOT leak into the
// serialised JSON body — otherwise `created(x)` returns {"...":..,"_status":201}
// and clients see framework internals.
static inline bool wings_is_meta_key(const char *k) {
  return k[0] == '_' &&
         (strcmp(k, "_status") == 0 || strcmp(k, "_stream") == 0 ||
          strcmp(k, "_raw") == 0 || strcmp(k, "_content_type") == 0 ||
          strcmp(k, "_headers") == 0);
}

// Return `v` with the Wings meta keys stripped, for JSON-body serialisation.
// Fast path: when the object carries no meta key (the common case — a plain
// `ok(data)` whose data has none) the original value is returned untouched, so
// no copy is made. Only when a meta key is present do we build a request-local
// shallow copy (arena-tracked, freed at the next arena_restore) without them.
static VMValue aot_wings_strip_meta(VMValue v) {
  if (!IS_OBJECT(v))
    return v;
  ObjObject *src = (ObjObject *)AS_OBJECT(v);
  bool has_meta = false;
  for (int i = 0; i < src->count; i++) {
    if (src->keys[i] && wings_is_meta_key(src->keys[i]->chars)) {
      has_meta = true;
      break;
    }
  }
  if (!has_meta)
    return v;
  ObjObject *dst = vm_allocate_object_aot_wrapper(nullptr);
  for (int i = 0; i < src->count; i++) {
    if (!src->keys[i] || wings_is_meta_key(src->keys[i]->chars))
      continue;
    vm_object_set(nullptr, dst, src->keys[i]->chars, nesne_deger(src, i));
  }
  return VM_OBJ((Obj *)dst);
}

VMValue aot_wings_build_response(VMValue resultVal, VMValue defaultHeadersVal,
                                 VMValue keepVal) {
  int status = 200;
  const char *content_type_str = nullptr;
  ObjString *raw_body = nullptr;
  // Per-response extra headers (e.g. Location for redirect(), Set-Cookie).
  // Threaded into the keep-alive builder below, merged over the defaults.
  ObjObject *extra_headers = nullptr;

  if (IS_OBJECT(resultVal)) {
    ObjObject *obj = (ObjObject *)AS_OBJECT(resultVal);
    for (int i = 0; i < obj->count; i++) {
      ObjString *k = obj->keys[i];
      if (!k) continue;
      const char *key = k->chars;
      VMValue v = nesne_deger(obj, i);
      if (strcmp(key, "_status") == 0 && IS_INT(v)) {
        status = (int)AS_INT(v);
      } else if (strcmp(key, "_raw") == 0 && IS_STRING(v)) {
        raw_body = AS_STRING(v);
      } else if (strcmp(key, "_content_type") == 0 && IS_STRING(v)) {
        content_type_str = AS_STRING(v)->chars;
      } else if (strcmp(key, "_headers") == 0 && IS_OBJECT(v)) {
        extra_headers = (ObjObject *)AS_OBJECT(v);
      }
    }
  }

  // Pick body + content type. Mirrors the Tulpar branch exactly so a
  // handler returning `{"_raw": "...", "_content_type": ""}` falls
  // back to text/plain just like before.
  VMValue body_val;
  if (raw_body) {
    if (!content_type_str || content_type_str[0] == '\0') {
      content_type_str = "text/plain; charset=utf-8";
    }
    body_val = VM_OBJ((Obj *)raw_body);
  } else {
    // Normal handler path: serialise the whole result to JSON. We
    // reuse aot_to_json (JSBuilder fast-path) rather than cJSON.
    content_type_str = "application/json";
    body_val = aot_to_json(aot_wings_strip_meta(resultVal));
  }

  // Stash content_type in a VMValue string so we can delegate the
  // actual wire framing to the existing keep-alive response builder.
  // This is the one allocation we don't fully fold today — collapsing
  // it would require teaching aot_http_create_response_keepalive to
  // take a (const char*, size_t) pair directly, which means a second
  // entry point. Left for a follow-up if profiling shows it matters.
  size_t ct_len = strlen(content_type_str);
  ObjString *ct_str = aot_allocate_string(content_type_str, (int)ct_len);
  VMValue ct_val = VM_OBJ((Obj *)ct_str);

  // When the handler supplied `_headers`, merge them over the default
  // headers so the keep-alive builder (which emits each header line and
  // already skips the Content-Type/Length/Connection it owns) writes
  // them onto the wire. Defaults first, per-response keys overlay.
  VMValue headers_val = defaultHeadersVal;
  if (extra_headers && extra_headers->count > 0) {
    ObjObject *merged = vm_allocate_object_aot_wrapper(nullptr);
    if (IS_OBJECT(defaultHeadersVal)) {
      ObjObject *dh = (ObjObject *)AS_OBJECT(defaultHeadersVal);
      for (int i = 0; i < dh->count; i++) {
        if (dh->keys[i])
          vm_object_set(nullptr, merged, dh->keys[i]->chars, nesne_deger(dh, i));
      }
    }
    for (int i = 0; i < extra_headers->count; i++) {
      if (extra_headers->keys[i])
        vm_object_set(nullptr, merged, extra_headers->keys[i]->chars,
                      nesne_deger(extra_headers, i));
    }
    headers_val = VM_OBJ((Obj *)merged);
  }

  return aot_http_create_response_keepalive(VM_INT(status), ct_val, body_val,
                                            headers_val, keepVal);
}

// ============================================================================
// Math Functions (AOT) - Using libm
// ============================================================================

// Close extern "C" block before including cmath (C++ header)
#ifdef __cplusplus
}
#endif

#include <cmath>

#ifdef __cplusplus
extern "C" {
#endif

void aot_math_abs(VMValue *result, VMValue *v_ptr) {
  VMValue v = *v_ptr;
  // fprintf(stderr, "DEBUG: abs input type=%d val=%lld\n", v.type,
  // v.as.int_val);
  if (IS_INT(v)) {
    int64_t val = AS_INT(v);
    // fprintf(stderr, "DEBUG: abs input int=%lld\n", val);
    *result = VM_INT(llabs(val));
    return;
  }
  if (IS_FLOAT(v)) {
    *result = VM_FLOAT(fabs(AS_FLOAT(v)));
    return;
  }
  *result = VM_INT(0);
}

VMValue aot_math_sqrt(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(sqrt(val));
}

VMValue aot_math_pow(VMValue base, VMValue exp) {
  double b = sayi_argumani(base);
  double e = sayi_argumani(exp);
  return VM_FLOAT(pow(b, e));
}

VMValue aot_math_floor(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(floor(val));
}

VMValue aot_math_ceil(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(ceil(val));
}

VMValue aot_math_round(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(round(val));
}

VMValue aot_math_sin(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(sin(val));
}

VMValue aot_math_cos(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(cos(val));
}

VMValue aot_math_tan(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(tan(val));
}

VMValue aot_math_asin(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(asin(val));
}

VMValue aot_math_acos(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(acos(val));
}

VMValue aot_math_atan(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(atan(val));
}

VMValue aot_math_atan2(VMValue y, VMValue x) {
  double yv = sayi_argumani(y);
  double xv = sayi_argumani(x);
  return VM_FLOAT(atan2(yv, xv));
}

VMValue aot_math_exp(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(exp(val));
}

VMValue aot_math_log(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(log(val));
}

VMValue aot_math_log10(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(log10(val));
}

VMValue aot_math_log2(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(log2(val));
}

VMValue aot_math_sinh(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(sinh(val));
}

VMValue aot_math_cosh(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(cosh(val));
}

VMValue aot_math_tanh(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(tanh(val));
}

VMValue aot_math_cbrt(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(cbrt(val));
}

VMValue aot_math_hypot(VMValue x, VMValue y) {
  double xv = sayi_argumani(x);
  double yv = sayi_argumani(y);
  return VM_FLOAT(hypot(xv, yv));
}

VMValue aot_math_trunc(VMValue v) {
  double val = sayi_argumani(v);
  return VM_FLOAT(trunc(val));
}

VMValue aot_math_fmod(VMValue x, VMValue y) {
  double xv = sayi_argumani(x);
  double yv = sayi_argumani(y);
  return VM_FLOAT(fmod(xv, yv));
}

VMValue aot_math_sqrt_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_sqrt(*v_ptr);
}

VMValue aot_math_pow_ptr(VMValue *b_ptr, VMValue *e_ptr) {
  if (!b_ptr || !e_ptr)
    return VM_INT(0);
  return aot_math_pow(*b_ptr, *e_ptr);
}

VMValue aot_math_floor_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_floor(*v_ptr);
}

VMValue aot_math_ceil_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_ceil(*v_ptr);
}

VMValue aot_math_round_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_round(*v_ptr);
}

VMValue aot_math_sin_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_sin(*v_ptr);
}

VMValue aot_math_cos_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_cos(*v_ptr);
}

VMValue aot_math_tan_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_tan(*v_ptr);
}

VMValue aot_math_asin_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_asin(*v_ptr);
}

VMValue aot_math_acos_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_acos(*v_ptr);
}

VMValue aot_math_atan_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_atan(*v_ptr);
}

VMValue aot_math_atan2_ptr(VMValue *y_ptr, VMValue *x_ptr) {
  if (!y_ptr || !x_ptr)
    return VM_INT(0);
  return aot_math_atan2(*y_ptr, *x_ptr);
}

VMValue aot_math_exp_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_exp(*v_ptr);
}

VMValue aot_math_log_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_log(*v_ptr);
}

VMValue aot_math_log10_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_log10(*v_ptr);
}

VMValue aot_math_log2_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_log2(*v_ptr);
}

VMValue aot_math_sinh_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_sinh(*v_ptr);
}

VMValue aot_math_cosh_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_cosh(*v_ptr);
}

VMValue aot_math_tanh_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_tanh(*v_ptr);
}

VMValue aot_math_cbrt_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_cbrt(*v_ptr);
}

VMValue aot_math_hypot_ptr(VMValue *x_ptr, VMValue *y_ptr) {
  if (!x_ptr || !y_ptr)
    return VM_INT(0);
  return aot_math_hypot(*x_ptr, *y_ptr);
}

VMValue aot_math_trunc_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_math_trunc(*v_ptr);
}

VMValue aot_math_fmod_ptr(VMValue *x_ptr, VMValue *y_ptr) {
  if (!x_ptr || !y_ptr)
    return VM_INT(0);
  return aot_math_fmod(*x_ptr, *y_ptr);
}

// Integer-flavoured modulo that mirrors the interpreter's `mod()` builtin:
// when both operands are int, return int (truncated `%`). Otherwise fall
// back to fmod for float-domain math. Modulo-by-zero returns 0 (quiet) to
// avoid crashing AOT'd binaries — divisor==0 is undefined for `%`.
// mod(a, b) — `a % b` ile AYNI (tests/modulo.test.tpr bunu iddia ediyor).
// Eskiden sifir bolende ayrisiyordu: `7 % 0` firlatiyordu, `mod(7, 0)` sessizce
// 0 donuyordu (cikis 0); `mod(INT64_MIN, -1)` x86'da SIGFPE ile TEK KELIME
// ETMEDEN oluyordu (cikis 136) — `%` ayni durumda tasma hatasi firlatiyor;
// ondalikta `%` fmod (0'a NaN), mod 0.0 donuyordu. Olculdu 2026-09-27 (K123).
// Artik uc kol da vm_binary_op'un TOKEN_MODULO dalinin aynisi. Sayi olmayan
// arguman eskiden AS_FLOAT ile COP okuyordu; simdi firlatir.
VMValue aot_math_mod(VMValue a, VMValue b) {
  if (IS_INT(a) && IS_INT(b)) {
    int64_t bv = AS_INT(b);
    if (bv == 0) {
      aot_div_error(0);
      return VM_INT(0);
    }
    if (AS_INT(a) == INT64_MIN && bv == -1) {
      aot_div_error(1);
      return VM_INT(0);
    }
    return VM_INT(AS_INT(a) % bv);
  }
  if (!(IS_INT(a) || IS_FLOAT(a)) || !(IS_INT(b) || IS_FLOAT(b))) {
    aot_runtime_error(tulpar::i18n::tr_en(
        "Calisma Zamani Hatasi: mod() sayi bekler",
        "Runtime Error: mod() expects numbers"));
    return VM_INT(0);
  }
  double av = sayi_argumani(a);
  double bv = sayi_argumani(b);
  return VM_FLOAT(fmod(av, bv));
}

VMValue aot_math_mod_ptr(VMValue *a_ptr, VMValue *b_ptr) {
  if (!a_ptr || !b_ptr)
    return VM_INT(0);
  return aot_math_mod(*a_ptr, *b_ptr);
}

// Random number generator (seeded on first call)
static int aot_random_seeded = 0;
VMValue aot_math_random(void) {
  if (!aot_random_seeded) {
    srand((unsigned int)time(nullptr));
    aot_random_seeded = 1;
  }
  return VM_FLOAT((double)rand() / RAND_MAX);
}

static int64_t randint_ucu(VMValue v) {
  if (IS_INT(v)) return AS_INT(v);
  const double d = sayi_argumani(v);
  if (!(d == d)) return 0;
  return d >= 9223372036854775807.0 ? INT64_MAX
         : d <= -9223372036854775808.0 ? INT64_MIN : (int64_t)d;
}
VMValue aot_math_randint(VMValue minVal, VMValue maxVal) {
  if (!aot_random_seeded) {
    srand((unsigned int)time(nullptr));
    aot_random_seeded = 1;
  }
  const int64_t min = randint_ucu(minVal), max = randint_ucu(maxVal);
  if (max < min) {  // 0 genislikte bolme SIGFPE, eksi genislikte aralik disi sayi veriyordu
    aot_runtime_error(tulpar::i18n::tr_en(
        "Calisma Zamani Hatasi: randint(alt, ust): alt sinir ustten buyuk",
        "Runtime Error: randint(min, max): min is greater than max"));
    return VM_INT(min);
  }
  const uint64_t genislik = (uint64_t)max - (uint64_t)min + 1;  // 0: butun int64
  uint64_t r = (uint64_t)rand();
  if (genislik == 0 || genislik > (uint64_t)RAND_MAX) {
    r = 0;
    for (int bit = 0; bit < 64; bit += 15) r = r << 15 | ((uint64_t)rand() & 0x7fff);
  }
  return VM_INT((int64_t)((uint64_t)min + (genislik ? r % genislik : r)));
}

VMValue aot_math_randint_ptr(VMValue *min_ptr, VMValue *max_ptr) {
  if (!min_ptr || !max_ptr)
    return VM_INT(0);
  return aot_math_randint(*min_ptr, *max_ptr);
}

VMValue aot_math_min(VMValue a, VMValue b) {
  double av = sayi_argumani(a);
  double bv = sayi_argumani(b);
  return VM_FLOAT(av < bv ? av : bv);
}

VMValue aot_math_min_ptr(VMValue *a_ptr, VMValue *b_ptr) {
  if (!a_ptr || !b_ptr)
    return VM_INT(0);
  return aot_math_min(*a_ptr, *b_ptr);
}

VMValue aot_math_max(VMValue a, VMValue b) {
  double av = sayi_argumani(a);
  double bv = sayi_argumani(b);
  return VM_FLOAT(av > bv ? av : bv);
}

VMValue aot_math_max_ptr(VMValue *a_ptr, VMValue *b_ptr) {
  if (!a_ptr || !b_ptr)
    return VM_INT(0);
  return aot_math_max(*a_ptr, *b_ptr);
}

// ============================================================================
// String Functions (AOT) - Extended
// ============================================================================

VMValue aot_string_upper(VMValue v) {
  if (!IS_STRING(v))
    return v;
  ObjString *s = AS_STRING(v);
  char *result = static_cast<char *>(aot_arena_alloc(s->length + 1));
  for (int i = 0; i < s->length; i++) {
    result[i] = toupper((unsigned char)s->chars[i]);
  }
  result[s->length] = '\0';
  return VM_OBJ((Obj *)aot_allocate_string(result, s->length));
}

VMValue aot_string_upper_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_string_upper(*v_ptr);
}

VMValue aot_string_lower(VMValue v) {
  if (!IS_STRING(v))
    return v;
  ObjString *s = AS_STRING(v);
  char *result = static_cast<char *>(aot_arena_alloc(s->length + 1));
  for (int i = 0; i < s->length; i++) {
    result[i] = tolower((unsigned char)s->chars[i]);
  }
  result[s->length] = '\0';
  return VM_OBJ((Obj *)aot_allocate_string(result, s->length));
}

VMValue aot_string_lower_ptr(VMValue *v_ptr) {
  if (!v_ptr)
    return VM_INT(0);
  return aot_string_lower(*v_ptr);
}

// Value equality for int/float/bool/string (mirrors the `==` operator).
// Used for array membership in contains() / indexOf().
static bool vm_values_equal(VMValue a, VMValue b) {
  switch (TYPE_PAIR(a, b)) {
  case TYPE_INT_INT:     return AS_INT(a) == AS_INT(b);
  case TYPE_FLOAT_FLOAT: return AS_FLOAT(a) == AS_FLOAT(b);
  case TYPE_BOOL_BOOL:   return AS_BOOL(a) == AS_BOOL(b);
  case TYPE_INT_FLOAT:   return (double)AS_INT(a) == AS_FLOAT(b);
  case TYPE_FLOAT_INT:   return AS_FLOAT(a) == (double)AS_INT(b);
  default:
    if (IS_STRING(a) && IS_STRING(b))
      return dizgi_ayni(AS_STRING(a), AS_STRING(b));
    return (IS_VOID(a) && IS_VOID(b)) || obj_values_equal(a, b);
  }
}

// ---- Dizi, json ve struct esitligi (SPEC 8.1) -------------------------------
// Struct 2026-12-26, dizi ve json nesnesi 2026-12-28: o gune kadar en az bir
// taraf struct degilse cevap hep false'tu (`a == a` dahil), uyarisiz.
//
// Iki struct degeri: AYNI tip ve butun alanlari esit. 2026-12-26'ya kadar
// `a == a` bile false'tu (vm_binary_op nesneyi hic karsilastirmiyordu, uyari da
// yoktu). Iki taraf da kutusuzsa codegen alanlari yerinde karsilastirir
// (emit_struct_equality); burasi kutulu bicimler: `str`/dizi alanli struct,
// `var`/json'daki struct, contains / indexOf.
//
// Struct'in ICINDEKI dizi/nesne alani icerigiyle karsilastirilir: global'e
// atama, thread ve async sinirlari derin KOPYA cikarir, kimlik karsilastirmasi
// ayni degerin kopyasina "farkli" derdi. Duz dizi ve json nesnesi de ayni kural.
struct EqYolu { const Obj *a, *b; const EqYolu *ust; int derinlik; };
static bool eq_icerik(VMValue a, VMValue b, const EqYolu *ust);
// Cok paylasimli deger (40 kez `a = [a, a]`) 2^40 yol icerir. Cift sayisi
// esigi asinca bakilan ciftler hatirlanir: yeniden gorulen cift esit sayilir
// (biri farkli olsaydi karsilastirma orada biterdi).
struct EqCift {
  const Obj *a, *b;
  bool operator==(const EqCift &o) const { return a == o.a && b == o.b; }
};
struct EqCiftOzet {
  size_t operator()(const EqCift &c) const {
    const uint64_t h = (uint64_t)(uintptr_t)c.a * 0x9E3779B97F4A7C15ull ^ (uint64_t)(uintptr_t)c.b;
    return (size_t)((h ^ h >> 32) * 0xD6E8FEB86659FD93ull >> 7);
  }
};
static thread_local int64_t eq_adim;
static thread_local std::unordered_set<EqCift, EqCiftOzet> *eq_gorulen;
static bool eq_goruldu(const Obj *a, const Obj *b, bool kok) {
  if (kok) {  // onceki karsilastirma hata firlatip kumeyi birakmis olabilir
    eq_adim = 0;
    delete eq_gorulen;
    eq_gorulen = nullptr;
  }
  if (++eq_adim <= 4096) return false;
  if (!eq_gorulen) eq_gorulen = new std::unordered_set<EqCift, EqCiftOzet>();
  return !eq_gorulen->insert({a, b}).second;
}

// Alan yoksa okuma 0 verir (`S s; s.n`) — esitlik de oyle gorur.
static VMValue eq_alan(const ObjObject *o, const char *ad, int tahmin) {
  int at = tahmin;
  if (at >= o->count || !o->keys[at] || strcmp(o->keys[at]->chars, ad) != 0)
    at = obj_ara(o, ad);
  return at >= 0 ? nesne_deger(o, at) : VM_INT(0);
}

static bool eq_nesne(const ObjObject *a, const ObjObject *b, const EqYolu *yol) {
  if (a->obj.struct_tag && b->obj.struct_tag && a->obj.struct_tag != b->obj.struct_tag)
    return false;
  // Iki duz json nesnesinde (struct'in json alani) eksik anahtar "0" DEGIL.
  if (!a->obj.struct_tag && !b->obj.struct_tag) {
    if (a->count != b->count) return false;
    for (int i = 0; i < yayin_oku(&a->count); i++)
      if (a->keys[i] && obj_ara_str(b, a->keys[i]) < 0) return false;
  }
  for (int i = 0; i < yayin_oku(&a->count); i++)
    if (a->keys[i] && !eq_icerik(nesne_deger(a, i), eq_alan(b, a->keys[i]->chars, i), yol))
      return false;
  for (int i = 0; i < yayin_oku(&b->count); i++)
    if (b->keys[i] && obj_ara_str(a, b->keys[i]) < 0 &&
        !eq_icerik(nesne_deger(b, i), VM_INT(0), yol))
      return false;
  return true;
}

// Struct dizisinin elemani ile kutulu struct (ayirmadan).
static bool eq_eleman_nesne(const ObjStructArray *a, int i, const ObjObject *o,
                            const EqYolu *yol) {
  if (o->obj.struct_tag) {
    const char *tn = aot_struct_tag_name(o->obj.struct_tag);
    if (!tn || !a->type_name || strcmp(tn, a->type_name) != 0) return false;
  }
  const char *e = sarr_elem_at(a, i);
  for (int f = 0; f < a->field_count; f++)
    if (!eq_icerik(sarr_field_value(a, e, f), eq_alan(o, a->field_names[f], f), yol))
      return false;
  for (int k = 0; k < yayin_oku(&o->count); k++) {
    bool var = !o->keys[k];
    for (int f = 0; f < a->field_count && !var; f++)
      var = strcmp(a->field_names[f], o->keys[k]->chars) == 0;
    if (!var && !eq_icerik(nesne_deger(o, k), VM_INT(0), yol)) return false;
  }
  return true;
}

static bool eq_icerik(VMValue a, VMValue b, const EqYolu *ust) {
  if (!IS_OBJ(a) || !IS_OBJ(b) || IS_STRING(a) || IS_STRING(b)) return vm_values_equal(a, b);
  const Obj *oa = AS_OBJ(a), *ob = AS_OBJ(b);
  // Dongusel deger: karsilastirilmakta olan cift yeniden gorulurse esit say
  // (fark varsa baska bir alanda bulunur).
  for (const EqYolu *y = ust; y; y = y->ust)
    if (y->a == oa && y->b == ob) return true;
  if (eq_goruldu(oa, ob, ust == nullptr)) return true;
  EqYolu yol = {oa, ob, ust, ust ? ust->derinlik + 1 : 0};
  if (yol.derinlik > 256) {  // coroutine yigini 128-256 KB
    aot_runtime_error(tulpar::i18n::tr_en(
        "Calisma Zamani Hatasi: == karsilastirmasi cok derin (256 kat)",
        "Runtime Error: == comparison is nested too deeply (256 levels)"));
    return false;
  }
  if (IS_OBJECT(a) && IS_OBJECT(b)) return eq_nesne(AS_OBJECT(a), AS_OBJECT(b), &yol);
  if (IS_ARRAY(a) && IS_ARRAY(b)) {
    ObjArray *x = AS_ARRAY(a), *y = AS_ARRAY(b);
    if (x->count != y->count) return false;
    // Ayni kutusuz depo: tamsayi ve bool bayt bayt; float `==` ile (NaN, -0.0).
    if (x->idata && y->idata && x->elem_bits == y->elem_bits) {
      if (x->elem_bits > 0 || x->elem_bits == ARR_ELEM_BOOL)
        return memcmp(x->idata, y->idata, (size_t)x->count * arr_unboxed_esz(x)) == 0;
      if (x->elem_bits == ARR_ELEM_F64) {
        const double *p = (const double *)x->idata, *q = (const double *)y->idata;
        for (int i = 0; i < yayin_oku(&x->count); i++)
          if (!(p[i] == q[i])) return false;
        return true;
      }
    }
    for (int i = 0; i < yayin_oku(&x->count); i++)
      if (!eq_icerik(arr_get(x, i), arr_get(y, i), &yol)) return false;
    return true;
  }
  if (IS_STRUCT_ARRAY(a) && IS_STRUCT_ARRAY(b)) {
    const ObjStructArray *x = AS_STRUCT_ARRAY(a), *y = AS_STRUCT_ARRAY(b);
    if (x->count != y->count || x->field_count != y->field_count || !x->type_name ||
        !y->type_name || strcmp(x->type_name, y->type_name) != 0)
      return false;
    for (int i = 0; i < yayin_oku(&x->count); i++)
      for (int f = 0; f < x->field_count; f++)
        if (!eq_icerik(sarr_field_value(x, sarr_elem_at(x, i), f),
                       sarr_field_value(y, sarr_elem_at(y, i), f), &yol))
          return false;
    return true;
  }
  if (IS_STRUCT_ARRAY(b)) { VMValue t = a; a = b; b = t; }
  if (IS_STRUCT_ARRAY(a) && IS_ARRAY(b)) {
    const ObjStructArray *x = AS_STRUCT_ARRAY(a);
    ObjArray *y = AS_ARRAY(b);
    if (x->count != y->count) return false;
    for (int i = 0; i < yayin_oku(&x->count); i++) {
      VMValue v = arr_get(y, i);
      if (!IS_OBJECT(v) || !eq_eleman_nesne(x, i, AS_OBJECT(v), &yol)) return false;
    }
    return true;
  }
  return oa == ob;  // kapanis, promise, fonksiyon: kimlik
}

// Iki dizgi buraya gelmez (cagiran karsilastirdi); dizgi ile dizi/nesne esit degil.
static bool __attribute__((noinline)) obj_values_equal(VMValue a, VMValue b) {
  if (!IS_OBJ(a) || !IS_OBJ(b) || !AS_OBJ(a) || !AS_OBJ(b) || IS_STRING(a) || IS_STRING(b))
    return false;
  const bool r = eq_icerik(a, b, nullptr);
  if (__builtin_expect(eq_gorulen != nullptr, 0)) { delete eq_gorulen; eq_gorulen = nullptr; }
  return r;
}

// contains / indexOf: `P[]` icinde struct arama; yoksa -1.
static int sarr_index_of(const ObjStructArray *a, VMValue igne) {
  if (IS_OBJECT(igne))
    for (int i = 0; i < yayin_oku(&a->count); i++)
      if (eq_eleman_nesne(a, i, AS_OBJECT(igne), nullptr)) return i;
  return -1;
}

// contains(haystack, needle): substring test for a string haystack, element
// membership for an array haystack (`contains([1,2,3], 2)` → true). An array
// haystack used to silently return false (the string-only guard rejected it).
VMValue aot_string_contains(VMValue haystack, VMValue needle) {
  if (IS_ARRAY(haystack)) {
    ObjArray *arr = AS_ARRAY(haystack);
    for (int i = 0; i < arr->count; i++)
      if (vm_values_equal(arr_get(arr, i), needle)) return VM_BOOL(1);
    return VM_BOOL(0);
  }
  if (IS_STRUCT_ARRAY(haystack))
    return VM_BOOL(sarr_index_of(AS_STRUCT_ARRAY(haystack), needle) >= 0);
  // Nesnede "bu anahtar var mi". Eskiden sessizce hep false donuyordu.
  if (IS_OBJECT(haystack) && IS_STRING(needle))
    return VM_BOOL(obj_ara_str(AS_OBJECT(haystack), AS_STRING(needle)) >= 0);
  if (!IS_STRING(haystack) || !IS_STRING(needle))
    return VM_BOOL(0);
  ObjString *h = AS_STRING(haystack);
  ObjString *n = AS_STRING(needle);
  const char *uc = h->chars + h->length;
  return VM_BOOL(n->length == 0 || bayt_bul(h->chars, uc, n) != uc);
}

VMValue aot_string_contains_ptr(VMValue *h_ptr, VMValue *n_ptr) {
  if (!h_ptr || !n_ptr)
    return VM_BOOL(0);
  return aot_string_contains(*h_ptr, *n_ptr);
}

VMValue aot_string_starts_with(VMValue str, VMValue prefix) {
  if (!IS_STRING(str) || !IS_STRING(prefix))
    return VM_BOOL(0);
  ObjString *s = AS_STRING(str);
  ObjString *p = AS_STRING(prefix);
  if (p->length > s->length)
    return VM_BOOL(0);
  return VM_BOOL(memcmp(s->chars, p->chars, (size_t)p->length) == 0);
}

VMValue aot_string_starts_with_ptr(VMValue *s_ptr, VMValue *p_ptr) {
  if (!s_ptr || !p_ptr)
    return VM_BOOL(0);
  return aot_string_starts_with(*s_ptr, *p_ptr);
}

VMValue aot_string_ends_with(VMValue str, VMValue suffix) {
  if (!IS_STRING(str) || !IS_STRING(suffix))
    return VM_BOOL(0);
  ObjString *s = AS_STRING(str);
  ObjString *x = AS_STRING(suffix);
  if (x->length > s->length)
    return VM_BOOL(0);
  return VM_BOOL(memcmp(s->chars + s->length - x->length, x->chars, (size_t)x->length) == 0);
}

VMValue aot_string_ends_with_ptr(VMValue *s_ptr, VMValue *x_ptr) {
  if (!s_ptr || !x_ptr)
    return VM_BOOL(0);
  return aot_string_ends_with(*s_ptr, *x_ptr);
}

// indexOf(haystack, needle): byte offset of a substring in a string, or the
// index of the first matching element in an array (`indexOf([9,8,7], 8)` → 1).
// Returns -1 when absent. An array haystack used to be rejected by the
// string-only guard.
VMValue aot_string_index_of(VMValue haystack, VMValue needle) {
  if (IS_ARRAY(haystack)) {
    ObjArray *arr = AS_ARRAY(haystack);
    for (int i = 0; i < arr->count; i++)
      if (vm_values_equal(arr_get(arr, i), needle)) return VM_INT(i);
    return VM_INT(-1);
  }
  if (IS_STRUCT_ARRAY(haystack))
    return VM_INT(sarr_index_of(AS_STRUCT_ARRAY(haystack), needle));
  if (!IS_STRING(haystack) || !IS_STRING(needle))
    return VM_INT(-1);
  ObjString *h = AS_STRING(haystack);
  ObjString *n = AS_STRING(needle);
  if (n->length == 0) return VM_INT(0);
  const char *uc = h->chars + h->length, *pos = bayt_bul(h->chars, uc, n);
  return VM_INT(pos == uc ? -1 : pos - h->chars);
}

VMValue aot_string_index_of_ptr(VMValue *h_ptr, VMValue *n_ptr) {
  if (!h_ptr || !n_ptr)
    return VM_INT(-1);
  return aot_string_index_of(*h_ptr, *n_ptr);
}

VMValue aot_string_substring(VMValue str, VMValue startVal, VMValue endVal) {
  if (!IS_STRING(str))
    return str;
  ObjString *s = AS_STRING(str);
  int start = IS_INT(startVal) ? idx_doyur(AS_INT(startVal)) : 0;
  int end = IS_INT(endVal) ? idx_doyur(AS_INT(endVal)) : s->length;

  if (start < 0)
    start = 0;
  if (end > s->length)
    end = s->length;
  if (start >= end)
    return VM_OBJ((Obj *)&aot_tek_harf.d[256]);

  int len = end - start;
  if (len == 1)
    return VM_OBJ((Obj *)tek_karakter_dizgisi((unsigned char)s->chars[start]));
  return VM_OBJ((Obj *)aot_allocate_string(s->chars + start, len));
}


// ---------------------------------------------------------------------------
// ERISIMCILER — `at` ve `json_get` (2026-09-10)
//
// NEDEN VAR: bu runtime bugun eksik anahtar / sinir disi indeks icin sessizce
// `0` ikame ediyor. Bu davranis MESRU kullanimlara sahip ("opsiyonel alan",
// "nobetci"), ama sorunlu olan sey ORTAMDA yasamasi: dogru erisim ile hatali
// erisim ayni sekilde davraniyor ve ikisi de sessiz.
//
// Politika tek cumle: YUMUSAKLIK ORTAMDA YASAMAZ, ERISIMCIDEDIR. Yokluk,
// CAGIRANIN KARARI olur — `at(a, i, 0)` yazan kisi varsayilani secmistir;
// `a[i]` yazan kisi elemanin var oldugunu iddia etmistir.
//
// SINIR POLITIKASI — BUGUNKU DAVRANIS BELGELENIYOR, DEGISTIRILMIYOR:
// negatif indeks "sondan sayma" DEGILDIR, basitce sinir disidir (olculdu:
// `a[-1]` tani basip 0 donuyor). `at` de ayni cizgiyi kullanir: [0, count)
// disindaki her indeks -> varsayilan. Goc sirasinda ikinci bir semantik karar
// kamufle etmemek icin bilerek boyle.
//
// Ikisi de TANI BASMAZ: cagiran zaten yoklugu bekliyor.
VMValue aot_at(VMValue arr_val, VMValue idx_val, VMValue def_val) {
  // ⚠ `IS_OBJECT` "heap nesnesi mi" DEGIL, "dict mi" demek (OBJ_OBJECT);
  // "heap nesnesi mi" sorusunun makrosu `IS_OBJ`. Ilk yazimda IS_OBJECT
  // kullanildi ve `at` dizilerde HER ZAMAN varsayilani dondurdu — ad ile
  // anlam ayrisiyor (#0'in makro katmanindaki hali). Dogrusu `IS_ARRAY`.
  if (!IS_ARRAY(arr_val) || !IS_INT(idx_val))
    return def_val;
  ObjArray *a = (ObjArray *)AS_OBJ(arr_val);
  long long i = AS_INT(idx_val);
  if (i < 0 || i >= (long long)a->count)
    return def_val;
  return arr_get(a, i);
}

VMValue aot_json_get(VMValue obj_val, VMValue key_val, VMValue def_val) {
  if (!IS_OBJECT(obj_val) || !IS_STRING(key_val))
    return def_val;   // IS_OBJECT = "dict mi" (yukaridaki nota bak)
  ObjObject *o = (ObjObject *)AS_OBJ(obj_val);
  const char *k = AS_STRING(key_val)->chars;
  // `vm_object_get` eksik anahtarda VM_INT(0) donuyor ve bu GERCEK bir 0'dan
  // ayirt edilemiyor — bu yuzden varligi burada acikca sinamak zorundayiz.
  for (int i = 0; i < yayin_oku(&o->count); i++)
    if (strcmp(o->keys[i]->chars, k) == 0)
      return nesne_deger(o, i);
  return def_val;
}

extern "C" VMValue aot_at_ptr(VMValue *a, VMValue *i, VMValue *d) {
  if (!a || !i || !d) return VM_INT(0);
  return aot_at(*a, *i, *d);
}

extern "C" VMValue aot_json_get_ptr(VMValue *o, VMValue *k, VMValue *d) {
  if (!o || !k || !d) return VM_INT(0);
  return aot_json_get(*o, *k, *d);
}

VMValue aot_string_substring_ptr(VMValue *s_ptr, VMValue *start_ptr,
                                 VMValue *end_ptr) {
  if (!s_ptr || !start_ptr || !end_ptr)
    return VM_INT(0);
  return aot_string_substring(*s_ptr, *start_ptr, *end_ptr);
}

VMValue aot_string_repeat(VMValue str, VMValue countVal) {
  if (!IS_STRING(str) || !IS_INT(countVal))
    return str;
  ObjString *s = AS_STRING(str);
  int64_t count = AS_INT(countVal);
  if (count <= 0 || s->length == 0)
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  if (count > DIZGI_EN_COK / s->length) {
    dizgi_boy_hatasi();
    return str;
  }

  int total_len = (int)(s->length * count);
  char *result = static_cast<char *>(aot_arena_alloc(total_len + 1));
  for (int64_t i = 0; i < count; i++) {
    memcpy(result + i * s->length, s->chars, s->length);
  }
  result[total_len] = '\0';
  return VM_OBJ((Obj *)aot_allocate_string(result, total_len));
}

VMValue aot_string_repeat_ptr(VMValue *s_ptr, VMValue *c_ptr) {
  if (!s_ptr || !c_ptr)
    return VM_INT(0);
  return aot_string_repeat(*s_ptr, *c_ptr);
}

VMValue aot_string_reverse(VMValue str) {
  if (!IS_STRING(str))
    return str;
  ObjString *s = AS_STRING(str);
  char *result = static_cast<char *>(aot_arena_alloc(s->length + 1));
  for (int i = 0; i < s->length; i++) {
    result[i] = s->chars[s->length - 1 - i];
  }
  result[s->length] = '\0';
  return VM_OBJ((Obj *)aot_allocate_string(result, s->length));
}

VMValue aot_string_reverse_ptr(VMValue *s_ptr) {
  if (!s_ptr)
    return VM_INT(0);
  return aot_string_reverse(*s_ptr);
}

VMValue aot_string_is_empty(VMValue str) {
  if (!IS_STRING(str))
    return VM_BOOL(1);
  return VM_BOOL(AS_STRING(str)->length == 0);
}

VMValue aot_string_is_empty_ptr(VMValue *s_ptr) {
  if (!s_ptr)
    return VM_BOOL(1);
  return aot_string_is_empty(*s_ptr);
}

VMValue aot_string_count(VMValue haystack, VMValue needle) {
  if (!IS_STRING(haystack) || !IS_STRING(needle))
    return VM_INT(0);
  ObjString *h = AS_STRING(haystack);
  ObjString *n = AS_STRING(needle);
  if (n->length == 0)
    return VM_INT(0);

  int count = 0;

  // TEK KARAKTER: memchr. glibc'de SIMD'li ve strstr dongusunden kat kat
  // hizli. Olculdu (2026-09-03): 7.78 MB'lik metinde ayrac saymak strstr
  // ile 10.1 ms (~1.3 GB/s) suruyordu — memchr o isi bir kac katinda
  // yapiyor. `count(s, ",")` en sik kullanim ve tam bu durum.
  //
  // Ayrica strstr NUL'a dayaniyor; memchr uzunlugu kullaniyor, yani ici
  // NUL iceren metinlerde de dogru sayiyor.
  if (n->length == 1) {
    // memchr her ISABETTE yeniden cagriliyor, yani maliyeti isabet
    // SAYISIYLA orantili. Ayrac YOGUNSA (ki `count(s, ",")` tam bu) bu
    // felaket: olculdu (2026-09-05, 7.42 MB, her ~4 baytta bir virgul)
    // memchr dongusu 10.2 ms, duz sayma dongusu 1.9 ms — 5.4 kat.
    //
    // Ama duz donguye KORU KORUNE gecmek daha kotu olurdu: ayni metinde
    // ayrac her 1 MB'de bir oldugunda memchr 0.06 ms, dongu yine 1.88 ms
    // — 30 KAT gerileme. (Once "dongu her zaman daha iyi" diye baslandi;
    // seyrek durum olculunce vazgecildi.)
    //
    // Bu yuzden UYARLANIYOR: ilk birkac isabet memchr ile bulunup ortalama
    // aralik olculuyor, sonra kalani hangisi kazaniyorsa onunla bitiriliyor.
    // Esik 32 bayt: olcumde donus noktasi 16 (dongu 1.88 / memchr 2.57) ile
    // 64 (dongu 1.89 / memchr 0.64) arasinda.
    const unsigned char needle = (unsigned char)n->chars[0];
    const char *p = h->chars;
    size_t left = (size_t)h->length;
    const int probe_hits = 64;
    int probed = 0;
    while (left > 0 && probed < probe_hits) {
      const char *hit = (const char *)memchr(p, needle, left);
      if (!hit) return VM_INT(count);
      count++;
      probed++;
      left -= (size_t)(hit - p) + 1;
      p = hit + 1;
    }
    if (left == 0) return VM_INT(count);
    size_t consumed = (size_t)h->length - left;
    if (consumed / (size_t)probe_hits < 32) {
      // YOGUN: tek gecis sayma dongusu. Derleyici bunu vektorlestiriyor
      // (-O3), isabet basina maliyet YOK.
      for (size_t i = 0; i < left; i++) count += (p[i] == (char)needle);
      return VM_INT(count);
    }
    while (left > 0) {   // SEYREK: memchr kazaniyor
      const char *hit = (const char *)memchr(p, needle, left);
      if (!hit) break;
      count++;
      left -= (size_t)(hit - p) + 1;
      p = hit + 1;
    }
    return VM_INT(count);
  }

  const char *uc = h->chars + h->length;
  for (const char *p = h->chars; (p = bayt_bul(p, uc, n)) != uc; p += n->length) count++;
  return VM_INT(count);
}

VMValue aot_string_count_ptr(VMValue *h_ptr, VMValue *n_ptr) {
  if (!h_ptr || !n_ptr)
    return VM_INT(0);
  return aot_string_count(*h_ptr, *n_ptr);
}

VMValue aot_string_capitalize(VMValue str) {
  if (!IS_STRING(str))
    return str;
  ObjString *s = AS_STRING(str);
  if (s->length == 0)
    return str;

  char *result = static_cast<char *>(aot_arena_alloc(s->length + 1));
  result[0] = toupper((unsigned char)s->chars[0]);
  for (int i = 1; i < s->length; i++) {
    result[i] = tolower((unsigned char)s->chars[i]);
  }
  result[s->length] = '\0';
  return VM_OBJ((Obj *)aot_allocate_string(result, s->length));
}

VMValue aot_string_capitalize_ptr(VMValue *s_ptr) {
  if (!s_ptr)
    return VM_INT(0);
  return aot_string_capitalize(*s_ptr);
}

VMValue aot_string_is_digit(VMValue str) {
  if (!IS_STRING(str))
    return VM_BOOL(0);
  ObjString *s = AS_STRING(str);
  if (s->length == 0)
    return VM_BOOL(0);
  for (int i = 0; i < s->length; i++) {
    if (!isdigit((unsigned char)s->chars[i]))
      return VM_BOOL(0);
  }
  return VM_BOOL(1);
}

VMValue aot_string_is_digit_ptr(VMValue *s_ptr) {
  if (!s_ptr)
    return VM_BOOL(0);
  return aot_string_is_digit(*s_ptr);
}

VMValue aot_string_is_alpha(VMValue str) {
  if (!IS_STRING(str))
    return VM_BOOL(0);
  ObjString *s = AS_STRING(str);
  if (s->length == 0)
    return VM_BOOL(0);
  for (int i = 0; i < s->length; i++) {
    if (!isalpha((unsigned char)s->chars[i]))
      return VM_BOOL(0);
  }
  return VM_BOOL(1);
}

VMValue aot_string_is_alpha_ptr(VMValue *s_ptr) {
  if (!s_ptr)
    return VM_BOOL(0);
  return aot_string_is_alpha(*s_ptr);
}

VMValue aot_string_join(VMValue sep, VMValue arr) {
  if (!IS_STRING(sep) || !IS_ARRAY(arr))
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  ObjString *separator = AS_STRING(sep);
  ObjArray *array = AS_ARRAY(arr);

  if (array->count == 0)
    return VM_OBJ((Obj *)aot_allocate_string("", 0));

  // Calculate total length
  int64_t toplam = 0;
  for (int i = 0; i < array->count; i++) {
    if (IS_STRING(arr_get(array, i))) {
      toplam += AS_STRING(arr_get(array, i))->length;
    }
    if (i > 0)
      toplam += separator->length;
  }
  if (toplam > DIZGI_EN_COK) {
    dizgi_boy_hatasi();
    return sep;
  }
  const int total_len = (int)toplam;

  char *result = static_cast<char *>(aot_arena_alloc(total_len + 1));
  int pos = 0;
  for (int i = 0; i < array->count; i++) {
    if (i > 0) {
      memcpy(result + pos, separator->chars, separator->length);
      pos += separator->length;
    }
    if (IS_STRING(arr_get(array, i))) {
      ObjString *s = AS_STRING(arr_get(array, i));
      memcpy(result + pos, s->chars, s->length);
      pos += s->length;
    }
  }
  result[total_len] = '\0';
  return VM_OBJ((Obj *)aot_allocate_string(result, total_len));
}

VMValue aot_string_join_ptr(VMValue *sep_ptr, VMValue *arr_ptr) {
  if (!sep_ptr || !arr_ptr)
    return VM_OBJ((Obj *)aot_allocate_string("", 0));
  return aot_string_join(*sep_ptr, *arr_ptr);
}

// ============================================================================
// Time Functions (AOT) - Extended
// ============================================================================

VMValue aot_timestamp(void) { return VM_INT((int64_t)time(nullptr)); }

VMValue aot_time_ms(void) {
  // Delegate to the shared cross-platform helper in common/platform.h so the
  // Win/POSIX branches live in one place.
  return VM_INT((int64_t)tulpar_epoch_ms());
}

void aot_sleep(VMValue msVal) {
  if (!IS_INT(msVal))
    return;
  int64_t ms = AS_INT(msVal);
  tulpar_sleep_ms((unsigned int)ms);
}

void aot_sleep_ptr(VMValue *ms_ptr) {
  if (!ms_ptr)
    return;
  aot_sleep(*ms_ptr);
}

// ============================================================================
// JSON Deserialization (AOT) - fromJson
// ============================================================================

// Forward declaration for recursive parsing
static VMValue parse_json_value(const char **p, const char *end);

static void skip_whitespace(const char **p, const char *end) {
  while (*p < end && isspace(**p))
    (*p)++;
}

static VMValue parse_json_string(const char **p, const char *end) {
  if (**p != '"')
    return VM_INT(0);
  (*p)++; // skip opening quote

  const char *start = *p;
  int len = 0;

  // Find end of string (handle escapes later)
  while (*p < end && **p != '"') {
    if (**p == '\\' && *p + 1 < end) {
      (*p) += 2; // skip escape sequence
      len += 1;  // escaped char counts as 1
    } else {
      (*p)++;
      len++;
    }
  }

  // Build unescaped string. Her kacis girdisinden KISA ya da esit cikti uretir (\uXXXX 6 bayt -> en cok
  // 3 bayt UTF-8; vekil cifti 12 -> 4), bu yuzden ham uzunluk yeter.
  (void)len;
  char *result = static_cast<char *>(aot_arena_alloc((size_t)(*p - start) + 1));
  const char *src = start;
  int i = 0;
  auto hex4 = [&](const char *h, unsigned *out) -> bool {
    if (h + 4 > *p) return false;
    unsigned v = 0;
    for (int k = 0; k < 4; k++) {
      char c = h[k];
      int d = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
      if (d < 0) return false;
      v = v * 16 + (unsigned)d;
    }
    *out = v;
    return true;
  };
  while (src < *p) {
    if (*src == '\\' && src + 1 < *p && src[1] == 'u') {
      // JSON \uXXXX (RFC 8259 §7) -> UTF-8; UTF-16 vekil cifti birlestirilir. Eskiden ters bolu
      // dusup "u00fc" metni kaliyordu (WoE sunucusu Turkce ferman, 2026-11-08).
      unsigned cp = 0;
      if (hex4(src + 2, &cp)) {
        src += 6;
        if (cp >= 0xD800 && cp <= 0xDBFF && src + 1 < *p && src[0] == '\\' && src[1] == 'u') {
          unsigned lo = 0;
          if (hex4(src + 2, &lo) && lo >= 0xDC00 && lo <= 0xDFFF) { cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); src += 6; }
          else cp = 0xFFFD;
        } else if (cp >= 0xD800 && cp <= 0xDFFF) cp = 0xFFFD;
        if (cp < 0x80) result[i++] = (char)cp;
        else if (cp < 0x800) { result[i++] = (char)(0xC0 | (cp >> 6)); result[i++] = (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { result[i++] = (char)(0xE0 | (cp >> 12)); result[i++] = (char)(0x80 | ((cp >> 6) & 0x3F)); result[i++] = (char)(0x80 | (cp & 0x3F)); }
        else { result[i++] = (char)(0xF0 | (cp >> 18)); result[i++] = (char)(0x80 | ((cp >> 12) & 0x3F)); result[i++] = (char)(0x80 | ((cp >> 6) & 0x3F)); result[i++] = (char)(0x80 | (cp & 0x3F)); }
        continue;
      }
    }
    if (*src == '\\' && src + 1 < *p) {
      src++;
      switch (*src) {
      case 'b':
        result[i++] = '\b';
        break;
      case 'f':
        result[i++] = '\f';
        break;
      case '/':
        result[i++] = '/';
        break;
      case 'n':
        result[i++] = '\n';
        break;
      case 't':
        result[i++] = '\t';
        break;
      case 'r':
        result[i++] = '\r';
        break;
      case '"':
        result[i++] = '"';
        break;
      case '\\':
        result[i++] = '\\';
        break;
      default:
        result[i++] = *src;
        break;
      }
      src++;
    } else {
      result[i++] = *src++;
    }
  }
  result[i] = '\0';

  if (*p < end)
    (*p)++; // skip closing quote

  return VM_OBJ((Obj *)aot_allocate_string(result, i));
}

static VMValue parse_json_number(const char **p, const char *end) {
  const char *start = *p;
  int is_float = 0;

  if (**p == '-')
    (*p)++;
  while (*p < end && isdigit(**p))
    (*p)++;

  if (*p < end && **p == '.') {
    is_float = 1;
    (*p)++;
    while (*p < end && isdigit(**p))
      (*p)++;
  }

  if (*p < end && (**p == 'e' || **p == 'E')) {
    is_float = 1;
    (*p)++;
    if (*p < end && (**p == '+' || **p == '-'))
      (*p)++;
    while (*p < end && isdigit(**p))
      (*p)++;
  }

  char buf[64];
  int len = *p - start;
  if (len >= 64)
    len = 63;
  strncpy(buf, start, len);
  buf[len] = '\0';

  if (is_float) {
    return VM_FLOAT(metin_float(buf));
  }
  return VM_INT(atoll(buf));
}

static VMValue parse_json_array(const char **p, const char *end) {
  if (**p != '[')
    return VM_INT(0);
  (*p)++; // skip [

  ObjArray *arr = (ObjArray *)aot_arena_alloc(sizeof(ObjArray));
  arr->obj.type = OBJ_ARRAY;
  arr->idata = nullptr;
  arr->obj.arena_allocated = 1;
  arr->capacity = 0;
  arr->count = 0;
  arr->items_ = nullptr;

  skip_whitespace(p, end);

  while (*p < end && **p != ']') {
    // Taninmayan karakter (`[}`, `[nul`): deger ayristirici ilerlemez; dongu
    // bellek bitene kadar 0 ekliyordu. Gerisi bozuk sayilir, okunan kalir.
    const char *once = *p;
    VMValue deger = parse_json_value(p, end);
    if (*p == once && **p != ',') {
      *p = end;
      break;
    }
    arr_ekle<true>(arr, deger);

    skip_whitespace(p, end);
    if (*p < end && **p == ',') {
      (*p)++;
      skip_whitespace(p, end);
    }
  }

  if (*p < end)
    (*p)++; // skip ]

  return VM_OBJ((Obj *)arr);
}

static VMValue parse_json_object(const char **p, const char *end) {
  if (**p != '{')
    return VM_INT(0);
  (*p)++; // skip {

  ObjObject *obj = (ObjObject *)aot_arena_alloc(sizeof(ObjObject));
  obj->obj.type = OBJ_OBJECT;
  obj->obj.arena_allocated = 1;
  obj->obj.is_moved = 0;
  obj->obj.struct_tag = 0;
  obj->capacity = 8;
  obj->count = 0;
  obj->index = nullptr;
  obj->keys =
      (ObjString **)kap_tamponu_al((Obj *)obj, sizeof(ObjString *) * obj->capacity);
  obj->values = (VMValue *)kap_tamponu_al((Obj *)obj, sizeof(VMValue) * obj->capacity);

  skip_whitespace(p, end);

  while (*p < end && **p != '}') {
    // Parse key
    VMValue key_val = parse_json_string(p, end);
    if (!IS_STRING(key_val))
      break;

    skip_whitespace(p, end);
    if (*p < end && **p == ':')
      (*p)++;
    skip_whitespace(p, end);

    // Parse value
    VMValue val = parse_json_value(p, end);

    // Grow object if needed
    if (obj->count >= obj->capacity) {
      int new_cap = obj->capacity * 2;
      ObjString **new_keys =
          (ObjString **)aot_arena_alloc(sizeof(ObjString *) * new_cap);
      VMValue *new_vals = (VMValue *)aot_arena_alloc(sizeof(VMValue) * new_cap);
      memcpy(new_keys, obj->keys, sizeof(ObjString *) * obj->count);
      memcpy(new_vals, obj->values, sizeof(VMValue) * obj->count);
      obj->keys = new_keys;
      obj->values = new_vals;
      obj->capacity = new_cap;
    }

    obj->keys[obj->count] = AS_STRING(key_val);
    obj->values[obj->count] = val;
    obj->count++;
    obj_index_note(obj);

    skip_whitespace(p, end);
    if (*p < end && **p == ',') {
      (*p)++;
      skip_whitespace(p, end);
    }
  }

  if (*p < end)
    (*p)++; // skip }

  return VM_OBJ((Obj *)obj);
}

static VMValue parse_json_value(const char **p, const char *end) {
  skip_whitespace(p, end);
  if (*p >= end)
    return VM_INT(0);

  char c = **p;

  if (c == '"') {
    return parse_json_string(p, end);
  } else if (c == '[' || c == '{') {
    // `[[[[...` yigini tasirmasin: sinirin alti bozuk metin sayilir.
    static thread_local int derinlik = 0;
    if (derinlik >= 512) {
      *p = end;
      return VM_VOID();
    }
    derinlik++;
    VMValue v = c == '[' ? parse_json_array(p, end) : parse_json_object(p, end);
    derinlik--;
    return v;
  } else if (c == 't' && strncmp(*p, "true", 4) == 0) {
    *p += 4;
    return VM_BOOL(1);
  } else if (c == 'f' && strncmp(*p, "false", 5) == 0) {
    *p += 5;
    return VM_BOOL(0);
  } else if (c == 'n' && strncmp(*p, "null", 4) == 0) {
    // JSON null is Tulpar null. It used to come back as int 0 (and the literal
    // here read "nullptr" — the same blanket NULL->nullptr rename the typeof
    // table carries a note about), so fromJson(toJson(x)) turned null into 0.
    *p += 4;
    return VM_VOID();
  } else if (c == '-' || isdigit(c)) {
    return parse_json_number(p, end);
  }

  return VM_INT(0);
}

VMValue aot_from_json(VMValue jsonStr) {
  if (!IS_STRING(jsonStr))
    return VM_INT(0);

  ObjString *s = AS_STRING(jsonStr);
  const char *p = s->chars;
  const char *end = s->chars + s->length;

  return parse_json_value(&p, end);
}

// ============================================================================
// Input Functions (AOT) - Extended
// ============================================================================

VMValue aot_input_int(VMValue promptVal) {
  if (IS_STRING(promptVal)) {
    printf("%s", AS_STRING(promptVal)->chars);
    fflush(stdout);
  }

  char buf[64];
  if (fgets(buf, sizeof(buf), stdin)) {
    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n') {
      buf[len - 1] = '\0';
      len--;
    }
    if (len > 0 && buf[len - 1] == '\r') {
      buf[len - 1] = '\0';
    }
    return VM_INT(atoll(buf));
  }
  return VM_INT(0);
}

VMValue aot_input_float(VMValue promptVal) {
  if (IS_STRING(promptVal)) {
    printf("%s", AS_STRING(promptVal)->chars);
    fflush(stdout);
  }

  char buf[64];
  if (fgets(buf, sizeof(buf), stdin)) {
    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n') {
      buf[len - 1] = '\0';
      len--;
    }
    if (len > 0 && buf[len - 1] == '\r') {
      buf[len - 1] = '\0';
    }
    return VM_FLOAT(atof(buf));
  }
  return VM_FLOAT(0.0);
}

// ============================================================================
// Range Function (AOT)
// ============================================================================

VMValue aot_range(VMValue endVal) {
  int64_t end = IS_INT(endVal) ? AS_INT(endVal) : 0;
  if (end <= 0) {
    ObjArray *arr = (ObjArray *)aot_arena_alloc(sizeof(ObjArray));
    arr->obj.type = OBJ_ARRAY;
    arr->idata = nullptr;
    arr->obj.arena_allocated = 1;
    arr->capacity = 0;
    arr->count = 0;
    arr->items_ = nullptr;
    return VM_OBJ((Obj *)arr);
  }

  if (end > INT32_MAX) {
    aot_runtime_error(tulpar::i18n::tr_en("Calisma Zamani Hatasi: range() cok uzun",
                                          "Runtime Error: range() is too long"));
    return VM_INT(0);
  }
  ObjArray *arr = (ObjArray *)aot_arena_alloc(sizeof(ObjArray));
  arr->obj.type = OBJ_ARRAY;
  arr->idata = nullptr;
  arr->obj.arena_allocated = 1;
  arr->capacity = (int)end;
  arr->count = (int)end;
  if (sayi_dizi_acik() && end <= INT32_MAX) {
    arr->items_ = nullptr;
    arr->idata = (long long *)aot_arena_alloc(sizeof(int32_t) * (size_t)end);
    arr->elem_bits = 32;
    for (int64_t i = 0; i < end; i++) ((int32_t *)arr->idata)[i] = (int32_t)i;
    return VM_OBJ((Obj *)arr);
  }
  arr->items_ = (VMValue *)aot_arena_alloc(sizeof(VMValue) * end);

  for (int64_t i = 0; i < end; i++) {
    arr_items(arr)[i] = VM_INT(i);
  }

  return VM_OBJ((Obj *)arr);
}

// range(bas, son[, adim]) — 2026-12-28. Eskiden fazla argumanlar dusuyor,
// `range(1, 4)` sessizce [0] veriyordu. Negatif adim geriye sayar.
extern "C" VMValue aot_range3_ptr(VMValue *bas, VMValue *son, VMValue *adim) {
  if (!IS_INT(*bas) || !IS_INT(*son) || !IS_INT(*adim) || AS_INT(*adim) == 0) {
    aot_runtime_error(tulpar::i18n::tr_en(
        "Calisma Zamani Hatasi: range() tamsayi bekler ve adim 0 olamaz",
        "Runtime Error: range() expects integers and a non-zero step"));
    return VM_INT(0);
  }
  const int64_t b = AS_INT(*bas), s = AS_INT(*son), a = AS_INT(*adim);
  // Isaretsiz fark: b/s uclarinda isaretli cikarma tasardi.
  uint64_t n = 0;
  if (a > 0 && s > b) n = ((uint64_t)s - (uint64_t)b - 1) / (uint64_t)a + 1;
  else if (a < 0 && s < b) n = ((uint64_t)b - (uint64_t)s - 1) / (0 - (uint64_t)a) + 1;
  if (n > INT32_MAX) {
    aot_runtime_error(tulpar::i18n::tr_en("Calisma Zamani Hatasi: range() cok uzun",
                                          "Runtime Error: range() is too long"));
    return VM_INT(0);
  }
  VMValue r = aot_range(VM_INT((int64_t)n));
  if (n == 0 || (b == 0 && a == 1)) return r;
  ObjArray *arr = AS_ARRAY(r);
  const int64_t son_eleman = b + (int64_t)(n - 1) * a;
  if (arr->idata && b >= INT32_MIN && b <= INT32_MAX && son_eleman >= INT32_MIN &&
      son_eleman <= INT32_MAX) {
    for (uint64_t i = 0; i < n; i++) ((int32_t *)arr->idata)[i] = (int32_t)(b + (int64_t)i * a);
    return r;
  }
  if (arr->idata) aot_arr_widen(arr);
  if (arr->idata) {
    for (uint64_t i = 0; i < n; i++) arr->idata[i] = b + (int64_t)i * a;
  } else {
    for (uint64_t i = 0; i < n; i++) arr_items(arr)[i] = VM_INT(b + (int64_t)i * a);
  }
  return r;
}

// SQLite yerlesikleri (db_*) src/vm/runtime_db.cpp'de — ayri derleme birimi
// ki SQLite kullanmayan ikili 636 KB SQLite tasimasin (bkz. oradaki not).

// ============================================================================
// Type Checking Functions (AOT)
// ============================================================================

// typeof(x) — tip adi OLUMSUZ, paylasilan bir dizgi (2026-10-02).
//
// Eskiden her cagri adi aot_allocate_string ile string arenasina YENIDEN
// kopyaliyordu: `if (typeof(x) == "int")` gibi bir sinamada cagri basina
// 48 + ad bayti, ve string arenasi (checkpoint yoksa) hic geri sarilmiyor.
// Tip adlari sabit: her biri ilk kullanimda BIR KEZ aot_intern_string ile
// (malloc, arena_allocated = 0, ref_count 1<<28 — dizgi sabitleriyle ayni
// olumsuzluk) olusturulup onbellekte tutuluyor.
// Kalicilik kurallariyla uyum: arena_allocated = 0 oldugu icin yazma bariyeri
// global'e / kalici kaba konunca KOPYALAMAZ; arena_restore/arena_drop ona
// dokunmaz (bolge kumesinde degil). Dizgiler degismez (ObjString::chars'i
// yerinde yazan yer yok), yani paylasmak guvenli. Kapilar:
// tests/typeof_sabit.sh (isaretci kimligi + drop sonrasi saglamlik, pozitif
// kontrollu) ve tests/typeof_sabit.test.tpr (anlam).
//
// Thread guvenligi: iki thread ayni adi ilk kez ayni anda isterse ikisi de
// olusturur, CAS'i kaybeden kendi kopyasini birakir — kazanan herkese doner.
static ObjString *typeof_name_obj(int k) {
  static const char *const names[] = {"int", "float", "bool", "string",
                                      "array", "object", "null"};
  static std::atomic<ObjString *> cache[7];
  ObjString *s = cache[k].load(std::memory_order_acquire);
  if (s) return s;
  ObjString *made = aot_intern_string(names[k], (int)strlen(names[k]));
  ObjString *expected = nullptr;
  if (!cache[k].compare_exchange_strong(expected, made, std::memory_order_acq_rel,
                                        std::memory_order_acquire)) {
    free(made);
    return expected;
  }
  return made;
}

VMValue aot_typeof(VMValue v) {
  int k;
  switch (v.type) {
  case VM_VAL_INT:
    k = 0;
    break;
  case VM_VAL_FLOAT:
    k = 1;
    break;
  case VM_VAL_BOOL:
    k = 2;
    break;
  case VM_VAL_OBJ:
    if (IS_STRING(v)) k = 3;
    else if (IS_ARRAY(v)) k = 4;
    else k = 5;   // object (ve diger nesne turleri)
    break;
  default:
    k = 6;        // eskiden "nullptr"in ilk 4 harfi: "null"
  }
  return VM_OBJ((Obj *)typeof_name_obj(k));
}

VMValue aot_is_int(VMValue v) { return VM_BOOL(IS_INT(v)); }

VMValue aot_is_float(VMValue v) { return VM_BOOL(IS_FLOAT(v)); }

VMValue aot_is_string(VMValue v) { return VM_BOOL(IS_STRING(v)); }

VMValue aot_is_array(VMValue v) { return VM_BOOL(IS_ARRAY(v)); }

VMValue aot_is_object(VMValue v) { return VM_BOOL(IS_OBJECT(v)); }

VMValue aot_is_bool(VMValue v) { return VM_BOOL(IS_BOOL(v)); }

VMValue aot_call_closure(ObjClosure *cls, VMValue *args, int argc) {
  VMValue result;
  result.type = VM_VAL_VOID;
  // Adli fonksiyon degeri (`ap(kare, 5)` icinde `fn(n)`) dizgi nesnesidir;
  // eskiden kapanis diye cozuluyor ve surec cokuyordu. call(fn, ..) ile ayni.
  if (cls && cls->obj.type == OBJ_STRING)
    return aot_call_dynamic_n(VM_OBJ((Obj *)cls), args, argc);
  if (!cls || cls->obj.type != OBJ_CLOSURE) {
    aot_runtime_error(tulpar::i18n::tr_en(
        "Calisma Zamani Hatasi: cagrilan deger bir fonksiyon degil",
        "Runtime Error: the called value is not a function"));
    return result;
  }
  if (cls->arity != argc) {
    {
      char _b[160];
      std::snprintf(_b, sizeof _b,
                    tulpar::i18n::tr_en(
                        "Calisma Zamani Hatasi: Hatali parametre sayisi. Beklenen: %d, Alinan: %d",
                        "Runtime Error: Wrong number of arguments. Expected: %d, got: %d"),
                    cls->arity, argc);
      aot_runtime_error(_b);
    }
    return result;
  }
  // Switch vm/boxed_call.hpp'de (call() ve async ile ortak). Eskiden burada
  // elle yazilmis 0..8 kollari vardi ve tavan call()'unkiyle ayri tutuluyordu.
  if (!tulpar_boxed_call_env(cls->func_ptr, &result, cls->env, args, argc))
    aot_call_arity_error(tulpar::i18n::tr_en("kapanis parametre sayisi",
                                             "closure parameter count"),
                         argc);
  return result;
}

// ============================================================================
// sort / map / filter / reduce (2026-12-27)
//
//   sort(dizi)            yerinde, artan; ayni diziyi dondurur
//   sort(dizi, fn(a, b))  fn sayi donerse JS gibi (<0: a once), bool donerse
//                         "a, b'den once mi"; KARARLI (birlestirme siralamasi)
//   map(dizi, fn(x)) / filter(dizi, fn(x))   YENI dizi
//   reduce(dizi, fn(birikim, x), ilk)
//
// Geri cagri diziyi degistirebilir ya da firlatabilir (longjmp): gecislerde
// uzunluk her adimda yeniden okunur; sort anlik goruntu uzerinde calisir ve
// yalniz sonunda yazar, yani firlatan karsilastirici diziyi BOZMAZ (malloc'lu
// gecici tampon o durumda sizar). Kutusuz depo (i32/i64/double/dizgi) ayni
// kalir: siralama eleman turlerini degistirmez. Hata satiri: geri cagri
// aot_hata_yeri'ni sildigi icin girisde saklanir.
// ============================================================================
static VMValue seq_hata(const char *yer, const char *tr, const char *en) {
  aot_hata_yeri = yer;
  aot_runtime_error(tulpar::i18n::tr_en(tr, en));
  aot_hata_yeri = nullptr;
  return VM_VOID();
}

static inline bool seq_dogru(VMValue v) {
  return IS_BOOL(v) ? AS_BOOL(v) != 0 : v.as.int_val != 0;
}

// map/filter/reduce geri cagrisi: hedef dongu basinda BIR KEZ cozulur (sort gibi);
// aot_call_dynamic_n eleman basina havuz/kapanis ayrimi + arite dagitimi yapiyordu.
// Cozulemeyen (adla gecen, aritesi bilinmeyen) hedef genel yolda kalir.
struct SeqHedef {
  VMValue fn;
  void *fp = nullptr, *env = nullptr;
  bool kapanis = false;
  SeqHedef(VMValue f, int argc) : fn(f) {
    if (!IS_OBJ(f)) return;
    if (AOTFnRef *e = fnref_of(AS_OBJ(f))) {
      if (e->arity == argc) fp = (void *)e->fp;
    } else if (AS_OBJ(f)->type == OBJ_CLOSURE && AS_CLOSURE(f)->arity == argc) {
      fp = (void *)AS_CLOSURE(f)->func_ptr;
      env = AS_CLOSURE(f)->env;
      kapanis = true;
    }
  }
  VMValue cagir1(VMValue x) const {
    if (UNLIKELY(!fp)) return aot_call_dynamic_n(fn, &x, 1);
    VMValue r = VM_VOID();
    if (kapanis) ((void (*)(VMValue *, void *, VMValue *))fp)(&r, env, &x);
    else ((void (*)(VMValue *, VMValue *))fp)(&r, &x);
    return r;
  }
  VMValue cagir2(VMValue x, VMValue y) const {
    if (UNLIKELY(!fp)) {
      VMValue ar[2] = {x, y};
      return aot_call_dynamic_n(fn, ar, 2);
    }
    VMValue r = VM_VOID();
    if (kapanis) ((void (*)(VMValue *, void *, VMValue *, VMValue *))fp)(&r, env, &x, &y);
    else ((void (*)(VMValue *, VMValue *, VMValue *))fp)(&r, &x, &y);
    return r;
  }
};

static inline bool seq_fn_mi(VMValue v) {
  return IS_STRING(v) ||
         (IS_OBJ(v) && AS_OBJ(v) && (fnref_of(AS_OBJ(v)) || AS_OBJ(v)->type == OBJ_CLOSURE));
}

// Geri cagrinin parametre sayisi tutmuyorsa ilk elemandan ONCE, cagri yeriyle
// soyle (fnref eksik argumani sessizce 0 sayardi). Adla gecen (dizgi) ya da
// arity'si bilinmeyen (-1) hedef denetlenmez.
static bool seq_arite(const char *yer, VMValue fn, int argc, const char *ad) {
  if (!IS_OBJ(fn)) return true;
  int ar = -1;
  if (AOTFnRef *e = fnref_of(AS_OBJ(fn))) ar = e->arity;
  else if (AS_OBJ(fn)->type == OBJ_CLOSURE) ar = AS_CLOSURE(fn)->arity;
  if (ar < 0 || ar == argc) return true;
  char b[192];
  snprintf(b, sizeof b,
           tulpar::i18n::tr_en("Calisma Zamani Hatasi: %s() fonksiyonu %d parametre almali, verilen %d aliyor",
                               "Runtime Error: %s() callback must take %d parameter(s), this one takes %d"),
           ad, argc, ar);
  seq_hata(yer, b, b);
  return false;
}

// Dizi ya da struct dizisi; degilse -1.
static inline long long seq_uzunluk(VMValue v) {
  if (IS_ARRAY(v)) return AS_ARRAY(v)->count;
  if (IS_STRUCT_ARRAY(v)) return AS_STRUCT_ARRAY(v)->count;
  return -1;
}
static inline VMValue seq_al(VMValue v, long long i) {
  if (IS_ARRAY(v)) return arr_get(AS_ARRAY(v), i);
  return vm_get_element(v, VM_INT(i));
}

// Sonuc dizisine ekle: deposu secilmis ve yeri olan int/float dizisinde satir ici;
// gerisi (ilk eleman, buyume, tur degisimi, nesne) aot_array_push.
static inline void seq_ekle(VMValue *out, VMValue v) {
  ObjArray *a = AS_ARRAY(*out);
  if (LIKELY(a->idata != nullptr && a->count < a->capacity)) {
    if (a->elem_bits == 32 && IS_INT(v) && (long long)(int32_t)AS_INT(v) == AS_INT(v)) {
      ((int32_t *)a->idata)[a->count++] = (int32_t)AS_INT(v);
      return;
    }
    if (a->elem_bits == ARR_ELEM_F64 && IS_FLOAT(v)) {
      ((double *)a->idata)[a->count++] = AS_FLOAT(v);
      return;
    }
  }
  aot_array_push(out, &v);
}

// Kararli birlestirme siralamasi. `once(a, b)`: a kesin olarak b'den once mi.
// Tutarsiz karsilastirici yanlis sira verir ama bellek disina cikmaz
// (std::sort'ta bu tanimsiz davranis).
//
// Birlestirme adimi DALLANMASIZ: karsilastirma sonucu rastgele veride tahmin
// edilemez, sonuca gore dallanmak adim basina ~yarim yanlis tahmin demekti.
// Zaten sirali iki komsu parca tek karsilastirmayla gecilir.
extern "C++" {  // sablon C baglantisinda olamaz
template <class T, class Once>
static void seq_birlestir(T *v, T *t, size_t n, Once once) {
  const size_t kKosu = 4;
  for (size_t b = 0; b < n; b += kKosu) {
    const size_t son = b + kKosu < n ? b + kKosu : n;
    for (size_t i = b + 1; i < son; i++) {
      T x = v[i];
      size_t j = i;
      while (j > b && once(x, v[j - 1])) { v[j] = v[j - 1]; j--; }
      v[j] = x;
    }
  }
  T *kay = v, *hed = t;
  for (size_t g = kKosu; g < n; g *= 2) {
    for (size_t b = 0; b < n; b += 2 * g) {
      const size_t m = b + g < n ? b + g : n, son = b + 2 * g < n ? b + 2 * g : n;
      T *sol = kay + b, *sag = kay + m, *h = hed + b;
      T *const sol_son = kay + m, *const sag_son = kay + son;
      if (sag < sag_son && once(*sag, sag[-1])) {
        while (sol < sol_son && sag < sag_son) {
          const size_t c = once(*sag, *sol) ? 1 : 0;
          T *const adres[2] = {sol, sag};
          *h++ = *adres[c];
          sag += c;
          sol += 1 - c;
        }
      }
      const size_t kalan = (size_t)(sol_son - sol);
      memcpy((void *)h, (const void *)sol, kalan * sizeof(T));
      memcpy((void *)(h + kalan), (const void *)sag, (size_t)(sag_son - sag) * sizeof(T));
    }
    T *g2 = kay; kay = hed; hed = g2;
  }
  if (kay != v) memcpy((void *)v, (const void *)kay, n * sizeof(T));
}

}  // extern "C++"

// NaN'lar sonda: `<` NaN'la tam sira degil.
static inline bool seq_double_once(double a, double b) {
  if (a != a) return false;
  if (b != b) return true;
  return a < b;
}
static inline bool seq_str_once(const ObjString *a, const ObjString *b) {
  const int n = a->length < b->length ? a->length : b->length;
  const int c = memcmp(a->chars, b->chars, (size_t)n);
  return c ? c < 0 : a->length < b->length;
}

struct SeqKutu {
  VMValue v;
  int sira;  // eski yer (struct dizisi satirlari icin)
};

static bool seq_sonuc_once(const VMValue &r) {
  if (LIKELY(IS_INT(r))) return AS_INT(r) < 0;
  if (IS_BOOL(r)) return AS_BOOL(r) != 0;
  if (IS_FLOAT(r)) return AS_FLOAT(r) < 0;
  aot_runtime_error(tulpar::i18n::tr_en(
      "Calisma Zamani Hatasi: sort karsilastiricisi sayi ya da bool dondurmeli",
      "Runtime Error: sort comparator must return a number or a bool"));
  return false;
}

extern "C++" {
// Hedef BIR KEZ cozulur; aot_call_dynamic_n her karsilastirmada havuz/kapanis
// ayrimini ve arite dagitimini yeniden yapardi. `kutula(oge)`: ogenin VMValue'su.
template <class T, class Kutula>
static void seq_karsilastir_sirala(VMValue fn, T *v, T *t, size_t n, Kutula kutula) {
  if (IS_OBJ(fn)) {
    void *fp = nullptr;
    if (AOTFnRef *e = fnref_of(AS_OBJ(fn))) {
      if (e->arity == 2) fp = (void *)e->fp;
    } else if (AS_OBJ(fn)->type == OBJ_CLOSURE && AS_CLOSURE(fn)->arity == 2) {
      ObjClosure *cls = AS_CLOSURE(fn);
      auto *cfp = (void (*)(VMValue *, void *, VMValue *, VMValue *))cls->func_ptr;
      void *env = cls->env;
      seq_birlestir(v, t, n, [=](const T &x, const T &y) {
        VMValue r = VM_VOID(), a = kutula(x), b = kutula(y);
        cfp(&r, env, &a, &b);
        return seq_sonuc_once(r);
      });
      return;
    }
    if (fp) {
      auto *bfp = (void (*)(VMValue *, VMValue *, VMValue *))fp;
      seq_birlestir(v, t, n, [=](const T &x, const T &y) {
        VMValue r = VM_VOID(), a = kutula(x), b = kutula(y);
        bfp(&r, &a, &b);
        return seq_sonuc_once(r);
      });
      return;
    }
  }
  seq_birlestir(v, t, n, [=](const T &x, const T &y) {
    VMValue ar[2] = {kutula(x), kutula(y)};
    return seq_sonuc_once(aot_call_dynamic_n(fn, ar, 2));
  });
}

// Kutusuz depo: 4/8 baytlik ogelerin kopyasi siralanir. Donen false: karsilastirici
// diziyi degistirdi (uzunluk ya da depo turu), hicbir sey yazilmadi.
template <class T, class Kutula>
static bool seq_kutusuz_sirala(ObjArray *a, VMValue fn, long long n, Kutula kutula) {
  const int tur = a->elem_bits;
  T *k = (T *)malloc(sizeof(T) * (size_t)n * 2);
  if (!k) { dizi_bellek_hatasi(); return true; }
  memcpy((void *)k, (const void *)a->idata, sizeof(T) * (size_t)n);
  void *nfp = nullptr;
  if (std::is_integral<T>::value && IS_OBJ(fn))
    if (AOTFnRef *e = fnref_of(AS_OBJ(fn)))
      if (e->arity == 2) nfp = e->nfp;
  if (nfp) {
    // Tumu-int hedef: ciplak `i64 f(i64, i64)`, kutulama yok.
    auto *f = (int64_t (*)(int64_t, int64_t))nfp;
    seq_birlestir(k, k + n, (size_t)n, [f](const T &x, const T &y) {
      return f((int64_t)x, (int64_t)y) < 0;
    });
  } else {
    seq_karsilastir_sirala(fn, k, k + n, (size_t)n, kutula);
  }
  const bool ayni = a->count == n && a->idata && a->elem_bits == tur;
  if (ayni) memcpy((void *)a->idata, (const void *)k, sizeof(T) * (size_t)n);
  free(k);
  return ayni;
}
}  // extern "C++"

extern "C++" {
// Tamsayi dizisi: tabani 2^11 olan basamak siralamasi (tek degerli basamak
// atlanir). false: kucuk dizi / bellek yok, cagiran std::sort'a duser.
template <class T>
static bool seq_kok_sirala(T *p, size_t n, bool ters) {
  typedef typename std::make_unsigned<T>::type U;
  const int gec = (int)((sizeof(T) * 8 + 10) / 11), bit = (int)sizeof(T) * 8 - 1;
  if (n < 1024 || n > 0xffffffffu) return false;
  U *t = (U *)malloc(sizeof(U) * n);
  uint32_t *say = (uint32_t *)calloc((size_t)gec << 11, sizeof(uint32_t));
  if (!t || !say) { free(t); free(say); return false; }
  const U cevir = ters ? (U) ~((U)1 << bit) : (U)((U)1 << bit);
  U *a = (U *)p, *b = t;
  for (size_t i = 0; i < n; i++) {
    const U u = a[i] ^= cevir;
    for (int g = 0; g < gec; g++) say[(g << 11) + ((u >> (11 * g)) & 2047)]++;
  }
  for (int g = 0; g < gec; g++) {
    uint32_t *c = say + (g << 11), top = 0;
    if (c[(a[0] >> (11 * g)) & 2047] == n) continue;
    for (int i = 0; i < 2048; i++) { const uint32_t x = c[i]; c[i] = top; top += x; }
    for (size_t i = 0; i < n; i++) b[c[(a[i] >> (11 * g)) & 2047]++] = a[i];
    std::swap(a, b);
  }
  for (size_t i = 0; i < n; i++) ((U *)p)[i] = a[i] ^ cevir;
  free(t);
  free(say);
  return true;
}
static uint64_t seq_dizgi_oneki(const char *p);
struct SeqMetin { uint64_t k; ObjString *s; };
// Dizgi dizisi: ilk 8 bayt anahtar olarak yanda durur, dizgiye yalniz
// esitlikte bakilir. `yaz(i, s)` sirali dizgiyi yerine koyar.
template <class Al, class Yaz>
static bool seq_metin_sirala(size_t n, Al al, Yaz yaz) {
  if (n < 16) return false;
  SeqMetin *k = (SeqMetin *)malloc(sizeof(SeqMetin) * n);
  if (!k) return false;
  for (size_t i = 0; i < n; i++) k[i] = {seq_dizgi_oneki(al(i)->chars), al(i)};
  std::sort(k, k + n, [](const SeqMetin &x, const SeqMetin &y) {
    return x.k != y.k ? x.k < y.k : seq_str_once(x.s, y.s);
  });
  for (size_t i = 0; i < n; i++) yaz(i, k[i].s);
  free(k);
  return true;
}
}  // extern "C++"

static VMValue sort_ic(VMValue *dizi, VMValue *fnp);
// Paylasilan dizi: ozel bir kopya siralanir (karsilastirici kilitsiz kosar),
// sonuc kilit altinda geri yazilir. Bu arada baska bir thread diziyi
// degistirdiyse hata.
static VMValue sort_paylasimli(VMValue *dizi, VMValue *fnp) {
  const char *yer = aot_hata_yeri;
  ObjArray *a = IS_ARRAY(*dizi) ? AS_ARRAY(*dizi) : nullptr;
  ObjStructArray *sa = a ? nullptr : AS_STRUCT_ARRAY(*dizi);
  ObjArray ga = {};
  ObjStructArray gs = {};
  size_t esz;
  int n;
  void *t = nullptr, *kaynak;
  {
    std::optional<KapKilidi> kilit;
    if (a) kilit.emplace(a); else kilit.emplace((const void *)sa);
    n = a ? a->count : sa->count;
    esz = !a ? sarr_esz(sa) : a->idata ? arr_unboxed_esz(a) : sizeof(VMValue);
    kaynak = !a ? (void *)sa->data : a->idata ? (void *)a->idata : (void *)a->items_;
    t = malloc(esz * (size_t)n + 1);
    if (t && a && !a->idata) degerleri_kopyala((VMValue *)t, a->items_, (size_t)n);
    else if (t && n > 0) memcpy(t, kaynak, esz * (size_t)n);
    if (a) ga = *a; else gs = *sa;
  }
  if (!t) { dizi_bellek_hatasi(); return *dizi; }
  VMValue g;
  if (a) {
    ga.obj.arena_allocated = 0;
    ga.obj.is_moved = KAP_OZEL;
    ga.capacity = n;
    if (ga.idata) ga.idata = (long long *)t; else ga.items_ = (VMValue *)t;
    g = VM_OBJ((Obj *)&ga);
  } else {
    gs.capacity = n;
    gs.data = (int64_t *)t;
    g = VM_OBJ((Obj *)&gs);
  }
  sort_ic(&g, fnp);
  bool ayni;
  {
    std::optional<KapKilidi> kilit;
    if (a) kilit.emplace(a); else kilit.emplace((const void *)sa);
    ayni = a ? a->count == n && (a->idata ? (void *)a->idata : (void *)a->items_) == kaynak
             : sa->count == n && sa->data == kaynak;
    if (ayni && a && !a->idata) degerleri_kopyala(a->items_, ga.items_, (size_t)n);
    else if (ayni && n > 0) memcpy(kaynak, t, esz * (size_t)n);
  }
  free(t);
  if (!ayni)
    return seq_hata(yer, "Calisma Zamani Hatasi: sort sirasinda dizi degisti (karsilastirici ya da baska bir thread)",
                    "Runtime Error: the array changed during sort (comparator or another thread)");
  return *dizi;
}
VMValue aot_sort_ptr(VMValue *dizi, VMValue *fnp) {
  if (isci_var() && (IS_ARRAY(*dizi) || IS_STRUCT_ARRAY(*dizi)) && kap_paylasimli(AS_OBJ(*dizi)))
    return sort_paylasimli(dizi, fnp);
  return sort_ic(dizi, fnp);
}
static VMValue sort_ic(VMValue *dizi, VMValue *fnp) {
  const char *yer = aot_hata_yeri;
  aot_hata_yeri = nullptr;
  const VMValue d = *dizi, fn = *fnp;
  const bool varsayilan = IS_INT(fn) && AS_INT(fn) == 0;  // eksik arguman 0 gelir
  const long long n = seq_uzunluk(d);
  if (n < 0)
    return seq_hata(yer, "Calisma Zamani Hatasi: sort() bir dizi bekler",
                    "Runtime Error: sort() expects an array");
  if (!varsayilan && !seq_fn_mi(fn))
    return seq_hata(yer, "Calisma Zamani Hatasi: sort() ikinci argumani bir fonksiyon olmali",
                    "Runtime Error: sort() second argument must be a function");
  if (varsayilan && IS_STRUCT_ARRAY(d))
    return seq_hata(yer, "Calisma Zamani Hatasi: struct dizisi icin karsilastirici verin: sort(d, (a, b) => a.x - b.x)",
                    "Runtime Error: sorting structs needs a comparator: sort(d, (a, b) => a.x - b.x)");
  if (!varsayilan && !seq_arite(yer, fn, 2, "sort")) return VM_VOID();
  if (n < 2) return d;

  ObjArray *a = IS_ARRAY(d) ? AS_ARRAY(d) : nullptr;
  if (varsayilan && a->idata) {
    if (a->elem_bits == 32) {
      int32_t *p = (int32_t *)a->idata;
      if (!seq_kok_sirala(p, (size_t)n, false)) std::sort(p, p + n);
      return d;
    }
    if (a->elem_bits == ARR_ELEM_F64) {
      double *p = (double *)a->idata;
      std::sort(p, p + n, seq_double_once);
      return d;
    }
    if (a->elem_bits == ARR_ELEM_STR) {
      ObjString **p = (ObjString **)a->idata;
      if (!seq_metin_sirala((size_t)n, [p](size_t i) { return p[i]; }, [p](size_t i, ObjString *x) { p[i] = x; }))
        std::sort(p, p + n, seq_str_once);
      return d;
    }
    if (a->elem_bits == ARR_ELEM_BOOL) {   // false < true: say ve doldur
      uint8_t *p = (uint8_t *)a->idata;
      size_t dogru = 0;
      for (long long i = 0; i < n; i++) dogru += p[i];
      memset(p, 0, (size_t)n - dogru);
      memset(p + ((size_t)n - dogru), 1, dogru);
      return d;
    }
    if (!seq_kok_sirala(a->idata, (size_t)n, false)) std::sort(a->idata, a->idata + n);
    return d;
  }

  if (varsayilan) {
    bool sayi = true, dizgi = true, mantik = true;
    for (long long i = 0; i < n; i++) {
      const VMValue v = deger_oku(&a->items_[i]);
      sayi = sayi && (IS_INT(v) || IS_FLOAT(v));
      dizgi = dizgi && IS_STRING(v);
      mantik = mantik && IS_BOOL(v);
    }
    if (!sayi && !dizgi && !mantik)
      return seq_hata(yer, "Calisma Zamani Hatasi: sort() elemanlari ayni turden (sayi, dizgi ya da bool) olmali; yoksa karsilastirici verin",
                      "Runtime Error: sort() needs elements of one kind (numbers, strings or bools), or a comparator");
    VMValue *p = a->items_;
    if (dizgi && seq_metin_sirala((size_t)n, [p](size_t i) { return AS_STRING(p[i]); },
                                  [p](size_t i, ObjString *x) { p[i] = VM_OBJ((Obj *)x); }))
      return d;
  }

  // bool deposu genel yolda (SeqKutu): karsilastirici bool gorur, sonuc
  // vm_array_set ile yerine yazilir.
  if (!varsayilan && a && a->idata && a->elem_bits != ARR_ELEM_BOOL) {
    bool ayni;
    if (a->elem_bits == 32)
      ayni = seq_kutusuz_sirala<int32_t>(a, fn, n, [](int32_t x) { return VM_INT(x); });
    else if (a->elem_bits == ARR_ELEM_F64)
      ayni = seq_kutusuz_sirala<double>(a, fn, n, [](double x) { return VM_FLOAT(x); });
    else if (a->elem_bits == ARR_ELEM_STR)
      ayni = seq_kutusuz_sirala<ObjString *>(a, fn, n, [](ObjString *x) { return VM_OBJ((Obj *)x); });
    else
      ayni = seq_kutusuz_sirala<int64_t>(a, fn, n, [](int64_t x) { return VM_INT(x); });
    if (ayni) return d;
    return seq_hata(yer, "Calisma Zamani Hatasi: sort karsilastiricisi diziyi degistirdi",
                    "Runtime Error: the sort comparator modified the array");
  }

  SeqKutu *k = (SeqKutu *)malloc(sizeof(SeqKutu) * (size_t)n * 2);
  if (!k) { dizi_bellek_hatasi(); return d; }
  for (long long i = 0; i < n; i++) k[i] = {seq_al(d, i), (int)i};
  if (varsayilan) {
    seq_birlestir(k, k + n, (size_t)n, [](const SeqKutu &x, const SeqKutu &y) {
      if (IS_STRING(x.v)) return seq_str_once(AS_STRING(x.v), AS_STRING(y.v));
      if (IS_BOOL(x.v)) return AS_BOOL(x.v) < AS_BOOL(y.v);
      if (IS_INT(x.v) && IS_INT(y.v)) return AS_INT(x.v) < AS_INT(y.v);
      return seq_double_once(IS_INT(x.v) ? (double)AS_INT(x.v) : AS_FLOAT(x.v),
                             IS_INT(y.v) ? (double)AS_INT(y.v) : AS_FLOAT(y.v));
    });
  } else {
    seq_karsilastir_sirala(fn, k, k + n, (size_t)n, [](const SeqKutu &x) { return x.v; });
  }
  // Karsilastirici diziyi degistirdiyse (push/pop) yazma: hangi eleman nerede
  // artik belirsiz.
  if (seq_uzunluk(d) != n) {
    free(k);
    return seq_hata(yer, "Calisma Zamani Hatasi: sort karsilastiricisi diziyi degistirdi",
                    "Runtime Error: the sort comparator modified the array");
  }
  if (a) {
    // vm_array_set: depo turu ve yazma bariyeri orada (elemanlar zaten kapta).
    for (long long i = 0; i < n; i++) vm_array_set(a, (int)i, k[i].v);
  } else {
    ObjStructArray *sa = AS_STRUCT_ARRAY(d);
    const size_t esz = sarr_esz(sa);
    char *kopya = (char *)malloc(esz * (size_t)n + 1);
    if (kopya) {
      memcpy(kopya, sarr_elem_at(sa, 0), esz * (size_t)n);
      for (long long i = 0; i < n; i++)
        memcpy(sarr_elem_at(sa, i), kopya + esz * (size_t)k[i].sira, esz);
      free(kopya);
    } else {
      dizi_bellek_hatasi();
    }
  }
  free(k);
  return d;
}

// ANAHTARLA SIRALAMA (2026-12-29): `sort(d, (a, b) => a.yas < b.yas)`,
// `(a, b) => b.x - a.x`, `(a, b) => a - b`. Karsilastirici yalniz iki elemanin
// AYNI alanini karsilastiriyorsa her elemanin anahtari bir kez okunur;
// siralama 64-bit on ek + eski yer uzerinden — kararli siralama tek oldugu
// icin sonuc birebir ayni. Kosul: butun anahtarlar tek turden (int, NaN'siz
// float, dizgi), alan her nesnede var; `-` icin fark tasmiyor. Tutmazsa
// karsilastiricili eski yol (hatasi da onun).
extern "C++" {
struct SeqAnahtar { uint64_t k; const ObjString *s; int sira; };
static inline uint64_t seq_dizgi_oneki(const char *p) {
  uint64_t k = 0;
  int i = 0;
  for (; i < 8 && p[i]; i++) k = k << 8 | (unsigned char)p[i];
  return i ? k << (8 * (8 - i)) : 0;
}
// false: anahtarlar uygun degil. islec: '<', '>' (ters) ya da '-', '~' (ters fark).
static bool seq_anahtar_cikar(const VMValue &v, int tur, char islec, int i, SeqAnahtar *c) {
  const bool fark = islec == '-' || islec == '~', ters = islec == '>' || islec == '~';
  c->s = nullptr;
  c->sira = i;
  if ((int)v.type != tur) return false;
  if (IS_INT(v)) {
    const int64_t x = AS_INT(v);
    if (fark && (x >= (1ll << 62) || x <= -(1ll << 62))) return false;
    c->k = (uint64_t)x ^ (1ull << 63);
  } else if (IS_FLOAT(v)) {
    double x = AS_FLOAT(v) + 0.0;  // -0.0 == 0.0
    if (!(x == x) || (fark && !(x - x == 0))) return false;
    uint64_t u;
    memcpy(&u, &x, 8);
    c->k = u >> 63 ? ~u : u | 1ull << 63;
  } else {
    if (fark || !AS_OBJ(v) || !IS_STRING(v)) return false;
    c->s = AS_STRING(v);
    c->k = seq_dizgi_oneki(c->s->chars);
  }
  if (ters) c->k = ~c->k;
  return true;
}
}  // extern "C++"

VMValue aot_sort_ptr(VMValue *dizi, VMValue *fnp);
VMValue aot_sort_anahtar_ptr(VMValue *dizi, VMValue *fnp, VMValue *alan, int32_t islec) {
  static const bool kapali = getenv("TULPAR_NO_ANAHTAR_SIRALA") != nullptr;
  static const bool bozuk = getenv("TULPAR_ANAHTAR_SIRALA_SINAMA") != nullptr;  // pozitif kontrol
  const VMValue d = *dizi;
  ObjArray *a = !kapali && IS_OBJ(d) && AS_OBJ(d) && IS_ARRAY(d) ? AS_ARRAY(d) : nullptr;
  // Baska bir thread gorebiliyorsa kopyada, karsilastiriciyla ("PAYLASILAN KAPLAR").
  if (a && kap_paylasimli((Obj *)a)) return aot_sort_ptr(dizi, fnp);
  const bool isci = isci_var();  // elemanlar yine de paylasilan nesneler olabilir
  const int n = a ? a->count : 0;
  if (n < 2 || (a->idata && (IS_OBJ(*alan) || a->elem_bits == ARR_ELEM_BOOL))) return aot_sort_ptr(dizi, fnp);
  // Tamsayi deposunda esit elemanlar ayirt edilemez: anahtar elemanin kendisi.
  // int32 farki tasmaz; int64'te yalniz `<` / `>`.
  if (a->idata && a->elem_bits > 0) {
    const int is = islec & 0xff;
    const bool t = (is == '>' || is == '~') && !bozuk;
    if (a->elem_bits == 32 ? seq_kok_sirala((int32_t *)a->idata, (size_t)n, t)
                           : (is == '<' || is == '>') && seq_kok_sirala(a->idata, (size_t)n, t)) {
      aot_hata_yeri = nullptr;
      return d;
    }
  }
  SeqAnahtar *k = (SeqAnahtar *)malloc((sizeof(SeqAnahtar) + sizeof(VMValue)) * (size_t)n);
  if (!k) return aot_sort_ptr(dizi, fnp);
  const ObjString *ad = IS_OBJ(*alan) ? AS_STRING(*alan) : nullptr;
  ObjString **kalip = nullptr;   // ayni anahtar tablosu: yer bir kez aranir
  const bool yalniz_int = (islec & 0x100) != 0;
  islec &= 0xff;
  int tur = -1, yer = -1, dolu = 0;
  for (; dolu < n; dolu++) {
    VMValue v = a->idata ? arr_unboxed_get(a, dolu) : a->items_[dolu];
    if (ad) {
      if (!IS_OBJ(v) || !AS_OBJ(v) || !IS_OBJECT(v)) break;
      ObjObject *o = AS_OBJECT(v);
      if (isci) {
        yer = obj_ara_str(o, ad);
      } else if (!nesne_kalipli(o) || o->keys != kalip || yer >= o->count) {
        yer = obj_find_h(o, ad->chars, (size_t)ad->length, nullptr, nullptr);
        kalip = nesne_kalipli(o) ? o->keys : nullptr;
      }
      if (yer < 0) break;
      v = nesne_deger(o, yer);
    }
    if (tur < 0) tur = (int)v.type;
    if (yalniz_int && !IS_INT(v)) break;
    if (!seq_anahtar_cikar(v, tur, (char)islec, dolu, &k[dolu])) break;
  }
  if (dolu < n) {
    free(k);
    return aot_sort_ptr(dizi, fnp);
  }
  aot_hata_yeri = nullptr;
  const bool ters = (islec == '>' || islec == '~') && !bozuk;
  if (k[0].s)
    std::sort(k, k + n, [ters](const SeqAnahtar &x, const SeqAnahtar &y) {
      if (x.k != y.k) return x.k < y.k;
      // vm_binary_op'un `<`i gibi uzunlukla (dizgi NUL tasiyabilir).
      if (seq_str_once(x.s, y.s)) return !ters;
      if (seq_str_once(y.s, x.s)) return ters;
      return x.sira < y.sira;
    });
  else
    std::sort(k, k + n, [](const SeqAnahtar &x, const SeqAnahtar &y) {
      return x.k != y.k ? x.k < y.k : x.sira < y.sira;
    });
  // Ayni elemanlarin yeni sirasi: depo turu ve omur degismez, bariyer gerekmez.
  VMValue *t = (VMValue *)(k + n);
  if (a->idata) {
    const size_t esz = arr_unboxed_esz(a);
    char *p = (char *)a->idata, *y = (char *)t;
    memcpy(y, p, esz * (size_t)n);
    for (int i = 0; i < n; i++) memcpy(p + esz * (size_t)i, y + esz * (size_t)k[i].sira, esz);
  } else {
    memcpy((void *)t, (const void *)a->items_, sizeof(VMValue) * (size_t)n);
    for (int i = 0; i < n; i++) a->items_[i] = t[k[i].sira];
  }
  free(k);
  return d;
}

// sort(P[] d, lambda) hizli yolu: `ham`, `void(sonuc, env, const P *a, const P *b)`
// — kutulama ve alan adi aramasi yok. Codegen: codegen_struct_sort.
extern "C++" {
template <size_t N> struct SeqBlok { uint64_t b[N]; };

template <class T, class Adres>
static void seq_ham_sirala(T *v, size_t n, void *ham, void *env, Adres adres) {
  auto *f = (void (*)(VMValue *, void *, const void *, const void *))ham;
  seq_birlestir(v, v + n, n, [=](const T &x, const T &y) {
    VMValue r = VM_VOID();
    f(&r, env, adres(x), adres(y));
    return seq_sonuc_once(r);
  });
}
template <size_t N>
static void seq_blok_sirala(void *k, size_t n, void *ham, void *env) {
  seq_ham_sirala((SeqBlok<N> *)k, n, ham, env,
                 [](const SeqBlok<N> &x) { return (const void *)&x; });
}
}  // extern "C++"

VMValue aot_sort_struct_ptr(VMValue *dizi, VMValue *fnp, void *ham, const char *tur) {
  const VMValue d = *dizi;
  ObjStructArray *sa = IS_STRUCT_ARRAY(d) ? AS_STRUCT_ARRAY(d) : nullptr;
  if (!sa || !sa->type_name || strcmp(sa->type_name, tur) != 0 || !seq_fn_mi(*fnp) ||
      kap_paylasimli((Obj *)sa))
    return aot_sort_ptr(dizi, fnp);
  const char *yer = aot_hata_yeri;
  aot_hata_yeri = nullptr;
  const long long n = sa->count;
  if (n < 2) return d;
  // Adli islev: ortam yok.
  void *env = AS_OBJ(*fnp)->type == OBJ_CLOSURE ? AS_CLOSURE(*fnp)->env : nullptr;
  const size_t esz = sarr_esz(sa), bayt = esz * (size_t)n;
  // Kucuk eleman dogrudan tasinir; buyukte adresler siralanir.
  const bool blok = esz == 8 || esz == 16 || esz == 24 || esz == 32;
  char *k = (char *)malloc(blok ? bayt * 2 : bayt * 2 + sizeof(char *) * (size_t)n * 2);
  if (!k) { dizi_bellek_hatasi(); return d; }
  memcpy(k, sarr_elem_at(sa, 0), bayt);
  const char *sonuc = k;
  switch (blok ? esz : 0) {
  case 8: seq_blok_sirala<1>(k, (size_t)n, ham, env); break;
  case 16: seq_blok_sirala<2>(k, (size_t)n, ham, env); break;
  case 24: seq_blok_sirala<3>(k, (size_t)n, ham, env); break;
  case 32: seq_blok_sirala<4>(k, (size_t)n, ham, env); break;
  default: {
    // Sira: adresler (hizali), kopya, sirali kopya.
    const char **adr = (const char **)k;
    char *kopya = k + sizeof(char *) * (size_t)n * 2, *hed = kopya + bayt;
    memcpy(kopya, sarr_elem_at(sa, 0), bayt);
    for (long long i = 0; i < n; i++) adr[i] = kopya + esz * (size_t)i;
    seq_ham_sirala(adr, (size_t)n, ham, env, [](const char *x) { return (const void *)x; });
    for (long long i = 0; i < n; i++) memcpy(hed + esz * (size_t)i, adr[i], esz);
    sonuc = hed;
  }
  }
  if (sa->count != n) {
    free(k);
    return seq_hata(yer, "Calisma Zamani Hatasi: sort karsilastiricisi diziyi degistirdi",
                    "Runtime Error: the sort comparator modified the array");
  }
  memcpy(sarr_elem_at(sa, 0), sonuc, bayt);
  free(k);
  return d;
}

// map/filter/reduce ortak giris denetimi.
static bool seq_giris(const char *yer, VMValue d, VMValue fn, const char *ad, int argc) {
  const bool dizi = seq_uzunluk(d) >= 0;
  if (dizi && seq_fn_mi(fn)) return seq_arite(yer, fn, argc, ad);
  char b[192];
  snprintf(b, sizeof b,
           dizi ? tulpar::i18n::tr_en("Calisma Zamani Hatasi: %s() ikinci argumani bir fonksiyon olmali",
                                      "Runtime Error: %s() second argument must be a function")
                : tulpar::i18n::tr_en("Calisma Zamani Hatasi: %s() bir dizi bekler",
                                      "Runtime Error: %s() expects an array"),
           ad);
  seq_hata(yer, b, b);
  return false;
}

VMValue aot_map_ptr(VMValue *dizi, VMValue *fnp) {
  const char *yer = aot_hata_yeri;
  aot_hata_yeri = nullptr;
  const VMValue d = *dizi, fn = *fnp;
  if (!seq_giris(yer, d, fn, "map", 1)) return VM_VOID();
  VMValue out = VM_OBJ((Obj *)vm_allocate_array_aot_wrapper(nullptr));
  const SeqHedef h(fn, 1);
  for (long long i = 0; i < seq_uzunluk(d); i++) {
    seq_ekle(&out, h.cagir1(seq_al(d, i)));
  }
  return out;
}

VMValue aot_filter_ptr(VMValue *dizi, VMValue *fnp) {
  const char *yer = aot_hata_yeri;
  aot_hata_yeri = nullptr;
  const VMValue d = *dizi, fn = *fnp;
  if (!seq_giris(yer, d, fn, "filter", 1)) return VM_VOID();
  const SeqHedef h(fn, 1);
  if (IS_STRUCT_ARRAY(d)) {  // sonuc da ayni yerlesimde struct dizisi
    ObjStructArray *sa = AS_STRUCT_ARRAY(d);
    VMValue out = sa->elem_size > 0
                      ? aot_sarr_new_layout(sa->type_name, sa->field_count, sa->field_names,
                                            sa->field_types, sa->elem_size)
                      : aot_sarr_new(sa->type_name, sa->field_count, sa->field_names, sa->field_types);
    for (long long i = 0; i < sa->count; i++)
      if (seq_dogru(h.cagir1(seq_al(d, i))) && i < sa->count)
        aot_sarr_push_ptr(&out, (const int64_t *)sarr_elem_at(sa, i));
    return out;
  }
  VMValue out = VM_OBJ((Obj *)vm_allocate_array_aot_wrapper(nullptr));
  for (long long i = 0; i < seq_uzunluk(d); i++) {
    VMValue x = seq_al(d, i);
    if (seq_dogru(h.cagir1(x))) seq_ekle(&out, x);
  }
  return out;
}

VMValue aot_reduce_ptr(VMValue *dizi, VMValue *fnp, VMValue *ilk) {
  const char *yer = aot_hata_yeri;
  aot_hata_yeri = nullptr;
  const VMValue d = *dizi, fn = *fnp;
  if (!seq_giris(yer, d, fn, "reduce", 2)) return VM_VOID();
  const SeqHedef h(fn, 2);
  VMValue birikim = *ilk;
  for (long long i = 0; i < seq_uzunluk(d); i++) birikim = h.cagir2(birikim, seq_al(d, i));
  return birikim;
}

// map/filter/reduce'nin SATIR ICI dongusu (llvm_backend.cpp codegen_seq_lambda):
// girdi kutusuz int32/double depodayken eleman basina is derlenmis kodda; deposu
// degisen/tasan/kutulu her durum asagidakilere duser. `i`den sonrasi ayni sirayla
// burada biter, yani geri cagri her eleman icin yine tam bir kez kosar.
void aot_seq_ekle_ptr(VMValue *out, VMValue *v, int64_t n) {
  seq_ekle(out, *v);
  ObjArray *a = AS_ARRAY(*out);  // map: boy belli, ikiye katlayarak buyume
  if (n <= a->capacity || n > INT32_MAX || !a->idata || a->obj.arena_allocated ||
      (a->elem_bits != 32 && a->elem_bits != ARR_ELEM_F64))
    return;
  if (void *y = realloc(a->idata, arr_unboxed_esz(a) * (size_t)n)) {
    a->idata = (long long *)y;
    a->capacity = (int)n;
  }
}
void aot_map_devam_ptr(VMValue *out, VMValue *d, VMValue *fn, int64_t i) {
  const SeqHedef h(*fn, 1);
  for (; i < seq_uzunluk(*d); i++) seq_ekle(out, h.cagir1(seq_al(*d, i)));
}
void aot_filter_devam_ptr(VMValue *out, VMValue *d, VMValue *fn, int64_t i) {
  const SeqHedef h(*fn, 1);
  for (; i < seq_uzunluk(*d); i++) {
    VMValue x = seq_al(*d, i);
    if (seq_dogru(h.cagir1(x))) seq_ekle(out, x);
  }
}
void aot_reduce_devam_ptr(VMValue *birikim, VMValue *d, VMValue *fn, int64_t i) {
  const SeqHedef h(*fn, 2);
  for (; i < seq_uzunluk(*d); i++) *birikim = h.cagir2(*birikim, seq_al(*d, i));
}

// HAM MATRIS DONGUSU'nun sinavi (llvm_backend.cpp ham_dongu_uret): [lo, hi)
// araligindaki okumalar `eb` deposunda ve sinirda mi? Evet: bicim 0 `d[k]` ve
// 1 `d[s][k]` icin eleman deposu, 2 `d[k][s]` icin satir tablosu; hayir: null
// (dongunun eski kopyasi kosar).
static inline const ObjArray *ham_satir(const VMValue &v, int eb) {
  if (!IS_OBJ(v) || !AS_OBJ(v) || !IS_ARRAY(v)) return nullptr;
  const ObjArray *a = AS_ARRAY(v);
  return yayin_oku(&a->idata) && a->elem_bits == eb ? a : nullptr;
}
// Uzunluk tampondan ONCE okunur ("PAYLASILAN KAPLAR"); depo o arada kutuluya
// gecmisse null.
static inline const void *ham_depo(const ObjArray *a, int64_t hi, bool bozuk) {
  return a && (hi <= yayin_oku(&a->count) || bozuk) ? yayin_oku(&a->idata) : nullptr;
}
const void *aot_ham_sina(const VMValue *d, int64_t lo, int64_t hi, int64_t s, int32_t bicim, int32_t eb) {
  static const bool bozuk = getenv("TULPAR_HAM_MATRIS_SINAMA") != nullptr;  // pozitif kontrol
  if (lo < 0 && !bozuk) return nullptr;
  if (bicim == 0) {
    return ham_depo(ham_satir(deger_oku(d), eb), hi, bozuk);
  }
  const VMValue dv = deger_oku(d);
  if (!IS_OBJ(dv) || !AS_OBJ(dv) || !IS_ARRAY(dv)) return nullptr;
  const ObjArray *m = AS_ARRAY(dv);
  if (yayin_oku(&m->idata)) return nullptr;
  const int mn = yayin_oku(&m->count);
  if (bicim == 1) {
    if (s < 0 || s >= mn) return nullptr;
    return ham_depo(ham_satir(deger_oku(yayin_oku(&m->items_) + s), eb), hi, bozuk);
  }
  return hi <= mn ? yayin_oku(&m->items_) : nullptr;  // satirlar tur basinda sinanir
}

#ifdef __cplusplus
}
#endif

// ============================================================================
// PROFILLEYICI (`tulpar --profile`, 2026-11-26)
//
// Enstrumantasyonlu: derleyici (TULPAR_PROFILE=1) her Tulpar fonksiyon
// GOVDESININ girisine aot_prof_enter(id, tur), her donusune aot_prof_exit
// koyar (llvm_backend.cpp instrument_profile). Iplik basina bir CAGRI AGACI
// tutulur: dugum = (ust, fonksiyon); oz sure, cagri sayisi, oz arena baytı.
// Cikista: fonksiyon basina tablo (oz %, oz/kapsayici ms, cagri, oz arena KB)
// stderr'e; TULPAR_PROFILE_OUT=<dosya> ise flamegraph/speedscope "folded"
// bicimi (`ana;f;g <oz mikrosaniye>`).
//
// Dogruluk kurallari:
//  * Kapsayici sure ozyinelemede iki kez sayilmaz: yalniz yigindaki EN DIS
//    cerceve ekler.
//  * Dagitici + kendi uzmanlasmasi (`t_f.f` -> `f$i`, tur 1 -> 2) TEK cagri.
//  * throw longjmp ile cikis kancalarini atlar: aot_try_push profil
//    derinligini saklar, aot_throw hedef derinlige kadar cerceveleri kapatir.
//  * exit() (test_summary) acik cerceveleri raporda simdiki zamanla kapatir.
//  * Iplikler: her iplik kendi agaci; rapor hepsini birlestirir (iplik
//    bitince agac korunur).
//  * Async govdeler enstrumante EDILMEZ (askiya alinan coroutine yigini
//    bozardi); await beklemesi cagiranin kapsayici suresinde gorunur.
// Kapaliyken (enstrumantasyon yokken) maliyet: aot_try_push'ta bir dallanma.
// ============================================================================
#include <chrono>
namespace {
struct ProfNode {
  int fn;
  int parent;
  uint64_t calls = 0, self_ns = 0, self_bytes = 0;
  std::vector<std::pair<int, int>> kids;  // (fn, node)
};
struct ProfFrame {
  int node;
  int fn;
  int kind;
  int merged;          // dagitici icine katlanan uzmanlasma sayisi
  uint64_t t0, child_ns, b0, child_bytes;
  bool outermost;      // bu fn'in yigindaki en dis cercevesi mi
};
struct ProfThread {
  std::vector<ProfNode> nodes;
  std::vector<ProfFrame> stack;
  std::vector<int> active;    // fn -> yigindaki cerceve sayisi
  std::vector<uint64_t> incl; // fn -> kapsayici ns (en dis cerceveler)
};
std::atomic<int> g_prof_on{0};
const char *const *g_prof_names = nullptr;
int g_prof_count = 0;
std::mutex g_prof_mu;
std::vector<ProfThread *> g_prof_threads;
thread_local ProfThread *t_prof = nullptr;
uint64_t g_prof_overhead_ns = 0;

inline uint64_t prof_now() {
  return (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(
             std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline uint64_t prof_bytes() {
  return g_aot_string_arena ? (uint64_t)g_aot_string_arena->total_allocated : 0;
}
ProfThread *prof_thread() {
  if (!t_prof) {
    t_prof = new ProfThread();
    t_prof->nodes.push_back(ProfNode{-1, -1});  // kok
    t_prof->active.assign((size_t)g_prof_count + 1, 0);
    t_prof->incl.assign((size_t)g_prof_count + 1, 0);
    std::lock_guard<std::mutex> g(g_prof_mu);
    g_prof_threads.push_back(t_prof);
  }
  return t_prof;
}
void prof_close_top(ProfThread *pt, uint64_t now) {
  ProfFrame f = pt->stack.back();
  pt->stack.pop_back();
  uint64_t total = now > f.t0 ? now - f.t0 : 0;
  uint64_t bytes = prof_bytes();
  uint64_t tb = bytes > f.b0 ? bytes - f.b0 : 0;
  ProfNode &n = pt->nodes[(size_t)f.node];
  n.self_ns += total > f.child_ns ? total - f.child_ns : 0;
  n.self_bytes += tb > f.child_bytes ? tb - f.child_bytes : 0;
  if (f.fn >= 0 && f.fn <= g_prof_count) {
    pt->active[(size_t)f.fn]--;
    if (f.outermost) pt->incl[(size_t)f.fn] += total;
  }
  if (!pt->stack.empty()) {
    pt->stack.back().child_ns += total;
    pt->stack.back().child_bytes += tb;
  }
}
void prof_report();
}  // namespace

extern "C" void aot_prof_init(const char *const *names, int count) {
  if (g_prof_on.load(std::memory_order_relaxed)) return;
  g_prof_names = names;
  g_prof_count = count;
  // Olcum gideri: bos enter/exit ciftinin maliyeti (raporda bildirilir).
  uint64_t a = prof_now();
  for (int i = 0; i < 2000; i++) { (void)prof_now(); (void)prof_now(); }
  g_prof_overhead_ns = (prof_now() - a) / 2000;
  g_prof_on.store(1, std::memory_order_relaxed);
  atexit(prof_report);
}

extern "C" void aot_prof_enter(int fn, int kind) {
  if (!g_prof_on.load(std::memory_order_relaxed)) return;
  ProfThread *pt = prof_thread();
  if (!pt->stack.empty()) {
    ProfFrame &top = pt->stack.back();
    // Dagiticinin (tur 1) kendi uzmanlasmasina (tur 2) gecisi: ayni cagri.
    if (kind == 2 && top.kind == 1 && top.fn == fn && top.merged == 0 && top.child_ns == 0) {
      top.merged++;
      return;
    }
  }
  int parent = pt->stack.empty() ? 0 : pt->stack.back().node;
  int node = -1;
  for (auto &k : pt->nodes[(size_t)parent].kids)
    if (k.first == fn) { node = k.second; break; }
  if (node < 0) {
    node = (int)pt->nodes.size();
    pt->nodes.push_back(ProfNode{fn, parent});
    pt->nodes[(size_t)parent].kids.push_back({fn, node});
  }
  pt->nodes[(size_t)node].calls++;
  bool outer = true;
  if (fn >= 0 && fn <= g_prof_count) outer = pt->active[(size_t)fn]++ == 0;
  pt->stack.push_back(ProfFrame{node, fn, kind, 0, prof_now(), 0, prof_bytes(), 0, outer});
}

extern "C" void aot_prof_exit(int fn, int kind) {
  (void)kind;
  if (!g_prof_on.load(std::memory_order_relaxed) || !t_prof) return;
  ProfThread *pt = t_prof;
  if (pt->stack.empty()) return;
  ProfFrame &top = pt->stack.back();
  if (top.fn == fn && top.merged > 0 && kind == 2) { top.merged--; return; }
  // Eslesmeyen cikis (olmamali): yigini o fonksiyona kadar kapat; yoksa yok say.
  size_t k = pt->stack.size();
  while (k > 0 && pt->stack[k - 1].fn != fn) k--;
  if (k == 0) return;
  uint64_t now = prof_now();
  while (pt->stack.size() >= k) prof_close_top(pt, now);
}

// aot_try_push / aot_throw icin: throw'un atlayacagi cerceveleri kapat.
static int aot_prof_depth(void) {
  return (g_prof_on.load(std::memory_order_relaxed) && t_prof) ? (int)t_prof->stack.size() : 0;
}
static void aot_prof_unwind_to(int depth) {
  if (!g_prof_on.load(std::memory_order_relaxed) || !t_prof) return;
  uint64_t now = prof_now();
  while ((int)t_prof->stack.size() > depth) prof_close_top(t_prof, now);
}

namespace {
void prof_folded(FILE *out, const ProfThread *pt, int node, std::string &path) {
  const ProfNode &n = pt->nodes[(size_t)node];
  size_t keep = path.size();
  if (node != 0) {
    if (!path.empty()) path += ';';
    path += (n.fn >= 0 && n.fn < g_prof_count) ? g_prof_names[n.fn] : "?";
    uint64_t us = n.self_ns / 1000;
    if (us > 0) fprintf(out, "%s %llu\n", path.c_str(), (unsigned long long)us);
  }
  for (const auto &k : n.kids) prof_folded(out, pt, k.second, path);
  path.resize(keep);
}

void prof_report() {
  if (!g_prof_on.load()) return;
  g_prof_on.store(0);
  std::lock_guard<std::mutex> g(g_prof_mu);
  uint64_t now = prof_now();
  // exit() ile acik kalan cerceveler (yalniz cagiran iplikte guvenli).
  if (t_prof) while (!t_prof->stack.empty()) prof_close_top(t_prof, now);
  struct Row { uint64_t calls = 0, self_ns = 0, incl_ns = 0, bytes = 0; };
  std::vector<Row> rows((size_t)g_prof_count + 1);
  uint64_t total_self = 0;
  for (const ProfThread *pt : g_prof_threads) {
    for (const auto &n : pt->nodes) {
      if (n.fn < 0 || n.fn > g_prof_count) continue;
      rows[(size_t)n.fn].calls += n.calls;
      rows[(size_t)n.fn].self_ns += n.self_ns;
      rows[(size_t)n.fn].bytes += n.self_bytes;
      total_self += n.self_ns;
    }
    for (int i = 0; i <= g_prof_count; i++) rows[(size_t)i].incl_ns += pt->incl[(size_t)i];
  }
  std::vector<int> order;
  for (int i = 0; i < g_prof_count; i++) if (rows[(size_t)i].calls) order.push_back(i);
  std::sort(order.begin(), order.end(),
            [&](int a, int b) { return rows[(size_t)a].self_ns > rows[(size_t)b].self_ns; });
  fprintf(stderr,
          "\n=== tulpar profil — %zu fonksiyon, %zu iplik, toplam oz %.3f ms ===\n"
          "   oz %%     oz ms   kapsayici ms      cagri   oz arena KB  fonksiyon\n",
          order.size(), g_prof_threads.size(), total_self / 1e6);
  const char *lim = getenv("TULPAR_PROFILE_TOP");
  size_t top = lim ? (size_t)atoi(lim) : 30;
  for (size_t i = 0; i < order.size() && i < top; i++) {
    const Row &r = rows[(size_t)order[i]];
    fprintf(stderr, "%6.1f %9.3f %14.3f %10llu %13.1f  %s\n",
            total_self ? 100.0 * (double)r.self_ns / (double)total_self : 0.0, r.self_ns / 1e6,
            r.incl_ns / 1e6, (unsigned long long)r.calls, r.bytes / 1024.0,
            g_prof_names[order[i]]);
  }
  if (order.size() > top)
    fprintf(stderr, "  ... %zu fonksiyon daha (TULPAR_PROFILE_TOP=<n>)\n", order.size() - top);
  fprintf(stderr,
          "  olcum gideri ~%llu ns/cagri (iki saat okumasi; kisa fonksiyonlarda oz sureyi "
          "sisirir) / ~%llu ns per call\n",
          (unsigned long long)g_prof_overhead_ns, (unsigned long long)g_prof_overhead_ns);
  if (const char *path = getenv("TULPAR_PROFILE_OUT")) {
    if (FILE *f = fopen(path, "w")) {
      for (const ProfThread *pt : g_prof_threads) {
        std::string p;
        prof_folded(f, pt, 0, p);
      }
      fclose(f);
      fprintf(stderr, "  folded yigin: %s (flamegraph.pl / speedscope)\n", path);
    } else {
      fprintf(stderr, "  folded yigin yazilamadi: %s\n", path);
    }
  }
}
}  // namespace
