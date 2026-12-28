#ifndef TULPAR_LLVM_NUM_TYPES_HPP
#define TULPAR_LLVM_NUM_TYPES_HPP

#include "../parser/parser.hpp"
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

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
  // Bu `int[]`in elemanlari KESIN int mi (sabit sekilli govde: giriste
  // kutusuz int depoda oldugu sinandi)? Varsayilan hayir: icinde float
  // olabilir, eleman DYN.
  // Sabit sekilli ad: elemani KESIN bildirilen turde (int[] / bool[]).
  virtual bool int_elems(const char *) const { return false; }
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

// SABIT SEKIL (`t_<ad>.s`, 2026-12-26) — bicim kaniti. Soru: `int[]`
// parametreleri girişte kutusuz 32-BIT depoda olan bu govde, o dizilerin
// seklini (idata, count, eleman genisligi) degistirebilir mi? `ok` = HAYIR:
//   * dizi parametresi yalniz `a[e]` (e kesin int), `len(a)` ve kullanici
//     fonksiyonuna ARGUMAN olarak geciyor (cagrilar `calls`ta; karsi tarafin da
//     kanitli olmasini cagiran sabit noktayla dogrular);
//   * her eleman yazmasi bu dizilerden birine ve degeri i32'ye SIGIYOR (ayni
//     dizilerden okunan deger, kucuk sabit, `x % C`, ya da butun yazmalari
//     boyle olan yerel) — yani genisletme de kutulama da olamaz;
//   * `bool[]` parametresi (bool_dizi; 1 baytlik depo) ayni kurallarla: yazilan
//     deger KESIN bool (sabit, `!x`, karsilastirma, `&&`/`||`, ayni turden
//     eleman);
//   * saf olmayan yerlesik, kapanis, try/throw, for-in, push... yok (izinli
//     dugum listesi; tanimadigi her sey ret).
struct NumPinPlan {
  bool ok = false;
  const char *why = nullptr;       // ret nedeni (TULPAR_DBG_TE)
  std::vector<int> arrays;         // `int[]` / `bool[]` parametre siralari
  std::vector<ASTNode_C *> calls;  // kullanici fonksiyonu cagrilari
  bool loops = false;
  bool others = false;             // baska bir diziden de okuyor
};
// `callee`: ad -> kullanici fonksiyonu (bilinmiyor / cift tanim: nullptr).
// `pure`: dizi seklini degistiremeyen yerlesik mi?
void num_pin_plan(ASTNode_C *fn, const FnNumInfo &info, const NumEnv &outer,
                  ASTNode_C *(*callee)(const char *name, void *ctx),
                  int (*pure)(const char *name, void *ctx), void *ctx,
                  bool bool_dizi, NumPinPlan *out);

// SABIT BOYLU GLOBAL FLOAT DIZISI (2026-12-26). `float[] x = array_fill(5, 0.0);`
// ya da `float[] k = [0.5, 1.0];` ust duzeyde bir kez kuruluyor ve programin
// HER kullanimi `x[e]` okumasi, KESIN float deger yazan `x[e] = v` / `op=`, ya da
// len/print/toString argumani ise dizinin deposu hic degisemez: C'nin `static
// double x[5]`i gibi durur (codegen: adres ve boy derleme zamani sabiti).
// Baska her kullanim (atama, push, fonksiyona/kapanisa gecme, for-in, ayni adli
// yerel...) adi dusurur.
struct NumStaticArr {
  ASTNode_C *decl = nullptr;
  long long n = 0;
  double fill = 0.0;          // init bossa butun elemanlar
  std::vector<double> init;   // literal
};
struct NumForeign {
  std::unordered_set<std::string> names;   // import edilen modullerde gecen her ad
  std::unordered_set<std::string> funcs;   // modullerin tanimladigi fonksiyonlar
  bool calls = false;   // bir modulun ust duzey kodu saf olmayan cagri yapiyor
                        // (ana dosyanin fonksiyonuna girebilir)
};
// `pure`: diziye
// dokunamayan ve kullanici kodu cagirmayan yerlesik mi (bildirimden ONCEKI
// deyimlerde yalniz bunlara izin var).
void num_static_float_arrays(ASTNode_C *program,
                             const NumForeign &foreign,
                             const NumEnv &outer,
                             bool (*is_captured)(ASTNode_C *fn, const char *name,
                                                 void *ctx),
                             int (*pure)(const char *name, void *ctx), void *ctx,
                             std::unordered_map<std::string, NumStaticArr> *out);

// `name` bir dongunun (kosulu, artimi ve govdesi) icinde geciyor mu — ya da
// dongulu bir govdede bir yerele aktariliyor mu (`int i = lo;`)?
bool num_used_in_loop(ASTNode_C *body, const char *name);

#endif
