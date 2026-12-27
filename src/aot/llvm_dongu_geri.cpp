// Dongu geri almasi — hangi dongude guvenli?
//
// Bellek guvenligi calisma zamani bariyerlerinden geliyor (kap yazmasi, global
// yazmasi, codegen'in yerel/donus/throw bariyeri): disari yazilan gecici deger
// kopyalanir. Bu dosya ANLAMI korur: kopya paylasimi bozar (`push(liste, o);
// o.x = 5;`), o yuzden turda kurulan bir NESNENIN disari kacabilecegi donguye
// hic dokunulmaz. Beyaz liste: taninmayan her yapi "uygun degil" demek.
#include "llvm_dongu_geri.hpp"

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
          "startsWith", "endsWith", "indexOf", "count", "file_exists", "write_file", "append_file"})
      m[n] = Y_SAYI;
    for (const char *n : {"print", "pop", "remove_at", "typeof"}) m[n] = Y_AYIRMAZ;
    for (const char *n :
         {"toString", "toJson", "fromJson", "split", "join", "substring", "trim", "upper", "lower",
          "toUpper", "toLower", "capitalize", "replace", "repeat", "keys", "values", "chr", "range",
          "array_fill", "csv_parse", "csv_emit", "parse_query", "parse_iso8601", "format_iso8601",
          "date_add_seconds", "now_iso8601", "base64_encode", "base64_decode", "hex_decode",
          "sha256", "sha1", "sha1_hex", "hmac_sha256", "html_escape", "regex_match",
          "regex_search", "regex_capture", "regex_replace", "read_file", "input", "uuid_v4",
          "secure_token", "db_query", "db_execute"})
      m[n] = Y_AYIRIR;
    return m;
  }();
  return t;
}

bool sayi_tipi(DataType t) { return t == TYPE_INT || t == TYPE_FLOAT || t == TYPE_BOOL; }

struct Ad {
  DonguTip tip;
  int param = -1;
  bool taze = false;     // yalniz `{}` / `[]` literaliyle kuruldu: takma adi yok
  bool nesne_yazildi = false;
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
    a.taze = !n->right || n->right->type == AST_OBJECT_LITERAL || n->right->type == AST_ARRAY_LITERAL;
    kapsam.back()[n->name] = a;
  }

  // `ad` kabinin icine NESNE yaziliyor.
  bool nesne_yaz(const char *ad) {
    Ad *a = ic(ad);
    if (!a) return red();
    if (a->param >= 0 && a->param < 64) { a->nesne_yazildi = true; s.yazilan |= 1ull << a->param; return true; }
    if (!a->taze) return red();
    a->nesne_yazildi = true;
    return true;
  }
  bool elemana_yaz(const ASTNode_C *hedef, const ASTNode_C *deger) {
    if (kacmaz(deger)) return true;
    const char *k = kok(hedef);
    return k ? nesne_yaz(k) : red();
  }
  bool ada_yaz(const char *ad, const ASTNode_C *deger, bool birlesik) {
    if (Ad *a = ic(ad)) {
      const bool literal = deger && !birlesik &&
          (deger->type == AST_OBJECT_LITERAL || deger->type == AST_ARRAY_LITERAL);
      if (!literal) {
        a->taze = false;                  // artik baska bir kabin takma adi olabilir
        a->param = -1;
        if (a->nesne_yazildi) return red();
      }
      return true;
    }
    DonguTip t = tip(ad);
    if (t.bilinen && sayi_tipi(t.tip)) return true;
    return !birlesik && kacmaz(deger) ? true : red();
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
          if (!o.guvenli || o.yazilan) return red();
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
        for (int i = 0; i < 64; i++) {
          if (!(o.yazilan >> i & 1)) continue;
          if (i >= n->argument_count) continue;  // varsayilan deger: sabit
          const ASTNode_C *arg = n->arguments[i];
          if (arg->type != AST_IDENTIFIER || !nesne_yaz(arg->name)) return red();
        }
        return true;
      }
    }
    if (ad == "push" && !n->receiver && n->argument_count == 2) {
      s.ayirir |= !kacmaz(n->arguments[1]);
      if (kacmaz(n->arguments[1])) return true;
      const ASTNode_C *k = n->arguments[0];
      return k->type == AST_IDENTIFIER ? nesne_yaz(k->name) : red();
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
    case AST_COMPOUND_ASSIGN:
      if (!gez(n->right)) return false;
      if (n->left) {
        if (n->left->type == AST_IDENTIFIER)
          return ada_yaz(n->left->name, n->right, n->type == AST_COMPOUND_ASSIGN);
        return gez(n->left) && elemana_yaz(n->left, n->right);
      }
      if (!n->name || !n->name[0]) return red();
      if (n->type == AST_COMPOUND_ASSIGN && dizgi_olasi(n->right)) s.ayirir = true;
      return ada_yaz(n->name, n->right, n->type == AST_COMPOUND_ASSIGN);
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
    a.param = i;
    if (i >= 64) return kotu;
    g.kapsam.back()[p->name] = a;
  }
  g.gez(f->body);
  return g.s.guvenli ? g.s : kotu;
}

}  // namespace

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
