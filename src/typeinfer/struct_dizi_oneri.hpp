#ifndef TULPAR_STRUCT_DIZI_ONERI_HPP
#define TULPAR_STRUCT_DIZI_ONERI_HPP

#include "typeinfer.hpp"

#include <string>
#include <vector>

namespace tulpar {

// `var ps = []` icinde struct tutan dizi: her eleman string anahtarli nesne,
// ayni is `P[] ps`e gore onlarca kat yavas (docs/mindmap/Performance.md,
// "Struct dizisi kaliplari"). `tulpar analyze` tipi yazmayi onerir; derleyici
// kendisi cevirmez, cunku eleman orada referans, `P[]`te deger.
struct StructDiziOneri {
  std::string name;         // dizi degiskeni
  std::string struct_name;  // eleman tipi
  std::string written;      // bugun yazili olan: "var" / "json" / "array" / "json[]"
  int line = 0;
  // Ayni dizinin gectigi, birlikte tiplenmesi gereken yerler.
  struct Yer {
    enum Tur { Degisken, Parametre, Donus } tur;
    std::string name;  // degisken / parametre adi (Donus: bos)
    std::string fn;    // Parametre / Donus: fonksiyon adi
    int line = 0;
  };
  std::vector<Yer> birlikte;
};

// `typeinfer_program`dan SONRA cagrilir (struct tablosu ve modul AST'leri dolu
// olmali). Yalniz bu dosyadaki bildirimler, kaynak sirasiyla.
std::vector<StructDiziOneri> struct_dizi_onerileri(const TypeInferContext *ctx,
                                                   const ASTNode *program);

}  // namespace tulpar

#endif
