// Tipsiz struct dizisi onerisi (2026-12-27). Ne ve neden: struct_dizi_oneri.hpp.
//
// KURAL BEYAZ LISTE: oneri, tip yazildiginda programin AYNI seyi yaptigi
// gosterilebiliyorsa cikar. Taninmayan her kullanim diziyi susturur; bedeli
// kacan oneri, yanlis oneri degil. Olculen anlam farklari (hepsi susturur):
//   * `for (e in ps) { e.k = 1; }` / `var e = ps[0]; e.k = 1;` — var'da dizi
//     degisir, P[]'te kopya degisir;
//   * `push(qs, ps[0]); ps[0].k = 1;` — var'da qs de degisir;
//   * `ps[0].x = 3` (x float) — var'da int kalir, `/ 2` farkli sonuc verir;
//   * `var p = f(); push(ps, p)`, `ps[0].yeni = 1` — P[]'te derlenmez;
//   * bos dizide `pop` — var'da sessiz, P[]'te hata;
//   * str / ic ice struct alanli P icin `P[]` hic kurulamaz.
//
// Dizi fonksiyonlardan gecer: `P[]`i TIPSIZ parametreye vermek de anlam
// degistirir (parametreden yazma diziye ulasmaz, olculdu). Bu yuzden degisken,
// parametre ve donus yerleri birlestirme-bulma ile tek GRUP olur; grup ya
// butunuyle onerilir ya hic.

#include "struct_dizi_oneri.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <unordered_map>
#include <utility>

namespace tulpar {
namespace {

template <typename T> const T *as(const ASTNode *n) {
  return n ? std::get_if<T>(&n->value) : nullptr;
}
template <typename T> const T *as(const std::unique_ptr<ASTNode> &n) { return as<T>(n.get()); }

// Dugumun butun dogrudan cocuklari (bos isaretci verilmez).
template <typename F> void each_child(const ASTNode *n, F &&f) {
  if (!n) return;
  auto g = [&](const std::unique_ptr<ASTNode> &c) { if (c) f(c.get()); };
  if (const auto *x = as<BinaryOp>(n)) { g(x->left); g(x->right); }
  else if (const auto *x = as<TernaryOp>(n)) { g(x->condition); g(x->then_branch); g(x->else_branch); }
  else if (const auto *x = as<UnaryOp>(n)) g(x->operand);
  else if (const auto *x = as<ArrayLiteral>(n)) { for (const auto &e : x->elements) g(e); }
  else if (const auto *x = as<ObjectLiteral>(n)) { for (const auto &e : x->fields) g(e.second); }
  else if (const auto *x = as<ArrayAccess>(n)) { g(x->object); g(x->index); }
  else if (const auto *x = as<FunctionCall>(n)) {
    g(x->receiver); g(x->callee);
    for (const auto &e : x->arguments) g(e);
  }
  else if (const auto *x = as<VariableDecl>(n)) g(x->initializer);
  else if (const auto *x = as<Assignment>(n)) { g(x->target); g(x->value); }
  else if (const auto *x = as<CompoundAssign>(n)) { g(x->target); g(x->value); }
  else if (const auto *x = as<IncrementOp>(n)) g(x->target);
  else if (const auto *x = as<DecrementOp>(n)) g(x->target);
  else if (const auto *x = as<FunctionDecl>(n)) g(x->body);
  else if (const auto *x = as<IfStatement>(n)) { g(x->condition); g(x->then_branch); g(x->else_branch); }
  else if (const auto *x = as<WhileLoop>(n)) { g(x->condition); g(x->body); }
  else if (const auto *x = as<ForLoop>(n)) { g(x->init); g(x->condition); g(x->increment); g(x->body); }
  else if (const auto *x = as<ForInLoop>(n)) { g(x->iterable); g(x->body); }
  else if (const auto *x = as<ReturnStatement>(n)) g(x->value);
  else if (const auto *x = as<Block>(n)) { for (const auto &e : x->statements) g(e); }
  else if (const auto *x = as<Program>(n)) { for (const auto &e : x->statements) g(e); }
  else if (const auto *x = as<TryCatch>(n)) { g(x->try_block); g(x->catch_block); g(x->finally_block); }
  else if (const auto *x = as<ThrowStatement>(n)) g(x->expression);
  else if (const auto *x = as<LambdaExpr>(n)) g(x->body);
  else if (const auto *x = as<MatchExpr>(n)) {
    g(x->subject);
    for (const auto &a : x->arms) { g(a.pattern); g(a.body); }
  }
}

// Yazilmamis ya da dinamik bildirim: tipi yazilabilir.
bool untyped(DataType t) {
  return t == TYPE_UNKNOWN || t == TYPE_VOID || t == TYPE_UNSPECIFIED || t == TYPE_JSON ||
         t == TYPE_ARRAY || t == TYPE_ARRAY_JSON;
}

struct Slot {
  int parent = -1;  // birlestirme-bulma; -1 = kok
  // --- bildirim ---
  enum Tur { Degisken, Parametre, Donus } tur = Degisken;
  std::string name, fn, written;
  int line = 0;
  bool typed = false;     // zaten `P[]`
  bool local = false;     // fonksiyon ici / blok degiskeni (dondurulebilir)
  bool literal = false;   // `= [...]` ile dogdu: onerinin capasi
  // --- kokte biriken ---
  bool poison = false;
  std::string elem;       // eleman struct'i (kanit)
  bool stored = false;    // gercekten struct kondu
  bool mutated = false;   // `ps[i].f = e`
  bool aliased = false;   // eleman referansi baska yerde yasiyor
  bool hot = false;       // dongude kullaniliyor
};

struct Sym {
  // Eski: bitmis for-in degiskeni; her kullanimi susturur.
  enum Kind { Other, Array, Elem, Eski, Struct } kind = Other;
  int slot = -1;              // Array / Elem / Eski
  DataType type = TYPE_UNKNOWN;  // Other: INT / FLOAT / BOOL ise bilinen sayi
  std::string st;             // Struct
};

class Analiz {
 public:
  Analiz(const TypeInferContext *ctx, const Program *prog) : ctx_(ctx), prog_(prog) {
    collect_types(prog);
    for (const auto &m : ctx->module_asts)
      if (const auto *mp = as<Program>(m.get())) collect_types(mp);
  }

  std::vector<StructDiziOneri> run() {
    // Iki gecis: `ps[i].x`in tipi, struct kaniti (push) kaynakta DAHA SONRA
    // gelse de bilinmeli. Yer numaralari gezinti sirasina bagli, yani ayni.
    pass();
    std::vector<std::string> ipucu;
    for (int i = 0; i < (int)slots_.size(); i++) ipucu.push_back(slots_[root(i)].elem);
    slots_.clear(); scopes_.clear(); fns_.clear(); dup_globals_.clear();
    fields_.clear(); stores_.clear();
    elem_hint_ = std::move(ipucu);
    pass();
    return report();
  }

 private:
  std::vector<std::string> elem_hint_;   // ilk gecisin struct kaniti, yer basina

  void pass() {
    scopes_.emplace_back();
    for (const auto &s : prog_->statements)
      if (const auto *fn = as<FunctionDecl>(s)) declare_function(fn);
    for (const auto &s : prog_->statements) {
      if (const auto *d = as<VariableDecl>(s)) {
        // Ayni adli ikinci global: hangisinin kastedildigi izlenmiyor.
        if (scopes_[0].count(d->name)) { poison_sym(scopes_[0][d->name]); dup_globals_.insert(d->name); }
        else declare_var(d, false);
      }
    }
    top_ = true;
    walk_list(prog_->statements);
    top_ = false;
    for (const auto &s : prog_->statements)
      if (const auto *fn = as<FunctionDecl>(s)) walk_function(fn);
  }

  const TypeInferContext *ctx_;
  const Program *prog_;
  std::unordered_map<std::string, const TypeDecl *> types_;
  std::vector<Slot> slots_;
  std::vector<std::unordered_map<std::string, Sym>> scopes_;
  std::set<std::string> dup_globals_;
  struct Fn { const FunctionDecl *decl; std::vector<int> params; int ret; };
  std::unordered_map<std::string, Fn> fns_;
  const Fn *cur_ = nullptr;   // icinde gezilen fonksiyon
  int loop_ = 0;
  int lambda_ = 0;
  bool top_ = false;          // ust duzey deyim listesi (globaller hazir)
  bool rest_risky_ = false;   // blogun kalani eleman yazabilir / cagri yapar

  void collect_types(const Program *p) {
    for (const auto &s : p->statements)
      if (const auto *t = as<TypeDecl>(s)) types_.emplace(t->name, t);
  }

  // ---- gruplar --------------------------------------------------------------
  int root(int i) const {
    while (slots_[i].parent >= 0) i = slots_[i].parent;
    return i;
  }
  Slot &grp(int i) { return slots_[root(i)]; }
  void evidence(int i, const std::string &st) {
    Slot &g = grp(i);
    if (g.elem.empty()) g.elem = st;
    else if (g.elem != st) g.poison = true;
  }
  void join(int a, int b) {
    a = root(a); b = root(b);
    if (a == b) return;
    Slot &x = slots_[a], &y = slots_[b];
    y.parent = a;
    x.poison |= y.poison; x.stored |= y.stored; x.mutated |= y.mutated;
    x.aliased |= y.aliased; x.hot |= y.hot;
    if (!y.elem.empty()) evidence(a, y.elem);
  }
  int new_slot(Slot s) { slots_.push_back(std::move(s)); return (int)slots_.size() - 1; }
  void poison_sym(const Sym &s) { if (s.slot >= 0) grp(s.slot).poison = true; }

  // Yalniz sayi/bool alanli duz struct `P[]` olabilir.
  const TypeDecl *flat_struct(const std::string &n) const {
    auto it = types_.find(n);
    if (it == types_.end() || !it->second->type_params.empty() || it->second->field_names.empty())
      return nullptr;
    for (DataType t : it->second->field_types)
      if (t != TYPE_INT && t != TYPE_FLOAT && t != TYPE_BOOL) return nullptr;
    return it->second;
  }

  // ---- adlar ----------------------------------------------------------------
  const Sym *lookup(const std::string &n) const {
    for (size_t i = scopes_.size(); i-- > 0;) {
      auto it = scopes_[i].find(n);
      if (it != scopes_[i].end()) return &it->second;
    }
    return nullptr;
  }
  const Fn *user_fn(const FunctionCall *c) const {
    if (c->receiver || c->callee || c->argument_names || lookup(c->name)) return nullptr;
    auto it = fns_.find(c->name);
    return it == fns_.end() ? nullptr : &it->second;
  }
  // Yerlesik `ad(ps, ...)` ya da `ps.ad(...)`: argumanlar tek listede.
  bool builtin(const FunctionCall *c, const char *name, size_t argc,
               std::vector<const ASTNode *> *args) const {
    if (c->name != name || c->callee || c->argument_names || ctx_->user_functions.count(name))
      return false;
    args->clear();
    if (c->receiver) {
      if (!array_slot_quiet(c->receiver.get())) return false;
      args->push_back(c->receiver.get());
    }
    for (const auto &a : c->arguments) args->push_back(a.get());
    return argc == 0 || args->size() == argc;
  }

  void declare_function(const FunctionDecl *fn) {
    if (fns_.count(fn->name)) return;
    Fn f{fn, {}, -1};
    for (const auto &p : fn->parameters) {
      Slot s;
      s.tur = Slot::Parametre;
      s.name = p.name; s.fn = fn->name; s.line = fn->loc.line;
      s.typed = p.elem_custom_type.has_value();
      s.poison = !untyped(p.type) || !p.generic.empty() || p.enum_type || fn->is_async;
      const int id = new_slot(std::move(s));
      if (p.elem_custom_type) evidence(id, *p.elem_custom_type);
      f.params.push_back(id);
    }
    Slot r;
    r.tur = Slot::Donus;
    r.fn = fn->name; r.line = fn->loc.line;
    r.typed = fn->return_type == TYPE_ARRAY_JSON;   // `: P[]` (AST struct adini tutmuyor)
    r.poison = !untyped(fn->return_type) || !fn->return_generic.empty() || fn->is_async;
    f.ret = new_slot(std::move(r));
    fns_.emplace(fn->name, std::move(f));
  }

  void declare_var(const VariableDecl *d, bool local) {
    Sym s;
    const auto *lit = as<ArrayLiteral>(d->initializer);
    const auto *call = as<FunctionCall>(d->initializer);
    const bool from_fn = call && user_fn(call);
    if (d->data_type == TYPE_CUSTOM && d->custom_type) {
      s.kind = Sym::Struct;
      s.st = *d->custom_type;
    } else if (untyped(d->data_type) && !d->enum_type && (lit || from_fn)) {
      Slot sl;
      sl.name = d->name; sl.line = d->loc.line; sl.local = local;
      sl.typed = d->elem_custom_type.has_value();
      sl.literal = lit != nullptr;
      sl.poison = d->is_const || d->is_thread_local;
      sl.written = d->data_type == TYPE_JSON ? "json"
                   : d->data_type == TYPE_ARRAY ? "array"
                   : d->data_type == TYPE_ARRAY_JSON ? "json[]" : "var";
      s.kind = Sym::Array;
      s.slot = new_slot(std::move(sl));
      if (d->elem_custom_type) evidence(s.slot, *d->elem_custom_type);
    } else if (d->data_type == TYPE_INT || d->data_type == TYPE_FLOAT || d->data_type == TYPE_BOOL) {
      s.type = d->data_type;
    } else if (d->data_type == TYPE_UNKNOWN || d->data_type == TYPE_VOID) {
      s.type = scalar(d->initializer.get());   // `var i = 0;` cikarildigi tipte kalir
    }
    scopes_.back()[d->name] = s;
  }

  // ---- ifadelerin sinifi (yan etkisiz) ----------------------------------------
  const Sym *sym_of(const ASTNode *e, Sym::Kind k) const {
    const auto *id = as<Identifier>(e);
    const Sym *s = id ? lookup(id->name) : nullptr;
    return s && s->kind == k ? s : nullptr;
  }
  bool array_slot_quiet(const ASTNode *e) const { return array_slot(e) >= 0; }
  int array_slot(const ASTNode *e) const {
    if (lambda_) return -1;
    if (const Sym *s = sym_of(e, Sym::Array)) return s->slot;
    if (const auto *c = as<FunctionCall>(e))
      if (const Fn *f = user_fn(c)) return f->ret;
    return -1;
  }
  // `ps[i]` -> ps'nin yeri.
  int elem_slot(const ASTNode *e) const {
    const auto *a = as<ArrayAccess>(e);
    if (!a || as<StringLiteral>(a->index)) return -1;
    return array_slot(a->object.get());
  }
  // `ps[i].f` / `e.f` -> yer; alan adi `*field`.
  int field_slot(const ASTNode *e, std::string *field, bool *through_alias = nullptr) const {
    const auto *a = as<ArrayAccess>(e);
    const auto *k = a ? as<StringLiteral>(a->index) : nullptr;
    if (!k || lambda_) return -1;
    *field = k->value;
    if (through_alias) *through_alias = false;
    if (const Sym *s = sym_of(a->object.get(), Sym::Elem)) {
      if (through_alias) *through_alias = true;
      return s->slot;
    }
    return elem_slot(a->object.get());
  }
  DataType field_type(const std::string &st, const std::string &f) const {
    const TypeDecl *t = flat_struct(st);
    if (!t) return TYPE_UNKNOWN;
    for (size_t i = 0; i < t->field_names.size() && i < t->field_types.size(); i++)
      if (t->field_names[i] == f) return t->field_types[i];
    return TYPE_UNKNOWN;
  }
  // Degeri struct olan ifade (P[]'e konabilen bicimler; `var p` degil).
  std::string struct_value(const ASTNode *e) const {
    if (const Sym *s = sym_of(e, Sym::Struct)) return s->st;
    if (const auto *c = as<FunctionCall>(e)) {
      const Fn *f = user_fn(c);
      if (f && !f->decl->is_async && f->decl->return_type == TYPE_CUSTOM &&
          f->decl->return_custom_type)
        return *f->decl->return_custom_type;
    }
    return "";
  }
  // Ifadenin KESIN sayi tipi; emin degilse UNKNOWN.
  DataType scalar(const ASTNode *e) const {
    if (!e) return TYPE_UNKNOWN;
    if (as<IntLiteral>(e)) return TYPE_INT;
    if (as<FloatLiteral>(e)) return TYPE_FLOAT;
    if (as<BoolLiteral>(e)) return TYPE_BOOL;
    if (const Sym *s = sym_of(e, Sym::Other)) return s->type;
    std::string f;
    const int fs = field_slot(e, &f);
    if (fs >= 0) return (size_t)fs < elem_hint_.size() ? field_type(elem_hint_[fs], f) : TYPE_UNKNOWN;
    if (const auto *a = as<ArrayAccess>(e)) {
      const auto *k = as<StringLiteral>(a->index);
      const Sym *s = k ? sym_of(a->object.get(), Sym::Struct) : nullptr;
      return s ? field_type(s->st, k->value) : TYPE_UNKNOWN;
    }
    auto num = [](DataType t) { return t == TYPE_INT || t == TYPE_FLOAT; };
    if (const auto *b = as<BinaryOp>(e)) {
      const DataType l = scalar(b->left.get()), r = scalar(b->right.get());
      switch (b->op) {
      case TOKEN_EQUAL: case TOKEN_NOT_EQUAL: case TOKEN_LESS: case TOKEN_GREATER:
      case TOKEN_LESS_EQUAL: case TOKEN_GREATER_EQUAL:
        return TYPE_BOOL;
      case TOKEN_PLUS: case TOKEN_MINUS: case TOKEN_MULTIPLY: case TOKEN_DIVIDE:
        if (!num(l) || !num(r)) return TYPE_UNKNOWN;
        return l == TYPE_INT && r == TYPE_INT ? TYPE_INT : TYPE_FLOAT;
      default:
        return l == TYPE_INT && r == TYPE_INT && b->op == TOKEN_MODULO ? TYPE_INT : TYPE_UNKNOWN;
      }
    }
    if (const auto *u = as<UnaryOp>(e)) {
      const DataType t = scalar(u->operand.get());
      if (u->op == TOKEN_MINUS && num(t)) return t;
      return u->op == TOKEN_BANG ? TYPE_BOOL : TYPE_UNKNOWN;
    }
    if (const auto *t = as<TernaryOp>(e)) {
      const DataType l = scalar(t->then_branch.get());
      return l == scalar(t->else_branch.get()) ? l : TYPE_UNKNOWN;
    }
    if (const auto *c = as<FunctionCall>(e)) {
      if (const Fn *f = user_fn(c)) {
        const DataType t = f->decl->return_type;
        return !f->decl->is_async && (num(t) || t == TYPE_BOOL) ? t : TYPE_UNKNOWN;
      }
      if (c->receiver || c->callee || ctx_->user_functions.count(c->name)) return TYPE_UNKNOWN;
      static const std::set<std::string> fl = {"toFloat", "sqrt", "sin", "cos", "tan",
                                               "atan2", "exp", "random"};
      if (fl.count(c->name)) return TYPE_FLOAT;
      if (c->name == "toInt" || c->name == "len" || c->name == "length") return TYPE_INT;
    }
    return TYPE_UNKNOWN;
  }

  // Eleman yazan ya da ne yaptigi izlenmeyen bir sey var mi?
  bool risky(const ASTNode *n) const {
    if (as<FunctionDecl>(n)) return false;
    if (const auto *x = as<Assignment>(n)) { if (x->target) return true; }
    if (const auto *x = as<CompoundAssign>(n)) { if (x->target) return true; }
    if (const auto *x = as<IncrementOp>(n)) { if (x->target) return true; }
    if (const auto *x = as<DecrementOp>(n)) { if (x->target) return true; }
    if (const auto *x = as<FunctionCall>(n))
      if (x->callee || x->receiver || ctx_->user_functions.count(x->name) || lookup(x->name))
        return true;
    bool r = false;
    each_child(n, [&](const ASTNode *c) { r = r || risky(c); });
    return r;
  }

  // ---- gezinti ----------------------------------------------------------------
  void touch(int slot) { if (loop_) grp(slot).hot = true; }
  void walk_children(const ASTNode *n) { each_child(n, [&](const ASTNode *c) { walk(c); }); }

  // `ps` bir kap olarak kullaniliyor (izinli): yalniz argumanlarini gez.
  void visit_array(const ASTNode *e) {
    touch(array_slot(e));
    if (const auto *c = as<FunctionCall>(e)) walk_call_args(c, *user_fn(c));
  }
  void visit_elem(const ASTNode *e) {
    const auto *a = as<ArrayAccess>(e);
    visit_array(a->object.get());
    walk(a->index.get());
  }
  // Alan erisimi: struct'ta olmayan alan P[]'te derlenmez.
  bool visit_field(const ASTNode *e) {
    std::string f;
    const int s = field_slot(e, &f);
    if (s < 0) return false;
    fields_.push_back({s, f});
    const auto *a = as<ArrayAccess>(e);
    if (as<Identifier>(a->object)) touch(s);
    else visit_elem(a->object.get());
    return true;
  }
  struct FieldUse { int slot; std::string field; };
  std::vector<FieldUse> fields_;

  // Diziye konan deger. false: P[]'in kabul edecegi bir deger degil.
  bool store_value(int slot, const ASTNode *v) {
    const int es = elem_slot(v);
    if (es >= 0) {   // eleman baska bir yere de baglaniyor
      join(slot, es);
      grp(slot).aliased = true;
      visit_elem(v);
      return true;
    }
    const std::string st = struct_value(v);
    if (st.empty()) return false;
    evidence(slot, st);
    grp(slot).stored = true;
    walk(v);
    return true;
  }
  // `slot`a dizi degeri akiyor (bildirim, atama, arguman, donus).
  bool flow(int slot, const ASTNode *v) {
    if (const auto *lit = as<ArrayLiteral>(v)) {
      for (const auto &e : lit->elements)
        if (!store_value(slot, e.get())) return false;
      return true;
    }
    if (as<FunctionCall>(v) && array_slot(v) >= 0) {   // donen dizi: gecici, tek sahipli
      join(slot, array_slot(v));
      visit_array(v);
      return true;
    }
    return false;
  }
  void fail(int slot, const ASTNode *v) { grp(slot).poison = true; walk(v); }

  void walk_call_args(const FunctionCall *c, const Fn &f) {
    for (size_t i = 0; i < c->arguments.size(); i++) {
      const ASTNode *a = c->arguments[i].get();
      if (i >= f.params.size()) { walk(a); continue; }
      const Parameter &p = f.decl->parameters[i];
      const int ps = f.params[i];
      if (array_slot(a) >= 0 && !as<FunctionCall>(a)) {   // referansla gecer
        join(ps, array_slot(a));
        touch(array_slot(a));
        continue;
      }
      if (p.type == TYPE_CUSTOM && p.custom_type) {       // struct parametresi kopyalar
        if (elem_slot(a) >= 0) { evidence(elem_slot(a), *p.custom_type); visit_elem(a); continue; }
        if (const Sym *s = lambda_ ? nullptr : sym_of(a, Sym::Elem)) {
          evidence(s->slot, *p.custom_type);
          touch(s->slot);
          continue;
        }
      }
      if (!flow(ps, a)) fail(ps, a);
    }
  }

  void walk_call(const ASTNode *n, const FunctionCall *c) {
    const bool stmt = stmt_;
    stmt_ = false;
    if (const Fn *f = user_fn(c)) {
      // Donen dizi baglamsiz kullanildi: deyim olarak zararsiz, baska yerde bilinmiyor.
      if (!stmt) grp(f->ret).poison = true;
      walk_call_args(c, *f);
      return;
    }
    std::vector<const ASTNode *> a;
    if (builtin(c, "push", 2, &a) && array_slot(a[0]) >= 0) {
      const int s = array_slot(a[0]);
      visit_array(a[0]);
      if (!store_value(s, a[1])) fail(s, a[1]);
      return;
    }
    // Yalniz okuyan yerlesikler: iki temsilde de ayni ciktiyi verir (olculdu).
    for (const char *b : {"len", "length", "print", "toString", "toJson"}) {
      if (!builtin(c, b, 0, &a)) continue;
      const bool whole = c->name != "print" && c->name != "toString";
      for (const ASTNode *x : a) {
        const Sym *e = lambda_ ? nullptr : sym_of(x, Sym::Elem);
        if (array_slot(x) >= 0) {
          visit_array(x);
        } else if (!whole && elem_slot(x) >= 0) visit_elem(x);
        else if (!whole && e) touch(e->slot);
        else walk(x);
      }
      return;
    }
    walk_children(n);
  }

  void walk_field_store(const ASTNode *target, DataType val, TulparTokenType op, bool plain) {
    std::string f;
    bool alias = false;
    const int s = field_slot(target, &f, &alias);
    if (s < 0) { walk(target); return; }
    visit_field(target);
    Slot &g = grp(s);
    if (alias) { g.poison = true; return; }   // `e.k = 1`: var'da dizi, P[]'te kopya
    g.mutated = true;
    stores_.push_back({s, f, val, op, plain});
  }
  struct FieldStore { int slot; std::string field; DataType val; TulparTokenType op; bool plain; };
  std::vector<FieldStore> stores_;

  bool store_ok(const FieldStore &w, const TypeDecl *t) const {
    for (size_t i = 0; i < t->field_names.size(); i++) {
      if (t->field_names[i] != w.field) continue;
      // f32 / i32 alani: P[]'te her yazma daralir, nesnede daralmaz.
      if (i < t->field_bits.size() && t->field_bits[i] == 32) return false;
      const DataType ft = t->field_types[i];
      if (w.plain) return ft == w.val;
      if (w.op != TOKEN_PLUS_EQUAL && w.op != TOKEN_MINUS_EQUAL &&
          w.op != TOKEN_MULTIPLY_EQUAL && w.op != TOKEN_DIVIDE_EQUAL)
        return false;
      if (ft == TYPE_INT) return w.val == TYPE_INT;
      return ft == TYPE_FLOAT && (w.val == TYPE_INT || w.val == TYPE_FLOAT);
    }
    return false;
  }

  void walk_list(const std::vector<std::unique_ptr<ASTNode>> &list) {
    const bool top = top_, saved = rest_risky_;
    std::vector<char> after(list.size() + 1, 0);   // i'den sonrasi riskli mi
    for (size_t i = list.size(); i-- > 0;) after[i] = after[i + 1] || risky(list[i].get());
    for (size_t i = 0; i < list.size(); i++) {
      if (as<FunctionDecl>(list[i])) {
        // Ust duzey fonksiyonlar sonra, kendi kapsaminda; ic fonksiyon yakalar.
        if (!top) { lambda_++; walk_function_body(as<FunctionDecl>(list[i])); lambda_--; }
        continue;
      }
      top_ = top;
      rest_risky_ = after[i + 1];
      walk_stmt(list[i].get());
    }
    top_ = top;
    rest_risky_ = saved;
  }
  bool stmt_ = false;
  void walk_stmt(const ASTNode *n) {
    if (!n) return;
    stmt_ = as<FunctionCall>(n) != nullptr;
    walk(n);
    stmt_ = false;
  }
  void scoped(const ASTNode *n) {
    if (!n) return;
    scopes_.emplace_back();
    walk_stmt(n);
    scopes_.pop_back();
  }

  void walk_function(const FunctionDecl *fn) {
    auto it = fns_.find(fn->name);
    if (it == fns_.end() || it->second.decl != fn) { lambda_++; walk_function_body(fn); lambda_--; return; }
    cur_ = &it->second;
    walk_function_body(fn);
    cur_ = nullptr;
  }
  void walk_function_body(const FunctionDecl *fn) { walk_body(fn->parameters, fn->body.get()); }
  void walk_body(const std::vector<Parameter> &params, const ASTNode *body) {
    const int loop = loop_;
    const bool top = top_;
    loop_ = 0;
    top_ = false;
    scopes_.emplace_back();
    for (size_t i = 0; i < params.size(); i++) {
      const Parameter &p = params[i];
      Sym s;
      if (p.type == TYPE_CUSTOM && p.custom_type) { s.kind = Sym::Struct; s.st = *p.custom_type; }
      else if (p.type == TYPE_INT || p.type == TYPE_FLOAT || p.type == TYPE_BOOL) s.type = p.type;
      else if (cur_ && !lambda_ && untyped(p.type)) { s.kind = Sym::Array; s.slot = cur_->params[i]; }
      scopes_.back()[p.name] = s;
    }
    if (as<Block>(body)) walk_stmt(body); else walk(body);
    scopes_.pop_back();
    loop_ = loop;
    top_ = top;
  }

  void walk(const ASTNode *n) {
    if (!n) return;
    const bool top = top_;
    top_ = false;
    if (const auto *d = as<VariableDecl>(n)) { walk_decl(d, top); return; }
    if (const auto *c = as<FunctionCall>(n)) { walk_call(n, c); return; }
    if (const auto *b = as<Block>(n)) {
      scopes_.emplace_back();
      walk_list(b->statements);
      scopes_.pop_back();
      return;
    }
    if (const auto *id = as<Identifier>(n)) {
      // Taninan baglamlarin disinda kalan ad: kacis.
      if (const Sym *s = lookup(id->name)) poison_sym(*s);
      else poison_fn(id->name);
      return;
    }
    if (const auto *s = as<StringLiteral>(n)) { poison_fn(s->value); return; }
    if (const auto *l = as<LambdaExpr>(n)) {
      lambda_++;
      walk_body(l->parameters, l->body.get());
      lambda_--;
      return;
    }
    if (as<ArrayAccess>(n)) {
      if (visit_field(n)) return;
      if (elem_slot(n) >= 0) grp(elem_slot(n)).poison = true;   // `ps[i]` bilinmeyen baglamda
      walk_children(n);
      return;
    }
    if (const auto *x = as<Assignment>(n)) { walk_assign(x); return; }
    if (const auto *x = as<CompoundAssign>(n)) {
      if (x->target) walk_field_store(x->target.get(), scalar(x->value.get()), x->op, false);
      else if (const Sym *s = lookup(x->name)) poison_sym(*s);
      walk(x->value.get());
      return;
    }
    if (const auto *x = as<IncrementOp>(n)) { walk_step(x->name, x->target.get()); return; }
    if (const auto *x = as<DecrementOp>(n)) { walk_step(x->name, x->target.get()); return; }
    if (const auto *x = as<ReturnStatement>(n)) { walk_return(x); return; }
    if (const auto *x = as<IfStatement>(n)) {
      walk(x->condition.get());
      scoped(x->then_branch.get());
      scoped(x->else_branch.get());
      return;
    }
    if (const auto *x = as<WhileLoop>(n)) {
      loop_++;
      walk(x->condition.get());
      scoped(x->body.get());
      loop_--;
      return;
    }
    if (const auto *x = as<ForLoop>(n)) {
      scopes_.emplace_back();
      walk_stmt(x->init.get());
      loop_++;
      walk(x->condition.get());
      walk_stmt(x->increment.get());
      scoped(x->body.get());
      loop_--;
      scopes_.pop_back();
      return;
    }
    if (const auto *x = as<ForInLoop>(n)) { walk_for_in(x); return; }
    if (const auto *x = as<TryCatch>(n)) {
      scoped(x->try_block.get());
      scopes_.emplace_back();
      scopes_.back()[x->catch_var] = Sym{};
      walk(x->catch_block.get());
      scopes_.pop_back();
      scoped(x->finally_block.get());
      return;
    }
    walk_children(n);
  }

  void poison_fn(const std::string &name) {   // `call(f, ..)`, `thread_create("f")`
    auto it = fns_.find(name);
    if (it == fns_.end()) return;
    for (int p : it->second.params) grp(p).poison = true;
    grp(it->second.ret).poison = true;
  }
  void walk_step(const std::string &name, const ASTNode *target) {
    if (target) walk_field_store(target, TYPE_INT, TOKEN_PLUS_EQUAL, false);
    else if (const Sym *s = lookup(name)) poison_sym(*s);
  }

  // Tipsiz ad bir elemani gosteriyor (`var e = ps[i]`, `for (e in ps)`).
  Sym elem_sym(int slot, bool risk) {
    if (risk) grp(slot).aliased = true;
    Sym s;
    s.kind = Sym::Elem;
    s.slot = slot;
    return s;
  }

  void walk_decl(const VariableDecl *d, bool top) {
    const ASTNode *init = d->initializer.get();
    const int es = elem_slot(init);
    if (es >= 0) {
      visit_elem(init);
      if (d->data_type == TYPE_CUSTOM && d->custom_type) evidence(es, *d->custom_type);   // kopya
      else if (untyped(d->data_type) && !top) {
        scopes_.back()[d->name] = elem_sym(es, rest_risky_);
        return;
      } else grp(es).poison = true;
    }
    if (!top) declare_var(d, true);
    else if (dup_globals_.count(d->name)) { walk(init); return; }
    if (es >= 0) return;
    const Sym s = scopes_.back()[d->name];
    if (s.kind != Sym::Array) { walk(init); return; }
    if (loop_ && as<ArrayLiteral>(init) && !as<ArrayLiteral>(init)->elements.empty()) touch(s.slot);
    if (!flow(s.slot, init)) fail(s.slot, init);
  }

  void walk_assign(const Assignment *x) {
    const ASTNode *v = x->value.get();
    if (!x->target) {
      const Sym *p = lookup(x->name);
      const Sym s = p ? *p : Sym{};
      if (s.kind == Sym::Struct && elem_slot(v) >= 0) {   // `P q; q = ps[i];`
        evidence(elem_slot(v), s.st);
        visit_elem(v);
        return;
      }
      if (s.kind == Sym::Array && !lambda_) {
        if (!flow(s.slot, v)) fail(s.slot, v);
        return;
      }
      poison_sym(s);
      walk(v);
      return;
    }
    const int es = elem_slot(x->target.get());
    if (es >= 0) {   // `ps[i] = p;`
      visit_elem(x->target.get());
      if (!store_value(es, v)) fail(es, v);
      return;
    }
    walk_field_store(x->target.get(), scalar(v), TOKEN_ASSIGN, true);
    walk(v);
  }

  void walk_return(const ReturnStatement *x) {
    const ASTNode *v = x->value.get();
    if (!v) return;
    if (!cur_ || lambda_) { walk(v); return; }
    const FunctionDecl *fn = cur_->decl;
    if (fn->return_type == TYPE_CUSTOM && fn->return_custom_type && elem_slot(v) >= 0) {
      evidence(elem_slot(v), *fn->return_custom_type);
      visit_elem(v);
      return;
    }
    const Sym *s = sym_of(v, Sym::Array);
    if (s && slots_[s->slot].tur == Slot::Degisken && slots_[s->slot].local) {
      join(cur_->ret, s->slot);
      return;
    }
    // Global / parametre donuyorsa iki ad ayni diziyi gosterir: izlenmiyor.
    if (!flow(cur_->ret, v)) fail(cur_->ret, v);
  }

  void walk_for_in(const ForInLoop *x) {
    const int s = array_slot(x->iterable.get());
    if (s < 0) walk(x->iterable.get());
    else visit_array(x->iterable.get());
    loop_++;
    // Dongu degiskeni donguden sonra da gorulebilir: cevreleyen kapsama yazilir,
    // dongu bitince Eski olur. Var olan bir adi ortuyorsa izlenmiyor.
    const Sym *old = lookup(x->variable);
    if (old && old->kind != Sym::Eski) {
      poison_sym(*old);
      if (s >= 0) grp(s).poison = true;
    }
    if (s >= 0) touch(s);
    scopes_.back()[x->variable] = s >= 0 ? elem_sym(s, risky(x->body.get())) : Sym{};
    scoped(x->body.get());
    scopes_.back()[x->variable].kind = Sym::Eski;
    loop_--;
  }

  // ---- rapor ------------------------------------------------------------------
  std::vector<StructDiziOneri> report() {
    for (const auto &w : stores_) {
      const TypeDecl *t = flat_struct(grp(w.slot).elem);
      if (!t || !store_ok(w, t)) grp(w.slot).poison = true;
    }
    for (const auto &u : fields_)
      if (field_type(grp(u.slot).elem, u.field) == TYPE_UNKNOWN) grp(u.slot).poison = true;

    std::map<int, std::vector<int>> groups;
    for (int i = 0; i < (int)slots_.size(); i++) groups[root(i)].push_back(i);
    std::vector<StructDiziOneri> out;
    for (const auto &kv : groups) {
      const Slot &g = slots_[kv.first];
      if (g.poison || !g.stored || !g.hot || (g.mutated && g.aliased) || !flat_struct(g.elem))
        continue;
      int anchor = -1;
      for (int i : kv.second)
        if (slots_[i].literal && !slots_[i].typed && (anchor < 0 || slots_[i].line < slots_[anchor].line))
          anchor = i;
      if (anchor < 0) continue;
      StructDiziOneri o;
      o.name = slots_[anchor].name;
      o.struct_name = g.elem;
      o.written = slots_[anchor].written;
      o.line = slots_[anchor].line;
      for (int i : kv.second) {
        const Slot &s = slots_[i];
        if (i == anchor || s.typed) continue;
        o.birlikte.push_back({s.tur == Slot::Degisken    ? StructDiziOneri::Yer::Degisken
                              : s.tur == Slot::Parametre ? StructDiziOneri::Yer::Parametre
                                                         : StructDiziOneri::Yer::Donus,
                              s.name, s.fn, s.line});
      }
      std::stable_sort(o.birlikte.begin(), o.birlikte.end(),
                       [](const auto &a, const auto &b) { return a.line < b.line; });
      out.push_back(std::move(o));
    }
    std::stable_sort(out.begin(), out.end(),
                     [](const auto &a, const auto &b) { return a.line < b.line; });
    return out;
  }
};

}  // namespace

std::vector<StructDiziOneri> struct_dizi_onerileri(const TypeInferContext *ctx,
                                                   const ASTNode *program) {
  const auto *prog = as<Program>(program);
  if (!ctx || !prog) return {};
  return Analiz(ctx, prog).run();
}

}  // namespace tulpar
