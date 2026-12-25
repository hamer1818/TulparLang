#ifndef TULPAR_LLVM_NUM_TYPES_HPP
#define TULPAR_LLVM_NUM_TYPES_HPP

#include "../parser/parser.hpp"
#include <string>
#include <unordered_map>
#include <unordered_set>

// Statik SAYI tipi cozumlemesi (LLVM'e bagimsiz, yalniz AST).
//
// Soru: hangi yerel degisken / parametre gercek bir makine sayisinda (i64 /
// double) durabilir? Kutulu yuva her aritmetikte etiket denetimi ve
// `vm_binary_op` geri dusus cagrisi demek; cagri hic yurutulmese bile LLVM'in
// dongu degismezlerini yazmacta tutmasini engelliyor.
//
// KANIT MUHAFAZAKAR: bir ad ancak ona yazilan HER SEY sayiysa aday. `int x =
// json["k"]` gibi tipi calisma zamaninda belli olan tek bir yazma, degiskeni
// bugunku kutulu yuvasinda birakir (null / dizgi tasiyabilsin diye).
enum NumType {
  NUM_BOTTOM = 0, // henuz bilinmiyor (sabit nokta hesabinin alt elemani)
  NUM_INT,
  NUM_FLOAT,
  NUM_BOOL,
  NUM_DYN,  // sayi, ama int mi float mi oldugu calisma zamaninda belli
  NUM_NONE, // sayi oldugu kanitlanamiyor
};

// Bir ifadenin tipini sorarken gereken dis bilgi.
struct NumEnv {
  virtual ~NumEnv() {}
  // Degiskenin tasidigi sayi tipi.
  virtual NumType ident(const char *name) const = 0;
  // Bildirilen tip (dizi elemanlari icin); bilinmiyorsa TYPE_UNKNOWN.
  virtual DataType declared(const char *name) const = 0;
  // Ad KUTUSUZ bir struct (`P p`, arr=false) ya da struct dizisi (`P[] d`,
  // arr=true) ise struct'in adi; degilse nullptr.
  virtual const char *struct_of(const char *name, bool arr) const = 0;
  // Struct alaninin bildirilen tipi; yalniz tumu int/bool/float alanli
  // (kutusuz duran) struct'lar icin, degilse TYPE_UNKNOWN.
  virtual DataType field_type(const char *sname, const char *field) const = 0;
  // Bu ad DISARIDA (global / cevreleyen fonksiyonun yakalanan yereli) var mi?
  virtual bool known(const char *name) const = 0;
  // Kullanici fonksiyonu: varsa true ve *out dolar. Yerlesikler false.
  virtual bool user_call(const char *name, NumType *out) const = 0;
};

// Bir fonksiyon / lambda / program govdesinin sonucu.
struct FnNumInfo {
  std::unordered_map<std::string, NumType> slot;   // NUM_INT / NUM_FLOAT / NONE
  std::unordered_map<std::string, DataType> decl;  // cakisma -> TYPE_UNKNOWN
  // Struct / struct dizisi adlari. Struct OLMAYAN yerel de burada (sname bos):
  // ayni adli global'i golgeliyor.
  struct StructDecl { std::string sname; bool arr; };
  std::unordered_map<std::string, StructDecl> sdecl;
  // IKI ANLAMLI adlar: ic blokta bildirilmis, blok disinda ayni adli dis
  // degiskeni gosteren adlar (`if (..) { int z = 1; } print(z);`). `decl`
  // bunlarda UNKNOWN; codegen kapsamdaki gercek degiskene bakar.
  std::unordered_set<std::string> ambig;
  // Cozumlemenin GORDUGU bildirim dugumleri. Codegen yalniz bunlara yuva acar:
  // sonradan uretilen (for-in acilimi) ya da baska bir programa ait (import
  // edilen modulun ust duzeyi main icinde uretiliyor) dugum kutulu kalir.
  std::unordered_set<const ASTNode_C *> seen;
  bool has_name(const char *n) const { return decl.count(n) != 0; }
};

NumType num_expr_type(ASTNode_C *n, const NumEnv &env);

// Bildirimin (VAR_DECL ya da parametre) struct adi: `P p` / `P[] d`.
FnNumInfo::StructDecl num_struct_decl(ASTNode_C *decl);

// for-in'in dongu degiskeni her zaman kutulu sayilir (acilim codegen aninda,
// kapsam bilgisiyle yapiliyor). `native_params`: int/float parametreler sayi
// sayilsin mi (`t_<ad>.n`) yoksa kutulu mu kalsin (`t_<ad>.f`).
void num_analyze_function(ASTNode_C *fn, bool native_params,
                          const NumEnv &outer,
                          bool (*is_captured)(ASTNode_C *fn, const char *name,
                                              void *ctx),
                          void *ctx, FnNumInfo *out);

// Govdedeki `return` ifadelerinin ortak tipi: sayi, BOOL ya da NONE.
NumType num_return_type(ASTNode_C *fn, const FnNumInfo &info,
                        const NumEnv &outer);

// Ust duzey `float` degiskene programin herhangi bir yerinde sayi olmayan
// (ya da tipi belirsiz) bir sey yaziliyor mu?
bool num_global_stores_numeric(ASTNode_C *program, const char *name,
                               const NumEnv &outer);

// `name` bir dongunun (kosulu, artimi ve govdesi) icinde geciyor mu — ya da
// dongulu bir govdede bir yerele aktariliyor mu (`int i = lo;`)?
bool num_used_in_loop(ASTNode_C *body, const char *name);

#endif
