#ifndef VM_H
#define VM_H

// Note: interpreter.h removed to avoid winsock conflicts
// Forward declare what we need
#include "bytecode.hpp"

// ============================================================================
// TULPAR VIRTUAL MACHINE - FAZ 3 OPTİMİZASYON
// Stack-based bytecode interpreter with Arena Allocator
// ============================================================================

#define VM_STACK_MAX 16384
#define VM_FRAMES_MAX 4096
#define VM_GLOBALS_MAX 1024

// ============================================================================
// ARENA ALLOCATOR - Fast bump allocation for VM objects
// ============================================================================

#define ARENA_DEFAULT_SIZE (1024 * 1024) // 1MB default arena
#define ARENA_ALIGNMENT 8

typedef struct ArenaBlock {
  char *base;
  char *current;
  size_t capacity;
  struct ArenaBlock *next; // For overflow blocks
} ArenaBlock;

typedef struct {
  ArenaBlock *current_block;
  ArenaBlock *first_block;
  size_t total_allocated;
} Arena;

// Arena functions (implemented in vm.c)
Arena *arena_create(size_t initial_size);
void arena_destroy(Arena *arena);
void *arena_alloc(Arena *arena, size_t size);
void arena_reset(Arena *arena); // Reset without freeing

// ============================================================================
// DEBUG/RELEASE MODE
// ============================================================================

#ifdef TULPAR_DEBUG
#define VM_BOUNDS_CHECK(cond, msg)                                             \
  do {                                                                         \
    if (!(cond)) {                                                             \
      fprintf(stderr, "VM Error: %s\n", msg);                                  \
      abort();                                                                 \
    }                                                                          \
  } while (0)
#define VM_ASSERT(cond)                                                        \
  do {                                                                         \
    if (!(cond)) {                                                             \
      fprintf(stderr, "VM Assert failed: %s:%d\n", __FILE__, __LINE__);        \
      abort();                                                                 \
    }                                                                          \
  } while (0)
#else
#define VM_BOUNDS_CHECK(cond, msg) ((void)0)
#define VM_ASSERT(cond) ((void)0)
#endif

// ============================================================================
// FAST PATH TYPE CHECKING - Combined type tags for quick dispatch
// ============================================================================

// Combine two types into single value for switch
#define TYPE_PAIR(a, b) (((uint8_t)(a).type << 4) | (uint8_t)(b).type)

// Common type pairs (for fast path in arithmetic)
#define TYPE_INT_INT ((VM_VAL_INT << 4) | VM_VAL_INT)         // 0x00
#define TYPE_INT_FLOAT ((VM_VAL_INT << 4) | VM_VAL_FLOAT)     // 0x01
#define TYPE_FLOAT_INT ((VM_VAL_FLOAT << 4) | VM_VAL_INT)     // 0x10
#define TYPE_FLOAT_FLOAT ((VM_VAL_FLOAT << 4) | VM_VAL_FLOAT) // 0x11

// Branch prediction hints
#ifdef __GNUC__
#define LIKELY(x) __builtin_expect(!!(x), 1)
#define UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define LIKELY(x) (x)
#define UNLIKELY(x) (x)
#endif

// ============================================================================
// VM VALUE - Lightweight, stack-allocated values
// ============================================================================

typedef enum {
  VM_VAL_INT,
  VM_VAL_FLOAT,
  VM_VAL_BOOL,
  VM_VAL_VOID,
  VM_VAL_OBJ // Heap-allocated (strings, arrays, objects)
} VMValueType;

// Object types for heap allocation
// OBJ_STRUCT_ARRAY SONA eklendi (P1.1, 2026-09-21): bu sayilar codegen'in
// urettigi IR'de sabit olarak duruyor (`1 /* OBJ_ARRAY */` karsilastirmalari)
// ve onceden derlenmis wasm/android arsivlerine siziyor — ortadan eklemek
// eski arsivlerle sessiz uyusmazlik demek.
//
// Alttaki tur uint8_t (2026-10-02): `Obj::type` tek bayt — bkz. asagidaki Obj.
typedef enum : uint8_t { OBJ_STRING, OBJ_ARRAY, OBJ_OBJECT, OBJ_FUNCTION, OBJ_STRUCT, OBJ_CLOSURE, OBJ_PROMISE, OBJ_STRUCT_ARRAY, OBJ_DILIM } ObjType;

// Base object header - ARC enabled
//
// 8 BAYT, HER HEDEFTE (2026-10-02; eskiden 64-bit'te 32, wasm32'de 20).
// Eski duzen `ObjType type` (4) + dolgu (4) + `Obj *next` (8) + uc kucuk alan
// ve dolgulari idi. `next` silinmis VM'in nesne listesiydi: AOT'ta yalniz
// `nullptr` yaziliyordu, okuyan tek yer vm.cpp'deki olu VM'di (vm_create
// hicbir yerde cagrilmiyor). Tur tek bayt, uc bayt alan yan yana: dolgu yok.
// benchmarks/fair parse'in 5M canli split parcasinda parca basina 16 bayt
// (ObjString 48 -> 24 ve 8'e yuvarlama) — olcum vm.hpp ObjString notunda.
//
// ⚠ Boy codegen'e gomulu: ObjArray/ObjStructArray tipleri basligi
// `{ i8 type, [7 x i8] }` diye modelliyor ve tur sinavlari i8 yukluyor.
// Sayilar src/vm/obj_layout.h'de TEK KAYNAK; runtime_bindings.cpp
// static_assert'leri iki tarafin ayni sayiyi gordugunu kilitler.
typedef struct Obj {
  ObjType type;            // @0 (1 bayt; codegen i8 yukler)
  uint8_t arena_allocated; // @1  1 if allocated from arena, 0 if malloc
  uint8_t is_moved;        // @2  Move semantics: 1 if ownership transferred
                           //     OBJ_OBJECT'te NESNE_KALIPLI isareti (asagida
                           //     NesneKalip); codegen okur, HER kurucu yazmali
  // @3  KUTULU STRUCT'IN TIP ETIKETI (2026-10-02; eskiden kullanilmayan
  //      dolgu). Yalniz OBJ_OBJECT okur: 0 = duz json nesnesi, 1..255 =
  //      aot_struct_tag_name() tablosundaki struct adi. Kutulu struct
  //      (`[p]`, str alanli struct) boylece `P { x: 1 }` yazilir —
  //      basliga 0 bayt. ObjObject KURAN her yer bunu SIFIRLAMALI (arena
  //      bellegi geri sarmadan sonra sifir degil); kopyalayan tasir.
  uint8_t struct_tag;
  int32_t ref_count;       // @4  ARC reference count
} Obj;

// String object
//
// 2026-10-01: `int capacity` alani KALDIRILDI. Hicbir yer okumuyordu (dizgiler
// degismez; silinmis VM'in yerinde ekleme yolundan kalmaydi) ama her dizgi
// 8 bayt tasiyordu: 64-bit'te 56 -> 48, wasm32'de 36 -> 32. benchmarks/fair
// parse'in 5M canli parcasinda 412 -> 374 MB. `hash` dolgu boslugunu
// dolduruyor. Boy codegen'e de gomulu (AOTFnRef / call() satir ici yolu:
// runtime_bindings.cpp static_assert'leri, split_toplu.sh beklenen boy).
//
// 2026-10-02: Obj basligi 32 -> 8 bayt (yukarida) — ObjString 64-bit'te
// 48 -> 24, wasm32'de 32 -> 20.
//
// 2026-10-02 (ikinci adim): KARAKTERLER NESNENIN ICINDE — `chars` artik
// isaretci degil, basligin hemen arkasindaki esnek dizi. Her ayirma yolu
// zaten tek blokta `[baslik][karakterler][NUL]` kuruyordu; isaretci yalniz
// 8 bayt ve her okumada bir bagimli yukleme ekliyordu. Baslik 24 -> 16 bayt
// (her hedefte; wasm32'de de 16). `s->chars` okuyan kod degismedi (dizi
// isaretciye donusur); ATAYAN kod derlenmez — dis bir tampona isaret eden
// dizgi artik yok, karakterler her zaman `sizeof(ObjString)` ofsetinde.
// Bir dizgiyi KOPYALAMAK icin `*a = *b` kullanmayin (yalniz baslik kopyalanir).
// benchmarks/fair/parse'in 5M canli parcasi: parca basina 32 -> 24 B.
// ⚠ Motor (tulpar-engine) koprusu bu basligi derleme zamaninda okuyor: eski
// duzenle derlenmis bir motor arsivi `chars`i isaretci sanir — yeniden kur.
typedef struct {
  Obj obj;
  int length;
  uint32_t hash;
  char chars[]; // @16; sizeof(ObjString) == 16 (esnek dizi: GNU/Clang uzantisi)
} ObjString;

// Function object
typedef struct ObjFunction {
  Obj obj;
  int arity;
  int upvalue_count;
  Chunk chunk;
  ObjString *name;
  int call_count; // Profiling counter
} ObjFunction;

// Closure Object
typedef struct {
  Obj obj;
  void *func_ptr;
  struct ObjArray *env;
  int arity;
} ObjClosure;

// VM Value - 16 bytes, stack allocated
typedef struct {
  VMValueType type;
  union {
    long long int_val;
    double float_val;
    int bool_val;
    Obj *obj;
  } as;
} VMValue;

// 16 baytin tamami TEK komutla (x86 movups, arm64 ldr/str q): baska bir thread
// ayni yuvaya yazarken etiket ile yuk karismaz. Hizali adreste x86'da (AVX'li
// islemci) ve arm64 LSE2'de donanim bunu atomik yapar.
typedef uint64_t VMDeger16 __attribute__((vector_size(16), aligned(8), may_alias));
static inline VMValue deger_oku(const VMValue *p) {
  const VMDeger16 x = *(const volatile VMDeger16 *)p;
  VMValue v;
  v.type = (VMValueType)(uint32_t)x[0];
  v.as.int_val = (long long)x[1];
  return v;
}
static inline void deger_yaz(VMValue *p, VMValue v) {
  __atomic_thread_fence(__ATOMIC_RELEASE);  // gosterilen nesne once gorunsun
  const VMDeger16 x = {(uint64_t)(uint32_t)v.type, (uint64_t)v.as.int_val};
  *(volatile VMDeger16 *)p = x;
}

static inline VMValue vm_make_int(long long v) {
  VMValue value;
  value.type = VM_VAL_INT;
  value.as.int_val = v;
  return value;
}

static inline VMValue vm_make_float(double v) {
  VMValue value;
  value.type = VM_VAL_FLOAT;
  value.as.float_val = v;
  return value;
}

static inline VMValue vm_make_bool(int v) {
  // Zero the whole `as` slot first — `as.bool_val = v` only writes one
  // byte and leaves the remaining 7 bytes uninitialised. After SysV ABI
  // splits VMValue into {i64, i64} for return, those uninitialised bytes
  // become part of the returned `as` field and `is_truthy` (which tests
  // `as != 0`) reports stale garbage as "truthy" even for VM_BOOL(0).
  VMValue value;
  value.type = VM_VAL_BOOL;
  value.as.int_val = 0;
  value.as.bool_val = v ? 1 : 0;
  return value;
}

static inline VMValue vm_make_void() {
  VMValue value;
  value.type = VM_VAL_VOID;
  value.as.int_val = 0;
  return value;
}

static inline VMValue vm_make_obj(void *v) {
  VMValue value;
  value.type = VM_VAL_OBJ;
  value.as.obj = (Obj *)v;
  return value;
}

// Value creation macros
#define VM_INT(v) vm_make_int((v))
#define VM_FLOAT(v) vm_make_float((v))
#define VM_BOOL(v) vm_make_bool((v))
#define VM_VOID() vm_make_void()
#define VM_OBJ(v) vm_make_obj((v))

// Value accessors
#define AS_INT(v) ((v).as.int_val)
#define AS_FLOAT(v) ((v).as.float_val)
#define AS_BOOL(v) ((v).as.bool_val)
#define AS_OBJ(v) ((v).as.obj)
#define AS_STRING(v) ((ObjString *)AS_OBJ(v))

// Type checks
#define IS_INT(v) ((v).type == VM_VAL_INT)
#define IS_FLOAT(v) ((v).type == VM_VAL_FLOAT)
#define IS_BOOL(v) ((v).type == VM_VAL_BOOL)
#define IS_VOID(v) ((v).type == VM_VAL_VOID)
#define IS_OBJ(v) ((v).type == VM_VAL_OBJ)
#define IS_STRING(v) (IS_OBJ(v) && AS_OBJ(v)->type == OBJ_STRING)
#define IS_FUNCTION(v) (IS_OBJ(v) && AS_OBJ(v)->type == OBJ_FUNCTION)
#define IS_NUMBER(v) (IS_INT(v) || IS_FLOAT(v))

#define AS_FUNCTION(v) ((ObjFunction *)AS_OBJ(v))
#define IS_ARRAY(v) (IS_OBJ(v) && AS_OBJ(v)->type == OBJ_ARRAY)
#define IS_OBJECT(v) (IS_OBJ(v) && AS_OBJ(v)->type == OBJ_OBJECT)
#define IS_CLOSURE(v) (IS_OBJ(v) && AS_OBJ(v)->type == OBJ_CLOSURE)
#define AS_CLOSURE(v) ((ObjClosure *)AS_OBJ(v))
#define IS_PROMISE(v) (IS_OBJ(v) && AS_OBJ(v)->type == OBJ_PROMISE)
#define AS_PROMISE(v) ((ObjPromise *)AS_OBJ(v))
#define AS_ARRAY(v) ((ObjArray *)AS_OBJ(v))
#define AS_OBJECT(v) ((ObjObject *)AS_OBJ(v))

// Array Object (Requires VMValue)
// KUTULANMAMIS SAYISAL DEPOLAMA (2026-09-03).
//
// Bir dizi ya KUTULU (`items`, eleman basina 16 bayt VMValue) ya da
// KUTULANMAMIS (`idata`, eleman basina 8 bayt ham int64) tutulur — ikisi
// ayni anda dolu olmaz. `items == NULL` ise dizi kutulanmamistir.
//
// Niye: elek kiyaslamasinda oran veri buyudukce buyuyordu (2.4x -> 2.8x ->
// 5.1x), yani darbogaz bellek bant genisligiydi. 20M elemanda Tulpar'in
// dizisi 305 MB, C'ninki 80 MB. Rakiplerin hepsi ham sayisal dizi kullaniyor
// (vec![0i32], []int32, Int32Array); biz eleman basina bir de tur etiketi
// tasiyorduk.
//
// GUVENLIK: `items` alani bilerek `items_` diye adlandirildi. Ona dogrudan
// dokunan her yer DERLENMEZ; erisim `arr_items()` uzerinden yapilmali, o da
// gerekiyorsa diziyi once kutuya cevirir (`arr_debox`). Boylece bir yeri
// atlamak sessiz bir bozulma degil, derleme hatasi olur.
typedef struct ObjArray {
  Obj obj;
  int count;
  int capacity;
  VMValue *items_;   // kutulu depolama (NULL ise kutulanmamis)
  long long *idata;  // kutulanmamis depolama (NULL ise kutulu)
  // `idata`nin ELEMAN GENISLIGI: 32 ya da 64. `idata == NULL` iken anlamsiz.
  //
  // Dilin `int`i 64-bit KALIYOR. Dizi 32-bit baslar ve i32'ye sigmayan bir
  // deger yazilinca 64'e GENISLETILIR (aot_arr_widen) — kutulanmaz. Yani
  // genislik bir DEPOLAMA ayrintisi, tip degil.
  //
  // ARR_ELEM_F64 (2026-10-01): `idata` ham DOUBLE tutar (eleman basina 8
  // bayt, bit deseni `long long` yuvasinda). Bu da yalniz bir depolama
  // ayrintisi: dizinin BUTUN elemanlari float iken gecerli; float OLMAYAN
  // bir deger yazilinca dizi kutuya cevrilir (arr_debox) ve eleman kendi
  // turunu korur — `float[] a; a[0] = 1;` sonrasi a[0] yine int 1 basar.
  // ⚠ "idata dolu = tamsayi" VARSAYIMI ARTIK GECERSIZ: idata okuyan her yer
  // elem_bits'e bakmak ZORUNDA (32 / 64 tamsayi, ARR_ELEM_F64 double).
  int elem_bits;
} ObjArray;

// Kutusuz DOUBLE depo isareti (elem_bits). Negatif: hicbir tamsayi
// genisligiyle karisamaz; codegen ayni sabiti kullanir (llvm_backend.cpp).
#define ARR_ELEM_F64 (-64)

// Kutusuz DIZGI depo isareti (elem_bits, 2026-10-06): `idata` bir
// `ObjString *` tablosu (eleman basina 8 bayt; kutulu depoda 16). Dizinin
// BUTUN elemanlari dizgi iken gecerli; dizgi OLMAYAN bir deger yazilinca
// dizi kutuya cevrilir (arr_debox) — ARR_ELEM_F64 ile ayni sozlesme.
// TAMSAYI DEPO = elem_bits > 0 (32/64); butun kutusuz-ama-tamsayi-degil
// isaretleri NEGATIF. Codegen'in "tamsayi depo mu" sinavi tek karsilastirma
// (`eb > 0`) — yeni bir negatif isaret eklemek o sinavi bozmaz.
// ⚠ idata okuyan her yer bu isareti de gormek ZORUNDA: "else 64-bit" diye
// dusen bir dal isaretciyi tamsayi sanar (sessiz bozulma). Kapi:
// tests/dizgi_dizisi_deposu.test.tpr + tests/split_toplu.sh.
#define ARR_ELEM_STR (-8)

// Kutusuz MANTIK depo isareti (elem_bits, 2026-12-28): `idata` eleman basina
// 1 BAYT (0/1; kutulu depoda 16). Dizinin BUTUN elemanlari bool iken gecerli;
// bool OLMAYAN bir deger yazilinca dizi kutuya cevrilir (ayni sozlesme), yani
// `a[0] = 1` sonrasi a[0] int 1, otekiler bool kalir. Bit basina paketleme
// BILEREK yok: ayri elemanlara yazan iki thread ayni bayta dokunurdu, bugun
// ise farkli elemana yazmak yarissiz. Kapi: tests/bool_dizisi.{test.tpr,sh}.
#define ARR_ELEM_BOOL (-1)

// Diziyi kutulu bicime cevirir. Kutuluysa hicbir sey yapmaz.
extern "C" void arr_debox(ObjArray *a);

// Kutulu eleman dizisi — gerekirse once cevirir. Genel amacli her yol
// bunu kullanir; yalniz sicak yollar `idata`ya dogrudan bakar.
static inline VMValue *arr_items(ObjArray *a) {
  if (a && a->idata) arr_debox(a);
  return a ? a->items_ : nullptr;
}

// KUTUSUZ DEPODAN OKUMA — TEK YER (2026-10-06). `a->idata` dolu olmali.
// Depoyu DEGISTIRMEZ (arr_items gibi kutuya cevirmez), yani yalniz okuyan
// yollar (print/toString, json, join, contains, pop, ...) diziyi 8 bayttan 16
// bayta cikarmaz ve eszamanli okuma saf kalir (FINDINGS T7). Eskiden her yol
// kendi `32 ? i32 : (F64 ? double : i64)` zincirini yaziyordu; "son dal
// 64-bit" varsayimi yeni bir isaretle (ARR_ELEM_STR) isaretciyi tamsayi
// okurdu. Yeni bir depo isareti BURAYA ve arr_debox'a eklenir.
static inline VMValue depodan_oku(const long long *d, int elem_bits, long long i) {
  switch (elem_bits) {
  case 32: return vm_make_int((long long)((const int32_t *)d)[i]);
  case ARR_ELEM_F64: return vm_make_float(((const double *)d)[i]);
  case ARR_ELEM_STR: return vm_make_obj(((Obj *const *)d)[i]);
  case ARR_ELEM_BOOL: return vm_make_bool(((const uint8_t *)d)[i]);
  default: return vm_make_int(d[i]);  // 64
  }
}
static inline VMValue arr_unboxed_get(const ObjArray *a, long long i) {
  return depodan_oku(a->idata, a->elem_bits, i);
}

// Kutulu ya da kutusuz depodan i. eleman, depoyu DEGISTIRMEDEN. Sinir
// denetimi cagiranin isi.
static inline VMValue arr_get(const ObjArray *a, long long i) {
  // `idata` BIR kez okunur: baska bir thread diziyi kutuya cevirebilir.
  const long long *d = __atomic_load_n(&a->idata, __ATOMIC_ACQUIRE);
  return d ? depodan_oku(d, a->elem_bits, i) : deger_oku(&a->items_[i]);
}

// Kutusuz depo eleman boyu: 32-bit tamsayi 4, i64/double 8, dizgi
// isaretcisi sizeof(ObjString *) (64-bit'te 8, wasm32'de 4), bool 1.
static inline size_t arr_unboxed_esz_of(int elem_bits) {
  if (elem_bits == 32) return sizeof(int32_t);
  if (elem_bits == ARR_ELEM_STR) return sizeof(ObjString *);
  if (elem_bits == ARR_ELEM_BOOL) return 1;
  return sizeof(long long);
}
static inline size_t arr_unboxed_esz(const ObjArray *a) { return arr_unboxed_esz_of(a->elem_bits); }

// Object (Map/Dictionary) Object (Requires VMValue)
//
// `index`: anahtar sayisi kObjIndexMin'i (16) gecince YAZMA yollarinda kurulan
// hash indeksi (runtime_bindings.cpp, "json nesnesi hash indeksi"). Okuma
// yollari onu yalniz OKUR — paylasilan json'u eszamanli okuma sozlesmesi
// (FINDINGS T7) korunur. null = indeks yok, dogrusal tarama. Nesneyi alan alan
// kopyalayan kod indeksi PAYLASABILIR; indeks sahibini (`owner`) tasidigi icin
// kopya onu yok sayar ve gerekirse kendi indeksini kurar.
struct ObjIndex;
typedef struct {
  Obj obj;
  int count;
  int capacity;
  ObjString **keys;
  VMValue *values;
  struct ObjIndex *index;
} ObjObject;

// KALIPLI NESNE (2026-12-28): sabit anahtarli `{"x": .., "y": ..}` literali tek
// malloc: baslik + degerler. `values` nesnenin kendi icine, `keys` derleyicinin
// SALT OKUNUR anahtar tablosuna bakar — ikisi de birakilmaz ve tabloya
// yazilmaz. `capacity == count`: ilk yeni anahtar buyume yoluna duser, orasi
// iki tamponu malloc'a kopyalayip isareti kaldirir (nesne siradanlasir).
#define NESNE_KALIPLI 2
typedef struct {
  ObjObject o;
  VMValue d[];
} NesneKalip;
static inline bool nesne_kalipli(const ObjObject *o) {
  return !o->obj.arena_allocated && o->obj.is_moved == NESNE_KALIPLI;
}

// Indeks sahibinin (malloc'lu) indeksini birakir; nesne serbest birakilirken
// keys/values ile birlikte cagrilir. Arena indeksi arena ile gider.
extern "C" void obj_index_release(ObjObject *o);

// KUTULU STRUCT ETIKETI (Obj::struct_tag). Ad -> 1..255 kimligi; tablo
// dolunca 0 (nesne json gibi yazilir — sessiz bozulma degil, eski bicim).
extern "C" uint8_t aot_struct_tag_of(const char *type_name);
extern "C" const char *aot_struct_tag_name(uint8_t tag);

// Promise Object — the value an async function produces and `await` consumes.
// Settled by the event-loop scheduler in runtime/tulpar_async.cpp. `value`
// carries the fulfilment value (state==1) or the rejection payload (state==2).
// `waiters` is an engine-private `Task**` vector of coroutines blocked in
// `await` on this promise; settling the promise moves them to the ready queue.
// Promises are created with arena_allocated=1 so ARC never reclaims them while
// the scheduler still holds raw pointers; the engine owns their lifetime.
typedef struct ObjPromise {
  Obj obj;
  int state; // 0 = pending, 1 = fulfilled, 2 = rejected
  VMValue value;
  void *waiters; // Task** (engine-private)
  int nwaiters;
  int cap_waiters;
  // Bu promise'i ureten gorev (engine-private Task*; async fn / gather /
  // with_timeout bagi). Gorev bitince null. cancel() buradan gorevi bulur.
  void *task;
  // Red kokeni (engine-private AsyncOrigin*): hangi gorev firlatti, hangi
  // promise'in reddini await'te iletti, biri await etti mi. Yalniz red
  // yolunda ayrilir; yakalanmayan hatada await zinciri buradan basilir (K156).
  void *origin;
} ObjPromise;

// Heap-allocated struct (Plan 04 v2 — heap promotion).
//
// Layout matches the stack-alloca path used by typed-struct VAR_DECLs:
// each field is a 64-bit slot, GEP-addressable by index. The compile-time
// struct registry (StructTypeEntry in llvm_backend.cpp) supplies the
// field names; ObjStruct only holds the `type_name` pointer (interned in
// the AOT module) so runtime print/diagnostics can recover the type.
//
// Phase 1 only handles trivially-unboxable structs (every field is int
// or bool — i.e. fits in i64). String/array/nested-struct fields require
// GC descent and are deferred to phase 2; the codegen path bails to the
// boxed json fallback when the struct can't take the typed path.
//
// `fields` is a flexible array member: total allocation is
// `sizeof(ObjStruct) + field_count * sizeof(int64_t)`.
typedef struct {
  Obj obj;
  const char *type_name;   // interned by the AOT module; lifetime ≥ struct
  int field_count;         // mirror of StructTypeEntry::field_count
  int64_t fields[1];       // flexible array — index 0..field_count-1 valid
} ObjStruct;

// TIPLI STRUCT DIZISI (P1.1, 2026-09-21): `Dusman[] d`. Elemanlar ARDISIK ve
// KUTUSUZ — her eleman field_count adet 8 baytlik yuva, ObjStruct/LLVM
// yerlesimiyle ayni bit deseni (int/bool i64, float double). Kutulu dizideki
// struct (VM_OBJECT: string anahtarli, her `d[i].x` bir strcmp aramasi +
// gidis-donuste 11 alanlik ac/paketle) yerine `d[i].x` = isaretci aritmetigi
// + tipli yuk. Motorun oyun betigi bu yuzden dusman verisini 11 paralel
// dizide tutuyordu; bu nesne o zorunlulugu kaldirir.
//
// `field_names` / `field_types` codegen'in modul duzeyi SABIT tablolari
// (print / toJson icin; 0 int, 1 float, 2 bool — aot_struct_unpack_typed ile
// ayni kod). `data` ObjArray::items_ gibi malloc/realloc; nesne basligi
// allocate_object ile (vm_allocate_struct_array).
//
// KUCUK ALANLI struct (K037/K035, 2026-09-29: `f32` / `i32` alan): eleman
// C YERLESIMINDE (hedefin hizalama/dolgu kurali, adim C'nin sizeof'u) —
// `elem_size` > 0 bunu soyler ve `field_types` 2*field_count uzunlukta:
// kodlar (0 int, 1 float, 2 bool, 3 f32, 4 i32, 5 C bool — @repr(C), K036) +
// alan bayt ofsetleri.
// `elem_size` == 0: yukaridaki eski yerlesim (field_count * 8, ofset i*8).
// Eleman okuyan her yer sarr_* yardimcilarindan gecmeli (runtime_bindings).
typedef struct {
  Obj obj;
  const char *type_name;
  const char *const *field_names;
  const int *field_types;
  int field_count;   // eleman basina alan
  int count;         // eleman sayisi
  int capacity;      // eleman cinsinden
  int elem_size;     // bayt; 0 = field_count * 8 (64-bit'te dolgu boslugunda)
  int64_t *data;     // count eleman (bayt adimi: elem_size ya da field_count*8)
} ObjStructArray;
#define IS_STRUCT_ARRAY(v) (IS_OBJ(v) && AS_OBJ(v)->type == OBJ_STRUCT_ARRAY)
#define AS_STRUCT_ARRAY(v) ((ObjStructArray *)AS_OBJ(v))

// SPLIT DILIMLERI (2026-12-26): `array p = split(s, ",")` ve `p` yalniz
// `len(p)` / `toInt(p[i])` / `toFloat(p[i])` / `len(p[i])` / `p[i] == "..."`
// ile okunuyorsa (derleme zamani kaniti: tulpar_dilim_uses) parca dizgileri
// HIC kurulmaz: yalniz bayt ofsetleri tutulur (parca basina 4 bayt; dizgi +
// isaretci 32). Tek arena ayirmasi, `base` kaynak dizginin karakterleri.
//
// AYRI TUR, ObjArray'in yeni bir depo isareti DEGIL: codegen'in satir ici
// okumasi tanimadigi elem_bits'i 64-bit tamsayi sayar. Bu tur oralarda "dizi
// degil" gorunur ve vm_get_element'e duser (parcayi dizgi olarak kurar).
// `count` ObjString::length / ObjArray::count ile ayni yerde (@8).
typedef struct {
  Obj obj;
  int count;
  int dlen;          // ayirici boyu
  const char *base;
  // off[i]: i. parcanin basi; sonu off[i + 1] - dlen (count + 1 eleman).
  uint32_t off[];
} ObjDilim;
#define IS_DILIM(v) (IS_OBJ(v) && AS_OBJ(v)->type == OBJ_DILIM)
#define AS_DILIM(v) ((ObjDilim *)AS_OBJ(v))

#define IS_STRUCT(v) (IS_OBJ(v) && AS_OBJ(v)->type == OBJ_STRUCT)
#define AS_STRUCT(v) ((ObjStruct *)AS_OBJ(v))

// ============================================================================
// CALL FRAME
// ============================================================================

#define VM_MAX_HANDLERS 16
typedef struct {
  // Try block start/end ip not needed if we push offset or use ranges
  // For stack unwinding we need stack depth
  int stack_depth;
  uint8_t *catch_ip;
  VMValue *stack_top; // To restore exact stack pointer
} VMExceptionHandler;

// Minimal call frame - optimized for speed
typedef struct {
  ObjFunction *function; // Function reference (for debugging/GC)
  uint8_t *ip;           // Instruction pointer / return address
  VMValue *slots;        // Local variables base pointer
  // Minimal exception handling (moved from 16 handlers to 4)
  uint8_t *catch_ips[4]; // Up to 4 nested try blocks
  VMValue *catch_stacks[4];
  int handler_count;
} CallFrame; // ~80 bytes - down from 400+ bytes!

// Exception handler stack - separate from hot call path
typedef struct {
  int frame_index; // Which frame this handler belongs to
  int stack_depth;
  uint8_t *catch_ip;
  VMValue *stack_top;
} VMExceptionEntry;

#define VM_MAX_EXCEPTIONS 64

// Forward declaration for inline caching
// Call site inline cache for function calls (MAJOR OPTIMIZATION!)
struct CallSiteCache {
  ObjFunction *cached_function;       // Cached target function
  uint8_t *cached_entry_point;        // Cached bytecode entry point
  uint32_t cache_hit_count;           // Statistics: cache hits
  uint32_t cache_miss_count;          // Statistics: cache misses
};
typedef struct CallSiteCache CallSiteCache;

// ============================================================================
// VIRTUAL MACHINE
// ============================================================================

typedef struct VM {
  // Call stack - minimal frames for speed
  CallFrame frames[VM_FRAMES_MAX];
  int frame_count;

  // Per-frame "where did this module's source live?" — populated when
  // OP_IMPORT pushes a new frame for a freshly-loaded `.tpr` and probed
  // by nested OP_IMPORTs to resolve bundle-local sibling imports
  // (e.g. tulpar_modules/multipkg/multipkg.tpr doing `import "greetings"`
  // finds tulpar_modules/multipkg/greetings.tpr before the cwd-rooted
  // candidates would either miss it or grab a wrong unrelated package).
  // Empty string for the top-level user script (lives in cwd) and for
  // the embedded-libs path. Mirrors `current_import_dir` tracking in
  // src/aot/llvm_backend.cpp's AST_IMPORT handler.
  char import_dirs[VM_FRAMES_MAX][256];

  // Value stack
  VMValue stack[VM_STACK_MAX];
  VMValue *stack_top;

  // Accumulator register - holds return value, reduces stack ops
  VMValue acc;

  // Exception handler stack - separate from hot call path
  VMExceptionEntry exceptions[VM_MAX_EXCEPTIONS];
  int exception_count;

  // Global variables (hash table)
  struct {
    ObjString *key;
    VMValue value;
  } globals[VM_GLOBALS_MAX];
  int global_count;

  // Global variable cache (for inline caching)
  int global_cache[VM_GLOBALS_MAX]; // Maps cache_slot -> global_index
  int global_cache_count;

  // Object allocation tracking (for GC)
  size_t bytes_allocated;
  size_t next_gc;

  // Arena allocator for fast object allocation
  Arena *arena;

  // String interning table
  ObjString **strings;
  int string_count;
  int string_capacity;

  // OPTIMIZATION: Inline caching for function calls
  CallSiteCache call_caches[256]; // Cache for OP_CALL_1_CACHED, etc.
  int call_cache_count;

} VM;

// ============================================================================
// VM RESULT
// ============================================================================

typedef enum { VM_OK, VM_COMPILE_ERROR, VM_RUNTIME_ERROR } VMResult;

// ============================================================================
// VM FUNCTIONS
// ============================================================================

#ifdef __cplusplus
extern "C" {
#endif

// Create and initialize VM
VM *vm_create();

// Free VM and all resources
void vm_free(VM *vm);

// vm_run (bytecode interpreter) removed 2026-06-15 — Tulpar is AOT-only.

// Object allocation
ObjString *vm_alloc_string(VM *vm, const char *chars, int length);
ObjString *vm_take_string(VM *vm, char *chars, int length);
ObjString *vm_copy_string(VM *vm, const char *chars, int length);
ObjString *vm_alloc_string_buffer(VM *vm, int length, int capacity); // New

// Global variables
void vm_define_global(VM *vm, ObjString *name, VMValue value);
VMValue *vm_get_global(VM *vm, ObjString *name);

// Print value (for debugging)
void vm_print_value(VMValue value);

// Runtime error
void vm_runtime_error(VM *vm, const char *format, ...);

// New function creation
ObjFunction *vm_new_function(VM *vm);

// Array functions
ObjArray *vm_allocate_array(VM *vm);
ObjStructArray *vm_allocate_struct_array(VM *vm);  // P1.1
void vm_array_push(VM *vm, ObjArray *array, VMValue value);

// Object functions
ObjObject *vm_allocate_object(VM *vm);

#ifdef __cplusplus
}
#endif

// Stack operations
static inline void vm_push(VM *vm, VMValue value) {
  *vm->stack_top = value;
  vm->stack_top++;
}

static inline VMValue vm_pop(VM *vm) {
  vm->stack_top--;
  return *vm->stack_top;
}

static inline VMValue vm_peek(VM *vm, int distance) {
  return vm->stack_top[-1 - distance];
}

// ============================================================================
// INLINE CACHING (Faz 3)
// ============================================================================

// Inline Cache for property/global access
typedef struct {
  ObjString *cached_key; // Cached property/variable name
  int cached_offset;     // Cached slot offset for fast lookup
  int cache_hits;        // Statistics
  int cache_misses;      // Statistics
} InlineCache;

// Type Feedback for speculative optimization
#define TYPE_FEEDBACK_SAMPLES 4
typedef struct {
  uint8_t observed_types[TYPE_FEEDBACK_SAMPLES]; // Last N observed types
  int sample_count;                              // Number of samples collected
  uint8_t dominant_type;                         // Most common type
} TypeFeedback;

// Maximum inline caches per chunk
#define MAX_INLINE_CACHES 64

#endif // VM_H
