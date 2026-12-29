#!/usr/bin/env bash
# FLOAT <-> METIN KAPISI: aot_format_float (kisa yol) ile eski 1..17 hane
# dongusu, aot_to_float (Clinger yolu) ile atof BIT BIT ayni mi?
#
# Sonda C++; calisma zamani arsivine programin kendi link satiriyla baglanir
# (tests/debox_yaris.sh ile ayni desen). Pozitif kontrol: karsilastirici, tek
# haneli bir bozulmayi yakalamak zorunda.
#
# Kullanim: tests/float_metin.sh [tulpar] [tur sayisi]
set -u
TULPAR=${1:-./tulpar}
TUR=${2:-300000}
CXX_BIN="${CXX:-}"
if [ -z "$CXX_BIN" ]; then
  for c in c++ clang++ g++; do command -v "$c" >/dev/null 2>&1 && { CXX_BIN="$c"; break; }; done
fi
[ -n "$CXX_BIN" ] || { echo "float metin kapisi DUSTU: C++ derleyicisi yok"; exit 1; }
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
printf 'call("float_kontrol");\n' > "$TMP/prog.tpr"
cat > "$TMP/sonda.cpp" <<'CPP'
#include "vm/vm.hpp"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
extern "C" int aot_format_float(char *, size_t, double);
extern "C" double aot_to_float_ptr(VMValue *);

// 2026-12-29 oncesi aot_format_float, birebir.
static int eski(char *buf, size_t n, double value) {
  if (!std::isfinite(value))
    return snprintf(buf, n, "%s", value != value ? "nan" : (value < 0 ? "-inf" : "inf"));
  for (int prec = 1; prec <= 17; prec++) {
    int len = snprintf(buf, n, "%.*g", prec, value);
    if (strtod(buf, nullptr) != value) continue;
    if (memchr(buf, 'e', (size_t)len) == nullptr) return len;
    double a = value < 0 ? -value : value;
    if (a < 1e-4 || a >= 1e16) return len;
    int flen = snprintf(buf, n, "%.0f", value);
    if (strtod(buf, nullptr) == value) return flen;
    return snprintf(buf, n, "%.*g", prec, value);
  }
  return snprintf(buf, n, "%.17g", value);
}
static uint64_t bit(double d) { uint64_t u; memcpy(&u, &d, 8); return u; }
static double cift(uint64_t u) { double d; memcpy(&d, &u, 8); return d; }
static uint64_t x = 88172645463325252ull;
static uint64_t r() { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return x; }
static long hata = 0, sayi = 0;
static void oku(const char *t) {
  alignas(16) static char yer[sizeof(ObjString) + 128];
  ObjString *o = (ObjString *)yer;
  o->obj.type = OBJ_STRING;
  o->length = (int)strlen(t);
  strcpy(o->chars, t);
  VMValue v = VM_OBJ((Obj *)o);
  sayi++;
  const double a = aot_to_float_ptr(&v), b = atof(t);
  if (bit(a) != bit(b) && !(a != a && b != b) && hata++ < 5)
    printf("float: OKUMA '%s' %.17g != %.17g\n", t, a, b);
}
static void yaz(double d) {
  char a[64], b[64];
  const int na = aot_format_float(a, sizeof a, d), nb = eski(b, sizeof b, d);
  sayi++;
  if ((na != nb || strcmp(a, b) != 0) && hata++ < 5) printf("float: YAZMA '%s' != '%s'\n", a, b);
  oku(a);
}
static void cevre(double d) {
  yaz(d); yaz(-d);
  yaz(cift(bit(d) + 1)); if (bit(d)) yaz(cift(bit(d) - 1));
}
extern "C" void t_float_kontrol(VMValue *sonuc) {
  (void)sonuc;
  const long n = atol(getenv("TUR"));
  char b[80];
  for (int e = -1074; e < 1024; e++) cevre(std::ldexp(1.0, e));   // bakisimsiz aralik
  for (int e = -30; e <= 25; e++) { cevre(std::pow(10.0, e)); cevre(5 * std::pow(10.0, e)); }
  static const char *const m[] = {"", " ", "-", "+", ".", "-.", "1.", ".5", "-.5", "+7", " 12", "\t3.5", "0x10",
      "0x1p3", "1e3", "1E-3", "1e", "1e+", "2.5abc", "12abc", "inf", "-inf", "nan", "infinity", "-0", "-0.0", "0",
      "00012.50", "9007199254740992", "9007199254740993", "9007199254740993.0", "123456789012345678901234567890",
      "0.1234567890123456789012", "1..2", "1.2.3", "--1", "1 2", "0.000000000000000000000001", "1,5",
      "99999999999999999999", "0.0000000000000000001", "1844674407370955161.5", "18446744073709551616"};
  for (const char *t : m) oku(t);
  for (long i = 0; i < n; i++) {
    yaz(cift(r()));                                              // her bit deseni
    yaz((double)(int64_t)(r() % 2000000000) / std::pow(10.0, (double)(r() % 12)));  // gundelik
    yaz((double)(r() % 1000000000000000ull) / std::pow(10.0, (double)(r() % 20)));  // 15 hane
    yaz((double)(r() % 100000) * 0.01 + (double)(r() % 100) * 0.1);  // birikmis yuvarlama
    yaz((double)(r() >> (r() % 60)));
    yaz((double)(r() % 1000) / (double)(1 + r() % 1000));
    const int k = (int)(r() % 19);
    snprintf(b, sizeof b, "%s%llu.%0*llu", r() % 2 ? "-" : "", (unsigned long long)(r() >> (r() % 64)), k + 1,
             (unsigned long long)(r() % (k < 18 ? (uint64_t)std::pow(10.0, k + 1) : ~0ull)));
    oku(b);
  }
  // Pozitif kontrol: ayni karsilastirma son hanesi bozulmus metni gormeli.
  aot_format_float(b, sizeof b, 0.30000000000000004);
  char c[64]; eski(c, sizeof c, 0.30000000000000004);
  c[strlen(c) - 1]++;
  if (strcmp(b, c) == 0) { printf("float: pozitif kontrol YAKALANMADI\n"); hata++; }
  printf("float: %ld sinama, %ld hata\n", sayi, hata);
  fflush(stdout);
  std::exit(hata ? 3 : 0);
}
CPP
if ! "$CXX_BIN" -std=c++17 -O1 -c "$TMP/sonda.cpp" -Isrc -o "$TMP/sonda.o" 2>"$TMP/cxx.err"; then
  echo "float metin kapisi DUSTU: sonda derlenemedi"; sed -n '1,12p' "$TMP/cxx.err"; exit 1
fi
if ! TULPAR_AOT_LINK_FLAGS="$TMP/sonda.o" "$TULPAR" build "$TMP/prog.tpr" "$TMP/prog" >"$TMP/b.out" 2>&1; then
  echo "float metin kapisi DUSTU: program linklenemedi"; tail -12 "$TMP/b.out"; exit 1
fi
P="$TMP/prog"; [ -x "$P" ] || P="$TMP/prog.exe"
TUR=$TUR "$P" > "$TMP/out" 2>&1
RC=$?
grep '^float:' "$TMP/out"
if [ "$RC" -ne 0 ] || [ "$(grep -c '^float: [0-9]* sinama, 0 hata' "$TMP/out")" -ne 1 ]; then
  echo "float metin kapisi DUSTU (cikis $RC)"; tail -5 "$TMP/out"; exit 1
fi
echo "float metin kapisi: yazma ve okuma eski uretecle ayni"
