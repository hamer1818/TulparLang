// `tulpar check` — bkz. check_cmd.hpp. Kapisi: tests/check_json.py.

#include "check_cmd.hpp"

#include "../aot/aot_cache.hpp"
#include "../aot/aot_pipeline.hpp"
#include "../common/diagnostics.hpp"
#include "../common/localization.hpp"
#include "../typeinfer/typeinfer_warn.hpp"
#include "../../runtime/cJSON.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace tulpar {
namespace {

struct Bulgu {
  Diagnostic d;
  const char *kind;  // "compile" | "type"
  bool error;
};

bool dosya_oku(const std::string &yol, std::string &metin) {
  std::error_code ec;
  if (std::filesystem::is_directory(yol, ec)) return false;
  std::ifstream in(yol, std::ios::binary);
  if (!in) return false;
  std::stringstream ss;
  ss << in.rdbuf();
  metin = ss.str();
  return true;
}

std::string satir_al(const std::string &metin, int satir) {
  size_t bas = 0;
  for (int i = 1; i < satir; i++) {
    bas = metin.find('\n', bas);
    if (bas == std::string::npos) return "";
    bas++;
  }
  size_t son = metin.find('\n', bas);
  if (son == std::string::npos) son = metin.size();
  if (son > bas && metin[son - 1] == '\r') son--;
  return metin.substr(bas, son - bas);
}

// Tip denetiminin tanilari satiri METINDE tasiyor ("... at line 12",
// "(satir 12)"): sayiyi alana tasi. Metin oldugu gibi kalir.
int satir_metinden(const std::string &m) {
  for (const char *anahtar : {"at line ", "satir "}) {
    size_t k = m.rfind(anahtar);
    if (k == std::string::npos) continue;
    const int n = std::atoi(m.c_str() + k + std::strlen(anahtar));
    if (n > 0) return n;
  }
  return 0;
}

bool ad_harfi(char c) {
  return std::isalnum((unsigned char)c) || c == '_' || (unsigned char)c >= 0x80;
}

// Sutunu bilinmeyen tanida: metindeki '...' icindeki ilk ad satirda (butun
// sozcuk olarak) geciyorsa yeri odur.
void sutun_bul(Diagnostic &d, const std::string &satir) {
  size_t p = 0;
  while ((p = d.message.find('\'', p)) != std::string::npos) {
    const size_t son = d.message.find('\'', p + 1);
    if (son == std::string::npos) return;
    const std::string ad = d.message.substr(p + 1, son - p - 1);
    p = son + 1;
    if (ad.empty() || !std::all_of(ad.begin(), ad.end(), ad_harfi)) continue;
    for (size_t y = satir.find(ad); y != std::string::npos; y = satir.find(ad, y + 1)) {
      if (y > 0 && ad_harfi(satir[y - 1])) continue;
      if (y + ad.size() < satir.size() && ad_harfi(satir[y + ad.size()])) continue;
      d.column = (int)y + 1;
      d.length = (int)ad.size();
      return;
    }
  }
}

bool hata_mi(const std::string &s) { return s == "error" || s == "hata"; }

}  // namespace

int check_cmd_main(int argc, char **argv, bool strict_default) {
  bool json = false, strict = strict_default;
  const char *path = nullptr;
  for (int i = 2; i < argc; i++) {
    if (std::strcmp(argv[i], "--json") == 0) json = true;
    else if (std::strcmp(argv[i], "--strict") == 0) strict = true;
    else if (argv[i][0] == '-' || path) {
      std::fprintf(stderr, "tulpar check: %s '%s'\n",
                   argv[i][0] == '-' ? "unknown flag" : "only one file at a time, extra:", argv[i]);
      return 2;
    } else path = argv[i];
  }
  if (!path) {
    std::fprintf(stderr, "Usage: tulpar check [--json] [--strict] <file.tpr>\n");
    return 2;
  }
  std::string kaynak;
  if (!dosya_oku(path, kaynak)) {
    std::fprintf(stderr, "tulpar check: cannot open '%s'\n", path);
    return 2;
  }

  // Yapili olmayan yerlerin stderr'i de yakalanir: kodgen "hata" deyip havuza
  // tani koymadiysa o metin tani olur — "ok degil ama neden yok" cikmasin.
  std::error_code ec;
  std::filesystem::path gecici = std::filesystem::temp_directory_path(ec);
  if (ec) gecici = ".";
  gecici /= "tulpar-check-" + std::to_string(std::random_device{}()) + ".txt";
  cache::StderrCapture yakala;
  yakala.begin(gecici.string());

  diag_sink_enable();
  const AOTResult sonuc = aot_check_only(kaynak.c_str(), path);
  const std::vector<Diagnostic> derleme = diag_sink_drain();
  diag_set_file(path);
  diag_set_anchor_line(0);
  typeinfer_emit_warnings(kaynak.c_str(), path);
  const std::vector<Diagnostic> tip = diag_sink_drain();
  diag_sink_disable();
  const std::string ham = yakala.end();

  std::vector<Bulgu> bulgular;
  for (const auto &d : derleme) bulgular.push_back({d, "compile", hata_mi(d.severity)});
  if (sonuc != AOT_OK &&
      std::none_of(bulgular.begin(), bulgular.end(), [](const Bulgu &b) { return b.error; })) {
    Diagnostic d{};
    d.file = path;
    d.message = ham.empty() ? i18n::tr_en("derleme basarisiz", "compilation failed") : ham;
    while (!d.message.empty() && d.message.back() == '\n') d.message.pop_back();
    bulgular.push_back({d, "compile", true});
  }
  for (const auto &d : tip) {
    Bulgu b{d, "type", strict && d.severity == "typecheck"};
    b.d.file = path;
    if (b.d.line <= 0) b.d.line = satir_metinden(b.d.message);
    // Ayni sorunu kodgen de soylediyse (or. olmayan struct alani) bir kez ver.
    const bool tekrar = std::any_of(derleme.begin(), derleme.end(), [&](const Diagnostic &k) {
      return k.line == b.d.line && !k.message.empty() && k.file == path &&
             b.d.message.compare(0, k.message.size(), k.message) == 0;
    });
    if (!tekrar) bulgular.push_back(b);
  }

  // Metne gomulu "\n  hint: ..." satirini alana ayir.
  for (auto &b : bulgular)
    for (const char *on : {"\n  hint: ", "\n  ipucu: "}) {
      const size_t k = b.d.message.find(on);
      if (k == std::string::npos || !b.d.hint.empty()) continue;
      b.d.hint = b.d.message.substr(k + std::strlen(on));
      b.d.message.erase(k);
    }

  std::map<std::string, std::string> metinler{{path, kaynak}};
  for (auto &b : bulgular) {
    if (b.d.file.empty()) b.d.file = path;
    if (b.d.line <= 0 || b.d.length > 0) continue;
    auto it = metinler.find(b.d.file);
    if (it == metinler.end()) {
      std::string m;
      dosya_oku(b.d.file, m);
      it = metinler.emplace(b.d.file, m).first;
    }
    sutun_bul(b.d, satir_al(it->second, b.d.line));
  }
  std::stable_sort(bulgular.begin(), bulgular.end(), [&](const Bulgu &a, const Bulgu &b) {
    const bool ka = a.d.file == path, kb = b.d.file == path;
    if (ka != kb) return ka;
    if (a.d.file != b.d.file) return a.d.file < b.d.file;
    return a.d.line < b.d.line;
  });
  const int hata = (int)std::count_if(bulgular.begin(), bulgular.end(),
                                      [](const Bulgu &b) { return b.error; });
  const int uyari = (int)bulgular.size() - hata;

  if (json) {
    cJSON *kok = cJSON_CreateObject();
    cJSON_AddNumberToObject(kok, "version", 1);
    cJSON_AddStringToObject(kok, "file", path);
    cJSON_AddBoolToObject(kok, "ok", hata == 0);
    cJSON_AddNumberToObject(kok, "errors", hata);
    cJSON_AddNumberToObject(kok, "warnings", uyari);
    cJSON *dizi = cJSON_AddArrayToObject(kok, "diagnostics");
    for (const auto &b : bulgular) {
      cJSON *o = cJSON_CreateObject();
      cJSON_AddStringToObject(o, "severity", b.error ? "error" : "warning");
      cJSON_AddStringToObject(o, "kind", b.kind);
      cJSON_AddStringToObject(o, "file", b.d.file.c_str());
      if (b.d.line > 0) cJSON_AddNumberToObject(o, "line", b.d.line);
      if (b.d.line > 0 && b.d.length > 0) {
        cJSON_AddNumberToObject(o, "column", b.d.column);
        cJSON_AddNumberToObject(o, "length", b.d.length);
      }
      cJSON_AddStringToObject(o, "message", b.d.message.c_str());
      if (!b.d.hint.empty()) cJSON_AddStringToObject(o, "hint", b.d.hint.c_str());
      if (b.d.line > 0) {
        const std::string s = satir_al(metinler[b.d.file], b.d.line);
        if (!s.empty()) cJSON_AddStringToObject(o, "source", s.c_str());
      }
      cJSON_AddItemToArray(dizi, o);
    }
    char *metin = cJSON_Print(kok);
    std::printf("%s\n", metin);
    std::free(metin);
    cJSON_Delete(kok);
    return hata ? 1 : 0;
  }

  for (const auto &b : bulgular) {
    std::printf("%s:%d", b.d.file.c_str(), b.d.line);
    if (b.d.length > 0) std::printf(":%d", b.d.column);
    std::printf(": %s: %s\n",
                b.error ? i18n::tr_en("hata", "error") : i18n::tr_en("uyari", "warning"),
                b.d.message.c_str());
    if (!b.d.hint.empty())
      std::printf("    = %s: %s\n", i18n::tr_en("ipucu", "hint"), b.d.hint.c_str());
  }
  std::printf(i18n::tr_en("tulpar check: %d hata, %d uyari (%s)\n",
                          "tulpar check: %d error(s), %d warning(s) (%s)\n"),
              hata, uyari, path);
  return hata ? 1 : 0;
}

}  // namespace tulpar
