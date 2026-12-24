#pragma once
// BAGLAYICIYA ASCII YOL (yalniz Windows, Tuzaklar 7af). MinGW'nin `ld.exe`si komut satirini sistemin ANSI sayfasiyla alir: 1252'de
// `ğ` -> `g`, `ş` -> `s` olur ve dosya bulunamaz. ld bizim degil (MSYS2'nin), manifestini degistiremeyiz; tulpar.exe'nin UTF-8
// olmasi da ona gecmez. O yuzden ASCII disi yol ona HIC gitmiyor: baglama suresince %ProgramData%\tulpar-<pid>-<an>\ altinda
// ASCII adli dizin baglantilari (junction; yetki istemez) acilir, komuttaki yollar onlara cevrilir, is bitince silinir.
// Dosyanin KENDI adi ASCII disiysa: girdi oraya kopyalanir; cikti gecici ASCII adla yazilip sonra yerine tasinir.
// Yollar ASCII ise hicbir sey yapmaz. Kapi: tests/turkce_yol.sh.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winioctl.h>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace tulpar::aot {

class WinAsciiYol {
 public:
  explicit WinAsciiYol(const std::string &komut) : komut_(komut) {
    if (ascii(komut)) return;
    std::string yeni;
    if (cevir(komut, yeni)) komut_ = yeni;
    else { temizle(); basarisiz_ = true; }
  }
  WinAsciiYol(const WinAsciiYol &) = delete;
  WinAsciiYol &operator=(const WinAsciiYol &) = delete;
  ~WinAsciiYol() { temizle(); }

  const char *komut() const { return komut_.c_str(); }
  // Yollar cevrilemedi (ag dizini, %ProgramData% yazilamiyor): komut oldugu gibi, link dusebilir.
  bool basarisiz() const { return basarisiz_; }

  // system() donusuyle cagrilir: gecici ciktiyi gercek adina tasir.
  int bitir(int sonuc) {
    if (gecici_cikti_.empty()) return sonuc;
    if (sonuc != 0) { DeleteFileW(gecici_cikti_.c_str()); return sonuc; }
    if (MoveFileExW(gecici_cikti_.c_str(), cikti_.c_str(), MOVEFILE_REPLACE_EXISTING)) return 0;
    DeleteFileW(gecici_cikti_.c_str());
    return 1;
  }

 private:
  std::string komut_;
  bool basarisiz_ = false;
  std::wstring sahne_;
  std::wstring gecici_cikti_, cikti_;
  std::vector<std::pair<std::wstring, std::wstring>> baglanti_;  // hedef dizin -> baglanti
  std::vector<std::wstring> kopya_;

  template <class S> static bool ascii(const S &s) {
    for (auto c : s) if (static_cast<unsigned>(c) >= 0x80u) return false;
    return true;
  }
  static std::wstring genis(const std::string &s) {
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
  }
  static std::wstring tam_yol(const std::wstring &w) {
    const DWORD n = GetFullPathNameW(w.c_str(), 0, nullptr, nullptr);
    if (!n) return L"";
    std::wstring t(n, L'\0');
    t.resize(GetFullPathNameW(w.c_str(), n, &t[0], nullptr));
    while (t.size() > 3 && t.back() == L'\\') t.pop_back();
    return t;
  }
  // Yalniz ASCII oldugu bilinen yol icin; `/`: tirnak onunde ters bolu kacis sayilmasin.
  static std::string dar(const std::wstring &w) {
    std::string s;
    for (wchar_t c : w) s += c == L'\\' ? '/' : (char)c;
    return s;
  }

  bool sahne_ac() {
    if (!sahne_.empty()) return true;
    for (const wchar_t *ad : {L"ProgramData", L"PUBLIC"}) {
      wchar_t kok[MAX_PATH];
      const DWORD n = GetEnvironmentVariableW(ad, kok, MAX_PATH);
      if (!n || n >= MAX_PATH || !ascii(std::wstring(kok))) continue;
      const std::wstring d = std::wstring(kok) + L"\\tulpar-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                             std::to_wstring(GetTickCount64());
      if (CreateDirectoryW(d.c_str(), nullptr)) { sahne_ = d; return true; }  // var olani KULLANMAZ
    }
    return false;
  }

  static bool junction(const std::wstring &link, const std::wstring &hedef) {
    if (hedef.size() < 3 || hedef[1] != L':') return false;  // ag yolu: junction olmaz
    if (!CreateDirectoryW(link.c_str(), nullptr)) return false;
    HANDLE h = CreateFileW(link.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                           FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h == INVALID_HANDLE_VALUE) { RemoveDirectoryW(link.c_str()); return false; }
    // REPARSE_DATA_BUFFER (MountPoint): etiket, uzunluk, 4 ofset/boy, sonra iki ad (ikisi de NUL'lu).
    const std::wstring asil = L"\\??\\" + hedef;
    const size_t ab = asil.size() * 2, hb = hedef.size() * 2;
    std::vector<unsigned char> b(16 + ab + 2 + hb + 2, 0);
    const DWORD etiket = 0xA0000003u;  // IO_REPARSE_TAG_MOUNT_POINT
    const WORD alan[6] = {(WORD)(b.size() - 8), 0, 0, (WORD)ab, (WORD)(ab + 2), (WORD)hb};
    memcpy(&b[0], &etiket, 4);
    memcpy(&b[4], alan, 12);
    memcpy(&b[16], asil.data(), ab);
    memcpy(&b[16 + ab + 2], hedef.data(), hb);
    DWORD don = 0;
    const BOOL ok = DeviceIoControl(h, FSCTL_SET_REPARSE_POINT, b.data(), (DWORD)b.size(), nullptr, 0, &don, nullptr);
    CloseHandle(h);
    if (!ok) RemoveDirectoryW(link.c_str());
    return ok != 0;
  }

  bool dizin(const std::wstring &d, std::wstring &out) {
    if (ascii(d)) { out = d; return true; }
    for (const auto &b : baglanti_) if (b.first == d) { out = b.second; return true; }
    if (!sahne_ac()) return false;
    const std::wstring l = sahne_ + L"\\d" + std::to_wstring(baglanti_.size());
    if (!junction(l, d)) return false;
    baglanti_.emplace_back(d, l);
    out = l;
    return true;
  }

  bool yol(const std::string &p, bool arama_dizini, bool cikti, std::string &out) {
    const std::wstring w = genis(p);
    const std::wstring t = w.empty() ? w : tam_yol(w);
    if (t.empty()) return false;
    std::wstring d;
    if (arama_dizini) {
      // Var olmayan -L (gelistirme agaci adaylari): bos doner, secenek komuttan dusurulur.
      const DWORD a = GetFileAttributesW(t.c_str());
      if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY)) { out.clear(); return true; }
      if (!dizin(t, d)) return false;
      out = dar(d);
      return true;
    }
    const size_t k = t.find_last_of(L'\\');
    if (k == std::wstring::npos) return false;
    std::wstring ad = t.substr(k + 1);
    std::wstring ust = t.substr(0, k);
    if (ust.size() == 2) ust += L'\\';
    if (ascii(ad) || cikti) {
      if (!dizin(ust, d)) return false;
      if (!ascii(ad)) {
        ad = L"tulpar-" + std::to_wstring(GetCurrentProcessId()) + L".gecici.exe";
        cikti_ = t;
        gecici_cikti_ = ust + L"\\" + ad;
      }
      out = dar(d + L"\\" + ad);
      return true;
    }
    if (!sahne_ac()) return false;
    const size_t n = ad.find_last_of(L'.');
    std::wstring uz = n == std::wstring::npos ? L"" : ad.substr(n);
    if (!ascii(uz)) uz.clear();
    const std::wstring h = sahne_ + L"\\g" + std::to_wstring(kopya_.size()) + uz;
    if (!CopyFileW(t.c_str(), h.c_str(), TRUE)) return false;
    kopya_.push_back(h);
    out = dar(h);
    return true;
  }

  // Komut sozcuk sozcuk (tirnak ici bosluk ayirmaz). Surucunun kendisi ve kabuk yonlendirmesi cevrilmez: onlari cmd.exe acar.
  bool cevir(const std::string &k, std::string &out) {
    std::string onceki;
    bool ilk = true;
    for (size_t i = 0; i < k.size();) {
      if (k[i] == ' ') { out += k[i++]; continue; }
      size_t j = i;
      for (bool t = false; j < k.size() && (t || k[j] != ' '); j++) if (k[j] == '"') t = !t;
      const std::string s = k.substr(i, j - i);
      i = j;
      if (ilk || ascii(s) || s.find('>') != std::string::npos) {
        out += s;
      } else {
        std::string duz;
        for (char c : s) if (c != '"') duz += c;
        const bool arama = duz.compare(0, 2, "-L") == 0;
        size_t on = arama ? 2 : 0;  // yolun onundeki secenek (-L, -Wl,x=, ...)
        if (!arama && duz[0] == '-') {
          on = duz.find_last_of(",=");
          if (on == std::string::npos) return false;
          on++;
        }
        std::string y;
        if (!yol(duz.substr(on), arama, onceki == "-o", y)) return false;
        if (!y.empty()) out += duz.substr(0, on) + "\"" + y + "\"";
      }
      onceki = s;
      ilk = false;
    }
    return true;
  }

  void temizle() {
    for (const auto &d : kopya_) DeleteFileW(d.c_str());
    for (const auto &b : baglanti_) RemoveDirectoryW(b.second.c_str());  // yalniz baglanti; hedefe dokunmaz
    if (!sahne_.empty()) RemoveDirectoryW(sahne_.c_str());
    kopya_.clear(); baglanti_.clear(); sahne_.clear();
  }
};

}  // namespace tulpar::aot
#endif
