// Dosya sistemi yerlesikleri: silme, tasima, kopyalama, listeleme, bilgi.
//
// AYRI DERLEME BIRIMI: runtime_net.cpp / runtime_db.cpp ile ayni sebep — nesne
// yalniz program bunlardan birini cagirdiginda ikiliye giriyor. Baglama
// `k_std_builtins` tablosundan (llvm_backend.cpp).
//
// Sozlesme (uc platformda ayni, tests/dosya_sistemi.test.tpr):
//   * Basarisizlik `false` / `-1` / `null` ile doner; hicbiri firlatmaz.
//   * Yol UTF-8. Windows'ta genis (W) API'ler: read_file/write_file'in
//     `.UTF8` yerelindeki fopen'iyle ayni ad ayni dosyayi gosterir.
//   * NUL iceren yol reddedilir: C API'si yolu orada keser ve BASKA bir
//     dosyaya dokunurdu.
//   * Silme sembolik bagi izlemez, bagin kendisini siler.
#include "../common/platform.h"
#include "vm.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#if !PLATFORM_WINDOWS
#include <cstdio>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

extern "C" {
ObjString *aot_allocate_string(const char *chars, int length);
ObjArray *vm_allocate_array_aot_wrapper(void *vm);
void aot_array_push(VMValue *arr_ptr, VMValue *item_ptr);
}

namespace {

VMValue metin(const std::string &s) {
  return VM_OBJ((Obj *)aot_allocate_string(s.data(), (int)s.size()));
}

bool yol_al(const VMValue *v, std::string &out) {
  if (!v || !IS_STRING(*v)) return false;
  ObjString *s = AS_STRING(*v);
  out.assign(s->chars, (size_t)s->length);
  return !out.empty() && out.find('\0') == std::string::npos;
}

struct Bilgi {
  bool dizin = false;   // bag izlenmisse hedefin turu
  bool duzenli = false;
  bool bag = false;     // yalniz izlenmeden sorulunca
  int64_t boyut = -1;
  int64_t degisim = -1; // Unix saniyesi
};

#if PLATFORM_WINDOWS

std::wstring genis(const std::string &s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w((size_t)n, L'\0');
  if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
  return w;
}

std::string dar(const wchar_t *w, int len) {
  if (len <= 0) return std::string();
  int n = WideCharToMultiByte(CP_UTF8, 0, w, len, nullptr, 0, nullptr, nullptr);
  std::string s((size_t)n, '\0');
  if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w, len, &s[0], n, nullptr, nullptr);
  return s;
}

// Tulpar'a verilen yol her platformda `/` ile: `dizin + "/" + ad` karismasin.
std::string egik(std::string s) {
  std::replace(s.begin(), s.end(), '\\', '/');
  return s;
}

bool bak(const std::string &yol, bool izle, Bilgi &b) {
  const std::wstring w = genis(yol);
  const DWORD oz = GetFileAttributesW(w.c_str());
  if (oz == INVALID_FILE_ATTRIBUTES) return false;
  const bool reparse = (oz & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
  if (reparse && !izle) {
    b.bag = true;
    b.dizin = (oz & FILE_ATTRIBUTE_DIRECTORY) != 0;
    return true;
  }
  HANDLE h = CreateFileW(w.c_str(), FILE_READ_ATTRIBUTES,
                         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                         OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  BY_HANDLE_FILE_INFORMATION fi;
  const bool ok = GetFileInformationByHandle(h, &fi) != 0;
  CloseHandle(h);
  if (!ok) return false;
  b.dizin = (fi.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
  b.duzenli = !b.dizin;
  b.boyut = (int64_t)(((uint64_t)fi.nFileSizeHigh << 32) | fi.nFileSizeLow);
  const uint64_t t =
      ((uint64_t)fi.ftLastWriteTime.dwHighDateTime << 32) | fi.ftLastWriteTime.dwLowDateTime;
  b.degisim = (int64_t)(t / 10000000ull) - 11644473600ll; // 1601 -> 1970
  return true;
}

// Salt okunur dosya Windows'ta silinemez, POSIX'te silinir: ayni davransin.
void yazilir_yap(const std::wstring &w) {
  const DWORD oz = GetFileAttributesW(w.c_str());
  if (oz != INVALID_FILE_ATTRIBUTES && (oz & FILE_ATTRIBUTE_READONLY))
    SetFileAttributesW(w.c_str(), oz & ~(DWORD)FILE_ATTRIBUTE_READONLY);
}

bool dosya_sil(const std::string &yol) {
  const std::wstring w = genis(yol);
  Bilgi b;
  if (!bak(yol, false, b)) return false;
  if (b.dizin) return b.bag && RemoveDirectoryW(w.c_str()) != 0; // dizine bag
  yazilir_yap(w);
  return DeleteFileW(w.c_str()) != 0;
}

bool bos_dizin_sil(const std::string &yol) { return RemoveDirectoryW(genis(yol).c_str()) != 0; }

bool dizin_kur(const std::string &yol) {
  return CreateDirectoryW(genis(yol).c_str(), nullptr) != 0 ||
         GetLastError() == ERROR_ALREADY_EXISTS;
}

bool adlari_oku(const std::string &yol, std::vector<std::string> &out) {
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((genis(yol) + L"\\*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return false;
  do {
    std::string ad = dar(fd.cFileName, (int)wcslen(fd.cFileName));
    if (ad != "." && ad != "..") out.push_back(ad);
  } while (FindNextFileW(h, &fd));
  const bool ok = GetLastError() == ERROR_NO_MORE_FILES;
  FindClose(h);
  return ok;
}

bool kopyala(const std::string &a, const std::string &b) {
  return CopyFileW(genis(a).c_str(), genis(b).c_str(), FALSE) != 0;
}

bool tasi(const std::string &a, const std::string &b) {
  return MoveFileExW(genis(a).c_str(), genis(b).c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) != 0;
}

#else

bool bak(const std::string &yol, bool izle, Bilgi &b) {
  struct stat st;
  if ((izle ? stat(yol.c_str(), &st) : lstat(yol.c_str(), &st)) != 0) return false;
  b.dizin = S_ISDIR(st.st_mode);
  b.duzenli = S_ISREG(st.st_mode);
  b.bag = S_ISLNK(st.st_mode);
  b.boyut = (int64_t)st.st_size;
  b.degisim = (int64_t)st.st_mtime;
  return true;
}

// macOS'ta unlink(dizin) root'ta dizini silebiliyor: turu once sor.
bool dosya_sil(const std::string &yol) {
  Bilgi b;
  return bak(yol, false, b) && !b.dizin && unlink(yol.c_str()) == 0;
}

bool bos_dizin_sil(const std::string &yol) { return rmdir(yol.c_str()) == 0; }

bool dizin_kur(const std::string &yol) {
  return mkdir(yol.c_str(), 0755) == 0 || errno == EEXIST;
}

bool adlari_oku(const std::string &yol, std::vector<std::string> &out) {
  DIR *d = opendir(yol.c_str());
  if (!d) return false;
  errno = 0;
  while (struct dirent *e = readdir(d)) {
    std::string ad = e->d_name;
    if (ad != "." && ad != "..") out.push_back(ad);
    errno = 0;
  }
  const bool ok = errno == 0;
  closedir(d);
  return ok;
}

bool ayni_dosya(const std::string &a, const std::string &b) {
  struct stat x, y;
  return stat(a.c_str(), &x) == 0 && stat(b.c_str(), &y) == 0 && x.st_dev == y.st_dev &&
         x.st_ino == y.st_ino;
}

bool kopyala(const std::string &a, const std::string &b) {
  if (ayni_dosya(a, b)) return false; // O_TRUNC kaynagi bosaltirdi
  const int in = open(a.c_str(), O_RDONLY | O_CLOEXEC);
  if (in < 0) return false;
  struct stat st;
  if (fstat(in, &st) != 0) {
    close(in);
    return false;
  }
  const int out = open(b.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, st.st_mode & 0777);
  if (out < 0) {
    close(in);
    return false;
  }
  std::vector<char> tampon(1 << 16);
  bool ok = true;
  while (ok) {
    const ssize_t n = read(in, tampon.data(), tampon.size());
    if (n == 0) break;
    if (n < 0) {
      ok = errno == EINTR;
      continue;
    }
    for (ssize_t i = 0; ok && i < n;) {
      const ssize_t y = write(out, tampon.data() + i, (size_t)(n - i));
      if (y >= 0) i += y;
      else ok = errno == EINTR;
    }
  }
  close(in);
  return close(out) == 0 && ok;
}

bool tasi(const std::string &a, const std::string &b) {
  Bilgi hedef;
  // rename() bos dizinin yerine dizin koyar, Windows koymaz: ikisinde de hayir.
  // (Ayni dosya: buyuk/kucuk harf duyarsiz diskte ad duzeltme, izinli.)
  if (bak(b, false, hedef) && hedef.dizin && !ayni_dosya(a, b)) return false;
  if (rename(a.c_str(), b.c_str()) == 0) return true;
  if (errno != EXDEV) return false;
  // Baska disk: duzenli dosyayi kopyala + sil (Windows COPY_ALLOWED gibi).
  Bilgi kaynak;
  if (!bak(a, false, kaynak) || !kaynak.duzenli) return false;
  if (!kopyala(a, b)) {
    unlink(b.c_str());
    return false;
  }
  return unlink(a.c_str()) == 0;
}

#endif

bool ayrac(char c) {
#if PLATFORM_WINDOWS
  return c == '/' || c == '\\';
#else
  return c == '/';
#endif
}

// Kok, "." ve ".." agaci silinmez (`rm -rf` de reddeder): bos bir degiskenle
// kurulan `taban + "/"` butun diski silmesin.
bool silinmez_agac(std::string y) {
  while (!y.empty() && ayrac(y.back())) y.pop_back();
  if (y.empty()) return true;
#if PLATFORM_WINDOWS
  if (y.size() == 2 && y[1] == ':') return true;
#endif
  size_t i = y.size();
  while (i > 0 && !ayrac(y[i - 1])) i--;
  const std::string son = y.substr(i);
  return son == "." || son == "..";
}

// Hata olsa da kalanini silmeyi dener, sonunda false doner.
bool agac_sil(const std::string &yol) {
  Bilgi b;
  if (!bak(yol, false, b)) return false;
  if (b.bag || !b.dizin) return dosya_sil(yol);
  std::vector<std::string> adlar;
  bool ok = adlari_oku(yol, adlar);
  for (const std::string &ad : adlar) ok = agac_sil(yol + "/" + ad) && ok;
  return bos_dizin_sil(yol) && ok;
}

} // namespace

extern "C" {

VMValue aot_delete_file_ptr(VMValue *p) {
  std::string y;
  return VM_BOOL(yol_al(p, y) && dosya_sil(y));
}

VMValue aot_delete_dir_ptr(VMValue *p) {
  std::string y;
  return VM_BOOL(yol_al(p, y) && bos_dizin_sil(y));
}

VMValue aot_delete_tree_ptr(VMValue *p) {
  std::string y;
  Bilgi b;
  if (!yol_al(p, y) || silinmez_agac(y)) return VM_BOOL(0);
  // `bag/` sonundaki `/` bagi izletir ve hedefi sildirirdi.
  while (ayrac(y.back())) y.pop_back();
  return VM_BOOL(bak(y, false, b) && b.dizin && !b.bag && agac_sil(y));
}

VMValue aot_move_file_ptr(VMValue *a, VMValue *b) {
  std::string x, y;
  return VM_BOOL(yol_al(a, x) && yol_al(b, y) && tasi(x, y));
}

VMValue aot_copy_file_ptr(VMValue *a, VMValue *b) {
  std::string x, y;
  Bilgi k;
  return VM_BOOL(yol_al(a, x) && yol_al(b, y) && bak(x, true, k) && !k.dizin && kopyala(x, y));
}

// Adlar bayt sirasinda: readdir'in sirasi dosya sistemine gore degisiyor.
VMValue aot_list_dir_ptr(VMValue *p) {
  std::string y;
  std::vector<std::string> adlar;
  if (!yol_al(p, y) || !adlari_oku(y, adlar)) return VM_VOID();
  std::sort(adlar.begin(), adlar.end());
  VMValue out = VM_OBJ((Obj *)vm_allocate_array_aot_wrapper(nullptr));
  for (const std::string &ad : adlar) {
    VMValue v = metin(ad);
    aot_array_push(&out, &v);
  }
  return out;
}

VMValue aot_is_dir_ptr(VMValue *p) {
  std::string y;
  Bilgi b;
  return VM_BOOL(yol_al(p, y) && bak(y, true, b) && b.dizin);
}

VMValue aot_is_file_ptr(VMValue *p) {
  std::string y;
  Bilgi b;
  return VM_BOOL(yol_al(p, y) && bak(y, true, b) && b.duzenli);
}

VMValue aot_file_size_ptr(VMValue *p) {
  std::string y;
  Bilgi b;
  return VM_INT(yol_al(p, y) && bak(y, true, b) && b.duzenli ? b.boyut : -1);
}

VMValue aot_file_mtime_ptr(VMValue *p) {
  std::string y;
  Bilgi b;
  return VM_INT(yol_al(p, y) && bak(y, true, b) ? b.degisim : -1);
}

VMValue aot_current_dir_ptr() {
#if PLATFORM_WINDOWS
  std::vector<wchar_t> t(GetCurrentDirectoryW(0, nullptr) + 1);
  const DWORD n = GetCurrentDirectoryW((DWORD)t.size(), t.data());
  return metin(egik(dar(t.data(), n < t.size() ? (int)n : 0)));
#else
  std::vector<char> t(4096);
  while (!getcwd(t.data(), t.size())) {
    if (errno != ERANGE) return metin("");
    t.resize(t.size() * 2);
  }
  return metin(t.data());
#endif
}

// Sonda `/` yok: `temp_dir() + "/ad"`.
VMValue aot_temp_dir_ptr() {
#if PLATFORM_WINDOWS
  std::vector<wchar_t> t(GetTempPathW(0, nullptr) + 1);
  const DWORD n = GetTempPathW((DWORD)t.size(), t.data());
  std::string s = egik(dar(t.data(), n < t.size() ? (int)n : 0));
#else
  const char *e = getenv("TMPDIR");
  std::string s = e && *e ? e : "/tmp";
#endif
  while (s.size() > 1 && s.back() == '/') s.pop_back();
  return metin(s);
}

// make_dirs(yol) -> bool: `mkdir -p` (Go os.MkdirAll). Var olan dizin true;
// yolun bir parcasi dosyaysa false. Izin 0755 (umask uygulanir).
VMValue aot_make_dirs_ptr(VMValue *pv) {
  std::string p;
  if (!yol_al(pv, p)) return VM_BOOL(0);
  for (size_t i = 1; i <= p.size(); i++) {
    if (i != p.size() && !ayrac(p[i])) continue;
    const std::string part = p.substr(0, i);
    Bilgi b;
    if (bak(part, true, b)) {
      if (!b.dizin) return VM_BOOL(0);
    } else if (!dizin_kur(part) || !bak(part, true, b) || !b.dizin) {
      return VM_BOOL(0);
    }
  }
  return VM_BOOL(1);
}

} // extern "C"
