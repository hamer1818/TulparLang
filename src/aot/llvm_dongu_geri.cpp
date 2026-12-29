// Dongu geri almasi — hangi dongude guvenli?
//
// Bellek guvenligi ve anlam calisma zamani bariyerlerinden geliyor: turdan
// disari yazilan kap KOPYALANMAZ, yerinde dis derinlige iner
// (runtime_bindings.cpp aot_tasi), yani paylasim korunur. Bu dosya bariyersiz
// yollari (tipli struct alani, dis dizgi yereli, kapanis, await, taninmayan
// yerlesik) ayiklar. Beyaz liste: taninmayan her yapi "uygun degil" demek.
#include "llvm_dongu_geri.hpp"
#include "llvm_array_shape.hpp"

#include <algorithm>
#include <cstring>

namespace {

enum YerlesikTur { Y_SAYI, Y_AYIRMAZ, Y_AYIRIR };

const std::unordered_map<std::string, YerlesikTur> &yerlesikler() {
  static const std::unordered_map<std::string, YerlesikTur> t = [] {
    std::unordered_map<std::string, YerlesikTur> m;
    for (const char *n :
         {"len", "length", "abs", "sqrt", "sin", "cos", "tan", "asin", "acos", "atan", "atan2",
          "sinh", "cosh", "tanh", "exp", "log", "log2", "log10", "cbrt", "pow", "floor", "ceil",
          "round", "trunc", "fmod", "hypot", "min", "max", "mod", "random", "randint", "time_ms",
          "clock_ms", "timestamp", "toInt", "toFloat", "toBool", "ord", "isInt", "isFloat",
          "isBool", "isString", "isArray", "isObject", "isEmpty", "isAlpha", "isDigit", "contains",
          "startsWith", "endsWith", "indexOf", "count", "file_exists", "write_file", "append_file",
          "make_dirs", "delete_file", "delete_dir", "delete_tree", "move_file", "copy_file", "is_dir",
          "is_file", "file_size", "file_mtime"})
      m[n] = Y_SAYI;
    for (const char *n : {"print", "pop", "remove_at", "typeof"}) m[n] = Y_AYIRMAZ;
    for (const char *n :
         {"toString", "toJson", "fromJson", "split", "join", "substring", "trim", "upper", "lower",
          "toUpper", "toLower", "capitalize", "replace", "repeat", "keys", "values", "chr", "range",
          "array_fill", "csv_parse", "csv_emit", "parse_query", "parse_iso8601", "format_iso8601",
          "date_add_seconds", "now_iso8601", "base64_encode", "base64_decode", "hex_decode",
          "sha256", "sha1", "sha1_hex", "hmac_sha256", "html_escape", "regex_match",
          "regex_search", "regex_capture", "regex_replace", "read_file", "input", "uuid_v4",
          "secure_token", "db_query", "db_execute", "list_dir", "current_dir", "temp_dir"})
      m[n] = Y_AYIRIR;
    return m;
  }();
  return t;
}

bool sayi_tipi(DataType t) { return t == TYPE_INT || t == TYPE_FLOAT || t == TYPE_BOOL; }

struct Ad {
  DonguTip tip;
  bool param = false;
};

struct Gezgin {
  const DonguOrtam &ort;
  const std::unordered_map<std::string, DonguOzet> &oz;
  std::vector<std::string> &gorulen;  // cozumlenmesi gereken fonksiyonlar
  bool fonksiyonda;                   // dis adlar: global mi, dongunun cevresi mi
  bool donus_olabilir;
  DonguOzet s;
  std::vector<std::unordered_map<std::string, Ad>> kapsam;

  Ad *ic(const char *n) {
    if (!n) return nullptr;
    for (size_t i = kapsam.size(); i-- > 0;) {
      auto it = kapsam[i].find(n);
      if (it != kapsam[i].end()) return &it->second;
    }
    return nullptr;
  }
  DonguTip tip(const char *n) {
    if (!n) return {};
    if (Ad *a = ic(n)) return a->tip;
    return fonksiyonda ? ort.kuresel_ad(n) : ort.dis_ad(n);
  }
  bool red() { s.guvenli = false; return false; }

  static const char *kok(const ASTNode_C *n) {  // `ad[...]` -> ad
    if (!n || n->type != AST_ARRAY_ACCESS) return nullptr;
    if (n->left) return n->left->type == AST_IDENTIFIER ? n->left->name : nullptr;
    return n->name;
  }

  // Turda kurulmus bir nesneye bakmadigi bilinen deger: sayi/bool ya da dizgi
  // sabiti (olumsuz). `int` bildirimi zayif kanit; bariyerler onu tamamliyor.
  bool kacmaz(const ASTNode_C *n) {
    return n && (n->type == AST_STRING_LITERAL || sayi(n));
  }
  bool sayi(const ASTNode_C *n) {
    if (!n) return false;
    switch (n->type) {
    case AST_INT_LITERAL: case AST_FLOAT_LITERAL: case AST_BOOL_LITERAL: case AST_NULL_LITERAL:
      return true;
    case AST_IDENTIFIER: {
      DonguTip t = tip(n->name);
      return t.bilinen && sayi_tipi(t.tip);
    }
    case AST_UNARY_OP: return true;
    case AST_BINARY_OP:
      return n->op != TOKEN_PLUS || (sayi(n->left) && sayi(n->right));
    case AST_TERNARY: return sayi(n->then_branch) && sayi(n->else_branch);
    case AST_ARRAY_ACCESS: {
      DonguTip t = tip(kok(n));
      return t.bilinen && (t.tip == TYPE_ARRAY_INT || t.tip == TYPE_ARRAY_FLOAT ||
                           t.tip == TYPE_ARRAY_BOOL || t.skaler_struct);
    }
    case AST_FUNCTION_CALL: {
      if (n->receiver || n->callee || !n->name) return false;
      if (const ASTNode_C *f = ort.fonksiyon(n->name)) return sayi_tipi(f->return_type);
      auto it = yerlesikler().find(n->name);
      return it != yerlesikler().end() && it->second == Y_SAYI;
    }
    default: return false;
    }
  }
  bool dizgi_olasi(const ASTNode_C *n) {
    if (!n) return false;
    if (n->type == AST_STRING_LITERAL) return true;
    if (n->type == AST_IDENTIFIER) {
      DonguTip t = tip(n->name);
      return t.bilinen && t.tip == TYPE_STRING;
    }
    if (n->type == AST_BINARY_OP && n->op == TOKEN_PLUS)
      return dizgi_olasi(n->left) || dizgi_olasi(n->right);
    if (n->type == AST_FUNCTION_CALL && n->name) {
      if (const ASTNode_C *f = ort.fonksiyon(n->name)) return f->return_type == TYPE_STRING;
      return strcmp(n->name, "toString") == 0;
    }
    return false;
  }

  static bool saf_anahtar(const ASTNode_C *n) {
    if (!n) return true;
    switch (n->type) {
    case AST_INT_LITERAL: case AST_STRING_LITERAL: case AST_IDENTIFIER: return true;
    case AST_BINARY_OP: return saf_anahtar(n->left) && saf_anahtar(n->right);
    case AST_FUNCTION_CALL:
      return n->name && !n->receiver && !n->callee && strcmp(n->name, "toString") == 0 &&
             n->argument_count == 1 && saf_anahtar(n->arguments[0]);
    default: return false;
    }
  }

  void bildir(const ASTNode_C *n) {
    Ad a;
    a.tip.bilinen = true;
    a.tip.tip = n->data_type;
    const char *ct = n->return_custom_type ? n->return_custom_type : n->elem_custom_type;
    a.tip.skaler_struct = n->data_type == TYPE_CUSTOM && ct && ort.skaler_struct(ct);
    kapsam.back()[n->name] = a;
  }

  // Deger tutan her yazmasi bariyerden gecen kap mi? Tipli struct'in alani
  // duz store: turun icinde bildirildiyse zararsiz, disaridaysa sarkardi.
  static bool kap_tipi(const DonguTip &t) {
    return t.bilinen && (t.tip == TYPE_JSON || t.tip == TYPE_ARRAY || t.tip == TYPE_ARRAY_JSON ||
                         t.tip == TYPE_ARRAY_STR);
  }
  bool nesne_yaz(const char *ad) {
    if (const Ad *a = ic(ad))
      return !a->param || a->tip.tip != TYPE_CUSTOM ? true : red();
    return kap_tipi(tip(ad)) ? true : red();
  }
  bool elemana_yaz(const ASTNode_C *hedef, const ASTNode_C *deger) {
    if (kacmaz(deger)) return true;
    while (hedef && hedef->type == AST_ARRAY_ACCESS && hedef->left) hedef = hedef->left;
    const char *k = hedef && (hedef->type == AST_IDENTIFIER || hedef->type == AST_ARRAY_ACCESS)
                        ? hedef->name : nullptr;
    return k ? nesne_yaz(k) : red();
  }
  bool ada_yaz(const char *ad, const ASTNode_C *deger, bool birlesik) {
    if (ic(ad)) return true;
    DonguTip t = tip(ad);
    if (t.bilinen && sayi_tipi(t.tip)) return true;
    if (birlesik) return red();
    // Dizgi yerelinin oteki atamalari disarida: her turda kopyalanirdi
    // (`s = s + x` metin_ekle'de).
    return kacmaz(deger) || kap_tipi(t) ? true : red();
  }

  // Tamponlu ekleme parcalari dogrudan tampona yazilir: gecici yalniz parcanin
  // kendi icinde ayrilir.
  bool metin_ekle(const std::vector<ASTNode_C *> &parca) {
    for (const ASTNode_C *p : parca) {
      if (p->type == AST_FUNCTION_CALL && p->name && !p->receiver && !p->callee &&
          p->argument_count == 1 && strcmp(p->name, "toString") == 0 && !ort.fonksiyon("toString"))
        p = p->arguments[0];
      if (!gez(p)) return false;
    }
    return true;
  }

  bool cagri(const ASTNode_C *n) {
    if (n->callee || !n->name) return red();
    if (n->receiver && !gez(n->receiver)) return false;
    for (int i = 0; i < n->argument_count; i++)
      if (!gez(n->arguments[i])) return false;
    const std::string ad = n->name;
    if (n->receiver) {
      std::vector<std::string> adaylar = ort.alici_adaylari(ad);
      if (!adaylar.empty()) {
        for (const std::string &a : adaylar) {
          const DonguOzet o = fonk(a);
          if (!o.guvenli) return red();
          s.ayirir |= o.ayirir;
        }
        return true;
      }
    } else {
      // Ayni adli degisken (kapanis tutan yerel/global) cagriyi golgeler.
      if (ic(n->name) || tip(n->name).bilinen) return red();
      if (ort.fonksiyon(ad)) {
        const DonguOzet o = fonk(ad);
        if (!o.guvenli) return red();
        s.ayirir |= o.ayirir;
        return true;
      }
    }
    if (ad == "push" && !n->receiver && n->argument_count == 2) {
      // push hep calisma zamani bariyerinden gecer. Var olan bir degeri eklemek
      // turda bir sey KURMAZ (`push(kuyruk, v)`): bariyerin kopyasi da, dizinin
      // buyumesi de kabin omrunde. Taze degeri kuran ifade `gez`de isaretlendi.
      const ASTNode_C *d = n->arguments[1];
      s.ayirir |= !kacmaz(d) && d->type != AST_IDENTIFIER && d->type != AST_ARRAY_ACCESS;
      return true;
    }
    auto it = yerlesikler().find(ad);
    if (it == yerlesikler().end()) return red();
    s.ayirir |= it->second == Y_AYIRIR;
    return true;
  }
  DonguOzet fonk(const std::string &ad) {
    auto it = oz.find(ad);
    if (it != oz.end()) return it->second;
    gorulen.push_back(ad);
    return {};
  }

  bool blok(const ASTNode_C *n) {
    kapsam.emplace_back();
    const bool r = gez(n);
    kapsam.pop_back();
    return r;
  }

  bool gez(const ASTNode_C *n) {
    if (!n) return true;
    if (!s.guvenli) return false;
    switch (n->type) {
    case AST_INT_LITERAL: case AST_FLOAT_LITERAL: case AST_STRING_LITERAL:
    case AST_BOOL_LITERAL: case AST_NULL_LITERAL: case AST_IDENTIFIER:
    case AST_BREAK: case AST_CONTINUE:
      return true;
    case AST_BINARY_OP:
      if (n->op == TOKEN_PLUS && (dizgi_olasi(n->left) || dizgi_olasi(n->right))) s.ayirir = true;
      return gez(n->left) && gez(n->right);
    case AST_UNARY_OP: return gez(n->left) && gez(n->right);
    case AST_TERNARY:
      return gez(n->condition) && gez(n->then_branch) && gez(n->else_branch);
    case AST_ARRAY_LITERAL:
      s.ayirir = true;
      for (int i = 0; i < n->element_count; i++)
        if (!gez(n->elements[i])) return false;
      return true;
    case AST_OBJECT_LITERAL:
      s.ayirir = true;
      for (int i = 0; i < n->object_count; i++)
        if (!gez(n->object_values[i])) return false;
      return true;
    case AST_ARRAY_ACCESS: {
      if (!gez(n->left)) return false;
      // `m["k" + toString(i)]`: saf anahtarin gecicisini kodgen erisimden sonra
      // zaten birakiyor (key_expr_is_pure); tek basina nokta acmaya degmez.
      const bool once = s.ayirir;
      if (!gez(n->index)) return false;
      if (saf_anahtar(n->index)) s.ayirir = once;
      return true;
    }
    case AST_FUNCTION_CALL: return cagri(n);
    case AST_VARIABLE_DECL: {
      const bool once = s.ayirir;
      if (!gez(n->right) || !n->name) return n->name ? false : red();
      bildir(n);
      // `P p = {x: 1};` kutusuz struct: yigina ayirmaz.
      if (ic(n->name)->tip.skaler_struct && n->right && n->right->type == AST_OBJECT_LITERAL)
        s.ayirir = once;
      return true;
    }
    case AST_ASSIGNMENT:
    case AST_COMPOUND_ASSIGN: {
      std::vector<ASTNode_C *> parca;
      const char *hedef = metin_eklemesi(n, &parca);
      if (hedef && !ic(hedef) && !fonksiyonda && ort.dis_ad(hedef).metin) return metin_ekle(parca);
      if (!gez(n->right)) return false;
      if (n->left) {
        if (n->left->type == AST_IDENTIFIER)
          return ada_yaz(n->left->name, n->right, n->type == AST_COMPOUND_ASSIGN);
        return gez(n->left) && elemana_yaz(n->left, n->right);
      }
      if (!n->name || !n->name[0]) return red();
      if (n->type == AST_COMPOUND_ASSIGN && dizgi_olasi(n->right)) s.ayirir = true;
      return ada_yaz(n->name, n->right, n->type == AST_COMPOUND_ASSIGN);
    }
    case AST_INCREMENT: case AST_DECREMENT: return gez(n->left);
    case AST_RETURN:
      if (!donus_olabilir) return red();
      return gez(n->return_value);
    case AST_IF:
      return gez(n->condition) && blok(n->then_branch) && blok(n->else_branch);
    case AST_WHILE: return gez(n->condition) && blok(n->body);
    case AST_FOR: {
      kapsam.emplace_back();
      const bool r = gez(n->init) && gez(n->condition) && blok(n->body) && gez(n->increment);
      kapsam.pop_back();
      return r;
    }
    case AST_FOR_IN: {
      if (!gez(n->iterable) || !n->name) return n->name ? false : red();
      kapsam.emplace_back();
      kapsam.back()[n->name] = Ad{};
      const bool r = blok(n->body);
      kapsam.pop_back();
      return r;
    }
    case AST_BLOCK: {
      kapsam.emplace_back();
      bool r = true;
      for (int i = 0; r && i < n->statement_count; i++) r = gez(n->statements[i]);
      kapsam.pop_back();
      return r;
    }
    case AST_TRY_CATCH: {
      if (!blok(n->try_block)) return false;
      kapsam.emplace_back();
      if (n->catch_var) kapsam.back()[n->catch_var] = Ad{};
      const bool r = blok(n->catch_block);
      kapsam.pop_back();
      return r && blok(n->finally_block);
    }
    case AST_THROW: return gez(n->throw_expr);
    default: return red();  // lambda, await, match, ic fonksiyon, import, ...
    }
  }
};

DonguOzet fonksiyonu_gez(const ASTNode_C *f, const DonguOrtam &ort,
                         const std::unordered_map<std::string, DonguOzet> &oz,
                         std::vector<std::string> &gorulen) {
  DonguOzet kotu;
  kotu.guvenli = false;
  if (!f || f->type != AST_FUNCTION_DECL || f->is_async || !f->body) return kotu;
  Gezgin g{ort, oz, gorulen, true, true, {}, {}};
  g.kapsam.emplace_back();
  for (int i = 0; i < f->param_count; i++) {
    const ASTNode_C *p = f->parameters[i];
    if (!p || !p->name) return kotu;
    Ad a;
    a.tip.bilinen = true;
    a.tip.tip = p->data_type;
    a.param = true;
    g.kapsam.back()[p->name] = a;
  }
  g.gez(f->body);
  return g.s.guvenli ? g.s : kotu;
}

}  // namespace

// ---- METIN TAMPONU ---------------------------------------------------------
namespace {

// Dogrudan cocuklar (alan listesi walk_all'da, tek yerde).
template <class F>
void cocuklar(const ASTNode_C *n, F f) {
  tulpar_ast_cocuklar(const_cast<ASTNode_C *>(n), [](ASTNode_C *c, void *p) -> int {
    (*static_cast<F *>(p))(c);
    return 1;
  }, &f);
}

bool duz_ad(const ASTNode_C *n, const char *ad) {
  return n && n->type == AST_IDENTIFIER && !n->is_moved && n->name && strcmp(n->name, ad) == 0;
}

struct MetinTarama {
  std::unordered_set<std::string> aday, kotu;
  std::vector<const ASTNode_C *> kosul;  // her turda degerlendirilen, deyim olmayan ifadeler

  // Ifadenin icindeki atamalar tamponu gormez; kapanistaki ad yakalanir.
  void ifade(const ASTNode_C *n) {
    if (!n) return;
    if (n->type == AST_LAMBDA || n->type == AST_FUNCTION_DECL) return hepsi(n);
    switch (n->type) {
    case AST_ASSIGNMENT: case AST_COMPOUND_ASSIGN: case AST_INCREMENT: case AST_DECREMENT:
    case AST_VARIABLE_DECL: case AST_FOR_IN:
      if (n->name) kotu.insert(n->name);
      if (n->left && n->left->name) kotu.insert(n->left->name);
      break;
    default: break;
    }
    cocuklar(n, [this](const ASTNode_C *c) { ifade(c); });
  }
  void hepsi(const ASTNode_C *n) {
    if (n->name) kotu.insert(n->name);
    cocuklar(n, [this](const ASTNode_C *c) { hepsi(c); });
  }
  void kosulda(const ASTNode_C *n) {
    if (!n) return;
    ifade(n);
    kosul.push_back(n);
  }
  void deyim(const ASTNode_C *n) {
    if (!n) return;
    switch (n->type) {
    case AST_BLOCK:
      for (int i = 0; i < n->statement_count; i++) deyim(n->statements[i]);
      return;
    case AST_IF:
      ifade(n->condition);
      deyim(n->then_branch);
      deyim(n->else_branch);
      return;
    case AST_WHILE:
      kosulda(n->condition);
      deyim(n->body);
      return;
    case AST_FOR:
      kosulda(n->init);
      kosulda(n->condition);
      kosulda(n->increment);
      deyim(n->body);
      return;
    case AST_FOR_IN:
      if (n->name) kotu.insert(n->name);
      ifade(n->iterable);
      deyim(n->body);
      return;
    case AST_TRY_CATCH:
      if (n->catch_var) kotu.insert(n->catch_var);
      deyim(n->try_block);
      deyim(n->catch_block);
      deyim(n->finally_block);
      return;
    case AST_ASSIGNMENT: case AST_COMPOUND_ASSIGN: {
      std::vector<ASTNode_C *> p;
      if (const char *ad = metin_eklemesi(n, &p)) aday.insert(ad);
      ifade(n->left);
      ifade(n->right);
      return;
    }
    default: ifade(n);
    }
  }
};

}  // namespace

const char *metin_eklemesi(const ASTNode_C *n, std::vector<ASTNode_C *> *parca) {
  parca->clear();
  if (!n || !n->name || !n->name[0] || n->left || !n->right) return nullptr;
  if (n->type == AST_COMPOUND_ASSIGN) {
    if (n->op != TOKEN_PLUS_EQUAL) return nullptr;
    parca->push_back(n->right);
    return n->name;
  }
  if (n->type != AST_ASSIGNMENT) return nullptr;
  ASTNode_C *e = n->right;
  for (; e && e->type == AST_BINARY_OP && e->op == TOKEN_PLUS && e->right; e = e->left)
    parca->push_back(e->right);
  // 16: calisma zamaninin parca siniri (aot_metin_ekle).
  if (parca->empty() || parca->size() > 16 || !duz_ad(e, n->name)) return nullptr;
  *parca = std::vector<ASTNode_C *>(parca->rbegin(), parca->rend());
  return n->name;
}

bool metin_paylasilir(const ASTNode_C *n, const char *ad, const MetinGolge &golgeli) {
  if (!n) return false;
  // Yalniz okuyan yerler `s`in kendisini alabilir; taninmayan her kullanim
  // paylasim sayilir.
  auto okur = [&](const ASTNode_C *c) { return !duz_ad(c, ad) && metin_paylasilir(c, ad, golgeli); };
  switch (n->type) {
  case AST_ASSIGNMENT: case AST_COMPOUND_ASSIGN: {
    std::vector<ASTNode_C *> parca;
    const char *h = metin_eklemesi(n, &parca);
    if (h && strcmp(h, ad) == 0) {
      for (const ASTNode_C *p : parca)
        if (okur(p)) return true;
      return false;
    }
    return metin_paylasilir(n->left, ad, golgeli) || metin_paylasilir(n->right, ad, golgeli);
  }
  case AST_BINARY_OP:
    switch (n->op) {
    case TOKEN_PLUS: case TOKEN_EQUAL: case TOKEN_NOT_EQUAL: case TOKEN_LESS:
    case TOKEN_GREATER: case TOKEN_LESS_EQUAL: case TOKEN_GREATER_EQUAL:
      return okur(n->left) || okur(n->right);
    default: break;
    }
    break;
  case AST_ARRAY_ACCESS:
    // Indeksteki `s` sozlukte anahtar olarak kalabilir; tabandaki yalniz okunur.
    if (!n->left && n->name && strcmp(n->name, ad) == 0)
      return metin_paylasilir(n->index, ad, golgeli);
    return okur(n->left) || metin_paylasilir(n->index, ad, golgeli);
  case AST_FUNCTION_CALL: {
    static const std::unordered_set<std::string> okuyan = {
        "len", "length", "print", "toInt", "toFloat", "ord", "contains", "startsWith", "endsWith",
        "indexOf", "count", "isEmpty", "write_file", "append_file"};
    if (n->receiver || n->callee || !n->name || !okuyan.count(n->name) || golgeli(n->name)) break;
    for (int i = 0; i < n->argument_count; i++)
      if (okur(n->arguments[i])) return true;
    return false;
  }
  default: break;
  }
  if (n->name && strcmp(n->name, ad) == 0) return true;
  bool r = false;
  cocuklar(n, [&](const ASTNode_C *c) { r = r || metin_paylasilir(c, ad, golgeli); });
  return r;
}

std::vector<std::string> dongu_metinleri(const ASTNode_C *d, const MetinGolge &golgeli) {
  MetinTarama t;
  t.deyim(d);
  std::vector<std::string> r;
  for (const std::string &ad : t.aday) {
    bool uygun = !t.kotu.count(ad);
    for (const ASTNode_C *k : t.kosul) uygun = uygun && !metin_paylasilir(k, ad.c_str(), golgeli);
    if (uygun) r.push_back(ad);
  }
  std::sort(r.begin(), r.end());  // belirlenimli IR
  return r;
}

const char *dongu_forin_adi(const ASTNode_C *d) {
  if (!d || d->type != AST_FOR || !d->init || !d->init->name ||
      strncmp(d->init->name, "__forin_idx_", 12) != 0 || !d->body ||
      d->body->type != AST_BLOCK || d->body->statement_count < 1)
    return nullptr;
  const ASTNode_C *a = d->body->statements[0];
  return a && a->type == AST_ASSIGNMENT ? a->name : nullptr;
}

bool dongu_geri_alinabilir(const ASTNode_C *d, bool donus_olabilir, const DonguOrtam &ort,
                           DonguOzetleri &kesin) {
  // `for (json x = ...; ...)`: baslatma turdan once kurulur, tur basinda
  // birakilamaz.
  if (d->type == AST_FOR && d->init &&
      (d->init->type != AST_VARIABLE_DECL || !sayi_tipi(d->init->data_type)))
    return false;
  // Sabit nokta: once iyimser, degisen kalmayana kadar yeniden gez. Ozetler
  // yalniz kotulesir, o yuzden biter.
  DonguOzetleri oz = kesin;
  std::vector<std::string> kume;
  DonguOzet son;
  auto ekle = [&](std::vector<std::string> &g) {
    bool yeni = false;
    for (const std::string &a : g)
      if (oz.emplace(a, DonguOzet{}).second) { kume.push_back(a); yeni = true; }
    g.clear();
    return yeni;
  };
  for (bool degisti = true; degisti;) {
    degisti = false;
    std::vector<std::string> g;
    Gezgin gz{ort, oz, g, false, donus_olabilir, {}, {}};
    gz.kapsam.emplace_back();
    if (const char *fi = dongu_forin_adi(d)) gz.kapsam.back()[fi] = Ad{};
    gz.gez(d);
    son = gz.s;
    if (!son.guvenli) return false;
    degisti |= ekle(g);
    for (size_t i = 0; i < kume.size(); i++) {
      const DonguOzet y = fonksiyonu_gez(ort.fonksiyon(kume[i]), ort, oz, g);
      if (!(y == oz[kume[i]])) { oz[kume[i]] = y; degisti = true; }
      degisti |= ekle(g);
    }
  }
  kesin = std::move(oz);
  return son.ayirir;
}
