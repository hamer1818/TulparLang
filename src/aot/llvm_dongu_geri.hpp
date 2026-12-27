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
  unsigned long long yazilan = 0;  // icine nesne yazilan parametreler
  bool operator==(const DonguOzet &o) const {
    return guvenli == o.guvenli && ayirir == o.ayirir && yazilan == o.yazilan;
  }
};

// Sonuclanmis fonksiyon ozetleri (derleme basina bir tane).
using DonguOzetleri = std::unordered_map<std::string, DonguOzet>;

// Dongunun her turunun basinda bir onceki turun gecicileri birakilabilir mi?
// Yalniz tur icinde bir sey ayriliyorsa true (yoksa kazanc yok).
bool dongu_geri_alinabilir(const ASTNode_C *dongu, bool donus_olabilir,
                           const DonguOrtam &ortam, DonguOzetleri &ozetler);

// for-in aciliminin tur degiskeni (`x = it[idx]`), degilse nullptr.
const char *dongu_forin_adi(const ASTNode_C *dongu);
