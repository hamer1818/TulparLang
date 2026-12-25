// Statik sayi tipi cozumlemesi — aciklama basliktaki dosyada.
#include "llvm_num_types.hpp"
#include "../lexer/lexer.hpp"
#include <cstring>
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
  static const char *const k_int1[] = {"len", "length", "toInt"};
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
    // Yalniz BILDIRILEN eleman tipi. `float[]` elemani float sayiliyor
    // (icinde int varsa donusturuluyor), `int[]` elemani DYN: icine float
    // konmus olabilir ve aritmetigi bugunku gibi kalmali.
    if (n->index && n->index->type == AST_STRING_LITERAL) return NUM_NONE;
    const char *base = n->name;
    if (!base && n->left && n->left->type == AST_IDENTIFIER)
      base = n->left->name;
    if (!base) return NUM_NONE;
    DataType d = env.declared(base);
    if (d == TYPE_ARRAY_FLOAT) return NUM_FLOAT;
    if (d == TYPE_ARRAY_INT) return NUM_DYN;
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
};

void num_analyze_function(ASTNode_C *fn, bool native_params,
                          const NumEnv &outer,
                          bool (*is_captured)(ASTNode_C *, const char *, void *),
                          void *ctx, void (*lower_for_in)(ASTNode_C *),
                          FnNumInfo *out) {
  // Bildirilen tipi degismeyen `var` (tipsiz) degiskenler: tipi yazmalardan
  // cikarilir ve TAM int ya da TAM float olmak zorunda.
  std::unordered_set<std::string> inferred;
  auto declare = [&](const char *name, DataType dt, bool is_param) {
    if (!name) return;
    std::string s = name;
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
        declare(fn->parameters[i]->name, fn->parameters[i]->data_type, true);

  // Programin ust duzey bildirimleri GLOBAL yuvada durur; tiplerini bu
  // cozumleme degil `outer` (gercek yuva) bilir.
  std::unordered_set<ASTNode_C *> top;
  std::unordered_set<std::string> nested;
  if (fn->type == AST_PROGRAM)
    for (int i = 0; i < fn->statement_count; i++)
      if (fn->statements[i]->type == AST_VARIABLE_DECL)
        top.insert(fn->statements[i]);

  std::vector<ASTNode_C *> stores;
  std::vector<const char *> catch_vars;
  auto visit = [&](ASTNode_C *n) -> bool {
    if (n != fn && (n->type == AST_FUNCTION_DECL || n->type == AST_LAMBDA ||
                    n->type == AST_TYPE_DECL))
      return false;
    // Dongu degiskeni ve gizli sayac da bildirim: once indirgenmeli.
    if (n->type == AST_FOR_IN && lower_for_in) lower_for_in(n);
    if (n->type == AST_VARIABLE_DECL) {
      declare(n->name, n->data_type, false);
      if (n->name && !top.count(n)) nested.insert(n->name);
    }
    if (n->type == AST_TRY_CATCH) {
      if (n->catch_var) catch_vars.push_back(n->catch_var);
      auto in_try = [&](ASTNode_C *t) -> bool {
        const char *w = store_target(t);
        if (w) out->try_assigned.insert(w);
        return t->type != AST_LAMBDA;
      };
      walk_all(n->try_block, in_try);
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
  for (const char *c : catch_vars) {
    out->decl[c] = TYPE_UNKNOWN;
    out->slot[c] = NUM_NONE;
    inferred.erase(c);
  }

  for (ASTNode_C *d : top) {
    if (!d->name) continue;
    if (!nested.count(d->name)) {
      out->slot.erase(d->name); // yalniz global: soru `outer`a gider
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
  return is_num(t) || t == NUM_BOTTOM ? t : NUM_NONE;
}

bool num_global_stores_numeric(ASTNode_C *program, const char *name,
                               const NumEnv &outer) {
  bool ok = true;
  auto scan = [&](ASTNode_C *fn) {
    FnNumInfo info;
    num_analyze_function(fn, true, outer, nullptr, nullptr, nullptr, &info);
    // Fonksiyonun kendi yereli / parametresi global'i golgeler. Ust duzeyde
    // ayni adli ikinci bir bildirim de (blok icinde) buraya dahil: tutucu.
    if (fn->type != AST_PROGRAM && info.has_name(name)) return;
    LocalEnv env(info, outer);
    auto visit = [&](ASTNode_C *n) -> bool {
      if (n != fn && n->type == AST_FUNCTION_DECL) return false;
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
