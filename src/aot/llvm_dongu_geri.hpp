// Dongu turunda kurulan gecici degerleri tur sonunda geri alma: AST cozumlemesi.
// Kural ve gerekce: docs/mindmap/Memory Model.md "Dongu geri almasi".
#pragma once

#include "../parser/parser.hpp"

#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

struct DonguTip {
  bool bilinen = false;  // ad gorunur ve bildirilen tipi biliniyor
  DataType tip = TYPE_UNKNOWN;
  bool skaler_struct = false;  // butun alanlari sayi olan kutusuz struct
  bool metin = false;          // acik bir metin tamponu var: `s = s + x` yerinde buyur
};

struct DonguOrtam {
  std::function<const ASTNode_C *(const std::string &)> fonksiyon;
  // Alicili cagrinin (`r.f()`) adi hangi fonksiyonlara cozulebilir?
  std::function<std::vector<std::string>(const std::string &)> alici_adaylari;
  std::function<DonguTip(const std::string &)> dis_ad;      // dongunun disindaki ad
  std::function<DonguTip(const std::string &)> kuresel_ad;  // fonksiyondan gorunen global
  std::function<bool(const char *)> skaler_struct;
};

struct DonguOzet {
  bool guvenli = true;
  bool ayirir = false;
  bool operator==(const DonguOzet &o) const {
    return guvenli == o.guvenli && ayirir == o.ayirir;
  }
};

// Sonuclanmis fonksiyon ozetleri (derleme basina bir tane).
using DonguOzetleri = std::unordered_map<std::string, DonguOzet>;

// Dongunun her turunun basinda bir onceki turun gecicileri birakilabilir mi?
// Yalniz tur icinde bir sey ayriliyorsa true (yoksa kazanc yok).
bool dongu_geri_alinabilir(const ASTNode_C *dongu, bool donus_olabilir,
                           const DonguOrtam &ortam, DonguOzetleri &ozetler);

// METIN TAMPONU: dongude `s = s + x` / `s += x` ile buyuyen dizgi yereli.
// Kural ve gerekce: docs/mindmap/Memory Model.md "Metin tamponu".
//
// `n` bir ekleme deyimi mi? Oyleyse hedefin adi (degilse nullptr); `parca`
// eklenenleri soldan saga alir.
const char *metin_eklemesi(const ASTNode_C *n, std::vector<ASTNode_C *> *parca);
// Yerlesik bu programda kullanici fonksiyonuyla golgeleniyor mu?
using MetinGolge = std::function<bool(const char *)>;
// `n`in degerlendirilmesi `ad`in dizgisine ikinci bir basvuru birakabilir mi?
bool metin_paylasilir(const ASTNode_C *n, const char *ad, const MetinGolge &golgeli);
// Dongude tamponla buyutulebilecek adlar (cozumleme ada gore; tip ve
// yakalanma denetimi cagiranda).
std::vector<std::string> dongu_metinleri(const ASTNode_C *dongu, const MetinGolge &golgeli);

// for-in aciliminin tur degiskeni (`x = it[idx]`), degilse nullptr.
const char *dongu_forin_adi(const ASTNode_C *dongu);

// Yalniz sozluk anahtari olarak okunan `str k = toString(E)` bildirimlerini metin
// kurmayan bicime cevirir (llvm_sayi_anahtar.cpp). TULPAR_NO_SAYI_METNI=1 kapatir.
void sayi_metni_anahtarlari(ASTNode_C *kok);
