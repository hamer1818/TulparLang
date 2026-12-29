// `str k = toString(E); ... contains(d, k) ... d[k] = v`: k yalniz sozluk anahtari
// olarak okunuyorsa metin hic kurulmaz. Dugumler `var k = E` ve `d[toString(k)]`
// diye yeniden yazilir; kodgenin tamsayi anahtar yolu (sayi_anahtari) gerisini yapar.
//
// Anlam: E bir kez, ayni yerde degerlendirilir ve degeri DEGISMEZ (sayi ya da
// dizgi) oldugu icin toString'i sonradan cagirmak ayni metni verir. Cozumleme ada
// gore: ad programin baska bir yerinde baska turlu geciyorsa dokunulmaz. Ust
// duzey bildirimler de disarida (modul govdesi onlari adla gorebilir).
#include "llvm_dongu_geri.hpp"
#include "llvm_array_shape.hpp"

#include <cstdlib>
#include <cstring>
#include <unordered_set>

namespace {

struct Tarama {
  std::unordered_set<std::string> kotu, anahtar;       // baska kullanilan / anahtar olan adlar
  std::unordered_set<std::string> sayi_degil;          // sayidan baska bir seye baglanabilen adlar
  std::unordered_set<std::string> baglanan;
  std::vector<ASTNode_C *> bildirim;                   // str k = toString(E)
  std::vector<ASTNode_C **> kullanim;
  bool golge = false;                                  // toString/contains kullanicida
};

// Islecin sonucu dizi/nesne olamaz mi? `+` disinda hicbiri kap vermez; `+` da bir
// yani duz deger ise vermez.
bool duz_sonuc(const ASTNode_C *n, int derin = 0) {
  if (!n || derin > 32) return false;
  if (n->type == AST_INT_LITERAL || n->type == AST_FLOAT_LITERAL || n->type == AST_STRING_LITERAL) return true;
  if (n->type != AST_BINARY_OP || n->op == TOKEN_AND || n->op == TOKEN_OR) return false;
  return n->op != TOKEN_PLUS || duz_sonuc(n->left, derin + 1) || duz_sonuc(n->right, derin + 1);
}
// Degeri sonradan degisemeyen ifade: islec sonucu ya da yalniz boyle baglanan ad.
bool degismez(const ASTNode_C *n, const Tarama &t) {
  if (n && n->type == AST_IDENTIFIER)
    return n->name && t.baglanan.count(n->name) && !t.sayi_degil.count(n->name);
  return duz_sonuc(n);
}

bool metin_cagrisi(const ASTNode_C *n) {
  return n && n->type == AST_FUNCTION_CALL && n->name && strcmp(n->name, "toString") == 0 && !n->receiver &&
         !n->callee && n->argument_count == 1 && n->arguments && !(n->argument_names && n->argument_names[0]);
}

struct Gezgin {
  Tarama &t;
  bool ust;  // ust duzey deyim listesindeyiz
  bool desen = false;  // match icinde: her ad bir desenin baglamasi olabilir
};

int gez(ASTNode_C *n, void *p);

void anahtar_yeri(ASTNode_C **yer, Gezgin *g) {
  g->t.anahtar.insert((*yer)->name);
  g->t.kullanim.push_back(yer);
}

int gez(ASTNode_C *n, void *p) {
  Gezgin *g = static_cast<Gezgin *>(p);
  Tarama &t = g->t;
  const bool ust = g->ust, desen = g->desen;
  if (n->type == AST_MATCH) g->desen = true;
  if (n->catch_var) { t.kotu.insert(n->catch_var); t.sayi_degil.insert(n->catch_var); }
  if (n->type != AST_BLOCK && n->type != AST_PROGRAM) g->ust = false;
  bool atla_index = false, atla_arg = false;
  switch (n->type) {
  case AST_IDENTIFIER:
    if (n->name) t.kotu.insert(n->name);
    if (n->name && g->desen) t.sayi_degil.insert(n->name);
    break;
  case AST_FUNCTION_DECL:
    if (n->name && (strcmp(n->name, "toString") == 0 || strcmp(n->name, "contains") == 0)) t.golge = true;
    for (int i = 0; i < n->param_count; i++)
      if (n->parameters[i] && n->parameters[i]->name) {
        t.kotu.insert(n->parameters[i]->name);
        t.sayi_degil.insert(n->parameters[i]->name);
      }
    break;
  case AST_VARIABLE_DECL:
    if (!n->name) break;
    t.baglanan.insert(n->name);
    if (!duz_sonuc(n->right)) t.sayi_degil.insert(n->name);
    if (!ust && n->data_type == TYPE_STRING && metin_cagrisi(n->right)) t.bildirim.push_back(n);
    else t.kotu.insert(n->name);
    break;
  case AST_INCREMENT: case AST_DECREMENT:
    if (n->name) t.kotu.insert(n->name);
    break;
  case AST_ARRAY_ACCESS:
    if (n->name) t.kotu.insert(n->name);
    if (n->index && n->index->type == AST_IDENTIFIER && n->index->name) {
      anahtar_yeri(&n->index, g);
      atla_index = true;
    }
    break;
  case AST_FUNCTION_CALL:
    if (n->name) t.kotu.insert(n->name);
    if (n->name && strcmp(n->name, "contains") == 0 && !n->callee && !n->receiver && n->argument_count == 2 &&
        n->arguments[1] && n->arguments[1]->type == AST_IDENTIFIER && n->arguments[1]->name) {
      anahtar_yeri(&n->arguments[1], g);
      atla_arg = true;
    }
    break;
  default:  // atama, for-in, lambda parametresi...: ad baska turlu baglaniyor
    if (n->name) {
      t.kotu.insert(n->name);
      if (n->type != AST_ASSIGNMENT || n->left || !duz_sonuc(n->right)) t.sayi_degil.insert(n->name);
    }
    for (int i = 0; i < n->param_count; i++)
      if (n->parameters && n->parameters[i] && n->parameters[i]->name) t.sayi_degil.insert(n->parameters[i]->name);
  }
  // Anahtar konumundaki ad cocuk gezisinde "baska kullanim" sayilmasin.
  ASTNode_C *ix = n->index, *arg = atla_arg ? n->arguments[1] : nullptr;
  if (atla_index) n->index = nullptr;
  if (atla_arg) n->arguments[1] = nullptr;
  const int r = tulpar_ast_cocuklar(n, gez, p);
  if (atla_index) n->index = ix;
  if (atla_arg) n->arguments[1] = arg;
  g->ust = ust;
  g->desen = desen;
  return r;
}

}  // namespace

void sayi_metni_anahtarlari(ASTNode_C *kok) {
  if (!kok || getenv("TULPAR_NO_SAYI_ANAHTAR") || getenv("TULPAR_NO_SAYI_METNI")) return;
  Tarama t;
  Gezgin g{t, true};
  if (!gez(kok, &g) || t.golge) return;
  std::unordered_set<std::string> olur;
  for (ASTNode_C *b : t.bildirim)
    if (!t.kotu.count(b->name) && t.anahtar.count(b->name)) olur.insert(b->name);
  // Ayni adli bildirimlerin HEPSI cevrilebilmeli: kullanimlar ada gore bulunuyor.
  for (ASTNode_C *b : t.bildirim)
    if (!degismez(b->right->arguments[0], t)) olur.erase(b->name);
  if (olur.empty()) return;
  for (ASTNode_C *b : t.bildirim) {
    if (!olur.count(b->name)) continue;
    ASTNode_C *cagri = b->right;
    b->right = cagri->arguments[0];
    cagri->arguments[0] = nullptr;
    cagri->argument_count = 0;
    ast_node_free(cagri);
    b->data_type = TYPE_UNKNOWN;
  }
  for (ASTNode_C **yer : t.kullanim) {
    ASTNode_C *ad = *yer;
    if (!olur.count(ad->name)) continue;
    ASTNode_C *c = ast_node_create(AST_FUNCTION_CALL);
    c->name = static_cast<char *>(malloc(9));
    memcpy(c->name, "toString", 9);
    c->line = ad->line;
    c->column = ad->column;
    c->arguments = static_cast<ASTNode_C **>(malloc(sizeof(ASTNode_C *)));
    c->arguments[0] = ad;
    c->argument_count = 1;
    *yer = c;
  }
}
