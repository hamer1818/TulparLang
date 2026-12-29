// Tulpar Type Inference Module - Implementation
// Full static type inference for compile-time type checking

#include "typeinfer.hpp"
#include "../common/import_resolve.hpp"
#include "thread_lint.hpp"
#include "../common/diagnostics.hpp"
#include <algorithm>
#include <cstring>
#include "../common/localization.hpp"
#include "../embedded_libs.h"
#include "../ext/extensions.hpp"  // yerel eklenti imzalari + modulleri (K303)
#include "../aot/aot_cache.hpp"   // onbellek oz denetimi (import okumalari)
#include "../lexer/lexer.hpp"
#include "../parser/parser.hpp"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

template <typename T> const T *as_node(const ASTNode *node) {
  return node ? std::get_if<T>(&node->value) : nullptr;
}

DataType infer_expr(TypeInferContext *ctx, const ASTNode *expr);
void infer_stmt(TypeInferContext *ctx, const ASTNode *stmt);

// Yapili toplama kipi (`tulpar check --json`): tani stderr yerine havuza.
// `severity`: "typecheck" = sayilan (--strict'te hata), "warning" = sayilmayan.
// line 0 ise satir numarasi metinden okunur (tulpar check yapar).
static bool push_diagnostic(const char *severity, int line, const char *message) {
  if (!tulpar::diag_sink_active()) return false;
  tulpar::diag_sink_push(line, 1, 0, severity, message, nullptr);
  return true;
}

// Sayilmayan `[typecheck] dosya...: metin` uyarisi: basilir ya da toplanir.
static void emit_note(int line, const char *format, ...) {
  char buffer[1024];
  va_list args;
  va_start(args, format);
  vsnprintf(buffer, sizeof(buffer), format, args);
  va_end(args);
  if (!tulpar::diag_sink_active()) {
    fputs(buffer, stderr);
    return;
  }
  // "[typecheck] <dosya>[:satir]: " onekini at (Windows'ta "C:" da olabilir:
  // ayrac iki nokta + bosluk).
  std::string m = buffer;
  const size_t ayrac = m.find(": ");
  if (ayrac != std::string::npos) m.erase(0, ayrac + 2);
  while (!m.empty() && m.back() == '\n') m.pop_back();
  push_diagnostic("warning", line, m.c_str());
}

static void report_error(TypeInferContext *ctx, const char *format, ...) {
  if (ctx->silent) return;  // K053 on-gecisi: bkz. typeinfer.hpp
  char buffer[512];
  va_list args;
  va_start(args, format);
  vsnprintf(buffer, sizeof(buffer), format, args);
  va_end(args);

  ctx->last_error = buffer;
  ctx->error_count++;
  if (push_diagnostic("typecheck", 0, buffer)) return;
  if (ctx->warning_mode) {
    // Pre-pass mode: tag as informational so users / editors know the build
    // is still continuing. Include source path when known so jump-to works.
    if (!ctx->source_path.empty()) {
      fprintf(stderr, "[typecheck] %s: %s\n", ctx->source_path.c_str(), buffer);
    } else {
      fprintf(stderr, "[typecheck] %s\n", buffer);
    }
  } else {
    fprintf(stderr, tulpar::i18n::tr_for_en("Type Error: %s\n"), buffer);
  }
}

static DataType lookup_symbol_type(TypeInferContext *ctx, const std::string &name) {
  auto it = ctx->symbols.find(name);
  if (it == ctx->symbols.end()) {
    // SENTINEL: "bu sembolu tanimiyorum" BILINMEYEN'dir, "void" DEGIL.
    // `function_return_type` ile ayni hatanin kardesiydi. Iki tetikleyici:
    // (1) bildirimden ONCE kullanim (lib/arcade.tpr:261 `_mus_track`, 274'te
    //     bildiriliyor), (2) adsiz atama hedefi (`a[i] = x`, `o.f = y`).
    // Ikisi de VOID donuyordu ve "VOID atamasi hata" degismezi 57 dosyada
    // yanlis pozitif veriyordu — P21 bunu boyle yakaladi.
    return TYPE_UNKNOWN;
  }
  return it->second.type;
}

// ---- K068 (2026-09-27): async sonucu FUTURE --------------------------------
// `async func f(): int` cagrisi hemen bir promise doner; deger `await` ile
// gelir. typeinfer eskiden `f()`yi dogrudan int sayiyordu: `int r = f();
// print(r + 1)` tanisiz gecip PROMISE ISARETCISINI (49342881) basiyordu.
// Future'i bekleyen yer: `await`, `var`/`json` yuvasi, tipsiz/json parametre
// (gather gibi). Somut tipli yuvaya (int/str/...) ya da aritmetige girmesi
// artik tani. `await <future-olmayan>` DOKUNULMADI: dilde kimlik islemi
// olarak tanimli ve testli (tests/async.test.tpr `await 7`).
static bool is_future_expr(TypeInferContext *ctx, const ASTNode *expr, DataType *inner) {
  if (const auto *call = as_node<FunctionCall>(expr)) {
    if (call->callee || call->receiver) return false;
    auto it = ctx->async_fns.find(call->name);
    if (it == ctx->async_fns.end()) return false;
    if (inner) *inner = it->second;
    return true;
  }
  if (const auto *id = as_node<Identifier>(expr)) {
    auto it = ctx->future_symbols.find(id->name);
    if (it == ctx->future_symbols.end()) return false;
    if (inner) *inner = it->second;
    return true;
  }
  return false;
}
// Somut (dinamik olmayan) bir tip mi: future buraya await'siz giremez.
static bool concrete_slot(DataType t) {
  return t != TYPE_UNKNOWN && t != TYPE_VOID && t != TYPE_UNSPECIFIED && t != TYPE_JSON &&
         t != TYPE_ARRAY && t != TYPE_ARRAY_JSON;
}
static void report_future_misuse(TypeInferContext *ctx, const char *where, int line);
// ---- K027 (2026-09-27): NOMINAL enum ---------------------------------------
// Enum ayristiricida int'e katlaniyor (kodgen icin enum = int). typeinfer
// adlari izliyor ve uc sessiz gecisi yakaliyor:
//   * `Renk r = Sekil.DAIRE;`  baska bir enum'un uyesi
//   * `Renk q = 42;`           duz int (literal, int degisken, int donen cagri)
//   * `match r { Renk.A => .., Renk.B => .. }`  eksik uye, `_` yok (uyari)
// enum -> int SERBEST (C'deki gibi genisletme): `int n = r + 5;` gecerli.
//
// DIZILER: `Renk[]`in kodgen tipi int[]; eleman enum'u ETIKETLE tasinir. Etiket
// (enum_symbols, fn_return_enum ve enum_name_of'un sonucu) sunlardan biri:
//   "Renk"    enum degeri                "Renk[]"  elemanlari Renk olan dizi
//   "?"       int, ama enum'u BILINMIYOR "?[]"     dizinin eleman enum'u bilinmiyor
//   ""        enum degil: duz int / int[] (ya da baska bir tip)
// "?" ile "" ayrimi sart: duz int enum'a yazilamaz, bilinmeyene TANI VERILMEZ.
static const char *const kEnumBelirsiz = "?";

static bool is_enum_array_tag(const std::string &tag) {
  return tag.size() > 2 && tag.compare(tag.size() - 2, 2, "[]") == 0;
}

// Dizi etiketi -> eleman etiketi ("Renk[]" -> "Renk", "?[]" -> "?").
static std::string enum_elem_tag(const std::string &tag) {
  return is_enum_array_tag(tag) ? tag.substr(0, tag.size() - 2) : "";
}

// Bildirilen tip + ayristiricinin enum adi -> etiket.
static std::string enum_tag(DataType type, const std::optional<std::string> &name) {
  if (!name) return "";
  return type == TYPE_ARRAY_INT ? *name + "[]" : *name;
}

static std::string unknown_enum_tag(DataType type) {
  return type == TYPE_INT         ? kEnumBelirsiz
         : type == TYPE_ARRAY_INT ? std::string(kEnumBelirsiz) + "[]"
                                  : "";
}

// Tani basmadan / saymadan tip cikarimi (ana gezinti ayni ifadeyi denetler).
static DataType infer_silent(TypeInferContext *ctx, const ASTNode *expr) {
  const bool saved = ctx->silent;
  ctx->silent = true;
  const DataType t = infer_expr(ctx, expr);
  ctx->silent = saved;
  return t;
}

static std::string enum_name_of(TypeInferContext *ctx, const ASTNode *expr);

// Ayni yuvaya giden degerlerin (dizi elemanlari, ternary kollari, ayni T'ye
// baglanan argumanlar) ortak etiketi. Uyusmazlikta: iki farkli enum ya da
// enum + duz int -> duz int; tipi dinamik (json...) bir deger varsa bilinmiyor.
static std::string common_enum_tag(TypeInferContext *ctx,
                                   const std::vector<const ASTNode *> &exprs) {
  std::vector<std::string> tags;
  tags.reserve(exprs.size());
  for (const auto *e : exprs) tags.push_back(enum_name_of(ctx, e));
  if (tags.empty()) return "";
  if (std::all_of(tags.begin(), tags.end(),
                  [&](const std::string &t) { return t == tags[0]; }))
    return tags[0];
  const bool arrays = std::any_of(tags.begin(), tags.end(), is_enum_array_tag);
  const std::string unknown = unknown_enum_tag(arrays ? TYPE_ARRAY_INT : TYPE_INT);
  for (size_t i = 0; i < exprs.size(); i++) {
    if (tags[i] == unknown) return unknown;
    if (tags[i].empty() &&
        infer_silent(ctx, exprs[i]) != (arrays ? TYPE_ARRAY_INT : TYPE_INT))
      return unknown;
  }
  return "";
}

static const StructTypeInfo *tuple_field_of(TypeInferContext *ctx, const ASTNode *expr,
                                            size_t *field_index);
static bool receiver_is_type_name(TypeInferContext *ctx, const FunctionCall *call);
static bool struct_method_exists(TypeInferContext *ctx, const std::string &name);
static std::string resolve_call_name(TypeInferContext *ctx, const FunctionCall *call,
                                     DataType receiver_type, bool *is_method);

static void check_data_enum_match(TypeInferContext *ctx, const MatchExpr *mt);

static std::string enum_name_of_call(TypeInferContext *ctx, const FunctionCall *call) {
  if (call->callee) return "";
  bool is_method = false;
  // Alicinin tipi yalniz ayni adda bir struct yontemi varken secimi etkiler.
  // Kosulsuz cikarmak `r.f().f().f()` zincirinde USTEL olurdu (infer_expr her
  // halkada enum_name_of'u, o da alicinin infer_expr'ini cagirir).
  const DataType receiver_type = call->receiver && !receiver_is_type_name(ctx, call) &&
                                         struct_method_exists(ctx, call->name)
                                     ? infer_silent(ctx, call->receiver.get())
                                     : TYPE_UNKNOWN;
  const std::string name = resolve_call_name(ctx, call, receiver_type, &is_method);
  auto it = ctx->fn_return_enum.find(name);
  if (it != ctx->fn_return_enum.end()) return it->second;
  // Jenerik donus (`T` / `T[]`): enum, T'yi baglayan argumanlardan gelir.
  auto git = ctx->fn_generic.find(name);
  if (git == ctx->fn_generic.end() || git->second.ret.empty()) return "";
  const TypeInferContext::GenericSig &sig = git->second;
  const bool ret_array = is_enum_array_tag(sig.ret);
  const std::string tp = ret_array ? sig.ret.substr(0, sig.ret.size() - 2) : sig.ret;
  std::vector<const ASTNode *> args;
  if (is_method) args.push_back(call->receiver.get());
  for (const auto &a : call->arguments) args.push_back(a.get());
  std::vector<const ASTNode *> scalars, arrays;   // `T x` ve `T[] xs` argumanlari
  for (size_t i = 0; i < args.size() && i < sig.params.size(); i++) {
    if (sig.params[i] == tp) scalars.push_back(args[i]);
    else if (sig.params[i] == tp + "[]") arrays.push_back(args[i]);
  }
  const std::string unknown = unknown_enum_tag(ret_array ? TYPE_ARRAY_INT : TYPE_INT);
  if (scalars.empty() && arrays.empty()) return unknown;
  const std::string s = common_enum_tag(ctx, scalars);
  std::string a = common_enum_tag(ctx, arrays);
  if (is_enum_array_tag(a)) a.resize(a.size() - 2);
  if (!scalars.empty() && !arrays.empty() && s != a) return unknown;
  const std::string elem = scalars.empty() ? a : s;
  if (elem.empty() || is_enum_array_tag(elem)) return elem.empty() ? "" : unknown;
  return ret_array ? elem + "[]" : elem;
}

// `l <op> r`nin etiketi (operandlarin etiketlerinden).
// `e + 1` / `e - 1` (enum ± duz int) ayni enum'un bir degeridir — C'deki
// gibi; korpusta `func sonraki(Ekran e): Ekran { return e + 1; }` bu
// bicimde (tests/enum.test.tpr). Iki enum'un farki (`a - b`) ise int.
static std::string enum_tag_of_sum(bool plus, const std::string &l, const std::string &r) {
  if (is_enum_array_tag(l) || is_enum_array_tag(r))
    return l == r ? l : unknown_enum_tag(TYPE_ARRAY_INT);
  if (!l.empty() && r.empty()) return l;
  if (l.empty() && !r.empty() && plus) return r;
  if (l == kEnumBelirsiz || (r == kEnumBelirsiz && !l.empty())) return kEnumBelirsiz;
  return "";
}

static std::string enum_name_of(TypeInferContext *ctx, const ASTNode *expr) {
  if (const auto *lit = as_node<IntLiteral>(expr)) return lit->enum_name;
  if (const auto *id = as_node<Identifier>(expr)) {
    auto it = ctx->enum_symbols.find(id->name);
    return it == ctx->enum_symbols.end() ? "" : it->second;
  }
  if (const auto *call = as_node<FunctionCall>(expr)) return enum_name_of_call(ctx, call);
  if (const auto *t = as_node<TernaryOp>(expr))
    return common_enum_tag(ctx, {t->then_branch.get(), t->else_branch.get()});
  if (const auto *arr = as_node<ArrayLiteral>(expr)) {
    if (arr->elements.empty()) return unknown_enum_tag(TYPE_ARRAY_INT);
    std::vector<const ASTNode *> elems;
    elems.reserve(arr->elements.size());
    for (const auto &e : arr->elements) elems.push_back(e.get());
    const std::string tag = common_enum_tag(ctx, elems);
    return tag.empty() || is_enum_array_tag(tag) ? "" : tag + "[]";   // `[[..]]` izlenmiyor
  }
  if (const auto *acc = as_node<ArrayAccess>(expr)) {
    // `t._0`: sentezlenen `__tup_*` struct'i enum adini tutmuyor.
    size_t fi = 0;
    if (const StructTypeInfo *st = tuple_field_of(ctx, expr, &fi))
      return unknown_enum_tag(st->field_types[fi]);
    return enum_elem_tag(enum_name_of(ctx, acc->object.get()));
  }
  if (const auto *un = as_node<UnaryOp>(expr)) {
    if (un->op != TOKEN_AWAIT) return "";
    // `var p = f(); await p`: future degiskeni enum adini tutmuyor.
    DataType inner = TYPE_UNKNOWN;
    if (as_node<Identifier>(un->operand.get()) && is_future_expr(ctx, un->operand.get(), &inner))
      return unknown_enum_tag(inner);
    return enum_name_of(ctx, un->operand.get());
  }
  if (const auto *bin = as_node<BinaryOp>(expr)) {
    if (bin->op == TOKEN_PLUS || bin->op == TOKEN_MINUS)
      return enum_tag_of_sum(bin->op == TOKEN_PLUS, enum_name_of(ctx, bin->left.get()),
                             enum_name_of(ctx, bin->right.get()));
  }
  return "";
}

// ---- K061 (2026-09-27): struct tipi artik "bilinmeyen" DEGIL ---------------
// TYPE_CUSTOM her `is_unknown`da muaf tutuluyordu ("alan tipleri izlenmiyor"
// — artik izleniyor). Sonuc: `int a = p;` (p struct), `f(p)` (f int alir),
// `Nokta q = 5;` typecheck'ten geciyor, --strict kosumu ISARETCI DEGERINI
// basiyordu. Kural (dar, yanlis pozitif vermesin diye):
//   * struct <-> skaler / dizgi / dizi: uyusmazlik;
//   * struct <-> json / bilinmeyen: serbest (json her degeri tasir; nesne
//     literali struct'a yazilir, kutulu eleman struct'a acilir);
//   * struct <-> struct: iki tarafin ADI biliniyor ve farkliysa uyusmazlik.
// Coklu bildirimin alani: ayristirici `float a, b = f();`yi
// `__tN = f(); float a = __tN._0; float b = __tN._1;`e aciyor (`__tN` tipi
// sentezlenmis `__tup_*` struct'i). Alanin tipi o struct'tan; baska hicbir
// struct alan erisimi tiplenmiyor (genel alan tiplemesi ayri — bkz.
// is_unknown notu). nullptr: bu bir tuple alani degil. (oyun geri bildirimi
// #7: tip uyusmazligi bildirimde degil sonraki ATAMA satirlarinda
// cikiyordu, cunku baslatici hep "bilinmiyor"du.)
static const StructTypeInfo *tuple_field_of(TypeInferContext *ctx, const ASTNode *expr,
                                            size_t *field_index);

static std::string custom_name_of(TypeInferContext *ctx, const ASTNode *expr) {
  {
    size_t fi = 0;
    if (const StructTypeInfo *st = tuple_field_of(ctx, expr, &fi)) {
      return (fi < st->field_custom_types.size() && st->field_custom_types[fi])
                 ? *st->field_custom_types[fi]
                 : "";
    }
  }
  if (const auto *id = as_node<Identifier>(expr)) {
    auto it = ctx->symbols.find(id->name);
    if (it != ctx->symbols.end() && it->second.type == TYPE_CUSTOM &&
        it->second.custom_type_name)
      return *it->second.custom_type_name;
    return "";
  }
  if (const auto *call = as_node<FunctionCall>(expr)) {
    if (call->callee || call->receiver) return "";
    auto it = ctx->fn_return_custom.find(call->name);
    return it == ctx->fn_return_custom.end() ? "" : it->second;
  }
  return "";
}

static const StructTypeInfo *tuple_field_of(TypeInferContext *ctx, const ASTNode *expr,
                                            size_t *field_index) {
  const auto *acc = as_node<ArrayAccess>(expr);
  if (!acc) return nullptr;
  const auto *id = as_node<Identifier>(acc->object.get());
  const auto *key = as_node<StringLiteral>(acc->index.get());
  if (!id || !key || key->value.size() < 2 || key->value[0] != '_') return nullptr;
  auto sym = ctx->symbols.find(id->name);
  if (sym == ctx->symbols.end() || sym->second.type != TYPE_CUSTOM ||
      !sym->second.custom_type_name || sym->second.custom_type_name->rfind("__tup", 0) != 0)
    return nullptr;
  auto st = ctx->struct_types.find(*sym->second.custom_type_name);
  if (st == ctx->struct_types.end()) return nullptr;
  size_t idx = 0;
  for (size_t i = 1; i < key->value.size(); i++) {
    if (key->value[i] < '0' || key->value[i] > '9') return nullptr;
    idx = idx * 10 + (size_t)(key->value[i] - '0');
  }
  if (idx >= st->second.field_types.size()) return nullptr;
  if (field_index) *field_index = idx;
  return &st->second;
}

// `Rect.area(r)` (K003): alici bir struct TIPININ adi — deger degil;
// gezilmez (tanimsiz degisken sanilmasin), yontem acik bicimde.
static bool receiver_is_type_name(TypeInferContext *ctx, const FunctionCall *call) {
  const auto *recv_id = as_node<Identifier>(call->receiver.get());
  return recv_id && !ctx->symbols.count(recv_id->name) &&
         ctx->struct_types.count(recv_id->name) &&
         ctx->functions.count(recv_id->name + "." + call->name);
}

// Herhangi bir struct'in `name` adli yontemi var mi (`Rect.area`).
static bool struct_method_exists(TypeInferContext *ctx, const std::string &name) {
  const std::string suffix = "." + name;
  return std::any_of(ctx->user_functions.begin(), ctx->user_functions.end(),
                     [&](const std::string &uf) {
                       return uf.size() > suffix.size() &&
                              uf.compare(uf.size() - suffix.size(), suffix.size(), suffix) == 0;
                     });
}

// Cagrinin gercekte gittigi fonksiyonun adi (kodgendeki
// `resolve_qualified_call`in ikizi). Bos: hangi yontem oldugu belirsiz.
// `*is_method`: alici ilk konumsal argumandir.
static std::string resolve_call_name(TypeInferContext *ctx, const FunctionCall *call,
                                     DataType receiver_type, bool *is_method) {
  *is_method = false;
  if (!call->receiver) return call->name;
  const auto *recv_id = as_node<Identifier>(call->receiver.get());
  if (receiver_is_type_name(ctx, call)) return recv_id->name + "." + call->name;
  if (recv_id) {
    const std::string mangled = recv_id->name + "__" + call->name;
    if (ctx->functions.count(mangled)) return mangled;
  }
  *is_method = true;
  // YONTEM (K003): kodgen `r.area()`yi alicinin statik struct tipine
  // gore `Rect.area`ya cozer. Alicinin struct adi biliniyorsa ayni
  // secim burada; bilinmiyor ama bu adda bir yontem VARSA serbest
  // fonksiyonun imzasiyla denetleme — yanlis pozitif olurdu.
  std::string rs;
  if (recv_id) {
    auto sit = ctx->symbols.find(recv_id->name);
    if (sit != ctx->symbols.end() && sit->second.type == TYPE_CUSTOM &&
        sit->second.custom_type_name)
      rs = *sit->second.custom_type_name;
  }
  if (!rs.empty() && ctx->functions.count(rs + "." + call->name)) return rs + "." + call->name;
  if ((receiver_type == TYPE_CUSTOM || receiver_type == TYPE_UNKNOWN ||
       receiver_type == TYPE_UNSPECIFIED) &&
      struct_method_exists(ctx, call->name))
    return "";   // hangi yontem oldugu belirsiz: denetleme
  return call->name;
}

// true: `want` enum'lu bir yuvaya (tip `got`, enum adi `got_enum`) yazilamaz.
static bool enum_mismatch(const std::string &want, DataType got, const std::string &got_enum) {
  const std::string unknown_array = unknown_enum_tag(TYPE_ARRAY_INT);
  if (want.empty() || want == kEnumBelirsiz || got_enum == kEnumBelirsiz) return false;
  if (want == unknown_array || got_enum == unknown_array) return false;
  // Dizi <-> skaler: tip uyusmazligini genel denetim soyler.
  if (!got_enum.empty())
    return is_enum_array_tag(want) == is_enum_array_tag(got_enum) && got_enum != want;
  // Adsiz deger: yalniz KESIN duz int / int[] reddedilir. `[]`, `array` ve json
  // TYPE_ARRAY / TYPE_JSON'dur, yani dinamik — serbest.
  if (is_enum_array_tag(want)) return got == TYPE_ARRAY_INT;
  return got == TYPE_INT;
}

static std::string enum_label(DataType t, const std::string &e);

// `Renk[]` elemanina yazma (`rs[i] = x`, `rs[i] *= x`). `want`: elemanin etiketi.
static void check_enum_element_store(TypeInferContext *ctx, const std::string &want, DataType got,
                                     const std::string &got_enum, int line) {
  if (!enum_mismatch(want, got, got_enum)) return;
  report_error(ctx, "Element type mismatch: array holds enum %s, assigned %s at line %d",
               want.c_str(), enum_label(got, got_enum).c_str(), line);
}

static void register_fn_enum(TypeInferContext *ctx, const std::string &name,
                             const FunctionDecl *func) {
  if (func->return_enum_type)
    ctx->fn_return_enum[name] = enum_tag(func->return_type, func->return_enum_type);
  std::vector<std::string> ps;
  bool any = false;
  for (const auto &p : func->parameters) {
    ps.push_back(enum_tag(p.type, p.enum_type));
    any = any || p.enum_type.has_value();
  }
  if (any) ctx->fn_param_enum[name] = std::move(ps);
}

static void set_symbol_enum(TypeInferContext *ctx, const std::string &name,
                            const std::string &en) {
  if (en.empty()) ctx->enum_symbols.erase(name);
  else ctx->enum_symbols[name] = en;
}

static void set_symbol_custom(TypeInferContext *ctx, const std::string &name,
                              const std::string &cname) {
  auto it = ctx->symbols.find(name);
  if (it == ctx->symbols.end()) return;
  if (cname.empty()) it->second.custom_type_name.reset();
  else it->second.custom_type_name = cname;
}

// TYPE_CUSTOM ancak ADI bilinen ve KAYITLI bir struct ise "somut" sayilir.
// Kayitsiz ad (`string s = "x"` — `string` anahtar kelime degil, ozel tip adi
// olarak ayristiriliyor ve kodgen onu tipsiz degisken gibi derliyor; korpusta
// scene3d/strings testi boyle yaziyor) ya da adi cikarilamayan ifade
// BILINMEYEN kalir — yoksa yanlis pozitif.
static bool known_struct(TypeInferContext *ctx, DataType t, const std::string &name) {
  return t == TYPE_CUSTOM && !name.empty() && ctx->struct_types.count(name);
}

static bool custom_mismatch(TypeInferContext *ctx, DataType want, const std::string &want_name,
                            DataType got, const std::string &got_name) {
  const bool ws = known_struct(ctx, want, want_name);
  const bool gs = known_struct(ctx, got, got_name);
  if (!ws && !gs) return false;
  auto dynamic = [&](DataType t, bool is_known_struct) {
    return (t == TYPE_CUSTOM && !is_known_struct) || t == TYPE_JSON || t == TYPE_UNKNOWN ||
           t == TYPE_UNSPECIFIED || t == TYPE_VOID;
  };
  if (ws && gs) return want_name != got_name;
  return !dynamic(want, ws) && !dynamic(got, gs);
}

static std::string type_label(DataType t, const std::string &cname);

// ---- Olmayan struct alani ve eksik `return` (2026-12-27) --------------------
static void check_field_exists(TypeInferContext *ctx, const std::string &sname,
                               const std::string &field, const void *node, int line) {
  auto st = ctx->struct_types.find(sname);
  if (st == ctx->struct_types.end()) return;
  const auto &names = st->second.field_names;
  if (std::find(names.begin(), names.end(), field) != names.end()) return;
  if (ctx->silent || !ctx->field_reported.insert(node).second) return;
  if (!names.empty() && names[0][0] == '$') {   // veri tasiyan enum
    report_error(ctx,
                 tulpar::i18n::tr_en(
                     "'%s' bir enum; '%s' alani dogrudan okunamaz, `match` ile ac (satir %d)",
                     "'%s' is an enum; field '%s' cannot be read directly, use `match` at line %d"),
                 sname.c_str(), field.c_str(), line);
    return;
  }
  std::string list;
  for (const auto &n : names) list += (list.empty() ? "" : ", ") + n;
  report_error(ctx,
               tulpar::i18n::tr_en("'%s' struct'inda '%s' alani yok (alanlar: %s; satir %d)",
                                   "struct '%s' has no field '%s' (fields: %s) at line %d"),
               sname.c_str(), field.c_str(), list.c_str(), line);
}

// Alicinin struct adi; ic ice erisim (`k.ic`) alanin bildirilen tipinden.
static std::string struct_name_of(TypeInferContext *ctx, const ASTNode *expr) {
  const auto *acc = as_node<ArrayAccess>(expr);
  const auto *key = acc ? as_node<StringLiteral>(acc->index.get()) : nullptr;
  if (!key) return custom_name_of(ctx, expr);
  auto st = ctx->struct_types.find(struct_name_of(ctx, acc->object.get()));
  if (st == ctx->struct_types.end()) return "";
  const StructTypeInfo &info = st->second;
  for (size_t i = 0; i < info.field_names.size() && i < info.field_custom_types.size(); i++)
    if (info.field_names[i] == key->value && info.field_types[i] == TYPE_CUSTOM &&
        info.field_custom_types[i])
      return *info.field_custom_types[i];
  return "";
}

// Veri tasiyan enum: oznenin statik tipi ile desenler ayni enum'dan olmali.
// (Tamlik ayristiricida; dinamik/json ozne calisma zamaninda denetlenir.)
static void check_data_enum_match(TypeInferContext *ctx, const MatchExpr *mt) {
  auto is_data_enum = [&](const std::string &n) {
    auto st = ctx->struct_types.find(n);
    return st != ctx->struct_types.end() && !st->second.field_names.empty() &&
           st->second.field_names[0][0] == '$';
  };
  const std::string sname = struct_name_of(ctx, mt->subject.get());
  for (const auto &arm : mt->arms) {
    if (!arm.pattern) continue;
    const auto *obj = as_node<ObjectLiteral>(arm.pattern.get());
    const std::string pname = obj ? obj->type_name : "";
    std::string got;
    if (is_data_enum(pname)) {
      if (sname == pname) continue;
      const DataType t = infer_expr(ctx, mt->subject.get());
      if (!sname.empty()) got = sname;
      else if (t == TYPE_INT || t == TYPE_FLOAT || t == TYPE_BOOL || t == TYPE_STRING ||
               t == TYPE_ARRAY || t == TYPE_ARRAY_INT || t == TYPE_ARRAY_FLOAT ||
               t == TYPE_ARRAY_STR || t == TYPE_ARRAY_BOOL)
        got = datatype_to_string(t);
      if (got.empty()) continue;
      report_error(ctx,
                   tulpar::i18n::tr_en("match: ozne %s, desen '%s' enum'undan — hic eslesmez (satir %d)",
                                       "match: subject is %s but the pattern is of enum '%s' - "
                                       "it can never match at line %d"),
                   got.c_str(), pname.c_str(), mt->loc.line);
    } else if (is_data_enum(sname)) {
      report_error(ctx,
                   tulpar::i18n::tr_en("match: ozne '%s' enum'u; desen `%s.Uye(...)` olmali (satir %d)",
                                       "match: subject is enum '%s'; patterns must be `%s.Member(...)` "
                                       "at line %d"),
                   sname.c_str(), sname.c_str(), mt->loc.line);
    } else {
      continue;
    }
    return;
  }
}

// `p.zz` — yalniz struct adi statik olarak bilinen alicida.
static void check_field_access(TypeInferContext *ctx, const ArrayAccess *acc) {
  const auto *key = as_node<StringLiteral>(acc->index.get());
  if (!key) return;
  const std::string sname = struct_name_of(ctx, acc->object.get());
  if (!sname.empty()) check_field_exists(ctx, sname, key->value, acc, acc->loc.line);
}

// `{ x: 1, zz: 5 }` bir `sname` struct'ina yaziliyor; struct tipli alanlar
// ozyinelemeli.
static void check_struct_literal(TypeInferContext *ctx, const std::string &sname,
                                 const ASTNode *value) {
  const auto *lit = as_node<ObjectLiteral>(value);
  auto st = ctx->struct_types.find(sname);
  if (!lit || st == ctx->struct_types.end()) return;
  const StructTypeInfo &info = st->second;
  for (const auto &f : lit->fields) {
    check_field_exists(ctx, sname, f.first, &f, lit->loc.line);
    for (size_t i = 0; i < info.field_names.size() && i < info.field_custom_types.size(); i++)
      if (info.field_names[i] == f.first && info.field_types[i] == TYPE_CUSTOM &&
          info.field_custom_types[i])
        check_struct_literal(ctx, *info.field_custom_types[i], f.second.get());
  }
}

// Donguyu kiran `break` var mi (ic dongulerinkiler sayilmaz).
static bool breaks_loop(const ASTNode *n) {
  if (!n) return false;
  if (as_node<BreakStatement>(n)) return true;
  if (const auto *b = as_node<Block>(n))
    return std::any_of(b->statements.begin(), b->statements.end(),
                       [](const std::unique_ptr<ASTNode> &s) { return breaks_loop(s.get()); });
  if (const auto *i = as_node<IfStatement>(n))
    return breaks_loop(i->then_branch.get()) || breaks_loop(i->else_branch.get());
  if (const auto *t = as_node<TryCatch>(n))
    return breaks_loop(t->try_block.get()) || breaks_loop(t->catch_block.get()) ||
           breaks_loop(t->finally_block.get());
  return false;
}

// Deyimin SONUNA ulasilamaz mi: her yol `return` / `throw` / `exit()` ile ya da
// kirilmayan sonsuz donguyle bitiyor.
static bool never_falls_through(const ASTNode *n) {
  if (!n) return false;
  if (as_node<ReturnStatement>(n) || as_node<ThrowStatement>(n)) return true;
  if (const auto *b = as_node<Block>(n))
    return std::any_of(
        b->statements.begin(), b->statements.end(),
        [](const std::unique_ptr<ASTNode> &s) { return never_falls_through(s.get()); });
  if (const auto *i = as_node<IfStatement>(n))
    return never_falls_through(i->then_branch.get()) && never_falls_through(i->else_branch.get());
  if (const auto *t = as_node<TryCatch>(n))
    return never_falls_through(t->finally_block.get()) ||
           (never_falls_through(t->try_block.get()) && never_falls_through(t->catch_block.get()));
  if (const auto *w = as_node<WhileLoop>(n)) {
    const auto *b = as_node<BoolLiteral>(w->condition.get());
    const auto *i = as_node<IntLiteral>(w->condition.get());
    return ((b && b->value) || (i && i->value != 0)) && !breaks_loop(w->body.get());
  }
  if (const auto *f = as_node<ForLoop>(n)) return !f->condition && !breaks_loop(f->body.get());
  if (const auto *c = as_node<FunctionCall>(n)) return !c->receiver && c->name == "exit";
  return false;
}

// Donus tipi yazilmis fonksiyonun sonuna dusen yol sessizce 0 donuyor.
static void check_missing_return(TypeInferContext *ctx, const FunctionDecl *func) {
  if (func->return_type == TYPE_VOID || func->return_type == TYPE_UNSPECIFIED ||
      func->return_type == TYPE_UNKNOWN || !func->body || never_falls_through(func->body.get()))
    return;
  const std::string label = type_label(
      func->return_type, func->return_custom_type ? *func->return_custom_type : std::string());
  report_error(ctx,
               tulpar::i18n::tr_en("'%s' fonksiyonu %s donduruyor ama her yol `return` ile "
                                   "bitmiyor; o yolda 0 doner (satir %d)",
                                   "function '%s' returns %s but not every path ends with "
                                   "`return`; such a path yields 0 - declared at line %d"),
               func->name.c_str(), label.c_str(), func->loc.line);
}

// Fonksiyonun donus / parametre struct adlarini kaydet (K061).
static void register_fn_custom(TypeInferContext *ctx, const std::string &name,
                               const FunctionDecl *func) {
  if (func->return_type == TYPE_CUSTOM && func->return_custom_type)
    ctx->fn_return_custom[name] = *func->return_custom_type;
  std::vector<std::string> ps;
  ps.reserve(func->parameters.size());
  bool any = false;
  for (const auto &p : func->parameters) {
    if (p.type == TYPE_CUSTOM && p.custom_type) {
      ps.push_back(*p.custom_type);
      any = true;
    } else {
      ps.push_back("");
    }
  }
  if (any) ctx->fn_param_custom[name] = std::move(ps);
  for (size_t i = 0; i < func->parameters.size(); i++)
    if (func->parameters[i].default_value) {
      ctx->fn_required[name] = static_cast<int>(i);
      break;
    }
  if (!func->type_params.empty()) {
    TypeInferContext::GenericSig g;
    g.type_params = func->type_params;
    for (const auto &p : func->parameters) g.params.push_back(p.generic);
    g.ret = func->return_generic;
    ctx->fn_generic[name] = std::move(g);
  }
}

// Jenerik birlestirme yardimcilari: dizi tipi <-> eleman tipi.
static DataType generic_elem_of(DataType t) {
  switch (t) {
  case TYPE_ARRAY_INT: return TYPE_INT;
  case TYPE_ARRAY_FLOAT: return TYPE_FLOAT;
  case TYPE_ARRAY_STR: return TYPE_STRING;
  case TYPE_ARRAY_BOOL: return TYPE_BOOL;
  case TYPE_ARRAY_JSON: return TYPE_JSON;
  default: return TYPE_UNKNOWN;
  }
}
static DataType generic_array_of(DataType t) {
  switch (t) {
  case TYPE_INT: return TYPE_ARRAY_INT;
  case TYPE_FLOAT: return TYPE_ARRAY_FLOAT;
  case TYPE_STRING: return TYPE_ARRAY_STR;
  case TYPE_BOOL: return TYPE_ARRAY_BOOL;
  case TYPE_JSON: return TYPE_ARRAY_JSON;
  default: return TYPE_ARRAY;
  }
}
static bool generic_is_array(DataType t) {
  return t == TYPE_ARRAY || t == TYPE_ARRAY_INT || t == TYPE_ARRAY_FLOAT || t == TYPE_ARRAY_STR ||
         t == TYPE_ARRAY_BOOL || t == TYPE_ARRAY_JSON;
}

// FONKSİYON REFERANSI: bir üst düzey fonksiyonun adı DEĞER olarak
// kullanıldığında (`var f = selam; call(f)`), çalışma zamanında taşınan şey
// fonksiyonun ADIDIR — bir string. `f + 0` yazınca "selam0" çıkması bunun
// ölçülmüş kanıtı.
//
// Değişken adları ÖNCE bakılıyor: yerel bir `selam` değişkeni aynı adlı
// fonksiyonu gölgeler.
static bool is_function_ref_name(TypeInferContext *ctx,
                                 const std::string &name) {
  if (ctx->symbols.find(name) != ctx->symbols.end()) return false;
  return ctx->functions.find(name) != ctx->functions.end();
}

// İfade, çıplak bir fonksiyon adı mı? (`selam`, `selam()` değil.)
static bool expr_is_function_ref(TypeInferContext *ctx, const ASTNode *expr) {
  const auto *id = as_node<Identifier>(expr);
  return id && is_function_ref_name(ctx, id->name);
}

// ---- KAPSAM ----------------------------------------------------------------
// Sembol tablosu duz (ad -> tip). Kodgen'in `enter_scope`/`exit_scope`una
// karsilik, icteki bildirim ezdigi kaydi saklar ve kapsam bitince geri koyar.
//
// Tablonun TAMAMI degil yalniz icerde BILDIRILEN adlar geri alinir: distaki
// degiskene icerden yapilan etki (`move`, future atamasi) kapsamdan sonra da
// gecerlidir.
//
// for-in dongu degiskeni ve catch degiskeni VariableDecl DEGIL: infer_stmt'teki
// dallari onlari declare_implicit ile kendi ScopeGuard'larinda bildirir.
template <typename Map>
static auto find_entry(const Map &map, const std::string &name) {
  auto it = map.find(name);
  return it == map.end() ? std::nullopt : std::make_optional(it->second);
}

template <typename Map, typename Entry>
static void restore_entry(Map &map, const std::string &name, const Entry &entry) {
  if (entry) map[name] = *entry;
  else map.erase(name);
}

// `name` bu kapsamda bildiriliyor. Tablolara yazilmadan ONCE cagrilir.
static void declare_in_scope(TypeInferContext *ctx, const std::string &name) {
  if (ctx->scopes.empty()) return;   // ust duzey: global, geri alinmaz
  auto &scope = ctx->scopes.back();
  if (scope.count(name)) return;     // ayni kapsamda ikinci bildirim
  scope[name] = {find_entry(ctx->symbols, name), find_entry(ctx->future_symbols, name),
                 find_entry(ctx->enum_symbols, name)};
}

// Ad su an acik bir ic kapsamin yerelini mi gosteriyor? (Ust duzeyde kapsam
// yok, yani global icin hep false.)
static bool is_scoped_local(const TypeInferContext *ctx, const std::string &name) {
  for (const auto &scope : ctx->scopes) {
    auto it = scope.find(name);
    if (it != scope.end() && it->second.bound) return true;
  }
  return false;
}

class ScopeGuard {
public:
  explicit ScopeGuard(TypeInferContext *ctx) : ctx_(ctx) { ctx_->scopes.emplace_back(); }
  ~ScopeGuard() {
    for (const auto &[name, old] : ctx_->scopes.back()) {
      restore_entry(ctx_->symbols, name, old.symbol);
      restore_entry(ctx_->future_symbols, name, old.future);
      restore_entry(ctx_->enum_symbols, name, old.enum_name);
    }
    ctx_->scopes.pop_back();
  }
  ScopeGuard(const ScopeGuard &) = delete;
  ScopeGuard &operator=(const ScopeGuard &) = delete;

private:
  TypeInferContext *ctx_;
};

// Bildirim dugumu olmayan degisken (for-in, catch): ayni adli dis degiskenin
// future/enum izi de bu ada tasinmaz.
static void declare_implicit(TypeInferContext *ctx, const std::string &name, DataType type,
                             const std::string &enum_tag) {
  declare_in_scope(ctx, name);
  typeinfer_add_symbol(ctx, name.c_str(), type);
  ctx->future_symbols.erase(name);
  set_symbol_enum(ctx, name, enum_tag);
}

static bool symbol_is_moved(TypeInferContext *ctx, const std::string &name) {
  auto it = ctx->symbols.find(name);
  if (it == ctx->symbols.end()) {
    return false;
  }
  return it->second.is_moved;
}

// DEGER URETMEYEN builtin'ler. Katalogda TYPE_VOID kayitli olanlardan,
// gercekte deger donduren ama tabloda VOID gorunen istisnalar cikarilarak
// (bkz. infer_expr'deki ozel durumlar) kayit sirasinda doldurulur.
//
// NEDEN AYRI BIR KUME: `TYPE_VOID` bu dosyada CIFT ANLAMLI — hem "deger
// uretmiyor" hem de infer_expr'in "cikaramadim" geri dusumu (son satir
// `return TYPE_VOID;`). Bu yuzden `is_unknown` onu bilinmeyen sayiyor ve
// atama denetimi atlaniyor. Genel davranisi degistirmek her yerde yanlis
// pozitif uretirdi; bunun yerine YALNIZ katalogdan gelen, otoriter "void"
// bilgisini ayri tutuyoruz.
//
// Bu delik gercek bir hataya yol acti: `push` VOID donuyor ve
//   int[] e = [1,2];  e = push(e, 3);
// typecheck'ten GECIYORDU, calisma zamaninda `e` 0 oluyordu. Bir
// eszamanlilik testi tam bu yuzden yanlis sonuc verdi (bkz. Tuzaklar 7a).
// ⚠ NEDEN HALA AYRI BIR KUME (genellestirilemiyor):
// "VOID ise atama hatadir" diye genellestirmek DENENDI ve OLCULDU (2026-09-09):
// 221 dosyanin 77'sinde yanlis pozitif. Sebep, sentinel'in UCUNCU bir anlami:
// parser.cpp:586 donus tipi YAZILMAYAN fonksiyonu TYPE_VOID kaydediyor. Yani
// `func f(n) { return n+1; }` VOID gorunuyor ama deger donduruyor — lib/wings,
// lib/router ve testlerin cogu boyle yaziyor.
//
// Sentinel'in uc anlami:
//   (a) katalogda gercekten deger uretmiyor   -> BU kume, otoriter
//   (b) infer_expr cikaramadi                 -> TYPE_UNKNOWN'a ayrildi (2026-09-09)
//   (c) kullanici fonksiyonunda donus YAZILMAMIS -> HALA VOID, ayrilmadi
//
// (c) ayrilmadan genelleme yapilamaz; ayirmak ya ayri bir sentinel ya da
// govdeden donus tipi cikarimi ister — ikisi de ayri bir is.
static std::set<std::string> &void_builtin_names() {
  static std::set<std::string> s;
  return s;
}

static bool expr_is_void_builtin_call(const ASTNode *expr) {
  const auto *call = as_node<FunctionCall>(expr);
  if (!call) return false;
  return void_builtin_names().count(call->name) > 0;
}

// OLCUM ARACI (gecici): infer_expr'in "cikaramadim" geri dusumu kac kez
// tetikleniyor? TULPAR_TYPEINFER_STATS=1 ile sonda basilir. Bu sayi, VOID
// sentinel'inin asiri yuklenmesinin TEORIK mi yoksa CANLI bir delik mi
// oldugunu soyler: fallback her tetiklendiginde o ifadenin tipi "bilinmiyor"
// olur ve ona yapilan atama DENETLENMEZ.
static long g_infer_fallback_hits = 0;
extern "C" long typeinfer_fallback_hits(void) { return g_infer_fallback_hits; }

static DataType function_return_type(TypeInferContext *ctx, const std::string &name) {
  auto it = ctx->functions.find(name);
  if (it == ctx->functions.end()) {
    // SENTINEL AYRIMI: "bu fonksiyonu tanimiyorum" BILINMEYEN'dir, "deger
    // uretmiyor" DEGIL. Eskiden ikisi de TYPE_VOID donuyordu ve o asiri
    // yukleme yuzunden `e = push(e,3)` gibi atamalar denetimsiz geciyordu.
    return TYPE_UNKNOWN;
  }
  return it->second.return_type;
}

// `==` / `!=` between two different scalar types can never be true: the
// runtime compares the value's type tag first, so `true == 1` is false and —
// the nastier half — `false != 0` is *true*. Nothing about that is visible at
// the call site, which is how `assert(x < y, ...)` silently never failed for
// the entire life of lib/test.tpr: the parameter was declared `int`, the
// caller passed a bool, and `cond == 0` could not hold. Flagging the constant
// comparison is what turns that whole bug family into a compile-time error.
//
// Deliberately conservative, in the same spirit as `cond_acceptable` below:
// only the four scalars are judged, int/float stay mutually comparable
// (numeric promotion makes `1 == 1.0` genuinely true), and anything dynamic
// or unknown (json, structs, arrays, VOID = "no signature entry") is skipped
// rather than guessed at.
static bool is_comparable_scalar(DataType t) {
  return t == TYPE_INT || t == TYPE_FLOAT || t == TYPE_STRING || t == TYPE_BOOL;
}

// `int x = <bool>` is a supported, tested coercion: the AOT backend rewrites
// the VMValue tag from VM_VAL_BOOL to VM_VAL_INT (slot 2 already holds 1/0, so
// it is lossless). Guarded by tests/bool_to_int_coerce.test.tpr.
//
// This used to be scoped to STORES only, because no such rewrite happened at a
// CALL boundary — which is exactly why `assert(x < y, msg)` against an
// `int cond` parameter silently never fired. As of 2026-08-25 the callee's
// parameter prologue runs the SAME coercion (`llvm_coerce_bool_tag_to_int`),
// so the pair is now legal in both positions and this predicate is shared by
// the declaration check and the argument check. Keeping them apart would now
// reject something that provably works.
static bool store_coercible(DataType declared, DataType initializer) {
  return declared == TYPE_INT && initializer == TYPE_BOOL;
}

static bool comparison_is_constant(DataType a, DataType b) {
  if (!is_comparable_scalar(a) || !is_comparable_scalar(b)) {
    return false;
  }
  if (a == b) {
    return false;
  }
  bool a_num = (a == TYPE_INT || a == TYPE_FLOAT);
  bool b_num = (b == TYPE_INT || b == TYPE_FLOAT);
  return !(a_num && b_num);
}

// Ifadenin kayitli struct tipi; struct degilse ya da adi bilinmiyorsa "".
static std::string struct_name_of(TypeInferContext *ctx, DataType type, const ASTNode *expr) {
  if (type != TYPE_CUSTOM) return "";
  const std::string n = custom_name_of(ctx, expr);
  return ctx->struct_types.count(n) ? n : "";
}

// Aritmetik/siralama islenenleri (2026-12-28): dizgi ya da dizi sayi degildir.
static bool is_text_or_array(DataType t) {
  return t == TYPE_STRING || t == TYPE_ARRAY || t == TYPE_ARRAY_INT || t == TYPE_ARRAY_FLOAT ||
         t == TYPE_ARRAY_STR || t == TYPE_ARRAY_BOOL || t == TYPE_ARRAY_JSON;
}
static void report_bad_operands(TypeInferContext *ctx, const BinaryOp *bin, DataType l,
                                DataType r) {
  const char *sp = bin->op == TOKEN_PLUS            ? "+"
                   : bin->op == TOKEN_MINUS         ? "-"
                   : bin->op == TOKEN_MULTIPLY      ? "*"
                   : bin->op == TOKEN_DIVIDE        ? "/"
                   : bin->op == TOKEN_MODULO        ? "%"
                   : bin->op == TOKEN_LESS          ? "<"
                   : bin->op == TOKEN_GREATER       ? ">"
                   : bin->op == TOKEN_LESS_EQUAL    ? "<="
                                                    : ">=";
  report_error(ctx,
               tulpar::i18n::tr_en("'%s' islemi '%s' ile '%s' arasinda tanimli degil; dizgi icin "
                                   "toInt/toFloat, dizi eklemek icin push kullanin - satir %d",
                                   "'%s' is not defined between '%s' and '%s'; use toInt/toFloat "
                                   "for strings, push to add to an array - at line %d"),
               sp, datatype_to_string(l), datatype_to_string(r), bin->loc.line);
}

DataType infer_expr(TypeInferContext *ctx, const ASTNode *expr) {
  if (!expr) {
    return TYPE_VOID;
  }

  if (as_node<IntLiteral>(expr)) {
    return TYPE_INT;
  }
  if (as_node<FloatLiteral>(expr)) {
    return TYPE_FLOAT;
  }
  if (as_node<StringLiteral>(expr)) {
    return TYPE_STRING;
  }
  if (as_node<BoolLiteral>(expr)) {
    return TYPE_BOOL;
  }
  if (as_node<NullLiteral>(expr)) {
    return TYPE_VOID;
  }

  if (const auto *arr = as_node<ArrayLiteral>(expr)) {
    if (arr->elements.empty()) {
      return TYPE_ARRAY;
    }

    DataType elem_type = infer_expr(ctx, arr->elements[0].get());
    for (size_t i = 1; i < arr->elements.size(); ++i) {
      DataType t = infer_expr(ctx, arr->elements[i].get());
      if (!types_compatible(elem_type, t)) {
        return TYPE_ARRAY;
      }
      elem_type = promote_types(elem_type, t);
    }

    switch (elem_type) {
    case TYPE_INT:
      return TYPE_ARRAY_INT;
    case TYPE_FLOAT:
      return TYPE_ARRAY_FLOAT;
    case TYPE_STRING:
      return TYPE_ARRAY_STR;
    case TYPE_BOOL:
      return TYPE_ARRAY_BOOL;
    default:
      return TYPE_ARRAY;
    }
  }

  if (as_node<ObjectLiteral>(expr)) {
    return TYPE_JSON;
  }

  if (const auto *lam = as_node<LambdaExpr>(expr)) {
    auto old_symbols = ctx->symbols;
    auto old_enums = ctx->enum_symbols;
    auto old_ret = ctx->current_return_type;
    ctx->current_return_type = TYPE_UNKNOWN;
    // Lambda'nin `return`u saran fonksiyonun enum donusune gore denetlenmesin.
    const std::string old_ret_enum = std::exchange(ctx->current_return_enum, "");
    for (const auto &param : lam->parameters) {
      TypeSymbol sym = { param.type, param.custom_type, true, false };
      ctx->symbols[param.name] = sym;
      set_symbol_enum(ctx, param.name, enum_tag(param.type, param.enum_type));
    }
    if (lam->body) {
      if (as_node<Block>(lam->body.get())) {
        infer_stmt(ctx, lam->body.get());
      } else {
        infer_expr(ctx, lam->body.get());
      }
    }
    ctx->symbols = old_symbols;
    ctx->enum_symbols = old_enums;
    ctx->current_return_type = old_ret;
    ctx->current_return_enum = old_ret_enum;
    return TYPE_UNKNOWN;
  }

  // `match` TAMLIGI (K027). Konu bir enum ise ve `_` kolu yoksa karsilanmayan
  // uyeler UYARI olarak soylenir (sayilmaz — tamlik bir yazim tercihi olabilir;
  // ama eksik kolda match hicbir kolu calistirmadan geciyor ve bu sessizdi).
  // Kollar ve govdeler BURADA gezilmiyor: match eskiden de denetlenmiyordu,
  // bu degisiklik yeni tip tanisi dogurmasin (korpus tabani).
  if (const auto *mt = as_node<MatchExpr>(expr)) {
    check_data_enum_match(ctx, mt);
    const std::string en = enum_name_of(ctx, mt->subject.get());
    auto members = ctx->enum_members.find(en);
    if (!en.empty() && members != ctx->enum_members.end()) {
      bool reasoned = true;
      std::set<long long> covered;
      for (const auto &arm : mt->arms) {
        if (!arm.pattern) { reasoned = false; break; }   // `_` -> tam
        const auto *lit = as_node<IntLiteral>(arm.pattern.get());
        if (!lit || (!lit->enum_name.empty() && lit->enum_name != en) ||
            lit->enum_name.empty()) {
          reasoned = false;   // baska bicim (degisken, ifade): akil yurutme yok
          break;
        }
        covered.insert(lit->value);
      }
      if (reasoned) {
        std::string missing;
        for (const auto &m : members->second) {
          if (covered.count(m.second)) continue;
          if (!missing.empty()) missing += ", ";
          missing += m.first;
        }
        if (!missing.empty() && !ctx->silent) {
          const char *src = ctx->source_path.empty() ? "<kaynak>" : ctx->source_path.c_str();
          emit_note(mt->loc.line,
                  tulpar::i18n::tr_en(
                      "[typecheck] %s: match (satir %d): '%s' sayiminin su uyeleri "
                      "karsilanmiyor: %s — eslesmeyen degerde HICBIR kol calismaz; "
                      "eksik kollari ya da `_ =>` ekle\n",
                      "[typecheck] %s: match (line %d): enum '%s' members not covered: "
                      "%s - no arm runs for them; add the arms or a `_ =>` arm\n"),
                  src, mt->loc.line, en.c_str(), missing.c_str());
        }
      }
    }
    g_infer_fallback_hits++;   // tip sonucu eskisi gibi "cikarilamadi"
    return TYPE_UNKNOWN;
  }

  if (const auto *id = as_node<Identifier>(expr)) {
    if (symbol_is_moved(ctx, id->name)) {
      report_error(ctx, "Use of moved variable '%s' at line %d", id->name.c_str(),
                   id->loc.line);
    }
    // Fonksiyon adı değer olarak kullanılıyorsa tipi STRING: çalışma
    // zamanında taşınan şey ad. Bunu bilmeden `call(f)` çağrısı "expected
    // str, got int" gibi YANLIŞ YERİ gösteren bir hata veriyordu — sorun
    // `call` değil, referansın `int` bildirilmiş olmasıydı.
    if (is_function_ref_name(ctx, id->name)) {
      return TYPE_STRING;
    }
    // P23 — "cozuldu" ile "baslatildi" ayri seylerdir.
    //
    // Bir fonksiyon govdesi icindeysek sira sorunu YOK: govde cagrildiginda
    // ust duzey coktan kosmustur. Ama UST DUZEY bir deyim, bildirim
    // satirindan once o global'i okuyorsa calisma zamaninda SIFIR gorur.
    // Olculdu (2026-09-11): `print(sayac); int sayac = 5;` -> "0" basiyor,
    // typecheck tek kelime etmiyordu.
    //
    // Tani "bulunamadi" DEMEZ — ad cozuldu, degeri henuz yok. Ikisini ayni
    // cumleye sikistirmak #7'nin hatasi olurdu: okuyan kisi yazim hatasi
    // arar, oysa yapmasi gereken bildirimi yukari tasimak.
    //
    // Acik bir ic kapsamin yereli global degildir: `for (int i = ...) {...}
    // int i = 5;` dogru programdi ve reddediliyordu (2026-12-25).
    if (ctx->current_function_name.empty() && !is_scoped_local(ctx, id->name)) {
      auto it = ctx->global_decl_line.find(id->name);
      if (it != ctx->global_decl_line.end() &&
          !ctx->initialized_globals.count(id->name)) {
        report_error(
            ctx,
            tulpar::i18n::tr_en(
                "'%s' bu satirda HENUZ BASLATILMADI (bildirimi satir %d); "
                "ust duzey deyimler yukaridan asagi kosar, deger su an 0 - "
                "bildirimi kullanimdan once tasi (satir %d)",
                "'%s' is NOT YET INITIALISED here (declared at line %d); "
                "top-level statements run top to bottom, so the value is 0 - "
                "move the declaration above this use at line %d"),
            id->name.c_str(), it->second, id->loc.line);
      }
    }
    return lookup_symbol_type(ctx, id->name);
  }

  if (const auto *bin = as_node<BinaryOp>(expr)) {
    DataType left_type = infer_expr(ctx, bin->left.get());
    DataType right_type = infer_expr(ctx, bin->right.get());
    // K068: `f() + 1` (f async) — promise isaretcisiyle aritmetik.
    if ((bin->op == TOKEN_PLUS || bin->op == TOKEN_MINUS || bin->op == TOKEN_MULTIPLY ||
         bin->op == TOKEN_DIVIDE || bin->op == TOKEN_MODULO) &&
        (is_future_expr(ctx, bin->left.get(), nullptr) ||
         is_future_expr(ctx, bin->right.get(), nullptr))) {
      report_future_misuse(ctx, tulpar::i18n::tr_en("aritmetik", "arithmetic"),
                           bin->loc.line);
    }

    switch (bin->op) {
    case TOKEN_EQUAL:
    case TOKEN_NOT_EQUAL:
    {
      // Struct: ayni tip alan alan karsilastirilir; baska struct tipi ya da
      // skaler/dizgi ile `==` sabittir (json / `var` dinamik — serbest).
      const std::string ln = struct_name_of(ctx, left_type, bin->left.get());
      const std::string rn = struct_name_of(ctx, right_type, bin->right.get());
      if (comparison_is_constant(left_type, right_type) ||
          (!ln.empty() && !rn.empty() && ln != rn) ||
          (!ln.empty() && is_comparable_scalar(right_type)) ||
          (!rn.empty() && is_comparable_scalar(left_type))) {
        report_error(ctx,
                     tulpar::i18n::tr_en(
                         "'%s' ile '%s' karsilastirmasi her zaman %s "
                         "(farkli tipler asla esit olmaz) - satir %d",
                         "comparison between '%s' and '%s' is always %s "
                         "(different types are never equal) at line %d"),
                     ln.empty() ? datatype_to_string(left_type) : ln.c_str(),
                     rn.empty() ? datatype_to_string(right_type) : rn.c_str(),
                     bin->op == TOKEN_EQUAL ? "false" : "true", bin->loc.line);
      }
    }
      return TYPE_BOOL;
    case TOKEN_LESS:
    case TOKEN_GREATER:
    case TOKEN_LESS_EQUAL:
    case TOKEN_GREATER_EQUAL: {
      auto num = [](DataType t) { return t == TYPE_INT || t == TYPE_FLOAT || t == TYPE_BOOL; };
      const bool la = is_text_or_array(left_type), ra = is_text_or_array(right_type);
      if ((la && num(right_type)) || (ra && num(left_type)) ||
          (la && ra && !(left_type == TYPE_STRING && right_type == TYPE_STRING)))
        report_bad_operands(ctx, bin, left_type, right_type);
      return TYPE_BOOL;
    }
    case TOKEN_AND:
    case TOKEN_OR:
      return TYPE_BOOL;

    // BIT ISLEMLERI — yalniz TAMSAYI.
    //
    // `float` operand HATA. Gerekce olcum: codegen bu operatorler icin her
    // operandi `toInt` ile AYNI kurala gore (sifira dogru kirparak) tam
    // sayiya ceviriyor, yani `1.5 & 1` sessizce `1 & 1` oluyordu. Sessiz
    // bir kirpma degil, gorunur bir tani olmali.
    //
    // KASITLI DAR: yalniz FLOAT ve STRING reddediliyor. TYPE_UNKNOWN /
    // TYPE_CUSTOM serbest — degilse tipi bilinmeyen her ifade (shader alt
    // kumesindeki `gl_VertexIndex`, kutulu `var`) yanlis pozitif verirdi.
    // BOOL da serbest: depoda bool->int etiket cevrimi zaten var.
    case TOKEN_BIT_AND:
    case TOKEN_PIPE:
    case TOKEN_BIT_XOR:
    case TOKEN_SHIFT_LEFT:
    case TOKEN_SHIFT_RIGHT: {
      const char *spelling = bin->op == TOKEN_BIT_AND     ? "&"
                             : bin->op == TOKEN_PIPE      ? "|"
                             : bin->op == TOKEN_BIT_XOR   ? "^"
                             : bin->op == TOKEN_SHIFT_LEFT ? "<<"
                                                           : ">>";
      auto bad = [](DataType t) {
        return t == TYPE_FLOAT || t == TYPE_STRING;
      };
      if (bad(left_type) || bad(right_type)) {
        report_error(
            ctx,
            tulpar::i18n::tr_en(
                "'%s' bit islemi yalnizca tamsayi ile calisir ('%s' ve '%s' "
                "verildi) - satir %d",
                "bitwise '%s' works on integers only (got '%s' and '%s') "
                "at line %d"),
            spelling, datatype_to_string(left_type),
            datatype_to_string(right_type), bin->loc.line);
      }
      return TYPE_INT;
    }
    default:
      break;
    }

    // STRUCT ARITMETIGI (2026-10-02). Dilde struct icin islec yok; ama
    // codegen'in iki yolu iki FARKLI sessiz sonuc veriyordu (olculdu):
    //   `p + 5`, `p * 2`, `p - v`   -> 0
    //   `p + v` (var/json), `p + q` -> "P { x: 1, y: 2 }5" dizgisi (#451'den
    //                                  beri; once o da 0)
    // ve typecheck tek kelime etmiyordu. Kural: bilinen bir struct, `+`'nin
    // obur tarafi DIZGI degilse ya da baska bir aritmetik islecin
    // operandiysa tani. Dizgi birlestirmesi (`"p=" + p`, `p + "!"`) serbest
    // — degerin metni tek kurala bagli (#451, Tuzaklar 7j). Tipi dinamik
    // (var/json/bilinmeyen) obur taraf ayri cumleyle: deger calisma
    // zamaninda dizgiyse birlestirme dogru olabilir, niyet acik yazilsin.
    if (bin->op == TOKEN_PLUS || bin->op == TOKEN_MINUS || bin->op == TOKEN_MULTIPLY ||
        bin->op == TOKEN_DIVIDE || bin->op == TOKEN_MODULO) {
      const std::string ln =
          left_type == TYPE_CUSTOM ? custom_name_of(ctx, bin->left.get()) : std::string();
      const std::string rn =
          right_type == TYPE_CUSTOM ? custom_name_of(ctx, bin->right.get()) : std::string();
      const bool ls = known_struct(ctx, left_type, ln);
      const bool rs = known_struct(ctx, right_type, rn);
      if (ls || rs) {
        const char *sp = bin->op == TOKEN_PLUS       ? "+"
                         : bin->op == TOKEN_MINUS    ? "-"
                         : bin->op == TOKEN_MULTIPLY ? "*"
                         : bin->op == TOKEN_DIVIDE   ? "/"
                                                     : "%";
        const DataType ot = ls ? right_type : left_type;
        const std::string &sname = ls ? ln : rn;
        const bool other_struct = ls && rs;
        const bool other_dynamic =
            !other_struct && (ot == TYPE_UNKNOWN || ot == TYPE_JSON || ot == TYPE_UNSPECIFIED ||
                              ot == TYPE_CUSTOM);
        if (bin->op == TOKEN_PLUS && ot == TYPE_STRING) {
          // dizgi birlestirmesi — serbest
        } else if (other_dynamic) {
          report_error(
              ctx,
              tulpar::i18n::tr_en(
                  "struct '%s' ile tipi dinamik ('%s') bir deger arasinda '%s' - "
                  "struct'ta islec yok: deger dizgi degilse sonuc ya 0 ya da "
                  "struct'in metniyle birlesmis bir dizgi olur; birlestirme "
                  "isteniyorsa `toString(...) + ...`, alan islemi isteniyorsa "
                  "alani yazin (`p.x %s ...`) - satir %d",
                  "struct '%s' and a dynamically typed ('%s') value under '%s' "
                  "- structs have no operators: unless the value is a string the "
                  "result is either 0 or a string joined with the struct's text; "
                  "write `toString(...) + ...` to concatenate, or name the field "
                  "(`p.x %s ...`) - at line %d"),
              sname.c_str(), datatype_to_string(ot), sp, sp, bin->loc.line);
        } else {
          report_error(
              ctx,
              tulpar::i18n::tr_en(
                  "struct '%s' ile '%s' arasinda '%s' tanimli degil - struct'ta "
                  "islec yok, sonuc sessizce 0 ya da bir dizgi olurdu; alani "
                  "yazin (`p.x %s ...`) - satir %d",
                  "struct '%s' and '%s' have no '%s' operator - structs have no "
                  "operators, the result would silently be 0 or a string; name "
                  "the field (`p.x %s ...`) - at line %d"),
              sname.c_str(),
              other_struct ? rn.c_str() : datatype_to_string(ot), sp, sp,
              bin->loc.line);
        }
      }
    }

    if (bin->op == TOKEN_PLUS &&
        (left_type == TYPE_STRING || right_type == TYPE_STRING)) {
      return TYPE_STRING;
    }
    // Dizgi/dizi ile aritmetik calisma zamaninda hatadir; tipi belliyse once
    // burada soylensin (2026-12-28).
    if (is_text_or_array(left_type) || is_text_or_array(right_type)) {
      report_bad_operands(ctx, bin, left_type, right_type);
      return TYPE_UNKNOWN;
    }

    return promote_types(left_type, right_type);
  }

  if (const auto *tern = as_node<TernaryOp>(expr)) {
    // Walk the condition for coverage, then unify the two branch types. When
    // both branches agree, that's the ternary's type; otherwise fall back to
    // numeric promotion (int/float) and, failing that, the then-branch type.
    infer_expr(ctx, tern->condition.get());
    DataType then_type = infer_expr(ctx, tern->then_branch.get());
    DataType else_type = infer_expr(ctx, tern->else_branch.get());
    if (then_type == else_type) {
      return then_type;
    }
    return promote_types(then_type, else_type);
  }

  if (const auto *un = as_node<UnaryOp>(expr)) {
    DataType operand_type = infer_expr(ctx, un->operand.get());
    // `await <future>` -> async fonksiyonun bildirilen donus tipi (K068).
    // Future olmayanda kimlik (dil kurali, tests/async.test.tpr).
    if (un->op == TOKEN_AWAIT) {
      DataType inner = TYPE_UNKNOWN;
      // Donus tipi yazilmamis async fonksiyon (`async func f(int x) {...}`)
      // TYPE_UNSPECIFIED kaydediyor; await'in sonucu o zaman DINAMIK. Eskiden
      // UNSPECIFIED oldugu gibi donuyordu: "unknown" diye basiliyor ama
      // "bilinmeyene karsi isaretleme" muafiyetine (TYPE_UNKNOWN) girmiyordu,
      // `func f(): int { var a = await p; return a; }` sahte "Return type
      // mismatch ... got unknown" uyarisi veriyordu (2026-11-30).
      if (is_future_expr(ctx, un->operand.get(), &inner))
        return inner == TYPE_UNSPECIFIED ? TYPE_UNKNOWN : inner;
      return operand_type;
    }
    if (un->op == TOKEN_BANG) {
      return TYPE_BOOL;
    }
    // `~x` — bit DEGIL. Ikili bit islemleriyle ayni kural: float/str hata,
    // sonuc her zaman int.
    if (un->op == TOKEN_BIT_NOT) {
      if (operand_type == TYPE_FLOAT || operand_type == TYPE_STRING) {
        report_error(ctx,
                     tulpar::i18n::tr_en(
                         "'~' bit islemi yalnizca tamsayi ile calisir ('%s' "
                         "verildi) - satir %d",
                         "bitwise '~' works on integers only (got '%s') "
                         "at line %d"),
                     datatype_to_string(operand_type), un->loc.line);
      }
      return TYPE_INT;
    }
    return operand_type;
  }

  if (const auto *call = as_node<FunctionCall>(expr)) {
    if (call->callee) {
      infer_expr(ctx, call->callee.get());
      for (const auto &arg : call->arguments) {
        infer_expr(ctx, arg.get());
      }
      return TYPE_UNKNOWN;
    }

    // Always recurse into arguments so nested calls / expressions get
    // checked even if THIS call is a built-in we don't have a signature
    // for (e.g., `print(add(1))` — print has no signature, but `add(1)`
    // inside it still needs its arg-count checked).
    std::vector<DataType> arg_types;
    std::vector<const ASTNode *> arg_nodes;   // K068 future argumani + K027 enum adi + K061 struct adi
    arg_types.reserve(call->arguments.size() + 1);
    for (const auto &arg : call->arguments) {
      arg_types.push_back(infer_expr(ctx, arg.get()));
      arg_nodes.push_back(arg.get());
    }

    // Method-call dispatch awareness: when the parser saw
    // `<recv>.<name>(args)` it stored `<recv>` in call->receiver and
    // left call->name unmangled. We mirror the codegen-side resolver
    // (`resolve_qualified_call`) so the arg-count / arg-type checks run
    // against the function shape the AOT/VM will actually emit.
    std::string effective_name = call->name;
    if (call->receiver) {
      const DataType receiver_type = receiver_is_type_name(ctx, call)
                                         ? TYPE_UNKNOWN
                                         : infer_expr(ctx, call->receiver.get());
      bool is_method = false;
      effective_name = resolve_call_name(ctx, call, receiver_type, &is_method);
      if (is_method) {
        // Method path: receiver counts as first positional arg.
        arg_types.insert(arg_types.begin(), receiver_type);
        arg_nodes.insert(arg_nodes.begin(), call->receiver.get());
      }
    }

    // `call("ad", ...)` (K009, 2026-09-27): ad bir DIZGI SABITIYSE derleme
    // zamaninda bilinir — kullanici fonksiyonu olmali (yerlesikler call()
    // ile cagrilamaz: calisma zamani `t_<ad>` arar). Eskiden bu yalniz
    // calisma aninda "Fonksiyon bulunamadi 't_yokboyle'" diye patliyordu;
    // ciplak ad bicimi `call(f)` ise zaten derleme hatasi veriyordu. Fazla
    // arguman da dogrudan cagridaki kuralla ayni: hata.
    if (effective_name == "call" && !ctx->user_functions.count("call") &&
        !call->arguments.empty()) {
      if (const auto *lit = as_node<StringLiteral>(call->arguments[0].get())) {
        const std::string &target = lit->value;
        if (target != "main" && !ctx->user_functions.count(target)) {
          report_error(ctx,
                       tulpar::i18n::tr_en(
                           "call(): '%s' adinda bir kullanici fonksiyonu yok (satir %d)",
                           "call(): no user function named '%s' at line %d"),
                       target.c_str(), call->loc.line);
        } else if (target != "main") {
          auto tit = ctx->functions.find(target);
          const int forwarded = static_cast<int>(call->arguments.size()) - 1;
          if (tit != ctx->functions.end() &&
              forwarded > static_cast<int>(tit->second.param_types.size())) {
            report_error(ctx,
                         "Function '%s' expects %d argument(s), got %d at line %d",
                         target.c_str(),
                         static_cast<int>(tit->second.param_types.size()),
                         forwarded, call->loc.line);
          }
        }
      }
    }

    // `to_struct(j, "Ad")` (K133): hedef tip derleme zamaninda bilinmeli.
    if (effective_name == "to_struct" && !ctx->user_functions.count("to_struct")) {
      const auto *lit = call->arguments.size() == 2
                            ? as_node<StringLiteral>(call->arguments[1].get())
                            : nullptr;
      if (!lit) {
        report_error(ctx,
                     tulpar::i18n::tr_en(
                         "to_struct(json, \"Ad\"): ikinci arguman struct adini veren bir "
                         "dizgi SABITI olmali (satir %d)",
                         "to_struct(json, \"Name\"): the second argument must be a string "
                         "LITERAL naming a struct at line %d"),
                     call->loc.line);
      } else if (!ctx->struct_types.count(lit->value)) {
        report_error(ctx,
                     tulpar::i18n::tr_en("to_struct: '%s' adinda bir struct yok (satir %d)",
                                         "to_struct: no struct named '%s' at line %d"),
                     lit->value.c_str(), call->loc.line);
      }
    }

    // K027: `push(rs, x)` / `rs.push(x)` — diziye YAZMA. Katalogdaki imza
    // (UNKNOWN, UNKNOWN) eleman tipini tasimiyor.
    if (effective_name == "push" && !ctx->user_functions.count("push") && arg_nodes.size() == 2) {
      const std::string at = enum_name_of(ctx, arg_nodes[0]);
      if (is_enum_array_tag(at)) {
        const std::string want = enum_elem_tag(at);
        const std::string ve = enum_name_of(ctx, arg_nodes[1]);
        if (enum_mismatch(want, arg_types[1], ve))
          report_error(ctx, "Argument %d of '%s': expected enum %s, got %s at line %d", 2,
                       call->name.c_str(), want.c_str(), enum_label(arg_types[1], ve).c_str(),
                       call->loc.line);
      }
    }

    // User-defined function call: check arg count + arg types against the
    // signature we registered during the pre-pass. Built-ins are not in
    // ctx->functions and are skipped — their argument contracts are too
    // varied to model here without a dedicated catalogue.
    auto sig_it = ctx->functions.find(effective_name);
    // JENERIK: T -> cagri yerinde baglanan somut tip (donus tipini de verir).
    std::map<std::string, DataType> gbind;
    const TypeInferContext::GenericSig *gsig = nullptr;
    if (auto git = ctx->fn_generic.find(effective_name); git != ctx->fn_generic.end())
      gsig = &git->second;
    if (gsig) {
      // Acik tip argumanlari (`ilk<int>(xs)`): T once bunlara baglanir; arguman
      // celiskisi asagidaki birlestirmede "hem ... hem ..." diye raporlanir.
      for (size_t i = 0; i < call->type_args.size() && i < gsig->type_params.size(); i++) {
        DataType ta = call->type_args[i];
        if (ta != TYPE_UNKNOWN && ta != TYPE_CUSTOM && ta != TYPE_UNSPECIFIED)
          gbind[gsig->type_params[i]] = ta;
      }
      for (size_t i = 0; i < arg_types.size() && i < gsig->params.size(); i++) {
        const std::string &g = gsig->params[i];
        if (g.empty()) continue;
        const bool arr = g.size() > 2 && g.compare(g.size() - 2, 2, "[]") == 0;
        const std::string tp = arr ? g.substr(0, g.size() - 2) : g;
        DataType a = arg_types[i];
        if (a == TYPE_UNKNOWN || a == TYPE_UNSPECIFIED || a == TYPE_VOID) continue;
        DataType elem = a;
        if (arr) {
          if (!generic_is_array(a)) continue;  // dizi olmayan arguman: normal parametre denetimi raporlar
          elem = generic_elem_of(a);
          if (elem == TYPE_UNKNOWN) continue;  // tipsiz dizi: baglama yok
        } else if (a == TYPE_CUSTOM) {
          continue;  // struct adlari ayri izleniyor (K061); v1 baglamaz
        }
        auto it = gbind.find(tp);
        if (it == gbind.end()) {
          gbind[tp] = elem;
        } else if (it->second != elem) {
          char gm[512];
          if (tulpar::i18n::is_turkish_locale())
            snprintf(gm, sizeof gm,
                     "'%s' cagrisinda tip parametresi %s hem %s hem %s olarak cikarildi (arguman %d) satir %d",
                     call->name.c_str(), tp.c_str(), datatype_to_string(it->second),
                     datatype_to_string(elem), (int)i + 1, call->loc.line);
          else
            snprintf(gm, sizeof gm,
                     "Type parameter %s of '%s' inferred as both %s and %s (argument %d) at line %d",
                     tp.c_str(), call->name.c_str(), datatype_to_string(it->second),
                     datatype_to_string(elem), (int)i + 1, call->loc.line);
          report_error(ctx, "%s", gm);
        }
      }
    }
    if (sig_it != ctx->functions.end()) {
      const FunctionSignature &sig = sig_it->second;
      const int expected = static_cast<int>(sig.param_types.size());
      const int got = static_cast<int>(arg_types.size());
      // Too MANY args is an error; too FEW is allowed — the codegen pads the
      // missing trailing slots with a default (0), which is what lets
      // `serve()` stand in for `serve(<default port>)`.
      // `call(name, ...)` is genuinely variadic (it forwards a callee's args by
      // name), so registering it with one param must not flag the extra args.
      // `call(name, ...)` çağrılanın argümanlarını adıyla iletiyor,
      // `print(...)` de istediği kadar değer alıyor: ikisi de gerçekten
      // değişken argümanlı, tek parametreyle kaydedilip burada muaf.
      const bool is_variadic_builtin =
          (effective_name == "call" || effective_name == "print" ||
           effective_name == "gather");
      if (got > expected && !is_variadic_builtin) {
        report_error(ctx,
                     "Function '%s' expects %d argument(s), got %d at line %d",
                     call->name.c_str(), expected, got, call->loc.line);
      } else {
        // Varsayilan parametreli fonksiyonda varsayilani OLMAYAN arguman
        // atlanamaz (varsayilansiz fonksiyonda eksik arguman 0 olmaya devam).
        if (auto rq = ctx->fn_required.find(effective_name);
            rq != ctx->fn_required.end() && got < rq->second)
          report_error(ctx, "Function '%s' expects at least %d argument(s), got %d at line %d",
                       call->name.c_str(), rq->second, got, call->loc.line);
        // Same unknown-aware tolerance as VarDecl/Assignment: if either side
        // is unknown (TYPE_VOID/UNKNOWN/CUSTOM) we don't flag — better a
        // false negative than a false positive while the catalogue grows.
        auto is_unknown = [](DataType t) {
          return t == TYPE_UNKNOWN || t == TYPE_CUSTOM ||
             t == TYPE_UNSPECIFIED;
        };
        // Polymorphism categories for select built-ins. The catalog
        // registers these with TYPE_UNKNOWN to keep the storage shape
        // simple, so the call-site check folds the category in here
        // rather than extending FunctionSignature with overload sets.
        // Only fires when the registered param IS the wildcard — user
        // functions named `len`/`abs` (rare but legal) keep their own
        // declared types.
        auto is_collection = [](DataType t) {
          // `length(json)` returns the key count (matches Python's
          // `len({})`, JS's `Object.keys(o).length`). Originally `json`
          // was rejected here because the runtime returned 0; now both
          // VM and AOT count keys, so accept json as a collection too.
          return t == TYPE_STRING || t == TYPE_ARRAY ||
                 t == TYPE_ARRAY_INT || t == TYPE_ARRAY_FLOAT ||
                 t == TYPE_ARRAY_STR || t == TYPE_ARRAY_BOOL ||
                 t == TYPE_ARRAY_JSON || t == TYPE_JSON;
        };
        auto is_numeric = [](DataType t) {
          return t == TYPE_INT || t == TYPE_FLOAT;
        };
        const bool poly_collection =
            (call->name == "len" || call->name == "length");
        const bool poly_numeric = (call->name == "abs");

        // Bounded by `got`: with default-arg padding `got` may be < expected,
        // and arg_types only holds the supplied args.
        for (int i = 0; i < got && i < expected; ++i) {
          DataType param_type = sig.param_types[i];
          DataType arg_type = arg_types[i];

          // K068: future, somut tipli parametreye await'siz.
          if (i < (int)arg_nodes.size() && concrete_slot(param_type) &&
              is_future_expr(ctx, arg_nodes[i], nullptr)) {
            char w[160];
            snprintf(w, sizeof w,
                     tulpar::i18n::tr_en("'%s' cagrisi, arguman %d", "call '%s', argument %d"),
                     call->name.c_str(), i + 1);
            report_future_misuse(ctx, w, call->loc.line);
            continue;
          }
          // K027: enum parametre.
          {
            auto pe = ctx->fn_param_enum.find(effective_name);
            if (pe != ctx->fn_param_enum.end() && i < (int)pe->second.size() &&
                i < (int)arg_nodes.size()) {
              const std::string ae = enum_name_of(ctx, arg_nodes[i]);
              if (enum_mismatch(pe->second[i], arg_type, ae)) {
                report_error(ctx, "Argument %d of '%s': expected enum %s, got %s at line %d",
                             i + 1, call->name.c_str(), pe->second[i].c_str(),
                             enum_label(arg_type, ae).c_str(), call->loc.line);
                continue;
              }
            }
          }

          // K061: struct parametre / arguman (bkz. custom_mismatch).
          {
            std::string pname, aname;
            auto pit = ctx->fn_param_custom.find(effective_name);
            if (pit != ctx->fn_param_custom.end() && i < (int)pit->second.size())
              pname = pit->second[i];
            if (i < (int)arg_nodes.size()) {
              aname = custom_name_of(ctx, arg_nodes[i]);
              check_struct_literal(ctx, pname, arg_nodes[i]);
            }
            if (custom_mismatch(ctx, param_type, pname, arg_type, aname)) {
              report_error(ctx, "Argument %d of '%s': expected %s, got %s at line %d", i + 1,
                           call->name.c_str(), type_label(param_type, pname).c_str(),
                           type_label(arg_type, aname).c_str(), call->loc.line);
              continue;
            }
          }
          // Polymorphic position with concrete arg → use category check
          // instead of the wildcard-skip default. Struct da "somut" (K061):
          // `abs(p)` / `len(p)` anlamsiz.
          if (param_type == TYPE_UNKNOWN && i == 0 &&
              (!is_unknown(arg_type) ||
               (i < (int)arg_nodes.size() &&
                known_struct(ctx, arg_type, custom_name_of(ctx, arg_nodes[i]))))) {
            const std::string alabel = type_label(
                arg_type, i < (int)arg_nodes.size() ? custom_name_of(ctx, arg_nodes[i]) : "");
            if (poly_collection && !is_collection(arg_type)) {
              report_error(ctx,
                           "Argument %d of '%s': expected string, array or json, got %s at line %d",
                           i + 1, call->name.c_str(), alabel.c_str(), call->loc.line);
              continue;
            }
            if (poly_numeric && !is_numeric(arg_type)) {
              report_error(ctx,
                           "Argument %d of '%s': expected int or float, got %s at line %d",
                           i + 1, call->name.c_str(), alabel.c_str(), call->loc.line);
              continue;
            }
          }

          // `f(true)` into an `int` parameter: the callee prologue rewrites
          // the tag, same as a store. See store_coercible.
          if (!is_unknown(param_type) && !is_unknown(arg_type) &&
              !store_coercible(param_type, arg_type) &&
              !types_compatible(param_type, arg_type)) {
            report_error(ctx,
                         "Argument %d of '%s': expected %s, got %s at line %d",
                         i + 1, call->name.c_str(),
                         datatype_to_string(param_type),
                         datatype_to_string(arg_type), call->loc.line);
          }
        }
      }
    }

    if (effective_name.empty()) return TYPE_UNKNOWN;   // belirsiz yontem (K003)
    if (gsig && !gsig->ret.empty()) {
      const bool arr = gsig->ret.size() > 2 && gsig->ret.compare(gsig->ret.size() - 2, 2, "[]") == 0;
      auto it = gbind.find(arr ? gsig->ret.substr(0, gsig->ret.size() - 2) : gsig->ret);
      if (it == gbind.end()) return arr ? TYPE_ARRAY : TYPE_UNKNOWN;
      return arr ? generic_array_of(it->second) : it->second;
    }
    DataType ret = function_return_type(ctx, effective_name);
    if (ret == TYPE_VOID && effective_name.find('.') == std::string::npos &&
        call->name != "print" && call->name != "println") {
      if (call->name == "len")
        return TYPE_INT;
      if (call->name == "to_string")
        return TYPE_STRING;
      if (call->name == "to_int")
        return TYPE_INT;
      if (call->name == "to_float")
        return TYPE_FLOAT;
      if (call->name == "input")
        return TYPE_STRING;
      if (call->name == "clock_ms")
        return TYPE_FLOAT;
      if (call->name == "abs" || call->name == "sqrt" || call->name == "floor" ||
          call->name == "ceil") {
        return TYPE_FLOAT;
      }
    }
    return ret;
  }

  if (const auto *access = as_node<ArrayAccess>(expr)) {
    {
      size_t fi = 0;
      if (const StructTypeInfo *st = tuple_field_of(ctx, expr, &fi)) return st->field_types[fi];
    }
    DataType arr_type = infer_expr(ctx, access->object.get());
    check_field_access(ctx, access);
    // `xs.length` / `s.length` (2026-12-28): alan yok, calisma zamaninda hata.
    // `arrayJson` eskiden beri json nesnesi yerine de yaziliyor (lib/async): haric.
    if (is_text_or_array(arr_type) && arr_type != TYPE_ARRAY_JSON) {
      if (const auto *key = as_node<StringLiteral>(access->index.get())) {
        report_error(ctx,
                     tulpar::i18n::tr_en("'%s' degerinin '%s' adli alani yok; uzunluk icin len(x) "
                                         "yazin - satir %d",
                                         "a value of type '%s' has no field '%s'; for the length "
                                         "write len(x) - at line %d"),
                     datatype_to_string(arr_type), key->value.c_str(), access->loc.line);
        return TYPE_UNKNOWN;
      }
    }
    switch (arr_type) {
    case TYPE_ARRAY_INT:
      return TYPE_INT;
    case TYPE_ARRAY_FLOAT:
      return TYPE_FLOAT;
    case TYPE_ARRAY_STR:
      return TYPE_STRING;
    case TYPE_ARRAY_BOOL:
      return TYPE_BOOL;
    case TYPE_STRING:
      return TYPE_STRING;
    default:
      g_infer_fallback_hits++;
      return TYPE_UNKNOWN;   // "cikaramadim" — bkz. sentinel ayrimi notu
    }
  }

  g_infer_fallback_hits++;
  return TYPE_UNKNOWN;       // "cikaramadim" — bkz. sentinel ayrimi notu
}

void infer_stmt(TypeInferContext *ctx, const ASTNode *stmt) {
  if (!stmt) {
    return;
  }
  // `enum` bildirimi ayristiricida cozuluyor (uyeler literal'e katlandi,
  // tip adi int'e cozuldu); burada denetlenecek bir sey yok. Dusseydi
  // asagidaki ifade-deyimi yoluna giderdi.
  if (as_node<EnumDecl>(stmt)) {
    return;
  }

  if (const auto *decl = as_node<VariableDecl>(stmt)) {
    declare_in_scope(ctx, decl->name);
    DataType declared_type = decl->data_type;
    // Validate custom-typed declarations: `Point p;` / `Point p = ...;`
    // referencing a user-defined struct must point at a registered
    // type. Catches typos (`Pont p;`) at typecheck time before codegen
    // emits opaque "field not found" diagnostics. Skipped silently if
    // the type system runs in warning mode and the lookup fails — the
    // strict mode (Plan 03) is what turns this into an exit-blocking
    // error.
    // `f32` / `i32` (K037/K035) yalniz struct ALANI tipi (4 bayt depolama).
    // Yerel olarak hicbir anlami yok — kodgen onu tipsiz degisken diye
    // derliyor; import olsa da soylensin.
    if (decl->data_type == TYPE_CUSTOM && decl->custom_type.has_value() &&
        (*decl->custom_type == "f32" || *decl->custom_type == "i32") &&
        !ctx->struct_types.count(*decl->custom_type)) {
      report_error(ctx,
                   tulpar::i18n::tr_en(
                       "'%s' yalniz struct alani tipi (4 bayt depolama); '%s' yereli icin "
                       "'%s' kullanin (satir %d)",
                       "'%s' is only a struct field type (4-byte storage); local '%s' "
                       "should use '%s' at line %d"),
                   decl->custom_type->c_str(), decl->name.c_str(),
                   *decl->custom_type == "f32" ? "float" : "int", decl->loc.line);
    } else if (decl->data_type == TYPE_CUSTOM && decl->custom_type.has_value() &&
        !ctx->struct_types.count(decl->custom_type.value()) &&
        !ctx->has_imports) {
      report_error(ctx, "Unknown type '%s' in declaration of '%s' at line %d",
                   decl->custom_type.value().c_str(), decl->name.c_str(),
                   decl->loc.line);
    }
    // Y1: `var x = e;` TAM OLARAK `T x = e;` demektir (T = infer(e)).
    // Once `var` TYPE_UNKNOWN olarak kaliyordu, yani degisken DINAMIK dogup
    // dinamik kaliyordu: `var b = [1,2]; b = 5;` typecheck'ten geciyordu.
    // Dilin "statik tipli" iddiasi ile deyimsel kullanim (tutorial'in hemen
    // her satiri `var`) boylece ayrisiyordu. Artik `var` cikarildigi tipte
    // dogar ve o tipte kalir; gercekten dinamik bir deger isteyen `json`
    // kullanir — o tipin dinamikligi belgelenmis bir ozellik.
    //
    // infer(e) cozulemezse degisken UNKNOWN dogar ve bugunku gibi denetimsiz
    // kalir (gurultulu hata yerine sessiz gecis) — bunu HATAYA cevirmek ayri
    // bir karar, once infer kapsaminin olculmesi gerekiyor.
    // K068: baslatici bir FUTURE (await'siz async cagri / future degisken).
    {
      DataType inner = TYPE_UNKNOWN;
      if (decl->initializer && is_future_expr(ctx, decl->initializer.get(), &inner)) {
        infer_expr(ctx, decl->initializer.get());   // argumanlar yine denetlensin
        set_symbol_enum(ctx, decl->name, "");
        if (concrete_slot(declared_type)) {
          const std::string w = std::string(tulpar::i18n::tr_en("'", "declaration of '")) +
                                decl->name + tulpar::i18n::tr_en("' bildirimi", "'");
          report_future_misuse(ctx, w.c_str(), decl->loc.line);
          typeinfer_add_symbol(ctx, decl->name.c_str(), declared_type);
          ctx->future_symbols.erase(decl->name);
        } else {
          // `var p = f();` / `json p = f();`: p bir future tutar; `await p` -> T.
          typeinfer_add_symbol(ctx, decl->name.c_str(),
                               declared_type == TYPE_JSON ? TYPE_JSON : TYPE_UNKNOWN);
          ctx->future_symbols[decl->name] = inner;
        }
        return;
      }
      ctx->future_symbols.erase(decl->name);
    }
    // Baslatici BIR KEZ cikarilir. Eskiden `var x = e;` icin e iki kez
    // gezildi ve icindeki her tani IKI KEZ basildi (olculdu 2026-09-27:
    // `var ikiz = sayac * 2;` "NOT YET INITIALISED" satirini iki kez basiyor,
    // tani sayaci 2 diyordu).
    DataType init_type = TYPE_UNKNOWN;
    if (decl->initializer) init_type = infer_expr(ctx, decl->initializer.get());
    // Struct adi (K061): acik `Nokta p` -> bildirilen ad; `var p = mk()` ->
    // baslaticinin adi.
    std::string declared_cname =
        (decl->data_type == TYPE_CUSTOM && decl->custom_type) ? *decl->custom_type : "";
    if (decl->initializer) check_struct_literal(ctx, declared_cname, decl->initializer.get());
    const std::string init_cname =
        decl->initializer ? custom_name_of(ctx, decl->initializer.get()) : std::string();
    if ((declared_type == TYPE_VOID || declared_type == TYPE_UNKNOWN) &&
        decl->initializer) {
      declared_type = init_type;
      if (declared_type == TYPE_CUSTOM) declared_cname = init_cname;
    }
    if (decl->initializer) {
      if (custom_mismatch(ctx, declared_type, declared_cname, init_type, init_cname)) {
        report_error(ctx, "Type mismatch in declaration of '%s': expected %s, got %s at line %d",
                     decl->name.c_str(), type_label(declared_type, declared_cname).c_str(),
                     type_label(init_type, init_cname).c_str(), decl->loc.line);
        typeinfer_add_symbol(ctx, decl->name.c_str(), declared_type);
        if (declared_type == TYPE_CUSTOM) set_symbol_custom(ctx, decl->name, declared_cname);
        return;
      }
      // Skip the check when either side is unknown: TYPE_VOID often means
      // "expression returns from a built-in we haven't catalogued";
      // TYPE_CUSTOM means a user-declared struct whose field set typeinfer
      // doesn't track here, and TYPE_UNKNOWN is the explicit `var x = …`
      // / `degisken x = …` form. Conservative on purpose — a future PR
      // can tighten once the builtin catalogue and custom-type tracking
      // are richer.
      auto is_unknown = [](DataType t) {
        return t == TYPE_UNKNOWN || t == TYPE_CUSTOM ||
           t == TYPE_UNSPECIFIED ||
               t == TYPE_JSON;
      };
      // FONKSİYON REFERANSINI `int`'e yazmak: çalışıyor (referans zaten bir
      // string, `call` onu adıyla buluyor) ama yazılan tip yalan ve hata
      // BAŞKA yerde patlıyordu — `call(f)` satırında "expected str, got int".
      // Suçlu satırı ve çareyi burada söylüyoruz.
      if (expr_is_function_ref(ctx, decl->initializer.get()) &&
          declared_type != TYPE_STRING && !is_unknown(declared_type)) {
        report_error(ctx,
                     tulpar::i18n::tr_en(
                         "'%s' bir FONKSIYON REFERANSI ama '%s' olarak "
                         "bildirilmis - 'var' kullan (satir %d)",
                         "'%s' is a FUNCTION REFERENCE but declared as '%s' "
                         "- use 'var' at line %d"),
                     decl->name.c_str(), datatype_to_string(declared_type),
                     decl->loc.line);
        // Değişken GERÇEKTE ne tutuyorsa onunla kaydediliyor. Bildirilen
        // yalanı taşımak, sonraki her kullanımda ("call(f) expected str, got
        // int") ikinci bir hata üretirdi — asıl sorunu zaten söyledik,
        // ardından gelen gürültü yalnız suçluyu gizler.
        typeinfer_add_symbol(ctx, decl->name.c_str(), TYPE_STRING);
        return;
      } else if (!is_unknown(declared_type) && !is_unknown(init_type) &&
          !store_coercible(declared_type, init_type) &&
          !types_compatible(declared_type, init_type)) {
        size_t fi = 0;
        if (tuple_field_of(ctx, decl->initializer.get(), &fi)) {
          // Coklu bildirim (oyun geri bildirimi #7): `bool bas, px, py = f();`
          // ucunu de bool yapar — tipi yazilmayan ad ILK adin tipini alir
          // (C'deki `int a, b;` gibi; degistirmek `float a, b = f()`yi
          // (float, int) donen f icin sessizce int'e cevirirdi). Tani bu
          // satirda ve cozumu soyler; eskiden ilk ATAMA satirinda
          // "expected bool, got float" diye cikiyordu.
          report_error(ctx,
                       tulpar::i18n::tr_en(
                           "Type mismatch in declaration of '%s': expected %s, got %s at line "
                           "%d — coklu bildirimin %zu. degeri %s; tipi yazilmayan ad ILK adin "
                           "tipini alir: tipini yazin (`..., %s %s = ...`) ya da `var` kullanin",
                           "Type mismatch in declaration of '%s': expected %s, got %s at line "
                           "%d — value %zu of the tuple is %s; a name without its own type "
                           "takes the FIRST name's type: write its type (`..., %s %s = ...`) "
                           "or use `var`"),
                       decl->name.c_str(), datatype_to_string(declared_type),
                       datatype_to_string(init_type), decl->loc.line, fi + 1,
                       datatype_to_string(init_type), datatype_to_string(init_type),
                       decl->name.c_str());
        } else {
          report_error(ctx, "Type mismatch in declaration of '%s': expected %s, got %s at line %d",
                       decl->name.c_str(), datatype_to_string(declared_type),
                       datatype_to_string(init_type), decl->loc.line);
        }
      } else if (decl->enum_type) {
        // K027: nominal enum (bkz. enum_mismatch).
        const std::string want = enum_tag(declared_type, decl->enum_type);
        const std::string ie = enum_name_of(ctx, decl->initializer.get());
        if (enum_mismatch(want, init_type, ie)) {
          report_error(ctx, "Type mismatch in declaration of '%s': expected enum %s, got %s at line %d",
                       decl->name.c_str(), want.c_str(),
                       enum_label(init_type, ie).c_str(), decl->loc.line);
        }
      }
    }
    typeinfer_add_symbol(ctx, decl->name.c_str(), declared_type);
    // Sembolun enum etiketi: acik `Renk r` / `Renk[] rs` ya da baslaticidan (`var`).
    set_symbol_enum(ctx, decl->name,
                    decl->enum_type ? enum_tag(declared_type, decl->enum_type)
                    : (decl->data_type == TYPE_UNKNOWN || decl->data_type == TYPE_VOID) &&
                              decl->initializer
                        ? enum_name_of(ctx, decl->initializer.get())
                        : "");
    if (declared_type == TYPE_CUSTOM) set_symbol_custom(ctx, decl->name, declared_cname);
    return;
  }

  // BILESIK ATAMA. Degisken hedefli bicim (`x &= y`) ayristiricida
  // `x = x & y` olarak seker aciliyor ve BinaryOp yolundan zaten deneteniyor;
  // buraya YALNIZ eleman hedefli bicim (`a[i] &= y`) dusuyor. Denetim
  // olmadan iki yol AYRISIYORDU: `x &= 2.5` uyari veriyor, `a[0] &= 2.5`
  // sessizce geciyordu (olculdu 2026-09-16). Ayni dilde ayni islemin iki
  // yazimi ayni seyi soylemeli.
  if (const auto *ca = as_node<CompoundAssign>(stmt)) {
    const bool bitwise =
        ca->op == TOKEN_BIT_AND_EQUAL || ca->op == TOKEN_BIT_OR_EQUAL ||
        ca->op == TOKEN_BIT_XOR_EQUAL || ca->op == TOKEN_SHIFT_LEFT_EQUAL ||
        ca->op == TOKEN_SHIFT_RIGHT_EQUAL;
    DataType lt = TYPE_UNKNOWN;
    if (ca->target) {
      if (const auto *acc = as_node<ArrayAccess>(ca->target.get())) {
        // Eleman tipi kabin tipinden gelir; `int[]` -> int.
        check_field_access(ctx, acc);
        switch (infer_expr(ctx, acc->object.get())) {
        case TYPE_ARRAY_INT:   lt = TYPE_INT;    break;
        case TYPE_ARRAY_FLOAT: lt = TYPE_FLOAT;  break;
        case TYPE_ARRAY_STR:   lt = TYPE_STRING; break;
        case TYPE_ARRAY_BOOL:  lt = TYPE_BOOL;   break;
        default: break;
        }
      }
    } else if (!ca->name.empty()) {
      lt = lookup_symbol_type(ctx, ca->name);
    }
    const DataType rt = infer_expr(ctx, ca->value.get());
    if (bitwise) {
      const char *spelling = ca->op == TOKEN_BIT_AND_EQUAL      ? "&="
                             : ca->op == TOKEN_BIT_OR_EQUAL     ? "|="
                             : ca->op == TOKEN_BIT_XOR_EQUAL    ? "^="
                             : ca->op == TOKEN_SHIFT_LEFT_EQUAL ? "<<="
                                                                : ">>=";
      // BinaryOp yolundaki ile AYNI darlik: yalniz float/string reddediliyor.
      auto bad = [](DataType t) { return t == TYPE_FLOAT || t == TYPE_STRING; };
      if (bad(lt) || bad(rt)) {
        report_error(
            ctx,
            tulpar::i18n::tr_en(
                "'%s' bit islemi yalnizca tamsayi ile calisir ('%s' ve '%s' "
                "verildi) - satir %d",
                "bitwise '%s' works on integers only (got '%s' and '%s') "
                "at line %d"),
            spelling, datatype_to_string(lt), datatype_to_string(rt),
            ca->loc.line);
        return;
      }
    }
    // K027: `rs[0] *= 2` ile `rs[0] = rs[0] * 2` ayni seyi soylemeli. `+=` /
    // `-=` duz int ile enum'da kalir (bkz. enum_tag_of_sum).
    if (ca->target && lt == TYPE_INT) {
      const std::string want = enum_name_of(ctx, ca->target.get());
      const bool plus = ca->op == TOKEN_PLUS_EQUAL;
      const std::string res =
          plus || ca->op == TOKEN_MINUS_EQUAL
              ? enum_tag_of_sum(plus, want, enum_name_of(ctx, ca->value.get()))
              : "";
      check_enum_element_store(ctx, want, promote_types(lt, rt), res, ca->loc.line);
    }
    return;
  }

  if (const auto *assign = as_node<Assignment>(stmt)) {
    // KARMASIK HEDEF (`a[i] = x`, `o.f = y`): `name` bos, hedef bir ifade.
    // P22 (2026-09-09) bu yolun HIC denetlenmedigini gosterdi:
    //   str[] s = ["a"];  s[0] = 5;   -> typecheck OK, program "5" basiyor
    //   int[] n = [1];    n[0] = "abc"; -> typecheck OK
    // Yani `str[]` eleman tipini atamada zorlamiyordu. Kapsam: yalniz
    // ArrayAccess hedefi ve YALNIZ tipli dizi kaplari; `json` bilerek disarida
    // (dinamik olmasi belgelenmis bir ozellik), string indeksi de disarida.
    if (assign->name.empty() && assign->target) {
      if (const auto *acc = as_node<ArrayAccess>(assign->target.get())) {
        DataType cont = infer_expr(ctx, acc->object.get());
        check_field_access(ctx, acc);
        DataType want = TYPE_UNKNOWN;
        switch (cont) {
        case TYPE_ARRAY_INT:   want = TYPE_INT;    break;
        case TYPE_ARRAY_FLOAT: want = TYPE_FLOAT;  break;
        case TYPE_ARRAY_STR:   want = TYPE_STRING; break;
        case TYPE_ARRAY_BOOL:  want = TYPE_BOOL;   break;
        default: break;
        }
        DataType got = infer_expr(ctx, assign->value.get());
        // Bilinen struct (TYPE_CUSTOM) artik muaf degil (K061): `int[]`
        // elemanina struct yazmak anlamsiz. Kayitsiz ozel tip adi muaf kalir.
        const bool got_unknown_custom =
            got == TYPE_CUSTOM &&
            !known_struct(ctx, got, custom_name_of(ctx, assign->value.get()));
        if (want != TYPE_UNKNOWN && got != TYPE_UNKNOWN && !got_unknown_custom &&
            got != TYPE_UNSPECIFIED &&
            !store_coercible(want, got) && !types_compatible(want, got)) {
          report_error(ctx,
                       "Element type mismatch: array holds %s, assigned %s at line %d",
                       datatype_to_string(want), datatype_to_string(got),
                       assign->loc.line);
        } else {
          // K027: `rs[0] = 5` / `rs[0] = Sekil.KARE` (rs: Renk[]).
          check_enum_element_store(ctx, enum_name_of(ctx, assign->target.get()), got,
                                   enum_name_of(ctx, assign->value.get()), assign->loc.line);
        }
      }
      infer_expr(ctx, assign->value.get());
      return;
    }
    DataType var_type = lookup_symbol_type(ctx, assign->name);
    DataType expr_type = infer_expr(ctx, assign->value.get());
    {
      // K068: future somut tipli degiskene await'siz.
      DataType inner = TYPE_UNKNOWN;
      if (is_future_expr(ctx, assign->value.get(), &inner)) {
        if (concrete_slot(var_type) && !ctx->future_symbols.count(assign->name)) {
          const std::string w = std::string(tulpar::i18n::tr_en("'", "assignment to '")) +
                                assign->name + tulpar::i18n::tr_en("' atamasi", "'");
          report_future_misuse(ctx, w.c_str(), assign->loc.line);
        } else {
          ctx->future_symbols[assign->name] = inner;
        }
        return;
      }
      ctx->future_symbols.erase(assign->name);
    }
    // See VariableDecl note above: don't flag against unknown-typed sides.
    auto is_unknown = [](DataType t) {
      return t == TYPE_UNKNOWN || t == TYPE_CUSTOM ||
             t == TYPE_UNSPECIFIED;
    };
    // Bildirimdekiyle aynı tanılama, atama yolunda. `int f = 0; f = selam;`
    // biçimi de aynı tuzağın kapısı.
    if (expr_is_function_ref(ctx, assign->value.get()) &&
        var_type != TYPE_STRING && !is_unknown(var_type)) {
      report_error(ctx,
                   tulpar::i18n::tr_en(
                       "'%s' degiskenine FONKSIYON REFERANSI atanıyor ama "
                       "'%s' olarak bildirilmis - 'var' kullan (satir %d)",
                       "assigning a FUNCTION REFERENCE to '%s', declared as "
                       "'%s' - use 'var' at line %d"),
                   assign->name.c_str(), datatype_to_string(var_type),
                   assign->loc.line);
      typeinfer_add_symbol(ctx, assign->name.c_str(), TYPE_STRING);
      return;
    }
    // DEGER URETMEYEN cagrinin atanmasi: her zaman hata, hedef tipi ne olursa
    // olsun (`var` dahil). `is_unknown(TYPE_VOID)` true oldugu icin asagidaki
    // genel denetim bunu goremiyordu.
    if (expr_is_void_builtin_call(assign->value.get())) {
      report_error(ctx,
                   tulpar::i18n::tr_en(
                       "'%s' DEGER URETMIYOR ama '%s' degiskenine atanıyor "
                       "(satir %d) — cagriyi tek basina deyim olarak yaz",
                       "'%s' does not return a value but is assigned to '%s' "
                       "at line %d - call it as a statement instead"),
                   as_node<FunctionCall>(assign->value.get())->name.c_str(),
                   assign->name.c_str(), assign->loc.line);
      return;
    }
    {
      // K027: enum tipli degiskene baska enum / duz int.
      auto es = ctx->enum_symbols.find(assign->name);
      if (es != ctx->enum_symbols.end()) {
        const std::string ee = enum_name_of(ctx, assign->value.get());
        if (enum_mismatch(es->second, expr_type, ee)) {
          report_error(ctx, "Type mismatch in assignment to '%s': expected enum %s, got %s at line %d",
                       assign->name.c_str(), es->second.c_str(),
                       enum_label(expr_type, ee).c_str(), assign->loc.line);
          return;
        }
      }
      // K061: struct hedef/kaynak (bkz. custom_mismatch).
      std::string var_cname;
      {
        auto sit = ctx->symbols.find(assign->name);
        if (sit != ctx->symbols.end() && sit->second.custom_type_name)
          var_cname = *sit->second.custom_type_name;
      }
      check_struct_literal(ctx, var_cname, assign->value.get());
      const std::string expr_cname = custom_name_of(ctx, assign->value.get());
      if (custom_mismatch(ctx, var_type, var_cname, expr_type, expr_cname)) {
        report_error(ctx, "Type mismatch in assignment to '%s': expected %s, got %s at line %d",
                     assign->name.c_str(), type_label(var_type, var_cname).c_str(),
                     type_label(expr_type, expr_cname).c_str(), assign->loc.line);
        return;
      }
    }
    if (!is_unknown(var_type) && !is_unknown(expr_type) &&
        !store_coercible(var_type, expr_type) &&
        !types_compatible(var_type, expr_type)) {
      report_error(ctx, "Type mismatch in assignment to '%s': expected %s, got %s at line %d",
                   assign->name.c_str(), datatype_to_string(var_type),
                   datatype_to_string(expr_type), assign->loc.line);
    }
    return;
  }

  if (const auto *ret = as_node<ReturnStatement>(stmt)) {
    if (ret->value) {
      DataType ret_type = infer_expr(ctx, ret->value.get());
      if (ctx->current_return_type == TYPE_CUSTOM) {
        auto rc = ctx->fn_return_custom.find(ctx->current_function_name);
        if (rc != ctx->fn_return_custom.end())
          check_struct_literal(ctx, rc->second, ret->value.get());
      }
      // K068: async OLMAYAN, somut donus tipli fonksiyon await'siz future
      // donduruyor (async fonksiyonun kendi `return`u zaten T).
      if (concrete_slot(ctx->current_return_type) && !ctx->current_is_async &&
          is_future_expr(ctx, ret->value.get(), nullptr)) {
        const std::string w = std::string(tulpar::i18n::tr_en("'", "return of '")) +
                              ctx->current_function_name +
                              tulpar::i18n::tr_en("' donusu", "'");
        report_future_misuse(ctx, w.c_str(), ret->loc.line);
        return;
      }
      // K027: `func f(): Renk { return 3; }` / baska enum.
      if (!ctx->current_return_enum.empty()) {
        const std::string re = enum_name_of(ctx, ret->value.get());
        if (enum_mismatch(ctx->current_return_enum, ret_type, re)) {
          report_error(ctx, "Return type mismatch in '%s': expected enum %s, got %s at line %d",
                       ctx->current_function_name.c_str(), ctx->current_return_enum.c_str(),
                       enum_label(ret_type, re).c_str(), ret->loc.line);
          return;
        }
      }
      // Don't flag against unknown-typed return expressions.
      if (ctx->current_return_type != TYPE_VOID &&
          ctx->current_return_type != TYPE_UNSPECIFIED &&
          ctx->current_return_type != TYPE_UNKNOWN &&
          ret_type != TYPE_VOID && ret_type != TYPE_UNKNOWN &&
          !types_compatible(ctx->current_return_type, ret_type)) {
        report_error(ctx,
                     "Return type mismatch in function '%s': expected %s, got %s at line %d",
                     ctx->current_function_name.c_str(),
                     datatype_to_string(ctx->current_return_type),
                     datatype_to_string(ret_type), ret->loc.line);
      }
    }
    return;
  }

  // For if/while/for-condition checks, treat TYPE_VOID as "unknown — we
  // don't have a return-type entry for whatever expression produced it"
  // and skip the check rather than emit a false positive. Conservative on
  // purpose; we'd rather miss a real bug than annoy users until typeinfer's
  // builtin catalogue is exhaustive.
  // TYPE_UNKNOWN is an untyped parameter (`func f(on) { if (on) ... }`, the
  // house style for every on/off toggle in scene3d/arcade/wings) and TYPE_JSON
  // is the dynamic type whose truthiness is only knowable at runtime. Both are
  // "no information", same as VOID, so warning on them is a false positive by
  // construction — `if (on)` is the correct way to read a flag, and the whole
  // point of the assert fix was that `on == 1` is the broken one.
  // ⚠ BU KURAL S1 TABLOSUNDAN TURETILIR — ayri bir hakikat kaynagi DEGIL.
  //
  // S1 (olculdu, FINDINGS): `if()` icinde YALNIZ SAYISAL SIFIR yanlistir.
  //   int 0 · float 0.0            -> false
  //   int 7 · -1 · float 1.5       -> true
  //   "" · "a" · "0"               -> true  (HER ZAMAN)
  //   [] · [1] · {} · {k:1}        -> true  (HER ZAMAN)
  //   j["OLMAYAN"]                 -> false (eksik anahtar 0 doner)
  //
  // Tablodan cikan UC sinif:
  //   SAYISAL  (bool/int/float) -> iki yon de anlamli, SESSIZ
  //   DINAMIK  (json/unknown/void/unspecified) -> calisma zamaninda belli,
  //            SESSIZ. `json` ozellikle: eksik anahtar 0 donuyor ve
  //            lib/wings'teki `if (hdrs)` deseni tam buna yasliyor.
  //   SABIT    (str/array/struct) -> HER ZAMAN dogru; uyari hak ediyor ama
  //            "boolean ya da integer olmali" cumlesi YANLIS: izinli ve
  //            tanimli. Dogru cumle "her zaman dogru" + duzeltme onerisi.
  //
  // Eskiden `float` da uyari aliyordu — S1'e gore YANLIS POZITIF: `if (0.0)`
  // yanlis, `if (1.5)` dogru, yani tam `int` kadar anlamli. Iki hakikat
  // kaynagi (tablo vs kural) burada ayrisiyordu; birlestirildi (#8).
  auto cond_numeric = [](DataType t) {
    return t == TYPE_BOOL || t == TYPE_INT || t == TYPE_FLOAT;
  };
  auto cond_dynamic = [](DataType t) {
    return t == TYPE_VOID || t == TYPE_UNSPECIFIED || t == TYPE_UNKNOWN ||
           t == TYPE_JSON;
  };
  auto cond_always_true = [&](DataType t) {
    return !cond_numeric(t) && !cond_dynamic(t);
  };
  auto check_condition = [&](DataType t, int line) {
    if (!cond_always_true(t)) return;
    report_error(
        ctx,
        tulpar::i18n::tr_en(
            "'%s' kosulu HER ZAMAN dogru - Tulpar'da yalnizca SAYISAL SIFIR "
            "yanlistir (bos dizgi ve bos dizi DOGRUdur). Bosluk sinamak icin "
            "`length(x) > 0` yaz (satir %d)",
            "a '%s' condition is ALWAYS true - in Tulpar only NUMERIC ZERO is "
            "false (an empty string and an empty array are both true). To test "
            "for emptiness write `length(x) > 0` at line %d"),
        datatype_to_string(t), line);
  };

  if (const auto *if_stmt = as_node<IfStatement>(stmt)) {
    DataType cond_type = infer_expr(ctx, if_stmt->condition.get());
    check_condition(cond_type, if_stmt->loc.line);
    infer_stmt(ctx, if_stmt->then_branch.get());
    if (if_stmt->else_branch) {
      infer_stmt(ctx, if_stmt->else_branch.get());
    }
    return;
  }

  if (const auto *while_stmt = as_node<WhileLoop>(stmt)) {
    DataType cond_type = infer_expr(ctx, while_stmt->condition.get());
    // ⚠ `while` kosulu SABIT dogruysa dongu sonsuzdur — `if`ten daha
    // tehlikeli, ayni tanidan gecmesi o yuzden onemli.
    check_condition(cond_type, while_stmt->loc.line);
    infer_stmt(ctx, while_stmt->body.get());
    return;
  }

  if (const auto *for_stmt = as_node<ForLoop>(stmt)) {
    ScopeGuard scope(ctx);   // `for (int i = ...)`: i dongude yasar
    infer_stmt(ctx, for_stmt->init.get());
    if (for_stmt->condition) {
      DataType cond_type = infer_expr(ctx, for_stmt->condition.get());
      check_condition(cond_type, for_stmt->loc.line);
    }
    infer_stmt(ctx, for_stmt->increment.get());
    infer_stmt(ctx, for_stmt->body.get());
    return;
  }

  // Eskiden bu iki dugum en alttaki ifade yoluna dusuyordu ve govdeleri HIC
  // denetlenmiyordu: `for (x in a) { int n = "s"; }` tanisiz geciyordu.
  if (const auto *for_in = as_node<ForInLoop>(stmt)) {
    // Dizi, dongu degiskeni bildirilmeden ONCE cikarilir (dis kapsamin adlari).
    const DataType elem = generic_elem_of(infer_expr(ctx, for_in->iterable.get()));
    const std::string elem_enum = enum_elem_tag(enum_name_of(ctx, for_in->iterable.get()));
    ScopeGuard scope(ctx);
    declare_implicit(ctx, for_in->variable, elem, elem_enum);   // tipsiz dizi -> UNKNOWN
    infer_stmt(ctx, for_in->body.get());
    return;
  }

  if (const auto *tc = as_node<TryCatch>(stmt)) {
    infer_stmt(ctx, tc->try_block.get());
    {
      ScopeGuard scope(ctx);   // catch degiskeni yalniz catch govdesinde
      if (!tc->catch_var.empty()) declare_implicit(ctx, tc->catch_var, TYPE_UNKNOWN, "");
      infer_stmt(ctx, tc->catch_block.get());
    }
    infer_stmt(ctx, tc->finally_block.get());
    return;
  }

  if (const auto *block = as_node<Block>(stmt)) {
    ScopeGuard scope(ctx);
    for (const auto &child : block->statements) {
      infer_stmt(ctx, child.get());
    }
    return;
  }

  if (const auto *func = as_node<FunctionDecl>(stmt)) {
    std::vector<DataType> param_types;
    param_types.reserve(func->parameters.size());
    for (const auto &param : func->parameters) {
      param_types.push_back(param.type);
    }
    typeinfer_register_function(ctx, func->name.c_str(), func->return_type,
                                param_types.empty() ? nullptr : param_types.data(),
                                static_cast<int>(param_types.size()));

    if (func->is_async) ctx->async_fns[func->name] = func->return_type;   // K068
    register_fn_enum(ctx, func->name, func);
    register_fn_custom(ctx, func->name, func);

    const DataType prev_return = ctx->current_return_type;
    const std::string prev_func = ctx->current_function_name;
    const bool prev_async = ctx->current_is_async;
    const std::string prev_ret_enum = ctx->current_return_enum;
    ctx->current_return_type = func->return_type;
    ctx->current_function_name = func->name;
    ctx->current_is_async = func->is_async;
    ctx->current_return_enum = enum_tag(func->return_type, func->return_enum_type);

    ScopeGuard scope(ctx);   // parametreler; govdenin kendi blogu ayrica acar
    for (const auto &param : func->parameters) {
      declare_in_scope(ctx, param.name);
      typeinfer_add_symbol(ctx, param.name.c_str(), param.type);
      ctx->future_symbols.erase(param.name);
      set_symbol_enum(ctx, param.name, enum_tag(param.type, param.enum_type));
      if (param.type == TYPE_CUSTOM && param.custom_type)
        set_symbol_custom(ctx, param.name, *param.custom_type);
      if (param.default_value) {
        const DataType dt = infer_expr(ctx, param.default_value.get());
        const bool bilinmez = param.type == TYPE_UNKNOWN || param.type == TYPE_CUSTOM ||
                              param.type == TYPE_UNSPECIFIED || dt == TYPE_UNKNOWN ||
                              dt == TYPE_VOID || dt == TYPE_CUSTOM || dt == TYPE_UNSPECIFIED;
        if (!bilinmez && !store_coercible(param.type, dt) && !types_compatible(param.type, dt))
          report_error(ctx, "Default value of '%s': expected %s, got %s at line %d",
                       param.name.c_str(), datatype_to_string(param.type), datatype_to_string(dt),
                       func->loc.line);
      }
    }
    infer_stmt(ctx, func->body.get());
    check_missing_return(ctx, func);

    ctx->current_return_type = prev_return;
    ctx->current_function_name = prev_func;
    ctx->current_is_async = prev_async;
    ctx->current_return_enum = prev_ret_enum;
    return;
  }

  // Expression-statement fallback: Tulpar doesn't have a dedicated AST node
  // for "expression used as a statement"; the parser just returns the bare
  // expression (FunctionCall, etc.). Without this fallback, top-level
  // function calls are never visited by infer_stmt and the new arg-count /
  // arg-type checks never run on them.
  infer_expr(ctx, stmt);
}

} // namespace

const char *datatype_to_string(DataType type) {
  switch (type) {
  case TYPE_INT:
    return "int";
  case TYPE_FLOAT:
    return "float";
  case TYPE_STRING:
    return "str";
  case TYPE_BOOL:
    return "bool";
  case TYPE_VOID:
    return "void";
  case TYPE_ARRAY:
    return "array";
  case TYPE_ARRAY_INT:
    return "arrayInt";
  case TYPE_ARRAY_FLOAT:
    return "arrayFloat";
  case TYPE_ARRAY_STR:
    return "arrayStr";
  case TYPE_ARRAY_BOOL:
    return "arrayBool";
  case TYPE_ARRAY_JSON:
    return "arrayJson";
  case TYPE_JSON:
    return "json";
  case TYPE_CUSTOM:
    return "custom";
  default:
    return "unknown";
  }
}

namespace {
static void report_future_misuse(TypeInferContext *ctx, const char *where, int line) {
  report_error(ctx,
               tulpar::i18n::tr_en(
                   "%s: async fonksiyonun sonucu bir FUTURE (promise) — degeri icin "
                   "`await` kullan (satir %d)",
                   "%s: the result of an async function is a FUTURE (promise) - use "
                   "`await` to get its value at line %d"),
               where, line);
}

static std::string enum_label(DataType t, const std::string &e) {
  if (!e.empty()) return "enum " + e;
  return datatype_to_string(t);
}

static std::string type_label(DataType t, const std::string &cname) {
  if (t == TYPE_CUSTOM && !cname.empty()) return cname;
  return datatype_to_string(t);
}
}  // namespace

int types_compatible(DataType a, DataType b) {
  if (a == b) {
    return 1;
  }
  // `json` is Tulpar's dynamic type: a json value holds any runtime value, and
  // any value flows into a json slot. Declaring it compatible in both
  // directions is what makes signatures like `assert_eq_str(json, json)` — the
  // deliberate "accept anything, stringify it" idiom in lib/test.tpr — mean
  // what they say. Nothing exercised this until imported signatures started
  // being checked; before that, json parameters were essentially all in
  // modules typeinfer never opened.
  if (a == TYPE_JSON || b == TYPE_JSON) {
    return 1;
  }
  if ((a == TYPE_INT && b == TYPE_FLOAT) || (a == TYPE_FLOAT && b == TYPE_INT)) {
    return 1;
  }
  if ((a == TYPE_ARRAY || a == TYPE_ARRAY_INT || a == TYPE_ARRAY_FLOAT ||
       a == TYPE_ARRAY_STR || a == TYPE_ARRAY_BOOL || a == TYPE_ARRAY_JSON) &&
      (b == TYPE_ARRAY || b == TYPE_ARRAY_INT || b == TYPE_ARRAY_FLOAT ||
       b == TYPE_ARRAY_STR || b == TYPE_ARRAY_BOOL || b == TYPE_ARRAY_JSON)) {
    return (a == TYPE_ARRAY || b == TYPE_ARRAY) ? 1 : 0;
  }
  return 0;
}

DataType promote_types(DataType a, DataType b) {
  if (a == b) {
    return a;
  }
  if ((a == TYPE_INT && b == TYPE_FLOAT) || (a == TYPE_FLOAT && b == TYPE_INT)) {
    return TYPE_FLOAT;
  }
  if (a == TYPE_STRING || b == TYPE_STRING) {
    return TYPE_STRING;
  }
  return a;
}

TypeInferContext *typeinfer_create(void) {
  auto *ctx = new TypeInferContext();
  ctx->current_return_type = TYPE_VOID;
  ctx->current_function_name.clear();
  ctx->error_count = 0;
  ctx->last_error.clear();
  ctx->warning_mode = false;
  ctx->source_path.clear();
  return ctx;
}

void typeinfer_destroy(TypeInferContext *ctx) { delete ctx; }

void typeinfer_add_symbol(TypeInferContext *ctx, const char *name, DataType type) {
  if (!name) {
    return;
  }
  TypeSymbol symbol;
  symbol.type = type;
  symbol.custom_type_name = std::nullopt;
  symbol.is_mutable = true;
  symbol.is_moved = false;
  ctx->symbols[std::string(name)] = std::move(symbol);
  // Bu kapsamda bildirilen ad artik yereli gosterir (bkz. is_scoped_local).
  if (!ctx->scopes.empty()) {
    auto it = ctx->scopes.back().find(name);
    if (it != ctx->scopes.back().end()) it->second.bound = true;
  }
}

DataType typeinfer_lookup_symbol(TypeInferContext *ctx, const char *name) {
  if (!name) {
    return TYPE_VOID;
  }
  return lookup_symbol_type(ctx, name);
}

void typeinfer_mark_moved(TypeInferContext *ctx, const char *name) {
  if (!name) {
    return;
  }
  auto it = ctx->symbols.find(name);
  if (it != ctx->symbols.end()) {
    it->second.is_moved = true;
  }
}

int typeinfer_is_moved(TypeInferContext *ctx, const char *name) {
  if (!name) {
    return 0;
  }
  return symbol_is_moved(ctx, name) ? 1 : 0;
}

void typeinfer_register_function(TypeInferContext *ctx, const char *name,
                                 DataType return_type, DataType *param_types,
                                 int param_count) {
  if (!name) {
    return;
  }
  FunctionSignature signature;
  signature.return_type = return_type;
  signature.return_custom_type = std::nullopt;
  if (param_count > 0 && param_types) {
    signature.param_types.assign(param_types, param_types + param_count);
  }
  ctx->functions[std::string(name)] = std::move(signature);
}

DataType typeinfer_get_function_return_type(TypeInferContext *ctx, const char *name) {
  if (!name) {
    return TYPE_VOID;
  }
  return function_return_type(ctx, name);
}

int typeinfer_has_errors(TypeInferContext *ctx) { return ctx->error_count > 0; }

const char *typeinfer_get_last_error(TypeInferContext *ctx) {
  return ctx->last_error.empty() ? nullptr : ctx->last_error.c_str();
}

DataType typeinfer_expression(TypeInferContext *ctx, const ASTNode *expr) {
  return infer_expr(ctx, expr);
}

// ---- K131 (2026-09-28) KALDIRILDI 2026-11-30 --------------------------------
// Burada "kontrol noktasi DISINDA bildirilmis yerele ICERIDE yigin degeri
// atamasi" lint'i vardi (`acc = acc + x` -> "cop okur, persist yaz"). D3 yerel
// bariyeri (llvm_backend.cpp yerel_derin_kaydet / emit_yerel_derin_bariyer)
// bu atamayi artik yerelin derinligine kopyaliyor; deger drop'tan sag cikiyor,
// yani uyari yanlis bilgi olurdu. Eski fail fiksturu
// tests/typeinfer/pass/28_checkpoint_outer_local_ok.tpr oldu.

void typeinfer_statement(TypeInferContext *ctx, const ASTNode *stmt) {
  infer_stmt(ctx, stmt);
}

// Pre-populate the function table with the language's built-in / runtime
// functions so calls like `len(42)` get the same arg-count + arg-type
// scrutiny as user-defined functions. Polymorphic positions (e.g. the
// argument to `len` — string OR array) use TYPE_UNKNOWN, which the
// FunctionCall checker treats as a wildcard so the count check still
// fires but the type check skips. Variadic / special-cased builtins
// (`print`, `println`, `call`) are intentionally absent — registering
// them with a fixed arity would false-positive valid programs. Keep
// this list ordered roughly by category for ease of audit.
static void register_builtin_signatures(TypeInferContext *ctx) {
  struct BuiltinSig {
    const char *name;
    DataType return_type;
    std::vector<DataType> params;
  };
  // NB: the AOT path's `lower_for_in_in_place` synthesises `length()` calls
  // on the C-bridge AST — those happen after our pre-pass on the std::variant
  // AST, so the synthetic calls never reach typeinfer.
  const BuiltinSig sigs[] = {
      // --- P27 (2026-09-10): LSP tablosunda VAR, katalogda YOK olan 20 native
      // builtin. LSP ile katalog CAPRAZ SUPURULUNCE cikti: 358 LSP adindan
      // 70'i katalogda yoktu, 50'si lib/*.tpr'de tanimli (import ile zaten
      // denetleniyor), geriye kalan 20'si GERCEK BOSLUKTU — yani tip ve arite
      // denetimi HIC yapilmiyordu. Olculdu: `thread_join(t, 99, "fazladan")`
      // typecheck'ten geciyordu.
      //
      // Iki hakikat tablosu (#0): bir sembol hem LSP'de hem katalogda yasiyor
      // ve ayrisabiliyor. Kalici cozum LSP'yi katalogdan uretmek; bu satirlar
      // o gune kadarki uzlastirma.
      //
      // NOT: `thread_join` BUGUNKU gercegiyle VOID kayitli — isciyi sonucunu
      // TASIMIYOR (P20, olculdu: `return id*100+7` yapan isciden 0 donuyor).
      // Boylece `var r = thread_join(t)` artik derleme zamaninda hata veriyor
      // ve bosluk sessiz kalmiyor. Donus degeri eklenince bu satir guncellenir.
      // ERISIMCILER (2026-09-10). Donus tipi UNKNOWN cunku eleman/alan tipi
      // kapta saklI; varsayilan da herhangi bir tip olabilir. UC ARGUMANLI —
      // iki argumanli asiri yukleme BILEREK yok: bir builtin, bir is (ayni
      // isim + farkli hakikat = katalog ciftlesmesi, bkz. `push` dersi).
      {"at", TYPE_UNKNOWN, {TYPE_UNKNOWN, TYPE_INT, TYPE_UNKNOWN}},
      {"json_get", TYPE_UNKNOWN, {TYPE_JSON, TYPE_STRING, TYPE_UNKNOWN}},
      // P20 KAPANDI (2026-09-10): join artik iscinin donusunu tasiyor
      // (sozlesme: kopyayla girer, join'le cikar). Donus tipi UNKNOWN cunku
      // isci herhangi bir tip donebilir.
      {"thread_join", TYPE_UNKNOWN, {TYPE_INT}},
      {"thread_detach", TYPE_VOID, {TYPE_INT}},
      // Muteksler CALISIYOR (olculdu): 8 thread x 50 000 artirma, muteksli
      // surumde counter tam 400 000 ve done tam 8, uc kosuda da. Yani
      // paylasilan degisebilir durumun sozlesmesi "desteklenmiyor" degil,
      // "muteks ister" — ilkel zaten vardi, yalniz katalogda yoktu.
      {"mutex_create", TYPE_INT, {}},
      {"mutex_lock", TYPE_VOID, {TYPE_INT}},
      {"mutex_unlock", TYPE_VOID, {TYPE_INT}},
      {"mutex_destroy", TYPE_VOID, {TYPE_INT}},
      {"StringBuilder", TYPE_INT, {TYPE_INT}},
      // sb_append HER tipi alir (tests/stringbuilder.test.tpr::run_mixed_types
      // int, float ve bool ekliyor). LSP tablosu "s: str" diyordu ve YANLISTI
      // — iki hakikat tablosunun ayristigi somut ornek (#0). LSP de duzeltildi.
      {"sb_append", TYPE_VOID, {TYPE_INT, TYPE_UNKNOWN}},
      {"sb_tostring", TYPE_STRING, {TYPE_INT}},
      {"sb_free", TYPE_VOID, {TYPE_INT}},
      {"db_last_insert_id", TYPE_INT, {TYPE_INT}},
      {"db_error", TYPE_STRING, {TYPE_INT}},
      {"http_status_text", TYPE_STRING, {TYPE_INT}},
      {"persist", TYPE_UNKNOWN, {TYPE_UNKNOWN}},
      {"wings_current_fd", TYPE_INT, {}},
      {"wings_set_current_fd", TYPE_INT, {TYPE_INT}},
      {"wings_ws_accept_key", TYPE_STRING, {TYPE_STRING}},
      {"wings_ws_send_frame", TYPE_INT, {TYPE_INT, TYPE_INT, TYPE_STRING}},
      {"wings_ws_recv_frame", TYPE_JSON, {TYPE_INT}},
      // `gather(...promises)` gercekten degisken argumanli — asagidaki arite
      // muafiyetine eklendi.
      {"gather", TYPE_UNKNOWN, {TYPE_UNKNOWN}},
      // K112: zaman asimi + iptal. with_timeout promise dondurur (await'le
      // acilir); ms int ya da float.
      {"with_timeout", TYPE_UNKNOWN, {TYPE_UNKNOWN, TYPE_UNKNOWN}},
      {"cancel", TYPE_BOOL, {TYPE_UNKNOWN}},
      // --- Denetimsiz kalan 40 builtin (2026-08-25) ---
      // Tabloda olmayan bir builtin HİÇ denetlenmiyor: dönüşü VOID sayılıyor,
      // o yüzden hem argümanları hem de sonucu kullanan her satır atlanıyor.
      //
      // Dönüş tipleri ÖLÇÜLDÜ — runtime_bindings.cpp okundu ve ayrıca
      // çalıştırılıp `isInt/isFloat/...` ile doğrulandı. İki sürpriz çıktı ve
      // ikisi de tahminle yanlış yazılırdı:
      //   * `min`/`max` HER ZAMAN float döndürüyor, int argümanlarda bile.
      //   * `path_match` bool değil, `{matched, params}` JSON'u döndürüyor
      //     (router'ın yol eşleyicisi, bir yüklem değil).
      // "Yanlış imza, imzasızlıktan kötüdür" — bu yüzden hiçbiri tahmin
      // edilmedi.

      // Matematik. min/max/mod'un argümanları float yazılı ama int de
      // geçiyor: types_compatible int↔float'ı karşılıklı kabul ediyor.
      {"random", TYPE_FLOAT, {}},
      {"randint", TYPE_INT, {TYPE_FLOAT, TYPE_FLOAT}},
      {"min", TYPE_FLOAT, {TYPE_FLOAT, TYPE_FLOAT}},
      {"max", TYPE_FLOAT, {TYPE_FLOAT, TYPE_FLOAT}},
      // mod int argümanda int, ondalıkta float döndürüyor; float yazmak
      // int↔float uyumu sayesinde yanlış pozitif üretmiyor.
      {"mod", TYPE_FLOAT, {TYPE_FLOAT, TYPE_FLOAT}},

      // Dize. join'in ARGÜMAN SIRASI ayırıcı-önce: join("-", dizi).
      {"join", TYPE_STRING, {TYPE_STRING, TYPE_ARRAY}},
      {"reverse", TYPE_STRING, {TYPE_STRING}},
      {"repeat", TYPE_STRING, {TYPE_STRING, TYPE_INT}},
      {"count", TYPE_INT, {TYPE_STRING, TYPE_STRING}},
      {"capitalize", TYPE_STRING, {TYPE_STRING}},
      {"isAlpha", TYPE_BOOL, {TYPE_STRING}},
      {"isDigit", TYPE_BOOL, {TYPE_STRING}},
      {"isEmpty", TYPE_BOOL, {TYPE_STRING}},

      // Tip yüklemleri: her şeyi kabul ederler, o yüzden argüman UNKNOWN.
      {"isArray", TYPE_BOOL, {TYPE_UNKNOWN}},
      {"isBool", TYPE_BOOL, {TYPE_UNKNOWN}},
      {"isFloat", TYPE_BOOL, {TYPE_UNKNOWN}},
      {"isInt", TYPE_BOOL, {TYPE_UNKNOWN}},
      {"isObject", TYPE_BOOL, {TYPE_UNKNOWN}},
      {"isString", TYPE_BOOL, {TYPE_UNKNOWN}},

      // Kodlama / özet
      {"base64_encode", TYPE_STRING, {TYPE_STRING}},
      {"base64_decode", TYPE_STRING, {TYPE_STRING}},
      {"sha1", TYPE_STRING, {TYPE_STRING}},
      {"sha1_hex", TYPE_STRING, {TYPE_STRING}},

      // Veri
      {"csv_parse", TYPE_ARRAY, {TYPE_STRING}},
      {"csv_emit", TYPE_STRING, {TYPE_ARRAY}},
      {"file_glob", TYPE_ARRAY, {TYPE_STRING}},
      // BOOL DEĞİL: {matched: int, params: json} döndürüyor.
      {"path_match", TYPE_JSON, {TYPE_STRING, TYPE_STRING}},
      {"parse_multipart", TYPE_JSON, {TYPE_STRING, TYPE_STRING}},
      // 3 ve 4 argümanlı iki biçimi var; 4 yazılıyor çünkü EKSİK argüman
      // serbest, FAZLA argüman hata.
      {"http_request", TYPE_JSON,
       {TYPE_STRING, TYPE_STRING, TYPE_STRING, TYPE_JSON}},
      {"http_request_async", TYPE_UNKNOWN,
       {TYPE_STRING, TYPE_STRING, TYPE_STRING}},

      // Girdi
      {"input_int", TYPE_INT, {TYPE_STRING}},
      {"input_float", TYPE_FLOAT, {TYPE_STRING}},

      // Tarih / saat
      {"time_ms", TYPE_INT, {}},
      {"timestamp", TYPE_INT, {}},
      {"weekday", TYPE_INT, {TYPE_INT}},
      {"now_iso8601", TYPE_STRING, {}},
      {"format_iso8601", TYPE_STRING, {TYPE_INT}},
      {"parse_iso8601", TYPE_INT, {TYPE_STRING}},
      {"date_add_seconds", TYPE_INT, {TYPE_INT, TYPE_INT}},

      // print DEĞİŞKEN ARGÜMANLI — aşağıdaki is_variadic_builtin listesinde.
      // Tek parametreyle kaydedilip orada muaf tutuluyor, yoksa `print(a, b)`
      // "1 argüman bekliyor, 2 aldı" derdi.
      {"print", TYPE_VOID, {TYPE_UNKNOWN}},

      // Time
      // --- Matematik: codegen'de VARDI ama tabloda YOKTU ---
      // Tabloda olmayan bir builtin HİÇ denetlenmiyor: `str s = pow("a","b")`
      // sessizce geçiyordu (dönüş VOID sayıldığı için sonraki denetimler de
      // atlanıyordu). Dönüş tipleri runtime_bindings.cpp'den OKUNDU, tahmin
      // edilmedi — hepsi VM_FLOAT döndürüyor.
      {"acos", TYPE_FLOAT, {TYPE_UNKNOWN}},
      {"asin", TYPE_FLOAT, {TYPE_UNKNOWN}},
      {"atan", TYPE_FLOAT, {TYPE_UNKNOWN}},
      {"cbrt", TYPE_FLOAT, {TYPE_UNKNOWN}},
      {"cosh", TYPE_FLOAT, {TYPE_UNKNOWN}},
      {"sinh", TYPE_FLOAT, {TYPE_UNKNOWN}},
      {"tanh", TYPE_FLOAT, {TYPE_UNKNOWN}},
      {"log2", TYPE_FLOAT, {TYPE_UNKNOWN}},
      {"round", TYPE_FLOAT, {TYPE_UNKNOWN}},
      {"trunc", TYPE_FLOAT, {TYPE_UNKNOWN}},
      {"atan2", TYPE_FLOAT, {TYPE_UNKNOWN, TYPE_UNKNOWN}},
      {"hypot", TYPE_FLOAT, {TYPE_UNKNOWN, TYPE_UNKNOWN}},
      {"fmod", TYPE_FLOAT, {TYPE_UNKNOWN, TYPE_UNKNOWN}},
      {"pow", TYPE_FLOAT, {TYPE_UNKNOWN, TYPE_UNKNOWN}},
      // `clock` KALDIRILDI: tabloda vardı, codegen'de yoktu, yani
      // çağıran "fonksiyon bulunamadı" alıyordu. Karşılığı zaten var ve
      // adı da net: `time_ms()` (duvar saati, ms) / `timestamp()`.
      // Belirsiz bir C adını uygulamaktansa tablodan çıkarmak doğru.
      {"clock_ms", TYPE_FLOAT, {}},
      // Collection / string size
      {"length", TYPE_INT, {TYPE_UNKNOWN}},
      {"len", TYPE_INT, {TYPE_UNKNOWN}},
      // Range / iteration
      {"range", TYPE_ARRAY_INT, {TYPE_INT, TYPE_INT, TYPE_INT}},
      // Object/json keys — returns a string array of field names.
      {"keys", TYPE_ARRAY_STR, {TYPE_UNKNOWN}},
      {"args", TYPE_ARRAY_STR, {}},
      {"values", TYPE_ARRAY, {TYPE_UNKNOWN}},
      // clone(obj) — shallow copy. Underlies the VM's typed-struct
      // pass-by-value prologue; surfaced as a user-callable builtin.
      {"clone", TYPE_UNKNOWN, {TYPE_UNKNOWN}},
      // Array mutation
      {"push", TYPE_VOID, {TYPE_UNKNOWN, TYPE_UNKNOWN}},
      {"pop", TYPE_UNKNOWN, {TYPE_UNKNOWN}},
      {"remove_at", TYPE_UNKNOWN, {TYPE_UNKNOWN, TYPE_INT}},
      // to_struct(json, "Ad") -> Ad (K133); ad bir struct'i adlayan dizgi
      // SABITI olmali — asagida ayrica denetleniyor.
      {"to_struct", TYPE_CUSTOM, {TYPE_UNKNOWN, TYPE_STRING}},
      // Atomikler (K040): ilk arguman ust duzey `int` global (codegen
      // denetler), son arguman istege bagli bellek sirasi dizgisi.
      {"atomic_load", TYPE_INT, {TYPE_INT, TYPE_STRING}},
      {"atomic_store", TYPE_VOID, {TYPE_INT, TYPE_INT, TYPE_STRING}},
      {"atomic_add", TYPE_INT, {TYPE_INT, TYPE_INT, TYPE_STRING}},
      {"atomic_sub", TYPE_INT, {TYPE_INT, TYPE_INT, TYPE_STRING}},
      {"atomic_xchg", TYPE_INT, {TYPE_INT, TYPE_INT, TYPE_STRING}},
      {"atomic_cas", TYPE_BOOL, {TYPE_INT, TYPE_INT, TYPE_INT, TYPE_STRING}},
      // env() — process env var lookup, "" when missing
      {"env", TYPE_STRING, {TYPE_STRING}},
      // call(name, ...) — handler dispatch by string. Args are variadic;
      // we still register it so length/arity isn't flagged.
      {"call", TYPE_UNKNOWN, {TYPE_STRING}},
      // Math (single float arg → float result)
      {"sqrt", TYPE_FLOAT, {TYPE_FLOAT}},
      {"sin", TYPE_FLOAT, {TYPE_FLOAT}},
      {"cos", TYPE_FLOAT, {TYPE_FLOAT}},
      {"tan", TYPE_FLOAT, {TYPE_FLOAT}},
      {"log", TYPE_FLOAT, {TYPE_FLOAT}},
      {"log10", TYPE_FLOAT, {TYPE_FLOAT}},
      {"exp", TYPE_FLOAT, {TYPE_FLOAT}},
      {"floor", TYPE_FLOAT, {TYPE_FLOAT}},
      {"ceil", TYPE_FLOAT, {TYPE_FLOAT}},
      // abs is int-or-float polymorphic — leave the arg open to avoid
      // false-positives on `abs(-3)`.
      {"abs", TYPE_UNKNOWN, {TYPE_UNKNOWN}},
      // Conversions (polymorphic input)
      {"toString", TYPE_STRING, {TYPE_UNKNOWN}},
      {"toJson", TYPE_STRING, {TYPE_UNKNOWN}},
      {"fromJson", TYPE_UNKNOWN, {TYPE_STRING}},
      {"toInt", TYPE_INT, {TYPE_UNKNOWN}},
      {"toFloat", TYPE_FLOAT, {TYPE_UNKNOWN}},
      {"toBool", TYPE_BOOL, {TYPE_UNKNOWN}},
      // I/O
      // input(prompt?) — istem ISTEGE BAGLI. "Cok argumani hata, az argumani
      // serbest" kurali geregi tek parametreyle kayit hem `input()` hem
      // `input("You: ")` cagrisini gecirir; ONCEDEN {} kayitliydi ve istem
      // veren her cagri "expects 0 argument(s), got 1" diye isaretleniyordu
      // (dogru uyariydi: runtime da o argumani okumuyordu).
      {"input", TYPE_STRING, {TYPE_STRING}},
      {"read_key", TYPE_STRING, {}},
      {"sys_lang", TYPE_STRING, {}},
      {"read_key_timeout", TYPE_STRING, {TYPE_INT}},
      {"term_width", TYPE_INT, {}},
      {"term_height", TYPE_INT, {}},
      {"display_width", TYPE_INT, {TYPE_STRING}},
      {"fit_width", TYPE_STRING, {TYPE_STRING, TYPE_INT}},
      {"screen_open", TYPE_VOID, {}},
      {"screen_close", TYPE_VOID, {}},
      {"screen_render", TYPE_VOID, {TYPE_STRING}},
      {"style", TYPE_STRING, {TYPE_STRING, TYPE_STRING}},
      {"exit", TYPE_VOID, {TYPE_INT}},
      {"sleep", TYPE_VOID, {TYPE_INT}},
      {"sleep_async", TYPE_JSON, {TYPE_INT}},
      // String utils
      {"split", TYPE_ARRAY_STR, {TYPE_STRING, TYPE_STRING}},
      // array_fill(n, deger): n elemanli dizi. Eleman tipi degere bagli
      // oldugu icin genel `array` donuyor.
      {"array_fill", TYPE_ARRAY, {TYPE_INT, TYPE_UNKNOWN}},
      {"dizi_dolu", TYPE_ARRAY, {TYPE_INT, TYPE_UNKNOWN}},
      {"replace", TYPE_STRING, {TYPE_STRING, TYPE_STRING, TYPE_STRING}},
      {"substring", TYPE_STRING, {TYPE_STRING, TYPE_INT, TYPE_INT}},
      {"ord", TYPE_INT, {TYPE_STRING, TYPE_INT}},
      {"chr", TYPE_STRING, {TYPE_INT}},
      // Polymorphic: string haystack (substring) OR array haystack (membership).
      {"indexOf", TYPE_INT, {TYPE_UNKNOWN, TYPE_UNKNOWN}},
      {"contains", TYPE_BOOL, {TYPE_UNKNOWN, TYPE_UNKNOWN}},
      {"startsWith", TYPE_BOOL, {TYPE_STRING, TYPE_STRING}},
      {"endsWith", TYPE_BOOL, {TYPE_STRING, TYPE_STRING}},
      {"trim", TYPE_STRING, {TYPE_STRING}},
      {"upper", TYPE_STRING, {TYPE_STRING}},
      {"toUpper", TYPE_STRING, {TYPE_STRING}},
      {"lower", TYPE_STRING, {TYPE_STRING}},
      {"toLower", TYPE_STRING, {TYPE_STRING}},
      // File I/O
      {"write_file", TYPE_BOOL, {TYPE_STRING, TYPE_STRING}},
      {"read_file", TYPE_STRING, {TYPE_STRING}},
      {"append_file", TYPE_BOOL, {TYPE_STRING, TYPE_STRING}},
      {"file_exists", TYPE_BOOL, {TYPE_STRING}},
      // System / process
      {"sys_run", TYPE_INT, {TYPE_STRING}},
      // Regex (std::regex ECMAScript; match = full-string, search = substring)
      {"regex_match", TYPE_INT, {TYPE_STRING, TYPE_STRING}},
      {"regex_search", TYPE_INT, {TYPE_STRING, TYPE_STRING}},
      {"regex_capture", TYPE_ARRAY, {TYPE_STRING, TYPE_STRING}},
      {"regex_replace", TYPE_STRING, {TYPE_STRING, TYPE_STRING, TYPE_STRING}},
      // Crypto / content integrity
      {"sha256", TYPE_STRING, {TYPE_STRING}},
      // Password KDF (PBKDF2-HMAC-SHA256)
      {"password_hash", TYPE_STRING, {TYPE_STRING}},
      {"password_verify", TYPE_BOOL, {TYPE_STRING, TYPE_STRING}},
      {"hmac_sha256", TYPE_STRING, {TYPE_STRING, TYPE_STRING}},
      {"secure_token", TYPE_STRING, {TYPE_INT}},
      {"gzip_compress", TYPE_STRING, {TYPE_STRING}},
      // Sunucu yardimcilari (src/vm/runtime_server.cpp, k_std_builtins).
      {"bcrypt_hash", TYPE_STRING, {TYPE_STRING, TYPE_INT}},
      {"bcrypt_verify", TYPE_BOOL, {TYPE_STRING, TYPE_STRING}},
      {"bcrypt_cost", TYPE_INT, {TYPE_STRING}},
      {"shared_set", TYPE_VOID, {TYPE_STRING, TYPE_UNKNOWN, TYPE_INT}},
      {"shared_get", TYPE_STRING, {TYPE_STRING}},
      {"shared_has", TYPE_BOOL, {TYPE_STRING}},
      {"shared_add", TYPE_BOOL, {TYPE_STRING, TYPE_UNKNOWN, TYPE_INT}},
      // sort ayni diziyi dondurur; geri cagri alanlar tipsiz (fonksiyon tipi yok).
      {"sort", TYPE_UNKNOWN, {TYPE_UNKNOWN, TYPE_UNKNOWN}},
      {"map", TYPE_ARRAY, {TYPE_UNKNOWN, TYPE_UNKNOWN}},
      {"filter", TYPE_UNKNOWN, {TYPE_UNKNOWN, TYPE_UNKNOWN}},
      {"reduce", TYPE_UNKNOWN, {TYPE_UNKNOWN, TYPE_UNKNOWN, TYPE_UNKNOWN}},
      {"shared_incr", TYPE_INT, {TYPE_STRING, TYPE_INT}},
      {"shared_del", TYPE_BOOL, {TYPE_STRING}},
      {"shared_ttl", TYPE_INT, {TYPE_STRING}},
      {"uuid_v4", TYPE_STRING, {}},
      {"html_escape", TYPE_STRING, {TYPE_STRING}},
      // int (Unix saniyesi) ya da dizgi zaman damgasi.
      {"rfc3339", TYPE_STRING, {TYPE_UNKNOWN}},
      {"detect_content_type", TYPE_STRING, {TYPE_STRING}},
      {"hex_decode", TYPE_STRING, {TYPE_STRING}},
      {"socket_timeout", TYPE_BOOL, {TYPE_UNKNOWN, TYPE_INT}},
      {"shutdown_requested", TYPE_BOOL, {}},
      {"tls_connect", TYPE_INT, {TYPE_STRING, TYPE_INT}},
      {"tls_starttls", TYPE_INT, {TYPE_UNKNOWN, TYPE_STRING}},
      {"tls_error", TYPE_STRING, {}},
      {"http_recv_error", TYPE_INT, {}},
      {"mem_stats", TYPE_JSON, {}},
      {"http_read_timeout", TYPE_INT, {TYPE_INT}},
      {"http_recv_ready", TYPE_STRING, {TYPE_UNKNOWN, TYPE_UNKNOWN}},
      {"http_recv_expired", TYPE_ARRAY, {}},
      {"http_send_queued", TYPE_INT, {TYPE_INT, TYPE_STRING, TYPE_UNKNOWN}},
      {"http_send_pending", TYPE_INT, {TYPE_UNKNOWN}},
      {"http_poll", TYPE_ARRAY, {TYPE_ARRAY, TYPE_INT}},
      {"http_accept_shared", TYPE_INT, {TYPE_INT}},
      {"http_header_ci", TYPE_STRING, {TYPE_UNKNOWN, TYPE_STRING}},
      {"http_loop_register", TYPE_INT, {TYPE_INT}},
      {"http_access_log", TYPE_INT,
       {TYPE_STRING, TYPE_STRING, TYPE_INT, TYPE_FLOAT, TYPE_INT, TYPE_INT,
        TYPE_INT}},
      {"make_dirs", TYPE_BOOL, {TYPE_STRING}},
      // Dosya sistemi (src/vm/runtime_files.cpp, k_std_builtins).
      {"delete_file", TYPE_BOOL, {TYPE_STRING}},
      {"delete_dir", TYPE_BOOL, {TYPE_STRING}},
      {"delete_tree", TYPE_BOOL, {TYPE_STRING}},
      {"move_file", TYPE_BOOL, {TYPE_STRING, TYPE_STRING}},
      {"copy_file", TYPE_BOOL, {TYPE_STRING, TYPE_STRING}},
      {"list_dir", TYPE_ARRAY, {TYPE_STRING}},
      {"is_dir", TYPE_BOOL, {TYPE_STRING}},
      {"is_file", TYPE_BOOL, {TYPE_STRING}},
      {"file_size", TYPE_INT, {TYPE_STRING}},
      {"file_mtime", TYPE_INT, {TYPE_STRING}},
      {"current_dir", TYPE_STRING, {}},
      {"temp_dir", TYPE_STRING, {}},
      // Sockets — handles + buffers are opaque to typeinfer; we still
      // catch arg-count typos via the wildcard params.
      {"socket_server", TYPE_UNKNOWN, {TYPE_STRING, TYPE_INT}},
      {"socket_client", TYPE_UNKNOWN, {TYPE_STRING, TYPE_INT}},
      {"socket_accept", TYPE_UNKNOWN, {TYPE_UNKNOWN}},
      {"socket_send", TYPE_INT, {TYPE_UNKNOWN, TYPE_STRING}},
      {"socket_receive", TYPE_STRING, {TYPE_UNKNOWN, TYPE_INT}},
      // `socket_recv` KALDIRILDI: gerçek ad `socket_receive` (üstte) ve
      // codegen yalnız onu tanıyor. Aynı şeyin ikinci bir adını
      // uydurmak yerine tabloyu gerçeğe uyduruyoruz.
      {"socket_close", TYPE_VOID, {TYPE_UNKNOWN}},
      {"socket_peer_ip", TYPE_STRING, {TYPE_UNKNOWN}},
      // `socket_select` KALDIRILDI (codegen'de yok). Karşılığı
      // `socket_poll` ve o codegen'de VAR ama imzasızdı — iki boşluk
      // tek satırda kapanıyor.
      // Dönüş DİZİ, int değil (aot_socket_poll her yoldan make_arr
      // döndürüyor — okundu, tahmin edilmedi). Yanlış imza imzasızlıktan
      // kötüdür: `int n = socket_poll(...)` gibi bir satırı doğrular.
      {"socket_poll", TYPE_ARRAY, {TYPE_ARRAY, TYPE_INT}},
      // Threads
      {"thread_create", TYPE_UNKNOWN, {TYPE_STRING, TYPE_UNKNOWN}},
      // HTTP helpers
      {"parse_query", TYPE_UNKNOWN, {TYPE_STRING}},
      {"parse_cookies", TYPE_UNKNOWN, {TYPE_STRING}},
      // Database (SQLite)
      {"db_open", TYPE_UNKNOWN, {TYPE_STRING}},
      {"db_close", TYPE_VOID, {TYPE_UNKNOWN}},
      // 3rd param (optional bound-params array) is wildcard; too-few-args is
      // allowed, so both db_query(db,sql) and db_query(db,sql,params) pass.
      {"db_query", TYPE_UNKNOWN, {TYPE_UNKNOWN, TYPE_STRING, TYPE_UNKNOWN}},
      {"db_execute", TYPE_BOOL, {TYPE_UNKNOWN, TYPE_STRING, TYPE_UNKNOWN}},
      // Array mutation — `push(arr, val)` accepts any value type.
  };
  // MUAFIYET LISTESI YOK. P19 supurmesi (2026-09-09) gosterdi ki katalogdaki
  // 289 builtin'in 83'u TYPE_VOID ve HEPSI gercekten deger uretmiyor (cizim,
  // kapatma, push, exit...). Eski muafiyet listesindeki 12 addan yalniz
  // `print` gercekten VOID kayitliydi; `len`/`toString`/`sqrt`/... zaten dogru
  // tiple kayitli, `println`/`to_string`/`to_int`/`to_float` ise katalogda HIC
  // yok. Yani liste 11/12 kurguydu — IKINCI BIR HAKIKAT KAYNAGI. Silindi;
  // degismez artik tek satir: KATALOGDA VOID ISE ATAMA HATADIR.
  std::set<std::string> seen_builtin_names;
  for (const auto &s : sigs) {
    std::vector<DataType> ps = s.params;
    typeinfer_register_function(ctx, s.name, s.return_type,
                                ps.empty() ? nullptr : ps.data(),
                                static_cast<int>(ps.size()));
    // TEKRAR DENETIMI: ayni ad iki kez kayitliysa hangisinin kazandigi kayit
    // sirasina bagli olur ve bir satiri duzelten kisi otekinin sessizce
    // kazandigini gormez. `push` tam olarak boyle iki kez duruyordu (ikisi de
    // ayni oldugu icin zararsizdi — bir sonraki duzenlemeye kadar).
    if (!seen_builtin_names.insert(s.name).second) {
      std::fprintf(stderr,
                   "[typeinfer] KATALOG HATASI: '%s' builtin tablosunda IKI KEZ "
                   "kayitli — birini silin (src/typeinfer/typeinfer.cpp)\n",
                   s.name);
      std::abort();
    }
    if (s.return_type == TYPE_VOID) void_builtin_names().insert(s.name);
  }
}

// ---------------------------------------------------------------------------
// Import resolution
//
// Until now typeinfer never opened a module's source, so every call into the
// stdlib was unchecked. That is precisely how `assert(x < y, msg)` survived:
// the argument checker below would have rejected `bool` against `assert`'s
// declared `int cond` on sight, but it never saw the signature. Pulling the
// exported signatures in closes the hole for `test`, `wings`, `router`, `orm`,
// `scene3d`, `arcade` — every module — at once.
//
// Only SIGNATURES are imported (functions + struct layouts), never the module
// body: type-checking stdlib internals on every user build would be both slow
// and noisy, and the module's own diagnostics belong to whoever edits it.
// ---------------------------------------------------------------------------

// Resolve `import "<name>"` the same way the AOT backend does: embedded
// stdlib → native extension module → the disk candidates of
// src/common/import_resolve.hpp (importer's directory first, then the
// working directory, then `tulpar_modules/`). Until 2026-10-08 this copy had
// no importer-directory slot at all, so a nested module's signatures came
// from whatever the WORKING directory held (oyun geri bildirimi #6).
// Returns false when nothing resolves; that stays silent here on purpose,
// because the AOT path owns the "Could not import file" error and we must
// not double-report it. `out_dir`: the module's own directory (its nested
// imports resolve from there); "" for embedded / working directory.
static bool load_import_source(const std::string &name, const std::string &from_dir,
                               std::string &out, std::string &out_path,
                               std::string &out_dir) {
  out_dir.clear();
  if (const char *embedded = get_embedded_lib(name.c_str())) {
    out = embedded;
    out_path = "<gomulu:" + name + ">";
    return true;
  }
  // Yerel eklenti modulu (K303) — AOT ile ayni sira: gomuluden sonra,
  // diskten once.
  if (tulpar::ext::read_module(name.c_str(), out, out_path, out_dir)) return true;
  const tulpar::imports::Resolution r = tulpar::imports::resolve_disk(name, from_dir);
  if (!r.found) return false;
  std::ifstream in(r.path, std::ios::binary);
  if (!in) return false;
  std::stringstream ss;
  ss << in.rdbuf();
  out = ss.str();
  out_path = r.path;
  out_dir = r.dir;
  return true;
}

// K028: ayristiricinin import on taramasi (modul enum'lari) icin yukleyici.
// Cozum sirasi AOT'nin import_load_module'u ile AYNI — paket-yerel kardes
// (`from_dir/<ad>.tpr`) dahil; gomulu stdlib hepsinden once.
static bool parser_import_loader(const std::string &name, const std::string &from_dir,
                                 std::string &out_src, std::string &out_dir) {
  out_dir.clear();
  if (const char *embedded = get_embedded_lib(name.c_str())) {
    out_src = embedded;
    return true;
  }
  {
    std::string path;
    if (tulpar::ext::read_module(name.c_str(), out_src, path, out_dir)) {
      tulpar::cache::note_input(path.c_str());  // onbellek oz denetimi
      return true;
    }
  }
  const tulpar::imports::Resolution r = tulpar::imports::resolve_disk(name, from_dir);
  if (!r.found) return false;
  std::ifstream in(r.path, std::ios::binary);
  if (!in) return false;
  // Ayristiricinin on taramasi bu dosyanin enum'larini KODA katiyor:
  // derleme girdisidir (onbellek oz denetimi, aot_cache.hpp).
  tulpar::cache::note_input(r.path.c_str());
  std::stringstream ss;
  ss << in.rdbuf();
  out_src = ss.str();
  out_dir = r.dir;
  return true;
}

// Derleyici ikilisine baglanan her yol (calistir/derle, typecheck, LSP)
// ayristiricinin import taramasini alsin diye statik kurulum: parser.cpp'deki
// isaretci sabit ilklendirmeli (nullptr), yani burasi ondan once de sonra da
// kosabilir. Runtime kitapligi typeinfer'i baglamaz -> orada tarama yok.
namespace {
struct ParserImportLoaderInstall {
  ParserImportLoaderInstall() { tulpar_parser_set_import_loader(&parser_import_loader); }
} g_parser_import_loader_install;
}  // namespace

// Modulu ayristir. Tani baglami MODULUN kendisi (K056: eskiden `(stdin):2`);
// on-gecis (warning_mode, calistir/derle yolu) SESSIZ — AOT ayni modulu
// ayristirip ayni hatayi modul adiyla zaten basiyor, iki kez basmak gurultu.
// `tulpar typecheck` (hata kipi) basar. Ayristirma hatasi varsa `*failed`.
static std::unique_ptr<ASTNode> parse_module_source(const std::string &source,
                                                    const std::string &path, bool quiet,
                                                    bool *failed) {
  const char *prev_text = nullptr, *prev_file = nullptr;
  parser_get_diagnostic_context(&prev_text, &prev_file);
  const int prev_quiet = parser_get_quiet();
  parser_set_diagnostic_context(source.c_str(), path.c_str());
  parser_set_quiet(quiet ? 1 : 0);
  struct Restore {
    const char *t, *f;
    int q;
    ~Restore() {
      parser_set_diagnostic_context(t, f);
      parser_set_quiet(q);
    }
  } restore{prev_text, prev_file, prev_quiet};
  try {
    Lexer lexer(source);
    std::vector<Token> tokens;
    while (true) {
      Token tok = lexer.next_token();
      bool eof = tok.type() == TOKEN_EOF;
      tokens.push_back(std::move(tok));
      if (eof) {
        break;
      }
    }
    Parser parser(std::move(tokens));
    std::unique_ptr<ASTNode> ast = parser.parse();
    if (parser_get_error_count() > 0) {
      if (failed) *failed = true;
      return nullptr;
    }
    return ast;
  } catch (...) {
    if (failed) *failed = true;
    return nullptr;
  }
}

// Register everything `import "<name>"` brings into scope. Existing entries are
// never overwritten, which gives the precedence we want without any extra
// bookkeeping: builtins beat modules (their hand-written signatures are more
// precise than a wrapper's), and the importing file's own declarations were
// registered first, so local definitions beat both.
static void register_module_exports(TypeInferContext *ctx,
                                    const std::string &module_name,
                                    const std::string &alias,
                                    const std::string &from_dir,
                                    std::set<std::string> &visited, int depth) {
  // Depth cap and visited set together make an import cycle terminate; the
  // AOT path guards this separately, so hitting either here is silent.
  // Visited holds FILE IDENTITIES (as AST_IMPORT does since 2026-10-08): the
  // same spelling may name two files, two spellings one file, and the root
  // file itself is pre-seeded so a module importing it back is a no-op.
  if (depth > 8) {
    return;
  }
  std::string source, path, mod_dir;
  if (!load_import_source(module_name, from_dir, source, path, mod_dir)) {
    return;
  }
  const std::string kimlik =
      path.empty() || path[0] == '<' ? path : tulpar::imports::identity(path);
  if (!visited.insert(kimlik + '\x1f' + alias).second) {
    return;
  }
  bool parse_failed = false;
  std::unique_ptr<ASTNode> module_ast =
      parse_module_source(source, path, ctx->warning_mode, &parse_failed);
  if (parse_failed) {
    // `tulpar typecheck` ice aktarilan modulde ayristirma hatasi varken
    // "ok" deyip 0 donuyordu (K056): hata basiliyor ama sayilmiyordu.
    if (!ctx->warning_mode) {
      report_error(ctx,
                   tulpar::i18n::tr_en("ice aktarilan '%s' modulu ayristirilamadi (%s)",
                                       "imported module '%s' failed to parse (%s)"),
                   module_name.c_str(), path.c_str());
    }
    return;
  }
  if (!module_ast) {
    return;
  }
  const auto *module_prog = as_node<Program>(module_ast.get());
  if (!module_prog) {
    return;
  }

  for (const auto &stmt : module_prog->statements) {
    if (const auto *func = as_node<FunctionDecl>(stmt.get())) {
      // `import "m" as a` mangles the module's top-level functions to
      // `a__<name>` (src/parser/import_alias.cpp); mirror that here or the
      // aliased call sites would look undefined.
      // Noktali ad (`Tip.ad` yontemi, `Enum.Uye` kurucusu) yeniden adlandirilmaz.
      std::string name = alias.empty() || func->name.find('.') != std::string::npos
                             ? func->name
                             : alias + "__" + func->name;
      ctx->user_functions.insert(name);
      ctx->fn_decls.emplace(name, func);   // K041 (yerel tanim once kaydedildi, kazanir)
      // K043: iki FARKLI modul ayni ust duzey adi tanimliyor. AOT de tipler
      // de ilk tanimi aliyor; ikinci modulun fonksiyonu SESSIZCE yok sayiliyordu
      // (`import "ma"; import "mb"; ortak()` -> ma'ninki, tani yok).
      //
      // UYARI, hata degil (yerlesik golgeleme uyarisiyla ayni sinif): cakisma
      // cogu zaman kullanicinin DUZELTEMEYECEGI bir yerde (iki stdlib modulu
      // arasinda) olabiliyor — olculdu: lib/tame.tpr ve lib/arcade.tpr ikisi de
      // `dokunuldu()` tanimliyor, farkli anlamla; arcade oyunlarinda tame'inki
      // kazaniyor. Sayilan bir tani `--strict`i ve `tulpar typecheck`i kullanicinin
      // elinde olmayan bir sebeple kirmiziya cevirirdi. Gorunur ama sayilmaz.
      auto warn = [&](const std::string &msg) {
        const char *src = ctx->source_path.empty() ? "<kaynak>" : ctx->source_path.c_str();
        if (push_diagnostic("warning", 0, msg.c_str())) return;
        fprintf(stderr, "[typecheck] %s: %s\n", src, msg.c_str());
      };
      if (alias.empty()) {
        auto lo = ctx->local_fn_line.find(name);
        if (lo != ctx->local_fn_line.end()) {
          char b[512];
          snprintf(b, sizeof b,
                   tulpar::i18n::tr_en(
                       "'%s' (satir %d) ice aktarilan '%s' modulundeki ayni adli fonksiyonu "
                       "(satir %d) programin TAMAMINDA golgeliyor — modulun kendi cagrilari "
                       "da seninkine gider",
                       "'%s' (line %d) shadows the function of the same name in imported "
                       "module '%s' (line %d) across the WHOLE program - the module's own "
                       "calls go to yours too"),
                   name.c_str(), lo->second, module_name.c_str(), func->loc.line);
          warn(b);
        }
      }
      if (!ctx->local_fn_line.count(name)) {
        auto o = ctx->module_fn_origin.find(name);
        if (o == ctx->module_fn_origin.end()) {
          ctx->module_fn_origin[name] = {module_name, func->loc.line};
        } else if (o->second.first != module_name) {
          char b[640];
          snprintf(b, sizeof b,
                   tulpar::i18n::tr_en(
                       "'%s' iki ice aktarilan modulde tanimli: '%s' (satir %d) ve '%s' "
                       "(satir %d) — ilki kullaniliyor, ikincisi SESSIZCE yok sayiliyordu; "
                       "birini `import \"...\" as ad` ile ice aktar",
                       "'%s' is defined in two imported modules: '%s' (line %d) and '%s' "
                       "(line %d) - the first one wins and the second is ignored; import "
                       "one of them with `import \"...\" as name`"),
                   name.c_str(), o->second.first.c_str(), o->second.second,
                   module_name.c_str(), func->loc.line);
          warn(b);
        }
      }
      if (ctx->functions.count(name)) {
        continue;
      }
      std::vector<DataType> param_types;
      param_types.reserve(func->parameters.size());
      for (const auto &param : func->parameters) {
        param_types.push_back(param.type);
      }
      typeinfer_register_function(
          ctx, name.c_str(), func->return_type,
          param_types.empty() ? nullptr : param_types.data(),
          static_cast<int>(param_types.size()));
      if (func->is_async) ctx->async_fns[name] = func->return_type;   // K068
      register_fn_enum(ctx, name, func);   // K027
      register_fn_custom(ctx, name, func);
      continue;
    }
    if (const auto *ed = as_node<EnumDecl>(stmt.get())) {   // K027 (K028 modul enum'lari)
      if (!ctx->enum_members.count(ed->name)) ctx->enum_members[ed->name] = ed->members;
      continue;
    }
    if (const auto *type_decl = as_node<TypeDecl>(stmt.get())) {
      if (ctx->struct_types.count(type_decl->name)) {
        continue;
      }
      StructTypeInfo info;
      info.field_names = type_decl->field_names;
      info.field_types = type_decl->field_types;
      info.field_custom_types = type_decl->field_custom_types;
      ctx->struct_types[type_decl->name] = std::move(info);
      continue;
    }
    // A module's own imports are transitive for the plain (unaliased) form —
    // `import "wings"` puts http_utils' helpers in scope too, matching how the
    // AOT path flattens them into one namespace.
    if (const auto *nested = as_node<ImportStatement>(stmt.get())) {
      register_module_exports(ctx, nested->path, nested->alias, mod_dir, visited,
                              depth + 1);
    }
  }
  // fn_decls modulun FunctionDecl'lerini isaret ediyor (K041): AST yasamali.
  ctx->module_asts.push_back(std::move(module_ast));
  ctx->module_asts_ad.emplace_back(path, alias);
}

// ---- K041 (2026-09-28): `@no_alloc` — statik, gecisli ayirma denetimi -------
//
// Oyun dongusunun sicak fonksiyonu "karede 0 ayirma" iddiasini ancak olcerek
// (AllocGate) ogrenebiliyordu; dil bunu SOYLEYEMIYORDU. `@no_alloc func f`
// govdesinin (ve cagirdigi kullanici fonksiyonlarinin, gecisli) Tulpar
// yiginina ayirma yapmadigini derleme zamaninda denetler.
//
// KURAL BEYAZ LISTE, bilerek: taninmayan her yapi / yerlesik "ayirabilir"
// sayilir. Kara liste yanlis tarafa hata yapardi (yeni bir ayiran yerlesik
// sessizce "temiz" gecerdi); beyaz liste en fazla gereksiz bir tani verir.
//   * ayiran: dizi/nesne literali (skaler struct'a bildirim/donus haric),
//     kapanis, dizgi birlestirme (`+` islenenleri SAYI olarak kanitlanamazsa),
//     dizgi indeksleme, tipi bilinmeyen indeksleme, try/throw, await, dizi
//     olmayan for-in, beyaz listede olmayan yerlesik, dolayli cagri;
//   * temiz: sayi aritmetigi, karsilastirma, tipli dizi / struct alani okuma-
//     yazma, dizgi SABITI (interned), beyaz listedeki matematik cagrilari,
//     temiz kullanici fonksiyonlari. (Motor `tm_*` beyaz listesi 2026-11-30'da
//     tame hattiyla kalkti.)
// Tani typeinfer hatasi (typecheck/--strict kirmizi), nedeniyle ve — cagri
// zincirindeyse — en derindeki yerin satiriyla.
namespace {

struct NoAllocState {
  TypeInferContext *ctx;
  std::unordered_map<std::string, std::string> memo;   // fn -> "" temiz / neden
  std::set<std::string> active;                         // ozyineleme korumasi
};

static bool noalloc_builtin_ok(TypeInferContext *ctx, const std::string &n) {
  static const std::set<std::string> ok = {
      "len",   "length", "abs",   "sqrt",  "sin",    "cos",     "tan",     "asin",
      "acos",  "atan",   "atan2", "sinh",  "cosh",   "tanh",    "exp",     "log",
      "log2",  "log10",  "cbrt",  "pow",   "floor",  "ceil",    "round",   "trunc",
      "fmod",  "hypot",  "min",   "max",   "mod",    "random",  "randint", "time_ms",
      "clock_ms", "toInt", "toFloat", "toBool", "ord", "isInt",  "isFloat", "isBool",
      "isString", "isArray", "isObject",
      // K040: atomikler yigina dokunmuyor (tek bir makine komutu).
      "atomic_load", "atomic_store", "atomic_add", "atomic_sub", "atomic_xchg", "atomic_cas"};
  if (ok.count(n)) return true;
  return false;
}

static bool scalar_type(DataType t) {
  return t == TYPE_INT || t == TYPE_FLOAT || t == TYPE_BOOL;
}

static std::string noalloc_check_fn(NoAllocState *st, const std::string &name);

struct NoAllocWalk {
  NoAllocState *st;
  const FunctionDecl *fn;
  std::unordered_map<std::string, DataType> types;
  std::unordered_map<std::string, std::string> custom;   // ad -> struct adi
  int line = 0;
  std::string why;

  bool fail(int l, const std::string &w) {
    if (why.empty()) { line = l; why = w; }
    return false;
  }
  DataType type_of(const std::string &n) const {
    auto it = types.find(n);
    if (it != types.end()) return it->second;
    auto g = st->ctx->symbols.find(n);
    return g != st->ctx->symbols.end() ? g->second.type : TYPE_UNKNOWN;
  }
  // Tum alanlari skaler, kayitli struct (kutusuz: yigina ayirmaz).
  bool scalar_struct(const std::string &s) const {
    auto it = st->ctx->struct_types.find(s);
    if (it == st->ctx->struct_types.end()) return false;
    for (DataType t : it->second.field_types)
      if (!scalar_type(t)) return false;
    return true;
  }
  std::string struct_of(const ASTNode *e) const {
    if (const auto *id = as_node<Identifier>(e)) {
      auto it = custom.find(id->name);
      if (it != custom.end()) return it->second;
      if (types.count(id->name)) return "";   // yerel, struct degil (globali golgeler)
      auto g = st->ctx->symbols.find(id->name);
      if (g != st->ctx->symbols.end() && g->second.type == TYPE_CUSTOM &&
          g->second.custom_type_name)
        return *g->second.custom_type_name;
    }
    return "";
  }

  // Cagrinin HEDEFI — kodgenin `resolve_qualified_call` + yontem (K003)
  // secimiyle ayni sira: `Rect.area(r)` acik bicim -> takma adli modul
  // (`m__f`) -> alicinin statik struct tipine gore `Tip.ad` -> serbest
  // fonksiyon. Eskiden yalniz takma ad bakiliyordu; `r.area()` hedefi ciplak
  // `area` kaliyor, `Rect.area` kullanici fonksiyonu olarak bulunamiyor ve
  // "'area' yerlesigi ayirabilir" diye REDDEDILIYORDU (yontem hic ayirmasa
  // da). `*walk_receiver` alicinin deger olarak gezilip gezilmeyecegi;
  // `*ambiguous` alicinin tipi bilinmiyor ama bu adda bir yontem var.
  std::string call_target(const FunctionCall *c, bool *walk_receiver, bool *ambiguous) const {
    *walk_receiver = false;
    *ambiguous = false;
    if (!c->receiver) return c->name;
    const auto *rid = as_node<Identifier>(c->receiver.get());
    if (rid && !types.count(rid->name) && !st->ctx->symbols.count(rid->name) &&
        st->ctx->struct_types.count(rid->name) && st->ctx->fn_decls.count(rid->name + "." + c->name))
      return rid->name + "." + c->name;   // `Rect.area(r)`: alici tip adi, deger degil
    if (rid && st->ctx->fn_decls.count(rid->name + "__" + c->name))
      return rid->name + "__" + c->name;   // takma adli modul
    *walk_receiver = true;
    const std::string s = struct_of(c->receiver.get());
    if (!s.empty() && st->ctx->fn_decls.count(s + "." + c->name)) return s + "." + c->name;
    if (s.empty()) {
      const std::string suffix = "." + c->name;
      for (const auto &kv : st->ctx->fn_decls) {
        const std::string &n = kv.first;
        if (n.size() > suffix.size() &&
            n.compare(n.size() - suffix.size(), suffix.size(), suffix) == 0) {
          *ambiguous = true;
          break;
        }
      }
    }
    return c->name;
  }
  bool numeric(const ASTNode *e) const {
    if (!e) return false;
    if (as_node<IntLiteral>(e) || as_node<FloatLiteral>(e) || as_node<BoolLiteral>(e))
      return true;
    if (const auto *id = as_node<Identifier>(e)) return scalar_type(type_of(id->name));
    if (const auto *b = as_node<BinaryOp>(e)) {
      switch (b->op) {
      case TOKEN_EQUAL: case TOKEN_NOT_EQUAL: case TOKEN_LESS: case TOKEN_GREATER:
      case TOKEN_LESS_EQUAL: case TOKEN_GREATER_EQUAL: case TOKEN_AND: case TOKEN_OR:
        return true;   // sonuc bool (islenenler ayrica denetleniyor)
      default:
        return numeric(b->left.get()) && numeric(b->right.get());
      }
    }
    if (const auto *u = as_node<UnaryOp>(e))
      return u->op != TOKEN_AWAIT && (u->op == TOKEN_BANG || numeric(u->operand.get()));
    if (const auto *t = as_node<TernaryOp>(e))
      return numeric(t->then_branch.get()) && numeric(t->else_branch.get());
    if (const auto *c = as_node<FunctionCall>(e)) {
      if (c->callee) return false;
      bool walk = false, ambiguous = false;
      const std::string target = call_target(c, &walk, &ambiguous);
      if (ambiguous) return false;
      auto it = st->ctx->functions.find(target);
      return it != st->ctx->functions.end() && scalar_type(it->second.return_type);
    }
    if (const auto *a = as_node<ArrayAccess>(e)) {
      if (const auto *id = as_node<Identifier>(a->object.get())) {
        const DataType t = type_of(id->name);
        if (t == TYPE_ARRAY_INT || t == TYPE_ARRAY_FLOAT || t == TYPE_ARRAY_BOOL) return true;
        const std::string s = struct_of(a->object.get());
        if (!s.empty()) {
          if (const auto *key = as_node<StringLiteral>(a->index.get())) {
            const auto &info = st->ctx->struct_types[s];
            for (size_t i = 0; i < info.field_names.size(); i++)
              if (info.field_names[i] == key->value) return scalar_type(info.field_types[i]);
          }
        }
      }
    }
    return false;
  }

  bool expr(const ASTNode *e) {
    if (!e || !why.empty()) return why.empty();
    const auto &v = e->value;
    if (as_node<IntLiteral>(e) || as_node<FloatLiteral>(e) || as_node<BoolLiteral>(e) ||
        as_node<StringLiteral>(e) || as_node<NullLiteral>(e) || as_node<Identifier>(e))
      return true;
    if (const auto *b = std::get_if<BinaryOp>(&v)) {
      if (b->op == TOKEN_PLUS && !(numeric(b->left.get()) && numeric(b->right.get())))
        return fail(b->loc.line, tulpar::i18n::tr_en(
                                     "`+` dizgi birlestirmesi olabilir (islenenler sayi "
                                     "olarak kanitlanamadi)",
                                     "`+` may be a string concatenation (operands not "
                                     "proven numeric)"));
      return expr(b->left.get()) && expr(b->right.get());
    }
    if (const auto *u = std::get_if<UnaryOp>(&v)) {
      if (u->op == TOKEN_AWAIT) return fail(u->loc.line, "await");
      return expr(u->operand.get());
    }
    if (const auto *t = std::get_if<TernaryOp>(&v))
      return expr(t->condition.get()) && expr(t->then_branch.get()) &&
             expr(t->else_branch.get());
    if (const auto *al = std::get_if<ArrayLiteral>(&v))
      return fail(al->loc.line, tulpar::i18n::tr_en("dizi literali", "array literal"));
    if (const auto *ol = std::get_if<ObjectLiteral>(&v))
      return fail(ol->loc.line, tulpar::i18n::tr_en("nesne literali", "object literal"));
    if (const auto *lm = std::get_if<LambdaExpr>(&v))
      return fail(lm->loc.line, tulpar::i18n::tr_en("kapanis (lambda)", "closure (lambda)"));
    if (const auto *a = std::get_if<ArrayAccess>(&v)) {
      const auto *id = as_node<Identifier>(a->object.get());
      const DataType t = id ? type_of(id->name) : TYPE_UNKNOWN;
      const bool typed_array = t == TYPE_ARRAY_INT || t == TYPE_ARRAY_FLOAT ||
                               t == TYPE_ARRAY_BOOL || t == TYPE_ARRAY_STR;
      const bool struct_field = !struct_of(a->object.get()).empty() &&
                                as_node<StringLiteral>(a->index.get());
      if (t == TYPE_STRING)
        return fail(a->loc.line, tulpar::i18n::tr_en(
                                     "dizgi indeksleme (tek karakterlik dizgi ayirir)",
                                     "string indexing (allocates a one-char string)"));
      if (!typed_array && !struct_field)
        return fail(a->loc.line, tulpar::i18n::tr_en(
                                     "tipi bilinmeyen indeksleme (dizgi olabilir)",
                                     "indexing a value of unknown type (may be a string)"));
      return expr(a->index.get());
    }
    if (const auto *c = std::get_if<FunctionCall>(&v)) {
      if (c->callee)
        return fail(c->loc.line, tulpar::i18n::tr_en("dolayli cagri", "indirect call"));
      bool walk_receiver = false, ambiguous = false;
      const std::string target = call_target(c, &walk_receiver, &ambiguous);
      if (walk_receiver && !expr(c->receiver.get())) return false;
      if (ambiguous) {
        char b[320];
        snprintf(b, sizeof b,
                 tulpar::i18n::tr_en("yontem cagrisi '.%s()': alicinin struct tipi statik "
                                     "bilinmiyor, hangi govdenin kosacagi (ve ayirip "
                                     "ayirmadigi) denetlenemiyor — aliciyi tipli bir "
                                     "degiskene al",
                                     "method call '.%s()': the receiver's struct type is not "
                                     "statically known, so which body runs (and whether it "
                                     "allocates) cannot be checked — bind the receiver to a "
                                     "typed variable"),
                 c->name.c_str());
        return fail(c->loc.line, b);
      }
      for (const auto &arg : c->arguments)
        if (!expr(arg.get())) return false;
      if (st->ctx->fn_decls.count(target)) {
        const std::string r = noalloc_check_fn(st, target);
        if (!r.empty()) {
          char b[640];
          snprintf(b, sizeof b,
                   tulpar::i18n::tr_en("'%s' cagrisi ayiriyor [%s]", "call to '%s' allocates [%s]"),
                   target.c_str(), r.c_str());
          return fail(c->loc.line, b);
        }
        return true;
      }
      if (noalloc_builtin_ok(st->ctx, target)) return true;
      char b[256];
      snprintf(b, sizeof b,
               tulpar::i18n::tr_en("'%s' yerlesigi ayirabilir (beyaz listede degil)",
                                   "built-in '%s' may allocate (not on the allowlist)"),
               target.c_str());
      return fail(c->loc.line, b);
    }
    if (const auto *m = std::get_if<MatchExpr>(&v)) {
      if (!expr(m->subject.get())) return false;
      for (const auto &arm : m->arms)
        if (!stmt(arm.body.get())) return false;
      return true;
    }
    if (const auto *as = std::get_if<Assignment>(&v)) {
      if (as->target && !expr(as->target.get())) return false;
      if (!as->target && !as->name.empty() && as_node<ObjectLiteral>(as->value.get())) {
        auto it = custom.find(as->name);
        if (it != custom.end() && scalar_struct(it->second)) return obj_fields(as->value.get());
      }
      return expr(as->value.get());
    }
    if (const auto *ca = std::get_if<CompoundAssign>(&v)) {
      const bool num = ca->target ? numeric(ca->target.get()) : scalar_type(type_of(ca->name));
      if (!num)
        return fail(ca->loc.line, tulpar::i18n::tr_en(
                                      "bilesik atama hedefi sayi olarak kanitlanamadi "
                                      "(dizgi `+=` ayirir)",
                                      "compound-assignment target not proven numeric "
                                      "(string `+=` allocates)"));
      if (ca->target && !expr(ca->target.get())) return false;
      return expr(ca->value.get());
    }
    if (const auto *inc = std::get_if<IncrementOp>(&v))
      return !inc->target || expr(inc->target.get());
    if (const auto *dec = std::get_if<DecrementOp>(&v))
      return !dec->target || expr(dec->target.get());
    return fail(0, tulpar::i18n::tr_en("desteklenmeyen ifade", "unsupported expression"));
  }

  // Skaler struct'a yazilan nesne literali: alanlarin DEGERLERI denetlenir.
  bool obj_fields(const ASTNode *e) {
    const auto *ol = as_node<ObjectLiteral>(e);
    if (!ol) return expr(e);
    for (const auto &f : ol->fields)
      if (!expr(f.second.get())) return false;
    return true;
  }

  bool stmt(const ASTNode *s) {
    if (!s || !why.empty()) return why.empty();
    const auto &v = s->value;
    if (const auto *b = std::get_if<Block>(&v)) {
      for (const auto &x : b->statements)
        if (!stmt(x.get())) return false;
      return true;
    }
    if (const auto *d = std::get_if<VariableDecl>(&v)) {
      DataType t = d->data_type;
      if ((t == TYPE_UNKNOWN || t == TYPE_VOID) && d->initializer)
        t = numeric(d->initializer.get()) ? TYPE_FLOAT : TYPE_UNKNOWN;
      types[d->name] = t;
      if (d->data_type == TYPE_CUSTOM && d->custom_type) {
        custom[d->name] = *d->custom_type;
        if (d->initializer && as_node<ObjectLiteral>(d->initializer.get()) &&
            scalar_struct(*d->custom_type))
          return obj_fields(d->initializer.get());
      }
      return !d->initializer || expr(d->initializer.get());
    }
    if (const auto *i = std::get_if<IfStatement>(&v))
      return expr(i->condition.get()) && stmt(i->then_branch.get()) &&
             (!i->else_branch || stmt(i->else_branch.get()));
    if (const auto *w = std::get_if<WhileLoop>(&v))
      return expr(w->condition.get()) && stmt(w->body.get());
    if (const auto *f = std::get_if<ForLoop>(&v))
      return (!f->init || stmt(f->init.get())) && (!f->condition || expr(f->condition.get())) &&
             (!f->increment || stmt(f->increment.get())) && stmt(f->body.get());
    if (const auto *fi = std::get_if<ForInLoop>(&v)) {
      const auto *id = as_node<Identifier>(fi->iterable.get());
      const DataType t = id ? type_of(id->name) : TYPE_UNKNOWN;
      if (t == TYPE_ARRAY_INT || t == TYPE_ARRAY_BOOL) types[fi->variable] = TYPE_INT;
      else if (t == TYPE_ARRAY_FLOAT) types[fi->variable] = TYPE_FLOAT;
      else if (t == TYPE_ARRAY_STR) types[fi->variable] = TYPE_STRING;
      else
        return fail(fi->loc.line, tulpar::i18n::tr_en(
                                      "for-in tipli dizi uzerinde degil (nesne anahtarlari "
                                      "dizisi ayirir)",
                                      "for-in not over a typed array (object keys allocate "
                                      "an array)"));
      return stmt(fi->body.get());
    }
    if (const auto *r = std::get_if<ReturnStatement>(&v)) {
      if (!r->value) return true;
      if (as_node<ObjectLiteral>(r->value.get()) && fn->return_type == TYPE_CUSTOM &&
          fn->return_custom_type && scalar_struct(*fn->return_custom_type))
        return obj_fields(r->value.get());
      return expr(r->value.get());
    }
    if (std::get_if<BreakStatement>(&v) || std::get_if<ContinueStatement>(&v)) return true;
    if (const auto *tc = std::get_if<TryCatch>(&v))
      return fail(tc->loc.line, tulpar::i18n::tr_en("try/catch (istisna nesnesi ayirir)",
                                                    "try/catch (exception objects allocate)"));
    if (const auto *th = std::get_if<ThrowStatement>(&v))
      return fail(th->loc.line, tulpar::i18n::tr_en("throw (istisna nesnesi ayirir)",
                                                    "throw (exception objects allocate)"));
    if (std::get_if<FunctionDecl>(&v) || std::get_if<TypeDecl>(&v) || std::get_if<EnumDecl>(&v))
      return true;
    return expr(s);
  }
};

static std::string noalloc_check_fn(NoAllocState *st, const std::string &name) {
  auto m = st->memo.find(name);
  if (m != st->memo.end()) return m->second;
  auto d = st->ctx->fn_decls.find(name);
  if (d == st->ctx->fn_decls.end()) return "";
  if (st->active.count(name)) return "";   // ozyineleme: govdenin geri kalani denetleniyor
  st->active.insert(name);
  NoAllocWalk w{st, d->second, {}, {}, 0, {}};
  for (const auto &p : d->second->parameters) {
    w.types[p.name] = p.type;
    if (p.type == TYPE_CUSTOM && p.custom_type) w.custom[p.name] = *p.custom_type;
  }
  w.stmt(d->second->body.get());
  st->active.erase(name);
  std::string r;
  if (!w.why.empty()) {
    char b[800];
    snprintf(b, sizeof b, tulpar::i18n::tr_en("%s (satir %d)", "%s at line %d"), w.why.c_str(),
             w.line);
    r = b;
  }
  st->memo[name] = r;
  return r;
}

static void noalloc_check_program(TypeInferContext *ctx, const Program *prog) {
  NoAllocState st{ctx, {}, {}};
  for (const auto &s : prog->statements) {
    const auto *fn = as_node<FunctionDecl>(s.get());
    if (!fn || !fn->no_alloc) continue;
    const std::string r = noalloc_check_fn(&st, fn->name);
    if (!r.empty())
      report_error(ctx,
                   tulpar::i18n::tr_en("'%s' @no_alloc ama ayiriyor: %s (fonksiyon satir %d)",
                                       "'%s' is @no_alloc but allocates: %s (function at line %d)"),
                   fn->name.c_str(), r.c_str(), fn->loc.line);
  }
}

}  // namespace

// `tulpar analyze` (K157): ayni denetimi @no_alloc isareti OLMAYAN
// fonksiyonlara da uygular — raporun kaynagi derleyicinin kendi kurali,
// ayri bir kopya degil (tests/analyze_smoke.sh bunu isaretleyip olcuyor).
std::vector<TypeinferAllocRow> typeinfer_alloc_report(TypeInferContext *ctx,
                                                      const ASTNode *program) {
  std::vector<TypeinferAllocRow> rows;
  const auto *prog = as_node<Program>(program);
  if (!ctx || !prog) return rows;
  NoAllocState st{ctx, {}, {}};
  for (const auto &s : prog->statements) {
    const auto *fn = as_node<FunctionDecl>(s.get());
    if (!fn) continue;
    rows.push_back({fn->name, fn->loc.line, fn->no_alloc, noalloc_check_fn(&st, fn->name)});
  }
  return rows;
}

// Bildirim tipi -> typeinfer tipi. `bool` parametresi C'de int: Tulpar'da
// hem bool hem int kabul eder (TYPE_INT + bool->int cagri kurali); float
// parametre int kabul eder (types_compatible int<->float). Dizgi parametresine
// sayi, sayiya dizgi gecmek ise yakalanir.
static DataType ext_param_type(tulpar::ext::CType t) {
  using tulpar::ext::CType;
  switch (t) {
  case CType::I32: case CType::I64: case CType::Bool: case CType::CBool: case CType::Ptr: return TYPE_INT;
  case CType::F32: case CType::F64: return TYPE_FLOAT;
  case CType::Str: return TYPE_STRING;
  case CType::Fn: // fonksiyon adi ya da 0 — kodgen denetler
  case CType::Struct: // struct degeri — kodgen yerlesimi denetler
  case CType::Void: break;
  }
  return TYPE_UNKNOWN;
}
static DataType ext_return_type(tulpar::ext::CType t) {
  using tulpar::ext::CType;
  switch (t) {
  case CType::Void: return TYPE_VOID;
  case CType::I32: case CType::I64: case CType::Ptr: return TYPE_INT;
  case CType::F32: case CType::F64: return TYPE_FLOAT;
  case CType::Bool: case CType::CBool: return TYPE_BOOL;
  case CType::Str: return TYPE_STRING;
  case CType::Fn: case CType::Struct: break;
  }
  return TYPE_UNKNOWN;
}
static void register_extension_signatures(TypeInferContext *ctx) {
  for (const auto &f : tulpar::ext::functions()) {
    std::vector<DataType> ps;
    for (auto t : f.params) ps.push_back(ext_param_type(t));
    typeinfer_register_function(ctx, f.name.c_str(), ext_return_type(f.ret),
                                ps.empty() ? nullptr : ps.data(), (int)ps.size());
    if (f.ret == tulpar::ext::CType::Void) void_builtin_names().insert(f.name);
  }
}

bool typeinfer_is_builtin_name(const char *name) {
  static const std::set<std::string> names = [] {
    TypeInferContext *c = typeinfer_create();
    register_builtin_signatures(c);
    std::set<std::string> out;
    for (const auto &kv : c->functions) out.insert(kv.first);
    typeinfer_destroy(c);
    return out;
  }();
  return name && names.count(name) > 0;
}

void typeinfer_program(TypeInferContext *ctx, const ASTNode *program) {
  const auto *prog = as_node<Program>(program);
  if (!prog) {
    return;
  }

  // Builtins go in BEFORE walking the AST so user code that calls a
  // builtin from a top-level statement (no enclosing function) is still
  // scrutinised. User-defined functions then layer on top — if a user
  // happens to define `func len(...)`, their signature wins (last write).
  register_builtin_signatures(ctx);

  // Bu noktada ctx->functions YALNIZ yerlesikleri tutuyor (ice aktarilan
  // modul disa aktarimlari daha sonra dolduruluyor). Yani buradaki kume,
  // "yerlesik adlari"nin tam listesi.
  std::set<std::string> builtin_names;
  for (const auto &kv : ctx->functions) builtin_names.insert(kv.first);

  // Yerel eklenti fonksiyonlari (K303): yerlesiklerden SONRA, kullanici
  // tanimlarindan ONCE — yani programin ayni adli fonksiyonu onu golgeler
  // (kodgenle ayni kural). Yerlesik adini tasiyan eklenti fonksiyonu yukleme
  // aninda reddediliyor (typeinfer_is_builtin_name), burada catisma yok.
  register_extension_signatures(ctx);

  for (const auto &stmt : prog->statements) {
    if (const auto *func = as_node<FunctionDecl>(stmt.get())) {
      // Yerlesigin adini tasiyan kullanici tanimi ARTIK KAZANIYOR (codegen
      // 2026-09-04'te duzeltildi; eskiden yerlesik kazaniyor ve bu tamamen
      // sessizdi — `func exit(int x)` tanimlayan program exit(5) cagirinca
      // surec 5 ile sonlaniyordu). Ama sessiz de olmamali: Tulpar'in tek
      // kuresel ad alani yuzunden bu golgeleme programin TAMAMINI kapsiyor,
      // ice aktarilan stdlib dahil — yani `func len(...)` tanimlamak
      // wings/router icindeki len cagrilarini da senin surumune yonlendirir.
      if (builtin_names.count(func->name)) {
        emit_note(func->loc.line,
                tulpar::i18n::tr_en(
                    "[typecheck] %s:%d: '%s' bir yerlesigin adi; tanimin onu "
                    "programin TAMAMINDA (ice aktarilan kutuphaneler dahil) "
                    "golgeliyor\n",
                    "[typecheck] %s:%d: '%s' is a built-in name; your "
                    "definition shadows it across the WHOLE program "
                    "(imported libraries included)\n"),
                ctx->source_path.empty() ? "<kaynak>" : ctx->source_path.c_str(),
                func->loc.line, func->name.c_str());
      }
      std::vector<DataType> param_types;
      param_types.reserve(func->parameters.size());
      for (const auto &param : func->parameters) {
        param_types.push_back(param.type);
      }
      typeinfer_register_function(ctx, func->name.c_str(), func->return_type,
                                  param_types.empty() ? nullptr : param_types.data(),
                                  static_cast<int>(param_types.size()));
      ctx->user_functions.insert(func->name);
      if (func->is_async) ctx->async_fns[func->name] = func->return_type;   // K068
      ctx->local_fn_line.emplace(func->name, func->loc.line);
      register_fn_enum(ctx, func->name, func);
      register_fn_custom(ctx, func->name, func);
      // Varsayilansiz parametre de zorunlu (2026-12-28): eksigi 0 oluyor ve
      // `carp(3)` sessizce 0 donuyordu. Moduller haric: wings `serve()`
      // gibi 0'i "varsayilan" sayan eski imzalar var.
      if (!ctx->fn_required.count(func->name))
        ctx->fn_required[func->name] = static_cast<int>(func->parameters.size());
      ctx->fn_decls.emplace(func->name, func);   // K041
    }
    // K027: enum uyeleri (match tamligi).
    if (const auto *ed = as_node<EnumDecl>(stmt.get())) {
      if (!ctx->enum_members.count(ed->name)) ctx->enum_members[ed->name] = ed->members;
    }
    // Pre-scan struct declarations so `<TypeName> ident;` decls
    // anywhere in the program (even before the type's definition
    // textually) can validate against ctx->struct_types.
    if (const auto *type_decl = as_node<TypeDecl>(stmt.get())) {
      if (ctx->struct_types.count(type_decl->name)) {
        report_error(ctx, "Duplicate struct/type declaration '%s' at line %d",
                     type_decl->name.c_str(), type_decl->loc.line);
      } else {
        StructTypeInfo info;
        info.field_names = type_decl->field_names;
        info.field_types = type_decl->field_types;
        info.field_custom_types = type_decl->field_custom_types;
        ctx->struct_types[type_decl->name] = std::move(info);
      }
    }
    // P23 — SEMBOL COZUMU BILDIRIM SIRASINA BAGLI DEGILDIR (2026-09-11).
    //
    // Ust duzey global'ler eskiden YALNIZ ana gezintide, kaynak sirasiyla
    // kaydoluyordu. Yani bir global'i bildirim satirindan ONCE kullanan her
    // fonksiyon govdesi DENETIMSIZ kaliyordu: ad cozulemiyor, tip UNKNOWN'a
    // dusuyor, ustundeki her kontrol atlaniyor — sessizce.
    //
    // Olculdu: ayni hata iki siralamada iki farkli sonuc veriyordu.
    //   int sayac = 5;  func oku(): int { return length(sayac); }  -> YAKALANIR
    //   func oku(): int { return length(sayac); }  int sayac = 5;  -> KACAR
    // Korpusta 1353 ust duzey global'in 231'i ilk kullanimindan sonra
    // bildirilmis (lib/scene3d.tpr tek basina 192) — kenar durum degil.
    //
    // Fonksiyonlar ve struct'lar bu on-gecise ZATEN giriyordu; eksik olan
    // tek kategori global'lerdi. Yani duzeltme yeni bir mekanizma degil,
    // var olan on-gecisin tamamlanmasi.
    if (const auto *gvar = as_node<VariableDecl>(stmt.get())) {
      // YALNIZ acik tipli bildirimler. `var x = e;`in tipi e'den cikiyor;
      // on-gecişte infer_expr cagirmak hem yan etkili (tani basar, cift
      // raporlar) hem de ayni sira sorununu bir katman yukari tasirdi
      // (e baska bir global'e bakabilir). Olculdu: riskli 231 site'in
      // TAMAMI acik tipli, tek bir `var` yok — kisit kapsamda kayip
      // yaratmiyor.
      //
      // ⚠ Bu YALNIZCA COZUM (ad -> tip). BASLATMA sirasi ayri bir sorudur ve
      // ayri denetlenir: ust duzeyde bildirim satirindan once okunan bir
      // global calisma zamaninda hala sifirdir.
      if (gvar->data_type != TYPE_UNKNOWN && gvar->data_type != TYPE_VOID &&
          gvar->data_type != TYPE_UNSPECIFIED) {
        typeinfer_add_symbol(ctx, gvar->name.c_str(), gvar->data_type);
        set_symbol_enum(ctx, gvar->name, enum_tag(gvar->data_type, gvar->enum_type));  // K027
      }
      // Baslatma tarafi: hangi satirda bildirilmis? (tipi cikarilamayan
      // `var` global'leri de buraya girer — cozumlerini yapamasak da
      // BASLATMA sirasini denetleyebiliriz.)
      ctx->global_decl_line[gvar->name] = gvar->loc.line;
    }
    // Programda import varsa, yerel olmayan custom-type'lar için "Unknown type"
    // uyarısını bastır (tip import edilen modülden gelmiş olabilir; typeinfer
    // modül kaynağını parse etmediğinden struct'ını göremez).
    if (as_node<ImportStatement>(stmt.get())) {
      ctx->has_imports = true;
    }
  }

  // Imported signatures come in AFTER the local pre-scan so this file's own
  // declarations always win a name clash, and the gap-filling in
  // register_module_exports needs no special case for it.
  if (ctx->has_imports) {
    std::set<std::string> visited;
    // Ana dosyanin import'lari ONUN dizinine gore (oyun geri bildirimi #6);
    // ana dosyanin kimligi ziyaret edilmis sayilir (geri ice aktarma no-op).
    const std::string &root_path =
        ctx->import_base_path.empty() ? ctx->source_path : ctx->import_base_path;
    const std::string root_dir = tulpar::imports::dir_of(root_path);
    if (!root_path.empty())
      visited.insert(tulpar::imports::identity(root_path) + '\x1f');
    for (const auto &stmt : prog->statements) {
      if (const auto *imp = as_node<ImportStatement>(stmt.get())) {
        register_module_exports(ctx, imp->path, imp->alias, root_dir, visited, 0);
      }
    }
  }

  // P23-v2 (K053, 2026-09-27): `var` GLOBAL'lerin tipi de SIRADAN BAGIMSIZ.
  // Yukaridaki on-gecis yalniz acik tipli global'leri kaydediyordu: `func
  // oku(): int { return length(sayac); }  var sayac = 5;` KACIYORDU (ayni
  // sey `int sayac` ile yakalaniyordu). Burada baslatici SESSIZCE cikariliyor
  // (tani basilmaz/sayilmaz — ana gezinti ayni ifadeyi yeniden denetler);
  // yan etkiler (sembol tablosu) tur sonunda geri aliniyor, yalniz bulunan
  // global tipleri ekleniyor. Bir `var` baska bir, daha ASAGIDA bildirilen
  // `var`'a dayanabilir: sabit noktaya kadar (en cok 4 tur).
  {
    std::vector<const VariableDecl *> var_globals;
    for (const auto &stmt : prog->statements) {
      const auto *gv = as_node<VariableDecl>(stmt.get());
      if (gv && gv->initializer &&
          (gv->data_type == TYPE_UNKNOWN || gv->data_type == TYPE_VOID) &&
          !ctx->symbols.count(gv->name))
        var_globals.push_back(gv);
    }
    for (int round = 0; round < 4 && !var_globals.empty(); round++) {
      const auto saved_symbols = ctx->symbols;
      const bool saved_silent = ctx->silent;
      const int saved_errors = ctx->error_count;
      ctx->silent = true;
      std::vector<std::pair<const VariableDecl *, DataType>> found;
      for (const auto *gv : var_globals) {
        DataType t = infer_expr(ctx, gv->initializer.get());
        if (t != TYPE_UNKNOWN && t != TYPE_VOID && t != TYPE_UNSPECIFIED)
          found.emplace_back(gv, t);
      }
      ctx->silent = saved_silent;
      ctx->error_count = saved_errors;
      ctx->symbols = saved_symbols;
      if (found.empty()) break;
      for (const auto &f : found) {
        typeinfer_add_symbol(ctx, f.first->name.c_str(), f.second);
        set_symbol_enum(ctx, f.first->name, enum_name_of(ctx, f.first->initializer.get()));
      }
      std::vector<const VariableDecl *> rest;
      for (const auto *gv : var_globals)
        if (!ctx->symbols.count(gv->name)) rest.push_back(gv);
      var_globals.swap(rest);
    }
  }

  // Veri yarisi denetimi: tip cikarimindan BAGIMSIZ bir analiz (kendi
  // gezicisi var), ama ayni tani kapisindan cikiyor. Ana gezintiden ONCE
  // kosuyor ki tanilari kaynak sirasinda gorunsun.
  std::vector<tulpar::LintModul> lint_mod;
  for (size_t i = 0; i < ctx->module_asts.size(); i++)
    lint_mod.push_back({ctx->module_asts[i].get(), ctx->module_asts_ad[i].first,
                        ctx->module_asts_ad[i].second});
  ctx->error_count += tulpar::thread_lint_run(program, ctx->source_path,
                                              ctx->warning_mode, lint_mod);

  for (const auto &stmt : prog->statements) {
    infer_stmt(ctx, stmt.get());
    // Bildirimin KENDISI islendikten sonra isaretleniyor; once degil.
    // Onemi var: `int n = n + 1;` kendi baslatmasinda kendini okuyor ve
    // bunun da yakalanmasi gerekiyor.
    if (const auto *gvar = as_node<VariableDecl>(stmt.get())) {
      ctx->initialized_globals.insert(gvar->name);
    }
  }

  // `@no_alloc` (K041): ana gezintiden SONRA — global sembol tipleri dolu.
  noalloc_check_program(ctx, prog);
}
