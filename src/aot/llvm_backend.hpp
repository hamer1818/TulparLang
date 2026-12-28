// Tulpar LLVM Backend - Core Interface

#ifndef TULPAR_LLVM_BACKEND_H
#define TULPAR_LLVM_BACKEND_H

#include "../parser/parser.hpp"
#include <llvm-c/Core.h>
#include <llvm-c/DebugInfo.h>
#include <llvm-c/Target.h>
#include <llvm-c/TargetMachine.h>

// Known type enumeration for type inference
typedef enum {
  INFERRED_UNKNOWN = 0, // Runtime type, use VMValue
  INFERRED_INT,         // Known int64
  INFERRED_FLOAT,       // Known double
  INFERRED_BOOL,        // Known bool
  INFERRED_STRING,      // Known string (still boxed)
  INFERRED_ARRAY        // Known array (still boxed)
} InferredType;

// Scope definition with type tracking
typedef struct {
  char *name;
  LLVMValueRef value;        // Alloca or direct value
  InferredType known_type;   // Known type for unboxing
  LLVMValueRef native_value; // Unboxed native value (i64/double) when known
  // When this local is a user-defined struct (`struct Point p;`) lowered to a
  // native LLVM struct type, this points at the registered StructTypeEntry's
  // name so field access can resolve fields against the layout. NULL for
  // regular VMValue locals (the historical default path).
  // Kapanisin yakaladigi struct'ta `value` bos: depo ortam yuvasindaki
  // ObjStruct'tir ve get_local onun alanlarina isaretci uretir.
  char *struct_type_name;
  // Tipli STRUCT DIZISI yereli (`Dusman[] d`, P1.1): eleman struct'inin adi.
  // Degerin kendisi siradan bir VMValue yuvasi (OBJ_STRUCT_ARRAY tutamaci);
  // yalniz tip bilgisi burada. struct_type_name ile ayni anda dolu OLMAZ.
  char *struct_array_elem;
  int is_captured;
  int slot_index;
  LLVMValueRef env_ptr;
  struct ASTNode_C *declaring_function;
  // D3 yerel (Kural 4.2): `arena_save` cagiran fonksiyonda nesne tutabilecek
  // yerelin bildirildigi kontrol noktasi derinligi (i32 alloca). NULL: bariyer
  // yok (skaler, yakalanan ya da fonksiyon nokta acmiyor).
  LLVMValueRef derin_yuva;
  // Bildirildigi anda acik olan geri alinan dongu sayisi (bkz. dongu_geri).
  int dongu_derin;
  // Kaynaktaki bildirim tipi (DataType + 1; 0 = bilinmiyor). Ayni ad ic
  // blokta ve disarida farkli tipteyse hangisinin gecerli oldugunu bu soyler.
  int decl_type_p1;
} LocalVar;

typedef struct FuncStackNode {
  struct ASTNode_C *node;
  struct FuncStackNode *parent;
} FuncStackNode;

typedef struct Scope {
  // 256 idi ve SESSİZCE taşıyordu. En üst kapsam programın BÜTÜN global
  // değişkenlerini tutuyor; scene3d tek başına 353 tanesine sahip. Taşınca
  // `scope_decl_slot` -1 döndürüyor, değişken hiç kaydedilmiyor ve okuması
  // çöp veriyordu — hata mesajı yok, derleme başarılı görünüyor. (Bulunuş
  // biçimi: test özetinde "Fail: 0" yerine "Fail: nullptr".)
  //
  // Kapsam `calloc` ile ayrılıyor, yani büyütmek yığını riske atmıyor;
  // 4096 * ~64 bayt = ~256 KB ve kapsamlar derinlemesine az sayıda.
  LocalVar vars[4096];
  int count;
  struct Scope *parent;
} Scope;

typedef struct {
  char *name;
  LLVMTypeRef type;
  InferredType return_type;  // Known return type
  InferredType *param_types; // Known parameter types
  int param_count;
  // Per-parameter struct type names (size matches param_count). Non-NULL slot
  // means the matching parameter is declared as a user struct (e.g.
  // `Point p`); the call-site codegen passes a struct pointer through that
  // slot instead of boxing the rhs into a VMValue. NULL slots (the common
  // case) keep the existing VMValue-pointer ABI.
  char **param_struct_names;
  // Non-NULL when the function returns a user struct (`func make(): Point`).
  // Caller allocates a typed-struct alloca and passes its pointer as
  // the result_ptr; callee writes into it via memcpy on return.
  const ASTNode_C *varsayilanli;  // varsayilan parametreli bildirim ya da null
  char *return_struct_name;
  const ASTNode_C *bildirim;  // govdesiyle FUNCTION_DECL (kayitta), yoksa null
  // Async fonksiyonun bildirilen struct donusu. Cagri promise verdigi icin
  // `return_struct_name` async'te hep null; bunu yalniz govde ve `tc_<ad>`
  // sarmalayicisi okur.
  char *async_return_struct_name;
  // 1 when declared `async`: a call site spawns it as a coroutine and yields
  // a promise instead of calling it directly. See codegen FUNCTION_CALL.
  int is_async;
} FunctionEntry;

// User-declared struct (`struct Point { int x; int y; }`) tracked by the
// AOT backend so field accesses can lower to a single getelementptr + load
// (typed path) instead of the generic vm_get_element runtime call (boxed
// path). The boxed path stays as a fallback when the local isn't tagged
// with a struct_type_name, so adding entries here is opt-in: only the new
// VAR_DECL TYPE_CUSTOM branch produces a typed-struct local.
typedef struct {
  char *name;            // e.g. "Point"
  LLVMTypeRef llvm_type; // %struct.Point = type { i64, i64 } / { double, ... } (float alan, P0.3)
  char **field_names;    // declaration-ordered (matches LLVM struct order)
  DataType *field_types;
  int field_count;
  // K037/K035: alan basina depolama genisligi (0 = 8 baytlik yuva; 32 = f32 /
  // i32). NULL = hepsi 0. `compact` 1 ise yerlesim "alan basina 8 bayt"
  // DEGIL — LLVM'in dogal (C) yerlesimi: runtime'in yuva tabanli yardimcilarina
  // (aot_struct_unpack_typed / format / alloc_from_fields) yuva gecicisi
  // uzerinden gidilir, struct dizisi elemani C'nin sizeof'u kadar.
  unsigned char *field_bits;
  int compact;
} StructTypeEntry;

typedef struct {
  LLVMContextRef context;
  LLVMModuleRef module;
  LLVMBuilderRef builder;

  // Type cache
  LLVMTypeRef int_type;
  LLVMTypeRef int32_type; // New for printf return
  LLVMTypeRef float_type;
  LLVMTypeRef bool_type;
  LLVMTypeRef void_type;
  LLVMTypeRef ptr_type;    // Generic pointer type (i8*)
  LLVMTypeRef string_type; // i8*

  // VM Types
  LLVMTypeRef vm_value_type;   // struct VMValue {i32, [4xi8], i64}
  LLVMTypeRef ret_pair_type;   // {i64, i64} - ABI-safe return type for VMValue
  LLVMTypeRef obj_type;        // struct Obj
  LLVMTypeRef obj_string_type; // struct ObjString
  // struct ObjArray — dizi erisiminin satir ici hizli yolu icin. Alan
  // ofsetleri runtime_bindings.cpp'deki static_assert'lerle kilitli.
  LLVMTypeRef obj_array_type;
  // struct ObjObject ve kalipli nesne { ObjObject, [0 x VMValue] } (vm.hpp)
  LLVMTypeRef obj_object_type;
  LLVMTypeRef nesne_kalip_type;
  LLVMTypeRef obj_sarr_type;  // struct ObjStructArray (P1.1)

  // TBAA: dizi ELEMAN deposu ile ObjArray BASLIGI/VMValue yuvalari ayri
  // takma-ad sinifi. Bu bilgi olmadan LLVM, `a[k] = 1` yazmasinin basligi
  // (count/idata) ezebilecegini varsayip her yinelemede yeniden okuyor;
  // dogru bilgiyle sinir denetimi ve etiket denetimleri dongu disina
  // tasiniyor — C/Rust/Go derleyicilerinin ayni isi yapma bicimi.
  // Dongu-degismezi dizi sekli onbellegi. Dongu basinda bir kez okunan
  // idata/count, govde boyunca YERELDEN okunuyor (Go'nun dilim basligini
  // yazmacta tutmasiyla ayni fikir). Yavas yoldan donuste TAZELENIYOR:
  // bir float yazimi diziyi kutuya cevirirse eski isaretci askida kalirdi.
  // Kanit tarafi: src/aot/llvm_array_shape.cpp.
  struct ArrShapeEntry {
    const char *name;
    LLVMValueRef idata_slot;   // ptr* (alloca)
    LLVMValueRef count_slot;   // i64* (alloca), sekil uymuyorsa 0
    // GERCEK uzunluk: dizi kutulu olsa bile dogru, dizi DEGILSE -1.
    // count_slot bunun yerine gecemez — o, kutulanmamis olmayan dizide
    // bilerek 0 tutuyor (her erisim eski yola dussun diye).
    LLVMValueRef len_slot;
    // Eleman genisligi yuvasi: 1 = 32-bit depo, 0 = degil. Dongu basinda bir
    // kez okunuyor; surumleme kosulu bunu kullaniyor.
    LLVMValueRef is32_slot;
    // Bos degilse: bu dizinin `[<ivar>]` erisiminde SINIR DENETIMI
    // GEREKSIZ (kanit: tulpar_loop_index_proven). Yalniz dongunun HIZLI
    // surumunde dolu — genel surumde daima nullptr.
    const char *proven_ivar;
    // 1 ise len_slot dongu basinda KESIN dolduruldu (dizi degilse bile
    // aot_len ile) -> kullanim yerinde dal da cagri da gerekmiyor.
    int len_eager;
    // `bool[]` bildirilmis ad: yuvalar 1 baytlik MANTIK depoya gore dolduruldu
    // (is32_slot burada "depo bool" demek; surum kosulu degismez). Erisimler
    // emit_shape_bool_load/store ile, sonuc BOOL etiketli.
    int is_bool;
  };
  ArrShapeEntry shape_cache[4];
  int shape_count;

  LLVMValueRef func_aot_div_error;
  // Sekil onbellegi tazeleme (codegen ic yardimcisi). Yavas yolda SATIR ICI
  // uretmek yerine cagriliyor: satir ici bicim 4 blok + ~25 komut ve dongu
  // govdesini LLVM'in acamayacagi kadar sisiriyordu (olculdu: arrayiter'de
  // 1,26 ms). Dongu BASINDAKI ilk doldurma hala satir ici — orada bir kez
  // calisiyor ve LLVM'e deger hakkinda bilgi veriyor.
  // MODUL-YEREL tazeleme fonksiyonu (lazy). Once runtime'da `aot_shape_refill`
  // olarak denendi ve GERI ALINDI: opak dissal cagri arrayiter'i
  // 6,51 -> 5,66 iyilestirirken sieve'i 9,64 -> 10,68 GERILETIYORDU —
  // kucuk bir dongude her dissal cagri LLVM'in gozunde butun bellegi
  // kirletiyor. Modul-yerel bicimde LLVM govdeyi GORUYOR: bellek etkilerini
  // kendi cikariyor ve nerede acacagina kendi karar veriyor.
  // IKI varyant: [0] len KULLANMAYAN dongular icin (govdesinde HIC dissal
  // cagri yok -> LLVM bellek etkilerini temiz cikariyor), [1] `len` icin
  // aot_len cagiran varyant. Tek fonksiyonda birlestirilince aot_len'in
  // bilinmeyen etkileri BUTUN fonksiyonu kirletiyor ve `len` kullanmayan
  // sicak dongular de bedelini oduyordu (olculdu: sieve 9,07 -> 9,60).
  // [eager][want]  want: 0 = 64-bit varsay, 1 = 32-bit varsay, 2 = varsayma
  LLVMValueRef fn_shape_refill[2][4];
  // Su an uretilen kodun ELEMAN GENISLIGI VARSAYIMI:
  //   1  -> dizi 32-bit (dongunun HIZLI surumu icindeyiz)
  //   0  -> dizi 64-bit (GENEL surum)
  //  -1  -> bilinmiyor (surumlenmemis dongu) -> erisim yerinde dallan
  //
  // Dal boylece HER ERISIMDEN dongunun SURUM SECIMINE tasiniyor: iki genislik
  // de sicak yolda dalsiz calisiyor. Olculdu (elek): erisim yerinde dallanmak
  // 8,06 -> 8,46 (kayip); surum basina uzmanlastirma 7,5 bandi.
  int shape_want32;
  // Su an uretilen KUTULU fonksiyon govdesi DEGER ABI'sini mi kullaniyor?
  //
  // Kutulu kullanici fonksiyonlari `void t_f(VMValue* ret, VMValue* a0, ...)`
  // imzasiyla cagriliyor: argumanlar ve donus BELLEKTEN geciyor. Olculdu —
  // tipsiz `fib` 11,9 ms, tipli zincirsiz ikizi 4,9: kutulamanin gercek cagri
  // maliyeti 2,4 kat.
  //
  // Cozum: govde `t_f.f` adinda, VMValue'yu DEGER olarak alip donduren bir
  // fonksiyona tasiniyor (SysV'de {i64,i64} cifti = iki yazmac). `t_f` ince
  // bir SARMALAYICI olarak kaliyor, boylece call() kayit defteri, async
  // coroutine motoru ve wasm sret yolu HIC DEGISMIYOR.
  int fn_value_abi;

  LLVMMetadataRef tbaa_header;
  LLVMMetadataRef tbaa_elem;
  unsigned tbaa_kind;

  // Runtime Functions
  LLVMValueRef func_printf;
  LLVMValueRef func_vm_alloc_string;
  // Dizgi sabitleri BİR KEZ ayrılır (aot_intern_string) ve site başına bir
  // modül global'inde önbelleklenir; gerekçe runtime_bindings.cpp'de.
  LLVMValueRef func_aot_intern_string;
  int str_lit_cache_n;
  LLVMValueRef func_print_value; // Helper: print_value(VMValue) with newline
  LLVMValueRef
      func_print_value_inline; // Helper: print_value_inline(VMValue) no newline
  LLVMValueRef func_print_newline; // Helper: print_newline()
  LLVMValueRef func_vm_binary_op; // Helper: vm_binary_op(VMValue, VMValue, int)

  // Array Runtime
  LLVMValueRef func_vm_allocate_array;
  LLVMValueRef func_vm_array_push;
  LLVMValueRef func_vm_array_get;
  LLVMValueRef func_vm_array_set;

  // Object/Generic Runtime
  LLVMValueRef func_vm_allocate_object;
  LLVMValueRef func_vm_object_set;  // Need this for object literals
  LLVMValueRef func_vm_get_element; // Generic get
  LLVMValueRef func_vm_set_element; // Generic set

  // Fast Array Access (value-based, no alloca needed)
  LLVMValueRef func_aot_array_get_fast;
  LLVMValueRef func_aot_array_set_fast;

  // RAW Pointer Array Access (Maximum Performance - no bounds check)
  LLVMValueRef func_aot_array_get_raw;      // Get ObjArray* from VMValue
  LLVMValueRef func_aot_array_get_raw_fast; // Direct access via ObjArray*
  LLVMValueRef func_aot_array_set_raw_fast; // Direct set via ObjArray*

  LLVMTypeRef vm_binary_op_type; // Explicitly store type

  LLVMValueRef current_function;
  struct ASTNode_C *current_function_node;
  LLVMValueRef current_env_ptr;
  LLVMValueRef current_parent_env;
  Scope *current_scope;
  FuncStackNode *func_stack;

  // 1024 idi ve gerçekten doldu: scene3d'nin editör katmanı (paneller +
  // widget'lar) eklenince tek bir programın fonksiyon sayısı sınırı aştı.
  // Sabit dizi, her girdi birkaç işaretçi — 4096'ya çıkarmak birkaç yüz KB'lik
  // derleyici-içi bir maliyet, yani kullanıcı ikilisinde iz bırakmıyor.
  FunctionEntry functions[4096];
  int function_count;

  StructTypeEntry struct_types[64];
  int struct_type_count;

  // Import tracking

  // Hedef web (wasm32-unknown-emscripten). declare_runtime_functions
  // llvm_backend_create İÇİNDE koştuğu için bu alan doğrudan set edilemez:
  // create'ten önce llvm_backend_set_target_web(1) çağrılır (aot_set_target_web
  // bunu yapar), create alanı oradan devralır. VMValue çağrı ABI'sini
  // değiştirir (sret+byval, Win64 gibi; bkz. vmvalue_abi_uses_sret /
  // llvm_values.cpp) ve emit'te triple'ı wasm32'ye çevirir.
  int target_web;

  // Hedef Android (aarch64/x86_64-linux-android). target_web gibi create'ten
  // ÖNCE llvm_backend_set_target_android ile kurulur. Codegen'in "host
  // Windows mu" diye verdiği her karar (VMValue sret ABI'si, _setjmpex,
  // optimizasyon triple'ı) bu alana bakar: Windows host'tan Android'e
  // derlerken hedef Windows DEĞİL, bionic/AAPCS (bkz. codegen_hedef_windows).
  int target_android;

  // Plan 02 PR3 multi-file paket: when processing an import statement
  // from inside a multi-file bundled package, sibling imports (`import
  // "util"` from `tulpar_modules/foo/main.tpr`) need to find the
  // bundle's own directory before falling back to the cwd-rooted
  // probes. Holds the path of the directory currently being recursed
  // into (e.g. `tulpar_modules/foo`); empty string when the import
  // came from cwd. Saved/restored across nested imports.
  // 2026-10-08 (oyun geri bildirimi #6): ana dosya icin de dolu — ana
  // dosyanin dizini (llvm_backend_compile kurar). 1024: mutlak yollar 256'yi
  // asabiliyordu ve snprintf SESSIZCE keserdi.
  char current_import_dir[1024];

  // AOT Builtin Functions
  LLVMValueRef func_aot_to_string;
  LLVMValueRef func_aot_to_int;
  LLVMValueRef func_aot_to_float;
  LLVMValueRef func_aot_len;
  LLVMValueRef func_aot_array_push;
  LLVMValueRef func_aot_array_pop;
  // Plan 04 v2 heap promotion — typed structs lifted onto the heap so
  // they can survive past their stack scope (push, return-as-array,
  // store into json object). Field codegen on a struct VMValue uses
  // the get/set helpers; field index is resolved at compile time from
  // the struct registry, so the helper is just an indexed slot access.
  LLVMValueRef func_aot_struct_alloc;
  LLVMValueRef func_aot_struct_alloc_from_fields;
  LLVMValueRef func_aot_struct_get_field;
  LLVMValueRef func_aot_struct_set_field;
  LLVMValueRef func_aot_struct_type_is; // (VMValue* v, ptr name) -> i64
  LLVMValueRef func_aot_struct_unpack_to;
  LLVMValueRef func_aot_to_json;
  LLVMValueRef func_aot_runtime_init;
  LLVMValueRef func_aot_register_func; // (name, ptr) -> void; seeds call() cache
  // input(prompt?)->str : 1 VMValue argumanli (aot_input_int ile ayni imza).
  // Istem argumansiz cagrida VM_VAL_VOID gecer; read_key/sys_lang'in 0-arg
  // tipiyle KARISTIRMA (bkz. llvm_backend.cpp declare_runtime_functions).
  LLVMValueRef func_aot_input;
  LLVMValueRef func_aot_read_key; // read_key()->str : single keypress, no echo
  LLVMValueRef func_aot_sys_lang; // sys_lang()->str : OS UI language (iso-639)
  LLVMValueRef func_aot_read_key_timeout; // read_key_timeout(ms)->str : timed key
  LLVMValueRef func_aot_term_width;       // term_width()->int : terminal columns
  LLVMValueRef func_aot_term_height;      // term_height()->int : terminal rows
  LLVMValueRef func_aot_display_width;    // display_width(s)->int : column width
  LLVMValueRef func_aot_fit_width;        // fit_width(s,w)->str : pad/truncate
  LLVMValueRef func_aot_ord;              // ord(s,i)->int : byte value at index i
  LLVMValueRef func_aot_chr;              // chr(c)->str : tek baytlık dize
  LLVMValueRef func_aot_screen_open;      // screen_open() : enter TUI screen
  LLVMValueRef func_aot_screen_close;     // screen_close() : restore screen
  LLVMValueRef func_aot_screen_render;    // screen_render(frame) : atomic draw
  LLVMValueRef func_aot_style;            // style(s,spec)->str : ANSI styling
  LLVMValueRef func_aot_env;
  LLVMValueRef func_aot_arena_save;
  LLVMValueRef func_aot_arena_save_try = nullptr; // @frame (__frame_arena_save)
  LLVMValueRef func_aot_arena_restore;
  LLVMValueRef func_aot_arena_drop;
  LLVMValueRef func_aot_yerel_derin;      // D3 yerel atama bariyeri
  LLVMValueRef func_aot_arena_derinlik;   // aot_arena_checkpoint_depth
  LLVMValueRef func_aot_now_iso8601;
  LLVMValueRef func_aot_format_iso8601;
  LLVMValueRef func_aot_parse_iso8601;
  LLVMValueRef func_aot_regex_match;
  LLVMValueRef func_aot_regex_search;
  LLVMValueRef func_aot_regex_capture;
  LLVMValueRef func_aot_regex_replace;
  LLVMValueRef func_aot_weekday;
  LLVMValueRef func_aot_date_add_seconds;
  LLVMValueRef func_aot_file_glob;
  LLVMValueRef func_aot_csv_parse;
  LLVMValueRef func_aot_csv_emit;
  LLVMValueRef func_aot_keys;
  LLVMValueRef func_aot_values;
  LLVMValueRef func_aot_to_bool;
  LLVMValueRef func_aot_args;
  LLVMValueRef func_aot_set_args;
  LLVMValueRef func_aot_object_clone;
  LLVMValueRef func_aot_persist; // persist(value) -> deep malloc'd copy (survives arena_restore)
  // Kuresel depolama bariyerleri (ic yardimci; bkz. runtime_bindings.cpp):
  LLVMValueRef func_aot_persist_global; // g = v / g += v: dizgi+sarr geciciyse, dizi/json her zaman kopya
  LLVMValueRef func_aot_persist_escape; // ust duzey bildirim: yalniz geciciyse kopya
  LLVMValueRef func_aot_http_request;
  LLVMValueRef func_aot_http_request_h;
  LLVMValueRef func_aot_http_request_async; // (method,url,body) -> promise
  LLVMValueRef func_aot_trim;
  LLVMValueRef func_aot_replace;
  LLVMValueRef func_aot_split;
  LLVMValueRef func_aot_array_fill;
  LLVMValueRef func_aot_array_slice; // (VMValue* arr, i64 start) -> VMValue

  LLVMValueRef func_aot_read_file;
  LLVMValueRef func_aot_write_file;
  LLVMValueRef func_aot_append_file;
  LLVMValueRef func_aot_file_exists;
  LLVMValueRef func_aot_sys_run; // sys_run(cmd)->int : run shell cmd, exit code
  LLVMValueRef func_aot_sha256;
  LLVMValueRef func_aot_password_hash;
  LLVMValueRef func_aot_password_verify;
  LLVMValueRef func_aot_hmac_sha256;
  LLVMValueRef func_aot_secure_token;
  LLVMValueRef func_aot_gzip_compress;

  // Exception Handling
  LLVMValueRef func_aot_try_push;
  LLVMValueRef func_aot_try_pop;
  LLVMValueRef func_aot_throw;
  LLVMValueRef func_aot_get_exception;
  LLVMValueRef func_setjmp;
  // llvm.frameaddress.p0 — Windows only, feeds _setjmpex's 2nd arg.
  LLVMValueRef func_frameaddress;

  // Time functions
  LLVMValueRef func_aot_clock_ms;

  // Socket Functions
  LLVMValueRef func_aot_socket_server;
  LLVMValueRef func_aot_socket_client;
  LLVMValueRef func_aot_socket_accept;
  LLVMValueRef func_aot_socket_send;
  LLVMValueRef func_aot_socket_receive;
  LLVMValueRef func_aot_socket_close;
  LLVMValueRef func_aot_socket_set_nonblocking;
  LLVMValueRef func_aot_socket_poll;

  // TLS server primitives — power lib/wings_tls.tpr
  LLVMValueRef func_aot_tls_init;
  LLVMValueRef func_aot_tls_accept;
  LLVMValueRef func_aot_tls_recv;
  LLVMValueRef func_aot_tls_send;
  LLVMValueRef func_aot_tls_close;
  LLVMValueRef func_aot_tls_ctx_free;

  // Dynamic Call (Wings support)
  LLVMValueRef func_aot_call_dynamic;
  LLVMValueRef func_aot_call_dynamic_1; // call(name, arg) — 1-arg dynamic dispatch
  LLVMValueRef func_aot_call_dynamic_n; // call(name, a, b, ...) — N-arg dynamic dispatch
  LLVMValueRef func_aot_struct_unpack_named; // Ent e = arr[i] — name-keyed unpack (eski imza)
  LLVMValueRef func_aot_struct_unpack_typed; // P0.3: ayni is, alan tipli (float alan)
  LLVMValueRef func_aot_sarr_new;   // P1.1: tipli struct dizisi kur
  LLVMValueRef func_aot_sarr_push;  // P1.1: eleman ekle (yerlesim isaretcisinden kopya)
  LLVMValueRef func_aot_sarr_elem;  // P1.1: eleman isaretcisi (sinir denetimli)
  // K043: ana programin AST'si — import edilen modulun fonksiyonu ana
  // programda AYNI adla tanimliysa yerel tanim kazanir (typeinfer ile ayni).
  struct ASTNode_C *main_program;
  // K056: bir import edilen modul ayristirilamadi — sonraki "fonksiyon
  // bulunamadi" tanilari o modulun fonksiyonlari icin yaniltici gurultu.
  int import_parse_failed;
  LLVMValueRef func_aot_sarr_pop;        // K033: son elemani cikar (kopya hedefe)
  LLVMValueRef func_aot_sarr_remove_at;  // K033: i. elemani cikar (sira korunur)
  LLVMValueRef func_aot_array_remove_at; // K033: remove_at genel (kutulu) yolu
  LLVMValueRef func_aot_struct_format;   // K198: toString(<struct>) = print bicimi
  LLVMValueRef func_aot_struct_from_json;   // K133: to_struct(json, "Ad")
  LLVMValueRef func_aot_create_closure;
  LLVMValueRef func_aot_call_closure;

  // Async runtime (runtime/tulpar_async.cpp)
  LLVMValueRef func_aot_async_spawn;   // (ptr fn, ptr args, i32 argc) -> ptr
  LLVMValueRef func_aot_await;         // (VMValue) -> VMValue
  LLVMValueRef func_aot_sleep_async;   // (i64 ms) -> ptr
  LLVMValueRef func_aot_gather;        // (ptr args, i32 argc) -> ptr
  LLVMValueRef func_aot_event_loop_run;// () -> void
  LLVMValueRef func_aot_async_with_timeout; // (VMValue* p, VMValue* ms) -> VMValue
  LLVMValueRef func_aot_async_cancel;       // (VMValue* p) -> VMValue

  // Fast String Operations
  LLVMValueRef func_aot_string_concat_fast;

  // StringBuilder Functions
  LLVMValueRef func_aot_stringbuilder_new;
  LLVMValueRef func_aot_stringbuilder_append_int;
  LLVMValueRef func_aot_stringbuilder_append;
  LLVMValueRef func_aot_stringbuilder_append_vmvalue;
  LLVMValueRef func_aot_stringbuilder_to_string;
  LLVMValueRef func_aot_stringbuilder_free;

  // Threading Functions
  LLVMValueRef func_aot_thread_create;
  LLVMValueRef func_aot_thread_join;
  LLVMValueRef func_aot_thread_detach;
  LLVMValueRef func_aot_mutex_create;
  LLVMValueRef func_aot_mutex_lock;
  LLVMValueRef func_aot_mutex_unlock;
  LLVMValueRef func_aot_mutex_destroy;

  // HTTP Functions
  LLVMValueRef func_aot_http_parse_request;
  LLVMValueRef func_aot_http_create_response;
  LLVMValueRef func_aot_http_create_response_full;
  LLVMValueRef func_aot_http_create_response_keepalive;
  LLVMValueRef func_aot_http_should_keepalive;
  LLVMValueRef func_aot_http_recv_request;
  LLVMValueRef func_aot_http_status_text;
  LLVMValueRef func_aot_path_match;
  LLVMValueRef func_aot_parse_query;
  LLVMValueRef func_aot_parse_cookies;
  LLVMValueRef func_aot_parse_multipart;
  // Wings-level fused response builder — folds the envelope check +
  // toJson + http_create_response_keepalive sequence into one native
  // call (one Tulpar function dispatch instead of three).
  LLVMValueRef func_aot_wings_build_response;
  // Native route lookup (exact + pattern) — replaces the per-request
  // Tulpar `_find_route_with_params` loop with a single C call.
  LLVMValueRef func_aot_wings_find_route;
  // Permanent-storage copy of a string (escapes the per-request arena).
  // Wings response cache uses this to pin cached wire bytes past the
  // serve loop's `arena_restore`.
  LLVMValueRef func_aot_string_pin;
  // Logical CPU count (sysconf / GetSystemInfo). Wings uses this to
  // default `listen_pool`'s worker count to a host-matched value.
  LLVMValueRef func_aot_cpu_count;

  // Crypto / encoding utilities — sha1 + base64. Self-contained C++
  // implementations (no OpenSSL needed); used by the WebSocket upgrade
  // handshake (`wings_ws_accept_key`) but also exposed directly for
  // signed cookies, JWT HMAC, ETag generation, etc.
  LLVMValueRef func_aot_sha1;
  LLVMValueRef func_aot_sha1_hex;
  LLVMValueRef func_aot_base64_encode;
  LLVMValueRef func_aot_base64_decode;
  // base64(sha1(client_key + RFC 6455 GUID)) — the only piece of the
  // WebSocket handshake that benefits from a native; rest is pure
  // string work that's fine in Tulpar source.
  LLVMValueRef func_aot_wings_ws_accept_key;
  // WebSocket frame I/O (RFC 6455 §5.2). Send is 3-arg
  // (fd, opcode, payload) → int; recv is 1-arg (fd) → object
  // {ok, opcode, fin, payload} / {ok=0, error}. Closes the upgrade
  // loop so a wings keep-alive socket can pump frames entirely in
  // Tulpar source without raw-byte bit-twiddling.
  LLVMValueRef func_aot_wings_ws_send_frame;
  LLVMValueRef func_aot_wings_ws_recv_frame;
  // Per-thread current-request fd. Wings dispatchers set this on
  // every request; streaming handlers read it back to write to the
  // socket directly and signal `{"_stream": 1}` to skip the
  // dispatcher's response build. Used as the SSE / WS-upgrade
  // sidechannel that doesn't go through `_request[k] = …` (cookies
  // miscompile turf).
  LLVMValueRef func_aot_wings_set_current_fd;
  LLVMValueRef func_aot_wings_current_fd;

  // Process control
  LLVMValueRef func_aot_exit;

  // Math Functions - Single param
  LLVMValueRef func_aot_math_abs;
  LLVMValueRef func_aot_math_sqrt;
  LLVMValueRef func_aot_math_floor;
  LLVMValueRef func_aot_math_ceil;
  LLVMValueRef func_aot_math_round;
  LLVMValueRef func_aot_math_sin;
  LLVMValueRef func_aot_math_cos;
  LLVMValueRef func_aot_math_tan;
  LLVMValueRef func_aot_math_asin;
  LLVMValueRef func_aot_math_acos;
  LLVMValueRef func_aot_math_atan;
  LLVMValueRef func_aot_math_exp;
  LLVMValueRef func_aot_math_log;
  LLVMValueRef func_aot_math_log10;
  LLVMValueRef func_aot_math_log2;
  LLVMValueRef func_aot_math_sinh;
  LLVMValueRef func_aot_math_cosh;
  LLVMValueRef func_aot_math_tanh;
  LLVMValueRef func_aot_math_cbrt;
  LLVMValueRef func_aot_math_trunc;

  // Math Functions - Two params
  LLVMValueRef func_aot_math_pow;
  LLVMValueRef func_aot_math_atan2;
  LLVMValueRef func_aot_math_hypot;
  LLVMValueRef func_aot_math_fmod;
  LLVMValueRef func_aot_math_mod;
  LLVMValueRef func_aot_math_min;
  LLVMValueRef func_aot_math_max;
  LLVMValueRef func_aot_math_randint;

  // Math Functions - No param
  LLVMValueRef func_aot_math_random;

  // String Functions - Single param
  LLVMValueRef func_aot_string_upper;
  LLVMValueRef func_aot_string_lower;
  LLVMValueRef func_aot_string_reverse;
  LLVMValueRef func_aot_string_is_empty;
  LLVMValueRef func_aot_string_capitalize;
  LLVMValueRef func_aot_string_is_digit;
  LLVMValueRef func_aot_string_is_alpha;

  // String Functions - Two params
  LLVMValueRef func_aot_string_contains;
  LLVMValueRef func_aot_string_starts_with;
  LLVMValueRef func_aot_string_ends_with;
  LLVMValueRef func_aot_string_index_of;
  LLVMValueRef func_aot_string_repeat;
  LLVMValueRef func_aot_string_count;
  LLVMValueRef func_aot_string_join;

  // String Functions - Three params
  LLVMValueRef func_aot_string_substring;
  LLVMValueRef func_aot_at;
  LLVMValueRef func_aot_json_get;

  // Time Functions
  LLVMValueRef func_aot_timestamp;
  LLVMValueRef func_aot_time_ms;
  LLVMValueRef func_aot_sleep;

  // JSON Functions
  LLVMValueRef func_aot_from_json;

  // Input Functions
  LLVMValueRef func_aot_input_int;
  LLVMValueRef func_aot_input_float;

  // Range Function
  LLVMValueRef func_aot_range;

  // SQLite Database Functions
  LLVMValueRef func_aot_db_open;
  LLVMValueRef func_aot_db_close;
  LLVMValueRef func_aot_db_execute;
  LLVMValueRef func_aot_db_query;
  LLVMValueRef func_aot_db_execute_params;
  LLVMValueRef func_aot_db_query_params;
  LLVMValueRef func_aot_db_last_insert_id;
  LLVMValueRef func_aot_db_error;

  // Type Checking Functions
  LLVMValueRef func_aot_typeof;
  LLVMValueRef func_aot_is_int;
  LLVMValueRef func_aot_is_float;
  LLVMValueRef func_aot_is_string;
  LLVMValueRef func_aot_is_array;
  LLVMValueRef func_aot_is_object;
  LLVMValueRef func_aot_is_bool;

  // ============================================================================
  // Native Type Runtime Functions (No VMValue boxing)
  // ============================================================================
  LLVMValueRef func_tulpar_print_int;
  LLVMValueRef func_tulpar_print_float;
  LLVMValueRef func_tulpar_print_bool;
  LLVMValueRef func_tulpar_print_string;
  LLVMValueRef func_tulpar_println_int;
  LLVMValueRef func_tulpar_println_float;
  LLVMValueRef func_tulpar_println_bool;
  LLVMValueRef func_tulpar_println_string;
  LLVMValueRef func_tulpar_print_newline;

  LLVMValueRef func_tulpar_string_concat;
  LLVMValueRef func_tulpar_string_length;
  LLVMValueRef func_tulpar_clock_ms;

  // Static typing mode flag
  int use_static_typing; // 1 = use native types, 0 = use VMValue

  // ABI tracking
  int current_function_is_void_abi;
  // Set to the registered struct name (managed pointer into struct_types[])
  // while emitting a function whose declared return type is a user struct.
  // Tells AST_RETURN to memcpy the source struct into the result pointer
  // (param 0) instead of building a VMValue store. NULL during regular
  // VMValue-returning functions.
  const char *current_function_returns_struct;
  // Hint slot for VAR_DECL `Point p = make_point();`: VAR_DECL allocates the
  // typed-struct local for `p` first, then sets this slot before calling
  // codegen_expression on the rhs. AST_FUNCTION_CALL, when the callee
  // returns a matching struct, reuses the supplied alloca as the call's
  // result_ptr — that avoids an extra alloca + copy and lets the function
  // write its struct return straight into `p`. Cleared back to NULL after
  // the rhs codegen returns so it doesn't leak across statements.
  LLVMValueRef pending_struct_result_ptr;
  const char *pending_struct_result_name;

  // Loop control-flow stack: tracks the {continue-target, break-target}
  // basic blocks of every `while`/`for` we're currently inside, so AST_BREAK
  // and AST_CONTINUE can branch to the right block. Capped at 32 (deeper
  // loop nesting is exotic; if we ever hit it we'd error out).
  struct LoopContext {
    LLVMBasicBlockRef continue_block;  // where `continue;` jumps to
    LLVMBasicBlockRef break_block;     // where `break;` jumps to
    int try_depth_at_entry;            // EH scopes open when the loop began
  } loop_stack[32];
  int loop_depth;

  // Number of setjmp try-frames pushed (aot_try_push) and not yet popped at
  // the current codegen position, per function. Any control transfer that
  // exits a try scope abnormally — `return` (pops all), `break`/`continue`
  // (pops down to the loop's try_depth_at_entry) — must emit matching
  // aot_try_pop() calls, or the runtime handler stack keeps a jmp_buf whose
  // stack frame is gone and the next throw longjmps into freed memory.
  int try_depth;
  int lambda_count;
  // Dolu: siradaki lambda, parametreleri bu struct'in HAM eleman isaretcisi
  // olan bir islev olarak uretilir (`sort(d, lambda)`); sonuc sort_ham_fn'de.
  StructTypeEntry *sort_ham_st;
  LLVMValueRef sort_ham_fn;
  // Adli karsilastiricinin lambda diye uretilen kopyasi: `: int` donus kirpmasi
  // onda da gecerli.
  const ASTNode_C *sort_ham_adli;
  int match_count;

  // Quiet mode - suppress [AOT] messages during compilation
  int quiet;

  // Codegen error flag — set by any site that prints an "HATA" diagnostic
  // (undefined identifier, undefined function, etc). aot_compile reads this
  // after llvm_backend_compile() and turns it into AOT_ERROR_CODEGEN so a
  // broken IR never silently produces a working-looking exe.
  int had_error;

  // Plan 07 PR 1 scaffold: `tulpar build --debug` sets this flag. Today
  // it forwards `-g` to clang at link time and pins the optimiser at
  // -O0 in the pipeline so subsequent debugger sessions don't see
  // inlined frames. PR 2 (this commit) lights up the LLVMDIBuilder
  // path below — compile unit + file metadata land in the IR when the
  // flag is on. Per-function subprogram metadata and per-statement
  // debug locations follow in PR 3.
  int emit_debug_info;

  // Plan 07 PR 2: LLVMDIBuilder bundle. NULL when `emit_debug_info`
  // is off (the no-op default — same path as before this PR). When
  // on, `llvm_backend_init_debug_info` populates all three slots, and
  // `llvm_backend_finalize_debug_info` must be called before the
  // first IR-consumer (`emit_ir_file` / `emit_object`) so the
  // metadata graph is closed and verifier-clean.
  LLVMDIBuilderRef di_builder;
  LLVMMetadataRef di_file;
  LLVMMetadataRef di_compile_unit;
  // Plan 07 PR 3e: cached `DIBasicType` for the int64 primitive.
  // Created once in `init_debug_info` so every local-int declaration
  // can reuse it (LLVM dedups identical types itself, but the cache
  // avoids re-walking the API per declaration). NULL when --debug
  // is off.
  LLVMMetadataRef di_int_type;
  // Plan 07 PR 3f: cached opaque `DIBasicType` for the 16-byte
  // `VMValue` carrier. Boxed locals (`json`, `str`, `array`, plus any
  // typed `VMValue` parameter) get this type for `info locals` /
  // `print <name>` to surface the variable existence and storage
  // address. Decoding the tag + payload back to a Tulpar-level type
  // is the gdb pretty-printer's job — out of scope for this PR.
  LLVMMetadataRef di_vmvalue_type;

  // Original source text (NUL-terminated). When non-null, codegen errors
  // include a source-line excerpt + caret next to the diagnostic message,
  // Rust-style. Owned by aot_compile, lives for the duration of codegen.
  const char *source_text;
  // Optional source filename used in the diagnostic prefix
  // ("HATA (lib/router.tpr:245): ..."). May be null for stdin/embedded input.
  const char *source_filename;
  void *capture_data;
  void *num_state;   // NumState (llvm_backend.cpp): statik sayi tipleri
  // Bu cercevede (fonksiyon/lambda govdesi) acik dongu ortamlari — RFC C1
  // dongu basina ortam. std::vector<LoopEnvEntry>*; nullptr = yok. Lambda /
  // fonksiyon govdesine girerken saklanip bosaltilir (baska LLVM fonksiyonu).
  void *loop_envs;
  // Import edilen modullerin ayristirilmis AST onbellegi + modul struct
  // tiplerinin kayit durumu (llvm_backend.cpp: ImportState). Her modul BIR
  // KEZ ayristirilir: once struct on taramasi (prescan_import_types), sonra
  // AST_IMPORT kodgeni ayni AST'yi kullanir.
  void *import_state;
  // BOLUMLU NESNE URETIMI (llvm_bolum.cpp). bolum_kapali: bu derlemede
  // bolme YASAK (--sanitize: ASan modul kurucusu ve global meta verisi tek
  // nesne varsayiyor). nesneler: bolumlu uretim yapildiysa link sirasiyla
  // butun nesnelerin yollari (std::vector<std::string>*); tek nesnede NULL.
  int bolum_kapali;
  void *nesneler;
} LLVMBackend;

LLVMBackend *llvm_backend_create(const char *module_name);
// Web hedefini create'ten ÖNCE kur (bkz. target_web alanının notu).
void llvm_backend_set_target_web(int enable);
// Android: create'ten ÖNCE kur (bkz. target_android alanının notu). Ayrıca
// ext struct deger gecisi reddedilir (tek IR'den iki ABI).
void llvm_backend_set_target_android(int enable);
// Uretilen kod bir Windows hedefi icin mi (Win64 C ABI'si, _setjmpex)?
// Host Windows VE hedef Android degil. Web'in Windows host'taki davranisi
// degismedi (bkz. llvm_values.cpp vmvalue_abi_uses_sret).
int codegen_hedef_windows(const LLVMBackend *backend);

// Emit an object for an EXPLICIT target triple (Android cross-compile:
// aarch64-linux-android34 / x86_64-linux-android34). Initializes both the
// AArch64 and X86 LLVM backends — CMake links both on every host. The
// module's triple/datalayout are (re)set per call, so the same compiled
// module can be emitted for several ABIs in sequence.
// IR'in FNV-1a ozeti — "emit modulu degistirmez" kapisi (Tuzaklar 8ap).
uint64_t llvm_backend_module_fingerprint(LLVMBackend *backend);

int llvm_backend_emit_object_for_triple(LLVMBackend *backend,
                                        const char *filename,
                                        const char *triple_str);
void llvm_backend_destroy(LLVMBackend *backend);
void llvm_backend_compile(LLVMBackend *backend, ASTNode_C *node);
void llvm_backend_optimize(LLVMBackend *backend);

// Calisma zamani hatasinda satir (2026-12-27). Kodgen o an isledigi dugumun
// yerini burada tutar; HATA FIRLATABILEN calisma zamani cagrilarina bu yer
// metadata olarak takilir (`hata_yeri_etiketle`). O3'ten SONRA
// `hata_yeri_isaretle` sag kalan etiketli cagrilarin cevresine
// "aot_hata_yeri = \"dosya:satir\" ... = null" yazar — optimizasyon hicbir sey
// gormez, sicak yollara ek is dusmez.
struct HataYeri {
  const char *dosya = nullptr;
  int satir = 0;
};
extern HataYeri g_hata_yeri;
LLVMValueRef hata_yeri_etiketle(LLVMValueRef cagri);
int llvm_backend_emit_object(LLVMBackend *backend, const char *filename);
// Link satirindaki nesne listesi. Tek nesnede `obj_filename`in KENDISI
// (eski komut bayt bayt ayni); bolumlu uretimde butun bolumler, sirayla,
// tirnakli. Donen isaretci bir sonraki cagriya kadar gecerli.
const char *llvm_backend_link_nesneleri(LLVMBackend *backend,
                                         const char *obj_filename);
// Bolumlu uretimin nesnelerini siler; `birak` (NULL olabilir) haric.
// Tek nesnede bir sey yapmaz.
void llvm_backend_ek_nesneleri_sil(LLVMBackend *backend, const char *birak);
int llvm_backend_emit_ir_file(LLVMBackend *backend, const char *filename);

// Plan 07 PR 2: open / close the LLVMDIBuilder bundle. Call init once
// after the backend is created but before codegen runs, then finalize
// once after `llvm_backend_compile` returns and before the first IR
// consumer (`emit_object` / `emit_ir_file`). Both are no-ops when
// `backend->emit_debug_info == 0`. `source_filename` is optional;
// when NULL, the compile unit uses "<stdin>" as the source path so
// downstream debuggers still see *something*.
void llvm_backend_init_debug_info(LLVMBackend *backend,
                                  const char *source_filename);
void llvm_backend_finalize_debug_info(LLVMBackend *backend);

// Plan 07 PR 3b: attach a `DISubprogram` to a user function and
// position the builder on its declaration line. Call this right
// after the entry basic block exists and before codegen walks the
// body — the returned subprogram is also stashed as
// `LLVMGetSubprogram(func)` so subsequent debug locations can scope
// against it. No-op + returns NULL when emit_debug_info is off.
// `decl_line` should be the parser-recorded line of the function
// declaration; 0 is accepted (debugger will report "no source line").
LLVMMetadataRef llvm_backend_emit_subprogram_for_function(
    LLVMBackend *backend, LLVMValueRef func, const char *name, int decl_line);

// Plan 07 PR 3e: emit `DILocalVariable` + `llvm.dbg.declare` for an
// int64 local. Hook this in right after a local `alloca` for a
// declared int variable so gdb's `info locals` / `print x` can read
// it back. No-op when --debug is off, when no DISubprogram is bound
// to the current function, or when alloca/name is null. `line`
// should be the parser-recorded declaration line.
void llvm_backend_emit_local_int_declare(LLVMBackend *backend,
                                         const char *name,
                                         LLVMValueRef alloca, int line);

// Plan 07 PR 3f: same shape as the int variant, but for a 16-byte
// boxed `VMValue` local (the `add_local(...)` path: json / str /
// array / generic VMValue declarations and function parameters).
// Surfaces variable existence and address to the debugger; a future
// gdb pretty-printer can decode the tag + payload into a Tulpar-
// level value display.
void llvm_backend_emit_local_vmvalue_declare(LLVMBackend *backend,
                                             const char *name,
                                             LLVMValueRef alloca, int line);

// Plan 07 PR 3g: attach a `DIGlobalVariableExpression` to a
// top-level global. Use `is_vmvalue=0` for native int globals
// (i64), `is_vmvalue=1` for boxed VMValue globals. Hook this in
// right after `LLVMAddGlobal` in the Pass 0.1 / module-import
// pre-scan. No-op when --debug is off.
void llvm_backend_emit_global_declare(LLVMBackend *backend, const char *name,
                                      LLVMValueRef global_var, int line,
                                      int is_vmvalue);

// Enable static typing mode for native performance
void llvm_backend_enable_static_typing(LLVMBackend *backend);

// Helper functions for testing
void enter_scope(LLVMBackend *backend);
void exit_scope(LLVMBackend *backend);
void add_local(LLVMBackend *backend, const char *name, LLVMValueRef val);

// Build an alloca pinned to the function's entry block. Use this any time
// the alloca site is inside a loop body — block-local LLVMBuildAlloca grows
// the stack frame on every iteration and overflows in long-running loops.
LLVMValueRef llvm_build_alloca_at_entry(LLVMBackend *backend, LLVMTypeRef type,
                                        const char *name);
void add_local_typed(LLVMBackend *backend, const char *name, LLVMValueRef val,
                     InferredType type, LLVMValueRef native_val);
LLVMValueRef get_local(LLVMBackend *backend, const char *name);
LocalVar *get_local_var(LLVMBackend *backend, const char *name);
void add_local_captured(LLVMBackend *backend, const char *name, LLVMValueRef env_ptr, int slot_index, struct ASTNode_C *decl_func, const char *struct_name = nullptr);
InferredType get_local_type(LLVMBackend *backend, const char *name);
LLVMValueRef codegen_expression(LLVMBackend *backend, ASTNode_C *node);
LLVMValueRef codegen_statement(LLVMBackend *backend, ASTNode_C *node);

// Native type codegen (static typing)
LLVMValueRef codegen_native_expr(LLVMBackend *backend, ASTNode_C *node,
                                 DataType expected_type);
void codegen_native_func_def(LLVMBackend *backend, ASTNode_C *node);

// DataType to LLVM type conversion
LLVMTypeRef datatype_to_llvm(LLVMBackend *backend, DataType type);
InferredType datatype_to_inferred(DataType type);

// User-defined struct tracking for the typed (unboxed) struct lower path.
// `register_struct_type` builds the LLVM struct layout from a TypeDecl AST
// node and adds it to backend->struct_types. Returns the entry pointer
// (or NULL if the table is full / inputs are invalid).
struct ASTNode_C;
StructTypeEntry *register_struct_type(LLVMBackend *backend, struct ASTNode_C *type_decl);
StructTypeEntry *find_struct_type(LLVMBackend *backend, const char *name);
// Returns the field index in declaration order, or -1 if the field isn't
// part of the struct.
int struct_type_field_index(StructTypeEntry *st, const char *field_name);
// `add_local_struct` adds a typed-struct local: `value` is an alloca to the
// LLVM struct type, `struct_name` is the registered StructTypeEntry name.
// P1.1: `Dusman[] d` — VMValue yuvasi + eleman struct adi.
void add_local_struct_array(LLVMBackend *backend, const char *name,
                            LLVMValueRef slot, const char *elem_struct);
const char *get_local_struct_array_elem(LLVMBackend *backend, const char *name);
void add_local_struct(LLVMBackend *backend, const char *name, LLVMValueRef alloca_ptr,
                      const char *struct_name);
// Returns the struct_type_name of the local (or NULL if it's a regular
// VMValue local). Walks the scope chain like get_local.
const char *get_local_struct_type(LLVMBackend *backend, const char *name);
// Predicate: a struct is "trivially unboxable" when every field is a plain
// int or bool. Strings/arrays/nested structs hit the fallback boxed path
// in this PR; later PRs will widen the predicate.
int struct_is_trivially_unboxable(StructTypeEntry *st);

#endif
