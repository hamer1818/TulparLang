// Statik sayi tipi cozumlemesi — aciklama basliktaki dosyada.
#include "llvm_num_types.hpp"
#include "../lexer/lexer.hpp"
#include <cstring>
#include <memory>
#include <vector>

static bool is_num(NumType t) {
  return t == NUM_INT || t == NUM_FLOAT || t == NUM_DYN;
}

// `a op b` aritmetigi. bool + sayi bugun 0 veriyor (vm_binary_op), o yuzden
// sayi sayilmiyor.
static NumType arith(NumType a, NumType b) {
  if (a == NUM_NONE || b == NUM_NONE) return NUM_NONE;
  if (a == NUM_BOTTOM || b == NUM_BOTTOM) return NUM_BOTTOM;
  if (!is_num(a) || !is_num(b)) return NUM_NONE;
  if (a == NUM_FLOAT || b == NUM_FLOAT) return NUM_FLOAT;
  if (a == NUM_INT && b == NUM_INT) return NUM_INT;
  return NUM_DYN;
}

static NumType join(NumType a, NumType b) {
  if (a == NUM_BOTTOM) return b;
  if (b == NUM_BOTTOM || a == b) return a;
  if (is_num(a) && is_num(b)) return NUM_DYN;
  return NUM_NONE;
}

static bool one_of(const char *n, const char *const *list, size_t count) {
  for (size_t i = 0; i < count; i++)
    if (strcmp(n, list[i]) == 0) return true;
  return false;
}
#define ONE_OF(n, list) one_of(n, list, sizeof(list) / sizeof(list[0]))

static NumType builtin_type(ASTNode_C *n, const NumEnv &env) {
  // HER ZAMAN float donduren yerlesikler (runtime: VM_FLOAT). min/max de
  // boyle: iki int verilse bile VM_FLOAT donuyor.
  static const char *const k_float1[] = {
      "sqrt", "floor", "ceil", "round", "trunc", "sin",   "cos",
      "tan",  "asin",  "acos", "atan",  "exp",   "log",   "log10",
      "log2", "sinh",  "cosh", "tanh",  "cbrt",  "toFloat"};
  static const char *const k_float2[] = {"pow", "atan2", "hypot",
                                         "fmod", "min", "max"};
  static const char *const k_int1[] = {"len", "length", "toInt", "ord"};
  if (n->argument_count >= 1 && ONE_OF(n->name, k_float1)) return NUM_FLOAT;
  if (n->argument_count >= 2 && ONE_OF(n->name, k_float2)) return NUM_FLOAT;
  if (n->argument_count >= 1 && ONE_OF(n->name, k_int1)) return NUM_INT;
  if (strcmp(n->name, "abs") == 0 && n->argument_count >= 1) {
    NumType a = num_expr_type(n->arguments[0], env);
    return is_num(a) || a == NUM_BOTTOM ? a : NUM_NONE;
  }
  if (strcmp(n->name, "mod") == 0 && n->argument_count >= 2)
    return arith(num_expr_type(n->arguments[0], env),
                 num_expr_type(n->arguments[1], env));
  return NUM_NONE;
}

NumType num_expr_type(ASTNode_C *n, const NumEnv &env) {
  if (!n) return NUM_NONE;
  switch (n->type) {
  case AST_INT_LITERAL:   return NUM_INT;
  case AST_FLOAT_LITERAL: return NUM_FLOAT;
  case AST_BOOL_LITERAL:  return NUM_BOOL;
  case AST_IDENTIFIER:    return n->name ? env.ident(n->name) : NUM_NONE;
  case AST_UNARY_OP: {
    if (n->op == TOKEN_BANG) return NUM_BOOL;
    if (n->op == TOKEN_BIT_NOT) return NUM_INT;
    if (n->op != TOKEN_MINUS) return NUM_NONE;
    NumType a = num_expr_type(n->left, env);
    return is_num(a) || a == NUM_BOTTOM ? a : NUM_NONE;
  }
  case AST_BINARY_OP:
    switch (n->op) {
    case TOKEN_AND: case TOKEN_OR:
    case TOKEN_LESS: case TOKEN_GREATER:
    case TOKEN_LESS_EQUAL: case TOKEN_GREATER_EQUAL:
    case TOKEN_EQUAL: case TOKEN_NOT_EQUAL:
      return NUM_BOOL;
    case TOKEN_BIT_AND: case TOKEN_PIPE: case TOKEN_BIT_XOR:
    case TOKEN_SHIFT_LEFT: case TOKEN_SHIFT_RIGHT:
      return NUM_INT;
    case TOKEN_PLUS: case TOKEN_MINUS: case TOKEN_MULTIPLY:
    case TOKEN_DIVIDE: case TOKEN_MODULO:
      return arith(num_expr_type(n->left, env), num_expr_type(n->right, env));
    default:
      return NUM_NONE;
    }
  case AST_TERNARY:
    return join(num_expr_type(n->then_branch, env),
                num_expr_type(n->else_branch, env));
  case AST_ARRAY_ACCESS: {
    // Kutusuz struct alani: `p.x` / `d[i].x`.
    if (n->index && n->index->type == AST_STRING_LITERAL &&
        n->index->value.string_value) {
      ASTNode_C *l = n->left;
      const char *sn = nullptr;
      if (l && l->type == AST_IDENTIFIER && l->name)
        sn = env.struct_of(l->name, false);
      else if (l && l->type == AST_ARRAY_ACCESS && l->left &&
               l->left->type == AST_IDENTIFIER && l->left->name && l->index &&
               l->index->type != AST_STRING_LITERAL)
        sn = env.struct_of(l->left->name, true);
      if (!sn) return NUM_NONE;
      switch (env.field_type(sn, n->index->value.string_value)) {
      case TYPE_INT:   return NUM_INT;
      case TYPE_FLOAT: return NUM_FLOAT;
      case TYPE_BOOL:  return NUM_BOOL;
      default:         return NUM_NONE;
      }
    }
    // Yalniz BILDIRILEN eleman tipi. `float[]` elemani float sayiliyor
    // (icinde int varsa donusturuluyor), `int[]` elemani DYN: icine float
    // konmus olabilir ve aritmetigi bugunku gibi kalmali.
    if (n->index && n->index->type == AST_STRING_LITERAL) return NUM_NONE;
    const char *base = n->name && n->name[0] ? n->name : nullptr;
    if (!base && n->left && n->left->type == AST_IDENTIFIER)
      base = n->left->name;
    if (!base) return NUM_NONE;
    DataType d = env.declared(base);
    if (d == TYPE_ARRAY_FLOAT) return NUM_FLOAT;
    if (d == TYPE_ARRAY_INT) return env.int_elems(base) ? NUM_INT : NUM_DYN;
    if (d == TYPE_ARRAY_BOOL) return env.int_elems(base) ? NUM_BOOL : NUM_NONE;
    return NUM_NONE;
  }
  case AST_FUNCTION_CALL: {
    if (!n->name || n->receiver || n->callee) return NUM_NONE;
    // Ad bir degiskense bu bir kapanis cagrisi.
    if (env.declared(n->name) != TYPE_UNKNOWN || env.ident(n->name) != NUM_NONE)
      return NUM_NONE;
    NumType t = NUM_NONE;
    if (env.user_call(n->name, &t)) return t;
    return builtin_type(n, env);
  }
  default:
    return NUM_NONE;
  }
}

// ---------------------------------------------------------------------------
// Govde gezintisi. Cocuk listesi llvm_array_shape.cpp::walk_all ile AYNI
// (tests/ast_child_fields_audit.py ikisini de denetliyor); fark: `visit` bir
// alt agaca girilmemesini isteyebilir.
// ---------------------------------------------------------------------------
template <class F> static void walk_all(ASTNode_C *n, F &visit) {
  if (!n) return;
  if (!visit(n)) return;
  ASTNode_C *singles[] = {n->left,       n->right,        n->body,
                          n->receiver,   n->callee,       n->condition,
                          n->then_branch, n->else_branch, n->init,
                          n->increment,  n->iterable,     n->return_value,
                          n->index,      n->try_block,    n->catch_block,
                          n->finally_block, n->throw_expr};
  for (ASTNode_C *c : singles) walk_all(c, visit);
  struct { ASTNode_C **arr; int count; } lists[] = {
      {n->field_types_nodes, n->field_count},
      {n->field_defaults, n->field_count},
      {n->parameters, n->param_count},
      {n->statements, n->statement_count},
      {n->arguments, n->argument_count},
      {n->elements, n->element_count},
      {n->object_values, n->object_count}};
  for (auto &l : lists)
    if (l.arr)
      for (int i = 0; i < l.count; i++) walk_all(l.arr[i], visit);
}

// Dogrudan bir degiskene yazan dugumse hedef adi, degilse null.
static const char *store_target(ASTNode_C *n) {
  switch (n->type) {
  case AST_VARIABLE_DECL:
    return n->name;
  case AST_ASSIGNMENT:
  case AST_COMPOUND_ASSIGN:
  case AST_INCREMENT:
  case AST_DECREMENT:
    if (n->left)
      return n->left->type == AST_IDENTIFIER ? n->left->name : nullptr;
    return n->name;
  default:
    return nullptr;
  }
}

static int compound_to_binary(int op) {
  switch (op) {
  case TOKEN_PLUS_EQUAL:
  case TOKEN_MINUS_EQUAL:
  case TOKEN_MULTIPLY_EQUAL:
  case TOKEN_DIVIDE_EQUAL:
  case TOKEN_MODULO_EQUAL:
    return 1;
  default:
    return 0;
  }
}

// Yazilan degerin tipi. `cur`: hedefin su anki tipi (`+=` / `++` icin).
static NumType stored_type(ASTNode_C *n, NumType cur, const NumEnv &env) {
  switch (n->type) {
  case AST_VARIABLE_DECL:
    return n->right ? num_expr_type(n->right, env) : NUM_INT; // `int x;` = 0
  case AST_ASSIGNMENT:
    return num_expr_type(n->right, env);
  case AST_COMPOUND_ASSIGN:
    if (!compound_to_binary(n->op)) return NUM_NONE;
    return arith(cur, num_expr_type(n->right, env));
  default:
    return arith(cur, NUM_INT);
  }
}

static bool accepts(NumType slot, NumType v) {
  if (v == NUM_BOTTOM) return true;
  if (slot == NUM_INT) return is_num(v) || v == NUM_BOOL;
  if (slot == NUM_FLOAT) return is_num(v);
  return false;
}

static bool mentions(ASTNode_C *n, const char *name) {
  bool hit = false;
  auto visit = [&](ASTNode_C *x) -> bool {
    if (x->name && strcmp(x->name, name) == 0) hit = true;
    return !hit;
  };
  walk_all(n, visit);
  return hit;
}

// `name` bu fonksiyonda HER YERDE kendi yerelini mi gosteriyor? Parametre ya da
// govdenin en dis duzeyinde, ilk kullanimdan once bildirilmisse evet. Ic
// blokta bildirilmisse blok disindaki kullanim DIS degiskendir.
static bool local_everywhere(ASTNode_C *fn, const char *name) {
  if (fn->type == AST_PROGRAM) return false;
  for (int i = 0; i < fn->param_count; i++)
    if (fn->parameters && fn->parameters[i] && fn->parameters[i]->name &&
        strcmp(fn->parameters[i]->name, name) == 0)
      return true;
  ASTNode_C *b = fn->body;
  if (!b || b->type != AST_BLOCK) return false;
  for (int i = 0; i < b->statement_count; i++) {
    ASTNode_C *s = b->statements[i];
    if (!s) continue;
    if (s->type == AST_VARIABLE_DECL && s->name && strcmp(s->name, name) == 0)
      return !s->right || !mentions(s->right, name);
    if (mentions(s, name)) return false;
  }
  return false;
}

struct LocalEnv : NumEnv {
  const FnNumInfo &info;
  const NumEnv &outer;
  LocalEnv(const FnNumInfo &i, const NumEnv &o) : info(i), outer(o) {}
  NumType ident(const char *name) const override {
    auto it = info.slot.find(name);
    return it != info.slot.end() ? it->second : outer.ident(name);
  }
  DataType declared(const char *name) const override {
    auto it = info.decl.find(name);
    return it != info.decl.end() ? it->second : outer.declared(name);
  }
  bool user_call(const char *name, NumType *out) const override {
    return outer.user_call(name, out);
  }
  const char *struct_of(const char *name, bool arr) const override {
    auto it = info.sdecl.find(name);
    if (it == info.sdecl.end()) return outer.struct_of(name, arr);
    return it->second.arr == arr && !it->second.sname.empty()
               ? it->second.sname.c_str() : nullptr;
  }
  DataType field_type(const char *sname, const char *field) const override {
    return outer.field_type(sname, field);
  }
  bool known(const char *name) const override {
    return info.has_name(name) || outer.known(name);
  }
};

FnNumInfo::StructDecl num_struct_decl(ASTNode_C *d) {
  if (d->data_type == TYPE_ARRAY && d->elem_custom_type)
    return {d->elem_custom_type, true};
  if (d->data_type == TYPE_CUSTOM) {
    const char *sn = d->return_custom_type;
    if (!sn && d->field_custom_types && d->field_count > 0)
      sn = d->field_custom_types[0];
    if (sn) return {sn, false};
  }
  return {"", false};
}

void num_analyze_function(ASTNode_C *fn, bool native_params,
                          const NumEnv &outer,
                          bool (*is_captured)(ASTNode_C *, const char *, void *),
                          void *ctx, FnNumInfo *out) {
  // Bildirilen tipi degismeyen `var` (tipsiz) degiskenler: tipi yazmalardan
  // cikarilir ve TAM int ya da TAM float olmak zorunda.
  std::unordered_set<std::string> inferred;
  std::unordered_set<std::string> plain_decl; // VAR_DECL / parametre adlari
  auto declare = [&](ASTNode_C *decl, bool is_param) {
    const char *name = decl->name;
    const DataType dt = decl->data_type;
    if (!name) return;
    plain_decl.insert(name);
    std::string s = name;
    {
      FnNumInfo::StructDecl sd = num_struct_decl(decl);
      if (is_captured && is_captured(fn, name, ctx)) sd.sname.clear();
      auto ins = out->sdecl.emplace(s, sd);
      if (!ins.second && (ins.first->second.sname != sd.sname ||
                          ins.first->second.arr != sd.arr))
        ins.first->second.sname.clear();
    }
    auto it = out->decl.find(s);
    if (it != out->decl.end() && it->second != dt) {
      it->second = TYPE_UNKNOWN; // ayni ad, iki farkli tip
      out->slot[s] = NUM_NONE;
      inferred.erase(s);
      return;
    }
    if (it != out->decl.end()) return;
    out->decl[s] = dt;
    NumType t = NUM_NONE;
    bool open = !is_param || native_params;
    if (is_captured && is_captured(fn, name, ctx)) open = false;
    if (open) {
      if (dt == TYPE_INT) t = NUM_INT;
      else if (dt == TYPE_FLOAT) t = NUM_FLOAT;
      else if (!is_param && (dt == TYPE_UNKNOWN || dt == TYPE_VOID)) {
        t = NUM_BOTTOM;
        inferred.insert(s);
      }
    }
    out->slot[s] = t;
  };

  if (fn->type != AST_PROGRAM)
    for (int i = 0; i < fn->param_count; i++)
      if (fn->parameters && fn->parameters[i])
        declare(fn->parameters[i], true);

  // Programin ust duzey bildirimleri GLOBAL yuvada durur; tiplerini bu
  // cozumleme degil `outer` (gercek yuva) bilir.
  std::unordered_set<ASTNode_C *> top;
  std::unordered_set<std::string> nested;
  if (fn->type == AST_PROGRAM)
    for (int i = 0; i < fn->statement_count; i++)
      if (fn->statements[i]->type == AST_VARIABLE_DECL)
        top.insert(fn->statements[i]);

  std::vector<ASTNode_C *> stores;
  std::vector<const char *> boxed_names;
  std::vector<ASTNode_C *> for_ins;
  auto visit = [&](ASTNode_C *n) -> bool {
    if (n != fn && (n->type == AST_FUNCTION_DECL || n->type == AST_LAMBDA ||
                    n->type == AST_TYPE_DECL))
      return false;
    if (n->type == AST_FOR_IN && n->name) {
      boxed_names.push_back(n->name);
      for_ins.push_back(n);
    }
    if (n->type == AST_VARIABLE_DECL) {
      out->seen.insert(n);
      declare(n, false);
      if (n->name && !top.count(n)) nested.insert(n->name);
    }
    if (n->type == AST_TRY_CATCH) {
      if (n->catch_var) boxed_names.push_back(n->catch_var);
    }
    if (store_target(n)) stores.push_back(n);
    return true;
  };
  if (fn->type == AST_PROGRAM) {
    for (int i = 0; i < fn->statement_count; i++)
      walk_all(fn->statements[i], visit);
  } else {
    walk_all(fn->body, visit);
  }
  for (const char *c : boxed_names) {
    out->decl[c] = TYPE_UNKNOWN;
    out->slot[c] = NUM_NONE;
    out->sdecl[c] = {"", false};
    inferred.erase(c);
  }
  // `for (p in ps)`, `ps` struct dizisi: `p` kutusuz struct yereli (acilim
  // oyle bildiriyor). Ayni ad bu fonksiyonda baska bir sey icin de
  // kullaniliyorsa (bildirim, catch, baska eleman tipi) bilinmiyor kalir.
  std::unordered_map<std::string, int> uses;
  for (const char *c : boxed_names) uses[c]++;
  for (ASTNode_C *f : for_ins) {
    if (uses[f->name] != 1 || !f->iterable || f->iterable->type != AST_IDENTIFIER ||
        !f->iterable->name || plain_decl.count(f->name) ||
        (is_captured && is_captured(fn, f->name, ctx)))
      continue;
    const char *sn = LocalEnv(*out, outer).struct_of(f->iterable->name, true);
    if (sn) out->sdecl[f->name] = {sn, false};
  }

  // Ic blokta bildirilen ad disarida da varsa blok disindaki kullanimlar DIS
  // degiskeni gosterir; ad tabanli bu cozumleme ikisini ayiramaz. Tipleri ayni
  // degilse ad bilinmiyor sayilir (2026-12-25: `if (s) { int z = 1; }
  // print(z);` global `json z`yi int okuyordu).
  std::unordered_set<std::string> top_names;
  for (ASTNode_C *d : top)
    if (d->name) top_names.insert(d->name);
  std::vector<std::string> names;
  for (auto &kv : out->decl) names.push_back(kv.first);
  for (const std::string &s : names) {
    const char *nm = s.c_str();
    if (top_names.count(s) || !outer.known(nm) || local_everywhere(fn, nm))
      continue;
    out->ambig.insert(s);
    if (out->decl[s] != outer.declared(nm)) out->decl[s] = TYPE_UNKNOWN;
    if (inferred.erase(s) || out->slot[s] != outer.ident(nm))
      out->slot[s] = NUM_NONE;
    auto sd = out->sdecl.find(s);
    if (sd != out->sdecl.end() && !sd->second.sname.empty()) {
      const char *o = outer.struct_of(nm, sd->second.arr);
      if (!o || sd->second.sname != o) sd->second.sname.clear();
    }
  }

  for (ASTNode_C *d : top) {
    if (!d->name) continue;
    if (!nested.count(d->name)) {
      out->slot.erase(d->name); // yalniz global: soru `outer`a gider
      out->sdecl.erase(d->name);
    } else if (out->slot[d->name] != outer.ident(d->name)) {
      out->slot[d->name] = NUM_NONE; // ayni ad iki yuvada, tipler ayri
      inferred.erase(d->name);
    }
  }

  // Yukselen sabit nokta: tipler yalniz BOTTOM -> INT/FLOAT -> NONE yonunde
  // degisir, yani dongu sonlu.
  LocalEnv env(*out, outer);
  for (bool changed = true; changed;) {
    changed = false;
    for (ASTNode_C *st : stores) {
      auto it = out->slot.find(store_target(st));
      if (it == out->slot.end() || it->second == NUM_NONE) continue;
      NumType cur = it->second;
      NumType v = stored_type(st, cur, env);
      if (v == NUM_BOTTOM) continue;
      NumType next = cur;
      if (inferred.count(it->first)) {
        if (cur == NUM_BOTTOM)
          next = (v == NUM_INT || v == NUM_FLOAT) ? v : NUM_NONE;
        else if (cur != v)
          next = NUM_NONE;
      } else if (!accepts(cur, v)) {
        next = NUM_NONE;
      }
      if (next != cur) {
        it->second = next;
        changed = true;
      }
    }
  }
  for (auto &kv : out->slot)
    if (kv.second == NUM_BOTTOM) kv.second = NUM_NONE;
}

NumType num_return_type(ASTNode_C *fn, const FnNumInfo &info,
                        const NumEnv &outer) {
  LocalEnv env(info, outer);
  NumType t = NUM_BOTTOM;
  auto visit = [&](ASTNode_C *n) -> bool {
    if (n->type == AST_FUNCTION_DECL || n->type == AST_LAMBDA) return false;
    if (n->type == AST_RETURN)
      t = join(t, n->return_value ? num_expr_type(n->return_value, env)
                                  : NUM_INT);
    return true;
  };
  walk_all(fn->body, visit);
  // Govdenin sonuna dusen fonksiyon int 0 donduruyor.
  ASTNode_C *b = fn->body;
  bool ends = b && b->type == AST_BLOCK && b->statement_count > 0 &&
              b->statements[b->statement_count - 1]->type == AST_RETURN;
  if (!ends) t = join(t, NUM_INT);
  return is_num(t) || t == NUM_BOTTOM || t == NUM_BOOL ? t : NUM_NONE;
}

bool num_global_stores_numeric(ASTNode_C *program, const char *name,
                               const NumEnv &outer) {
  bool ok = true;
  auto scan = [&](ASTNode_C *fn) {
    FnNumInfo info;
    num_analyze_function(fn, true, outer, nullptr, nullptr, &info);
    // Fonksiyonun kendi yereli / parametresi global'i golgeler. Ust duzeyde
    // ayni adli ikinci bir bildirim de (blok icinde) buraya dahil: tutucu.
    // Ic blokta bildirilen ad ise blok disinda global'in KENDISIDIR: yazmalar
    // taranir, yalniz yerelin bildirimi sayilmaz.
    const bool shadowed = fn->type != AST_PROGRAM && info.has_name(name);
    if (shadowed && local_everywhere(fn, name)) return;
    LocalEnv env(info, outer);
    auto visit = [&](ASTNode_C *n) -> bool {
      if (n != fn && n->type == AST_FUNCTION_DECL) return false;
      if (shadowed && n->type == AST_VARIABLE_DECL) return true;
      const char *w = store_target(n);
      if (w && strcmp(w, name) == 0 &&
          !accepts(NUM_FLOAT, stored_type(n, NUM_FLOAT, env)))
        ok = false;
      return ok;
    };
    if (fn->type == AST_PROGRAM)
      for (int i = 0; i < fn->statement_count; i++)
        walk_all(fn->statements[i], visit);
    else
      walk_all(fn->body, visit);
  };
  scan(program);
  for (int i = 0; ok && i < program->statement_count; i++)
    if (program->statements[i]->type == AST_FUNCTION_DECL)
      scan(program->statements[i]);
  return ok;
}

// ---------------------------------------------------------------------------
// Sabit sekil kaniti — aciklama basliktaki dosyada.
// ---------------------------------------------------------------------------
struct PinEnv : LocalEnv {
  const std::unordered_set<std::string> &pins;
  PinEnv(const FnNumInfo &i, const NumEnv &o,
         const std::unordered_set<std::string> &p)
      : LocalEnv(i, o), pins(p) {}
  bool int_elems(const char *name) const override { return pins.count(name) != 0; }
};

struct PinScan {
  ASTNode_C *fn;
  const FnNumInfo &info;
  const NumEnv &outer;
  ASTNode_C *(*callee)(const char *, void *);
  int (*pure)(const char *, void *);
  void *ctx;
  NumPinPlan *out;
  bool bool_dizi;
  std::unordered_set<std::string> pins;
  std::unordered_set<std::string> bpins;  // pins'in `bool[]` olanlari
  std::unordered_set<std::string> fits;   // yazmalarinin hepsi i32'ye sigan yerel

  bool no(const char *why) {
    if (!out->why) out->why = why;
    return false;
  }
  bool pinned(const char *n) const { return n && pins.count(n) != 0; }
  NumType type(ASTNode_C *n) const {
    return num_expr_type(n, PinEnv(info, outer, pins));
  }
  static const char *base(ASTNode_C *a) {
    if (a->name && a->name[0]) return a->name;
    return a->left && a->left->type == AST_IDENTIFIER ? a->left->name : nullptr;
  }
  // `a[e]`, `a` sabit sekilli ve e kesin int.
  bool elem(ASTNode_C *a) {
    if (!a->index || a->index->type == AST_STRING_LITERAL ||
        type(a->index) != NUM_INT)
      return no("indeks kesin int degil");
    return expr(a->index);
  }
  bool fit(ASTNode_C *n) const {
    if (!n) return false;
    const long long lim = 2147483647LL;
    switch (n->type) {
    case AST_INT_LITERAL:
      return n->value.int_value >= -lim && n->value.int_value <= lim;
    case AST_UNARY_OP:
      return n->op == TOKEN_MINUS && n->left && n->left->type == AST_INT_LITERAL &&
             fit(n->left);
    case AST_ARRAY_ACCESS:
      return pinned(base(n)) && !bpins.count(base(n));
    case AST_IDENTIFIER:
      return n->name && fits.count(n->name) != 0;
    case AST_TERNARY:
      return fit(n->then_branch) && fit(n->else_branch);
    case AST_BINARY_OP:
      // |x % C| < |C|;  x & C, C >= 0: 0..C.
      return n->right && n->right->type == AST_INT_LITERAL && fit(n->right) &&
             type(n->left) == NUM_INT &&
             (n->op == TOKEN_MODULO ||
              (n->op == TOKEN_BIT_AND && n->right->value.int_value >= 0));
    default:
      return false;
    }
  }
  // Degeri KESIN BOOL etiketli mi (1 baytlik depoya yazma sarti)?
  bool kesin_bool(ASTNode_C *n) const {
    if (!n) return false;
    if (n->type == AST_ARRAY_ACCESS) return base(n) && bpins.count(base(n)) != 0;
    if (n->type == AST_TERNARY) return kesin_bool(n->then_branch) && kesin_bool(n->else_branch);
    return n->type == AST_BOOL_LITERAL ||
           ((n->type == AST_UNARY_OP || n->type == AST_BINARY_OP) && type(n) == NUM_BOOL);
  }
  bool dizi_param(const ASTNode_C *p) const {
    return p->data_type == TYPE_ARRAY_INT || (bool_dizi && p->data_type == TYPE_ARRAY_BOOL);
  }
  // Ayni adli global/dis degisken varken `name`in her gecisi kendi blogundaki
  // bildirimden SONRA mi (yani hep yereli mi gosteriyor)? `in`: bildirim
  // gorunur durumda. Blok disinda kalan bildirim: hayir (tutucu).
  static bool scoped(ASTNode_C *n, const char *name, bool in) {
    if (!n || in) return true;
    if (n->type == AST_BLOCK) {
      for (int i = 0; i < n->statement_count; i++)
        if (!scoped_decl(n->statements[i], name, in)) return false;
      return true;
    }
    if (n->type == AST_FOR) {
      bool f = false;
      return scoped_decl(n->init, name, f) && scoped(n->condition, name, f) &&
             scoped(n->increment, name, f) && scoped(n->body, name, f);
    }
    if (n->type == AST_IF)
      return scoped(n->condition, name, false) && scoped(n->then_branch, name, false) &&
             scoped(n->else_branch, name, false);
    if (n->type == AST_WHILE)
      return scoped(n->condition, name, false) && scoped(n->body, name, false);
    return !mentions(n, name);
  }
  static bool scoped_decl(ASTNode_C *s, const char *name, bool &in) {
    if (s && s->type == AST_VARIABLE_DECL && s->name && strcmp(s->name, name) == 0) {
      if (!in && s->right && mentions(s->right, name)) return false;
      in = true;
      return true;
    }
    return scoped(s, name, in);
  }
  bool expr(ASTNode_C *n) {
    if (!n) return true;
    switch (n->type) {
    case AST_INT_LITERAL: case AST_FLOAT_LITERAL: case AST_BOOL_LITERAL:
      return true;
    case AST_IDENTIFIER:
      return !pinned(n->name) || no("dizi deger olarak kullaniliyor");
    case AST_BINARY_OP:
      return expr(n->left) && expr(n->right);
    case AST_UNARY_OP:
      return expr(n->left) && expr(n->right);
    case AST_TERNARY:
      return expr(n->condition) && expr(n->then_branch) && expr(n->else_branch);
    case AST_ARRAY_ACCESS: {
      const char *b = base(n);
      if (pinned(b)) return elem(n);
      if (n->index && n->index->type == AST_STRING_LITERAL)
        return b ? true : expr(n->left);
      out->others = true;
      return (b || expr(n->left)) && expr(n->index);
    }
    case AST_FUNCTION_CALL:
      return call(n);
    default:
      return no("desteklenmeyen ifade");
    }
  }
  bool call(ASTNode_C *n) {
    if (!n->name || n->receiver || n->callee || info.has_name(n->name) ||
        outer.declared(n->name) != TYPE_UNKNOWN)
      return no("dolayli cagri");
    NumType rt;
    if (!outer.user_call(n->name, &rt)) {
      if (!pure(n->name, ctx)) return no("saf olmayan yerlesik");
      const bool len = strcmp(n->name, "len") == 0;
      for (int i = 0; i < n->argument_count; i++) {
        ASTNode_C *a = n->arguments[i];
        if (len && i == 0 && a && a->type == AST_IDENTIFIER) continue;
        if (!expr(a)) return false;
      }
      return true;
    }
    ASTNode_C *c = callee(n->name, ctx);
    if (!c || c->is_async || c->param_count != n->argument_count)
      return no("cagrilan bilinmiyor");
    for (int i = 0; i < n->argument_count; i++) {
      ASTNode_C *a = n->arguments[i], *p = c->parameters[i];
      if (!a || !p) return no("cagrilan bilinmiyor");
      const bool arr = a->type == AST_IDENTIFIER && pinned(a->name);
      if (arr != dizi_param(p) ||
          (arr && (bpins.count(a->name) != 0) != (p->data_type == TYPE_ARRAY_BOOL)))
        return no("dizi argumani uyusmuyor");
      if (arr) continue;
      const NumType t = type(a);
      if (p->data_type == TYPE_INT ? t != NUM_INT
          : p->data_type == TYPE_FLOAT ? t != NUM_FLOAT && t != NUM_INT
          : p->data_type == TYPE_BOOL  ? t != NUM_BOOL : true)
        return no("arguman turu belirsiz");
      if (!expr(a)) return false;
    }
    out->calls.push_back(n);
    return true;
  }
  bool stmt(ASTNode_C *n) {
    if (!n) return true;
    switch (n->type) {
    case AST_BLOCK:
      for (int i = 0; i < n->statement_count; i++)
        if (!stmt(n->statements[i])) return false;
      return true;
    case AST_IF:
      return expr(n->condition) && stmt(n->then_branch) && stmt(n->else_branch);
    case AST_WHILE:
      out->loops = true;
      return expr(n->condition) && stmt(n->body);
    case AST_FOR:
      out->loops = true;
      return stmt(n->init) && expr(n->condition) && stmt(n->increment) &&
             stmt(n->body);
    case AST_RETURN:
      return expr(n->return_value);
    case AST_BREAK: case AST_CONTINUE:
      return true;
    case AST_VARIABLE_DECL:
      if (n->data_type != TYPE_INT && n->data_type != TYPE_FLOAT &&
          n->data_type != TYPE_BOOL && n->data_type != TYPE_UNKNOWN &&
          n->data_type != TYPE_VOID)
        return no("bildirim turu");
      return !pinned(n->name) && expr(n->right);
    case AST_ASSIGNMENT:
      if (n->left && n->left->type == AST_ARRAY_ACCESS) {
        if (!pinned(base(n->left))) return no("baska diziye yazma");
        if (bpins.count(base(n->left)) ? !kesin_bool(n->right) : !fit(n->right))
          return no("yazilan degerin depoya sigdigi belirsiz");
        return elem(n->left) && expr(n->right);
      }
      // fall through
    case AST_COMPOUND_ASSIGN: case AST_INCREMENT: case AST_DECREMENT: {
      const char *t = store_target(n);
      if (!t || pinned(t)) return no("yazma hedefi");
      return n->type == AST_INCREMENT || n->type == AST_DECREMENT || expr(n->right);
    }
    default:
      return expr(n);
    }
  }
  void run() {
    for (int i = 0; i < fn->param_count; i++) {
      ASTNode_C *p = fn->parameters ? fn->parameters[i] : nullptr;
      if (!p || !p->name) { no("parametre"); return; }
      if (!dizi_param(p)) continue;
      auto it = info.decl.find(p->name);
      if (it == info.decl.end() || it->second != p->data_type ||
          info.ambig.count(p->name)) { no("dizi adi golgeli"); return; }
      pins.insert(p->name);
      if (p->data_type == TYPE_ARRAY_BOOL) bpins.insert(p->name);
      out->arrays.push_back(i);
    }
    // Sigan yereller: iyimser baslangic, yanlislanan duser.
    std::vector<ASTNode_C *> stores;
    auto visit = [&](ASTNode_C *n) {
      if (n->type == AST_VARIABLE_DECL && n->name && n->data_type == TYPE_INT) {
        auto it = info.slot.find(n->name);
        if (it != info.slot.end() && it->second == NUM_INT &&
            (!info.ambig.count(n->name) || scoped(fn->body, n->name, false)))
          fits.insert(n->name);
      }
      if (store_target(n)) stores.push_back(n);
      return true;
    };
    walk_all(fn->body, visit);
    for (int i = 0; i < fn->param_count; i++) fits.erase(fn->parameters[i]->name);
    for (bool changed = true; changed;) {
      changed = false;
      for (ASTNode_C *s : stores) {
        const char *t = store_target(s);
        if (!fits.count(t)) continue;
        const bool good = s->type == AST_VARIABLE_DECL ? !s->right || fit(s->right)
                          : s->type == AST_ASSIGNMENT  ? fit(s->right)
                                                       : false;
        if (!good) { fits.erase(t); changed = true; }
      }
    }
    out->ok = stmt(fn->body);
  }
};

void num_pin_plan(ASTNode_C *fn, const FnNumInfo &info, const NumEnv &outer,
                  ASTNode_C *(*callee)(const char *, void *),
                  int (*pure)(const char *, void *), void *ctx, bool bool_dizi,
                  NumPinPlan *out) {
  PinScan s{fn, info, outer, callee, pure, ctx, out, bool_dizi, {}, {}, {}};
  s.run();
}

// ---------------------------------------------------------------------------
// Sabit boylu global float dizisi — aciklama basliktaki dosyada.
// ---------------------------------------------------------------------------
static const char *access_base(ASTNode_C *a) {
  if (!a || a->type != AST_ARRAY_ACCESS) return nullptr;
  if (a->name && a->name[0]) return a->name;
  return a->left && a->left->type == AST_IDENTIFIER ? a->left->name : nullptr;
}

struct StaticArrScan {
  // Bss disinda (sifir olmayan) baslangic degeri ikilide yer tutar.
  static const long long kMaxN = 1 << 19, kMaxInit = 4096;
  ASTNode_C *program;
  const NumForeign &foreign;
  const NumEnv &outer;
  bool (*captured)(ASTNode_C *, const char *, void *);
  int (*pure)(const char *, void *);
  void *ctx;
  std::unordered_map<std::string, NumStaticArr> &cand;

  struct Write { std::string arr; ASTNode_C *n; const FnNumInfo *info; };
  std::vector<Write> writes;
  std::vector<std::unique_ptr<FnNumInfo>> infos;
  std::unordered_set<const ASTNode_C *> fine;   // izinli gecisler

  bool is(const char *n) const { return n && cand.count(n) != 0; }
  bool builtin(ASTNode_C *n) const {
    NumType t;
    return n->name && !n->receiver && !n->callee && !foreign.funcs.count(n->name) &&
           outer.declared(n->name) == TYPE_UNKNOWN && !outer.user_call(n->name, &t);
  }
  static bool lit(ASTNode_C *n, double *v) {
    if (n && n->type == AST_UNARY_OP && n->op == TOKEN_MINUS && n->left &&
        n->left->type == AST_FLOAT_LITERAL) {
      *v = -n->left->value.float_value;
      return true;
    }
    if (!n || n->type != AST_FLOAT_LITERAL) return false;
    *v = n->value.float_value;
    return true;
  }
  bool shape(ASTNode_C *d, NumStaticArr *o) const {
    ASTNode_C *r = d->right;
    if (d->data_type != TYPE_ARRAY_FLOAT || d->is_thread_local || !r) return false;
    o->decl = d;
    if (r->type == AST_ARRAY_LITERAL) {
      if (r->element_count < 1 || r->element_count > kMaxInit) return false;
      o->n = r->element_count;
      o->init.resize((size_t)o->n);
      for (int i = 0; i < r->element_count; i++)
        if (!lit(r->elements[i], &o->init[(size_t)i])) return false;
      return true;
    }
    if (r->type != AST_FUNCTION_CALL || !r->name || strcmp(r->name, "array_fill") != 0 ||
        !builtin(r) || r->argument_count != 2 || !r->arguments[0] ||
        r->arguments[0]->type != AST_INT_LITERAL || !lit(r->arguments[1], &o->fill))
      return false;
    o->n = r->arguments[0]->value.int_value;
    const bool zero = o->fill == 0.0 && !__builtin_signbit(o->fill);
    return o->n >= 1 && o->n <= (zero ? kMaxN : kMaxInit);
  }
  // Bildirimden once kosan deyim kullanici koduna girebilir mi?
  bool quiet(ASTNode_C *s) const {
    if (!s || s->type == AST_FUNCTION_DECL || s->type == AST_TYPE_DECL) return true;
    if (s->type == AST_IMPORT) return true;   // foreign.calls: run()
    static const char *const k_ok[] = {"array_fill", "print", "toString", "env",
                                       "clock_ms", "args", "range"};
    bool good = true;
    auto visit = [&](ASTNode_C *n) {
      if (n->type == AST_FUNCTION_CALL &&
          !(builtin(n) && (pure(n->name, ctx) || ONE_OF(n->name, k_ok))))
        good = false;
      return good;
    };
    walk_all(s, visit);
    return good;
  }

  // Calisma zamani etiketi KESIN float / sayi mi? num_expr_type'tan siki:
  // `float[]` elemani, `: float` donusu ve kutulu `float` parametre orada float
  // sayilir ama dinamik cagriyla baska tur tasiyabilir.
  bool strict(ASTNode_C *n, const LocalEnv &env, bool want_float) const {
    if (!n) return false;
    switch (n->type) {
    case AST_FLOAT_LITERAL: return true;
    case AST_INT_LITERAL:   return !want_float;
    case AST_IDENTIFIER: {
      const NumType t = n->name ? env.ident(n->name) : NUM_NONE;
      return t == NUM_FLOAT || (!want_float && t == NUM_INT);
    }
    case AST_UNARY_OP:
      return n->op == TOKEN_MINUS && strict(n->left, env, want_float);
    case AST_TERNARY:
      return strict(n->then_branch, env, want_float) &&
             strict(n->else_branch, env, want_float);
    case AST_BINARY_OP:
      if (n->op != TOKEN_PLUS && n->op != TOKEN_MINUS && n->op != TOKEN_MULTIPLY &&
          n->op != TOKEN_DIVIDE)
        return false;
      // `-` `*` `/` islenen ne olursa olsun SAYI verir (vm_binary_op: sayi
      // olmayan cift -> int 0); yalniz `+` dizgi uretebilir. `x[i] + dt * v`
      // boylece `float dt` parametresiyle de kesin float.
      if (!want_float && n->op != TOKEN_PLUS) return true;
      return strict(n->left, env, false) && strict(n->right, env, false) &&
             (!want_float || strict(n->left, env, true) || strict(n->right, env, true));
    case AST_ARRAY_ACCESS: {
      if (n->index && n->index->type == AST_STRING_LITERAL) {   // kutusuz struct alani
        const NumType t = num_expr_type(n, env);
        return t == NUM_FLOAT || (!want_float && t == NUM_INT);
      }
      return is(access_base(n));
    }
    case AST_FUNCTION_CALL: {
      if (!builtin(n) || env.declared(n->name) != TYPE_UNKNOWN) return false;
      if (strcmp(n->name, "abs") == 0 || strcmp(n->name, "mod") == 0) return false;
      const NumType t = builtin_type(n, env);
      return t == NUM_FLOAT || (!want_float && t == NUM_INT);
    }
    default:
      return false;
    }
  }

  void scan(ASTNode_C *fn, bool lambda) {
    infos.emplace_back(new FnNumInfo());
    const FnNumInfo *info = infos.back().get();
    num_analyze_function(fn, false, outer, captured, ctx, infos.back().get());
    std::vector<ASTNode_C *> inner;
    auto drop = [&](const char *nm) { cand.erase(nm); };
    auto visit = [&](ASTNode_C *n) -> bool {
      if (n->type == AST_ARRAY_ACCESS) {
        const char *b = access_base(n);
        if (is(b)) {
          if (!n->index || n->index->type == AST_STRING_LITERAL) drop(b);
          else fine.insert(n->name && n->name[0] ? n : n->left);
        }
      } else if (n->type == AST_ASSIGNMENT || n->type == AST_COMPOUND_ASSIGN ||
                 n->type == AST_INCREMENT || n->type == AST_DECREMENT) {
        const char *b = access_base(n->left);
        if (is(b)) {
          // Lambda: yakalanan ad ayni adli global sanilabilir (bkz. NumOuterEnv).
          if (lambda) drop(b);
          else writes.push_back({b, n, info});
        }
      } else if (n->type == AST_FUNCTION_CALL && builtin(n) &&
                 (strcmp(n->name, "print") == 0 ||
                  (n->argument_count == 1 && (strcmp(n->name, "len") == 0 ||
                                              strcmp(n->name, "toString") == 0)))) {
        for (int i = 0; i < n->argument_count; i++)   // yalniz okurlar
          if (n->arguments[i] && n->arguments[i]->type == AST_IDENTIFIER)
            fine.insert(n->arguments[i]);
      }
      if (is(n->catch_var)) drop(n->catch_var);
      if (is(n->name) && !fine.count(n) && cand[n->name].decl != n) drop(n->name);
      if (n != fn && (n->type == AST_FUNCTION_DECL || n->type == AST_LAMBDA)) {
        inner.push_back(n);
        return false;
      }
      return true;
    };
    walk_all(fn, visit);
    for (ASTNode_C *c : inner) scan(c, lambda || c->type == AST_LAMBDA);
  }

  void run() {
    // Modullerin ust duzey kodu ana programin BUTUN deyimlerinden once kosuyor;
    // ana dosyanin fonksiyonuna girerse diziyi kurulmadan gorur.
    if (foreign.calls) return;
    // Bildirimden once anilan ad aday degil: dizi o anda henuz kurulmamisti.
    std::unordered_set<std::string> seen;
    auto note = [&](ASTNode_C *n) {
      if (n->name) seen.insert(n->name);
      return true;
    };
    for (int i = 0; i < program->statement_count; i++) {
      ASTNode_C *s = program->statements[i];
      if (s && s->type == AST_VARIABLE_DECL && s->name && !foreign.names.count(s->name) &&
          !seen.count(s->name)) {
        NumStaticArr a;
        if (shape(s, &a)) cand.emplace(s->name, std::move(a));   // ikinci bildirim: scan dusurur
      }
      if (!quiet(s)) break;
      if (s && s->type != AST_FUNCTION_DECL && s->type != AST_TYPE_DECL) walk_all(s, note);
    }
    if (cand.empty()) return;
    scan(program, false);
    for (bool changed = true; changed;) {
      changed = false;
      for (const Write &w : writes) {
        if (!cand.count(w.arr)) continue;
        LocalEnv env(*w.info, outer);
        const bool good = w.n->type == AST_ASSIGNMENT ? strict(w.n->right, env, true)
                          : w.n->type == AST_COMPOUND_ASSIGN &&
                                w.n->op != TOKEN_MODULO_EQUAL && compound_to_binary(w.n->op)
                              ? strict(w.n->right, env, false)
                              : false;
        if (!good) { cand.erase(w.arr); changed = true; }
      }
    }
  }
};

void num_static_float_arrays(ASTNode_C *program,
                             const NumForeign &foreign, const NumEnv &outer,
                             bool (*is_captured)(ASTNode_C *, const char *, void *),
                             int (*pure)(const char *, void *), void *ctx,
                             std::unordered_map<std::string, NumStaticArr> *out) {
  StaticArrScan s{program, foreign, outer, is_captured, pure, ctx, *out, {}, {}, {}};
  s.run();
}

bool num_used_in_loop(ASTNode_C *body, const char *name) {
  bool found = false, has_loop = false, copied = false;
  // Cagri argumani olarak gecmek aktarim sayilmaz (deger cagrilana gidiyor).
  auto copy = [&](ASTNode_C *n) {
    if (n->type == AST_FUNCTION_CALL) return false;
    if (n->type == AST_IDENTIFIER && n->name && strcmp(n->name, name) == 0)
      copied = true;
    return !copied;
  };
  auto use = [&](ASTNode_C *n) {
    if (n->name && strcmp(n->name, name) == 0) found = true;
    return !found;
  };
  auto loops = [&](ASTNode_C *n) {
    if (found) return false;
    if (n->type == AST_VARIABLE_DECL && n->right) walk_all(n->right, copy);
    if (n->type != AST_WHILE && n->type != AST_FOR && n->type != AST_FOR_IN)
      return true;
    has_loop = true;
    walk_all(n, use);
    return false; // ic donguler `use` ile zaten gezildi
  };
  walk_all(body, loops);
  return found || (has_loop && copied);
}
