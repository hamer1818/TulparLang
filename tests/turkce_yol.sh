#!/usr/bin/env bash
# TURKCE KARAKTERLI YOL KAPISI (Tuzaklar 7af) — kullanici adi `Çağrı Işık` olan biri program derleyip kosabiliyor mu?
#
# Kurulum, onbellek, proje, eklenti ve cikti AYNI anda `Çağrı Işık` altinda: Windows'ta hepsi C:\Users\<ad> altindadir.
# `ğ`, `ı`, `ş` 1252'de (Ingilizce Windows, CI kosucusu) HIC yazilamaz; yani ANSI sayfasindan gecen her yol burada duser.
# Bosluk da bilerek var: tirnaksiz bir yol ayni kullanicida duser.
#
# POZITIF KONTROL (yalniz Windows): UTF-8 istemeyen KENDI manifestiyle linklenen program argumani BOZMALI. Bozmuyorsa kosucunun
# sayfasi zaten UTF-8'dir ve kapi bir sey olcmuyordur. Ayni adim, programin kendi manifestinin bizimkini ezdigini de olcer.
#
#   tests/turkce_yol.sh [tulpar_yolu]
set -uo pipefail
cd "$(dirname "$0")/.."
TUL="${1:-./tulpar}"
[ -x "$TUL" ] || TUL="$TUL.exe"
[ -x "$TUL" ] || { echo "turkce yol kapisi: $TUL yok — atlandi"; exit 0; }
SRC="$(pwd)/tests/yerel_eklenti"
KOK=$(mktemp -d); trap 'rm -rf "$KOK"' EXIT
EV="$KOK/Çağrı Işık"; mkdir -p "$EV/kurulum" "$EV/proje" "$EV/ext/lib" "$EV/onbellek" "$EV/gecici"
cp "$TUL" "$EV/kurulum/"; TA="$EV/kurulum/$(basename "$TUL")"
for a in libtulpar_runtime.a build/libtulpar_runtime.a build-*/libtulpar_runtime.a; do [ -f "$a" ] && { cp "$a" "$EV/kurulum/"; break; }; done
WIN=0; case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) WIN=1 ;; esac
yol() { if [ $WIN = 1 ]; then cygpath -w "$1"; else printf '%s' "$1"; fi; }
export LC_ALL=C.UTF-8
export TULPAR_CACHE_DIR; TULPAR_CACHE_DIR="$(yol "$EV/onbellek")"
export TULPAR_DENEME_ORTAM="ortam ğışÇ"
unset TULPAR_EXT_PATH
fail=0
# Gecici dizin de kullanicinin altinda (Windows: AppData\Local\Temp); yalniz tulpar'a verilir.
ta() { TMPDIR="$EV/gecici" TMP="$EV/gecici" TEMP="$EV/gecici" "$TA" "$@"; }
artik() { ls -d "$(cygpath -u "${PROGRAMDATA:-C:/ProgramData}")"/tulpar-*-* 2>/dev/null; }
gecti() { printf "  \033[0;32mgecti\033[0m  %s\n" "$1"; }
dustu() { printf "  \033[0;31mDUSTU\033[0m  %s\n" "$1"; [ -n "${2:-}" ] && tail -12 "$2" | sed 's/^/         /'; fail=1; }

cat > "$EV/proje/şiir.tpr" <<'T'
array a = args();
print("[" + a[1] + "]");
print("[" + env("TULPAR_DENEME_ORTAM") + "]");
write_file("çıktı ğ.txt", "içerik");
print("[" + read_file("çıktı ğ.txt") + "]");
T
beklenen=$'[ığ şÇ]\n[ortam ğışÇ]\n[içerik]'

# 1) calistir (sessiz yol + onbellek)
(cd "$EV/proje" && ta şiir.tpr "ığ şÇ") > "$KOK/o1" 2> "$KOK/e1"; rc=$?
cat "$KOK/o1" "$KOK/e1" > "$KOK/h1"
if [ $rc -eq 0 ] && [ "$(tr -d '\r' < "$KOK/o1")" = "$beklenen" ]; then gecti "calistir: arguman, ortam ve dosya bayt bayt"; else dustu "calistir (rc=$rc)" "$KOK/h1"; fi
if [ -f "$EV/proje/çıktı ğ.txt" ]; then gecti "yazilan dosyanin adi diskte dogru"; else dustu "yazilan dosyanin adi diskte yanlis: $(ls "$EV/proje" | tr '\n' ' ')"; fi

# 2) build: mutlak kaynak + mutlak cikti
(cd "$KOK" && ta build "$(yol "$EV/proje/şiir.tpr")" "$(yol "$EV/proje/ikili ğ")") > "$KOK/b2" 2>&1; rc=$?
(cd "$EV/proje" && "./ikili ğ" "ığ şÇ") > "$KOK/o2" 2>&1
if [ $rc -eq 0 ] && [ "$(tr -d '\r' < "$KOK/o2")" = "$beklenen" ]; then gecti "build: mutlak Turkce yollar"; else cat "$KOK/o2" >> "$KOK/b2"; dustu "build (rc=$rc)" "$KOK/b2"; fi

# 3) eklenti: TULPAR_EXT_PATH mutlak yol (tulpar-engine editoru F5'te boyle verir)
CC_BIN="${CC:-}"; [ -n "$CC_BIN" ] || for c in cc clang gcc; do command -v "$c" >/dev/null 2>&1 && { CC_BIN="$c"; break; }; done
cp "$SRC/tulpar-ext.json" "$SRC/ornek.tpr" "$EV/ext/"; cp "$SRC/kullan.tpr" "$EV/proje/"
if "$CC_BIN" -std=c99 -O2 -fPIC -c "$SRC/ornek_eklenti.c" -o "$KOK/e.o" 2> "$KOK/cc" && (cd "$KOK" && ar rcs l.a e.o) && cp "$KOK/l.a" "$EV/ext/lib/libornek.a"; then
  (cd "$EV/proje" && TULPAR_EXT_PATH="$(yol "$EV/ext")" ta kullan.tpr) > "$KOK/o3" 2> "$KOK/e3"; rc=$?
  if [ $rc -eq 0 ] && diff <(tr -d '\r' < "$KOK/o3") <(tr -d '\r' < "$SRC/kullan.beklenen") > "$KOK/f3"; then gecti "eklenti: TULPAR_EXT_PATH Turkce yolda"; else cat "$KOK/e3" >> "$KOK/f3"; dustu "eklenti (rc=$rc)" "$KOK/f3"; fi
else dustu "ornek eklenti derlenemedi" "$KOK/cc"; fi

# Baglayiciya acilan gecici dizin baglantilari (src/aot/win_ascii_yol.hpp) silinmis, kaynaklar yerinde olmali.
if [ $WIN = 1 ]; then
  if [ -z "$(artik)" ] && [ -f "$EV/proje/şiir.tpr" ] && [ -f "$EV/ext/lib/libornek.a" ]; then gecti "gecici baglantilar temizlendi"
  else dustu "gecici baglanti artigi: $(artik | tr '\n' ' ')"; fi
fi

# 4) pozitif kontrol
if [ $WIN = 1 ]; then
  sed '/activeCodePage/d' cmake/windows/utf8.manifest > "$KOK/ansi.manifest"
  printf 'LANGUAGE 9, 1\n1 24 "ansi.manifest"\n' > "$KOK/ansi.rc"
  if (cd "$KOK" && windres -O coff ansi.rc ansi.o) 2> "$KOK/w4" &&
     (cd "$EV/proje" && TULPAR_AOT_LINK_FLAGS="$(cygpath -m "$KOK/ansi.o")" ta build şiir.tpr ansi) > "$KOK/w4" 2>&1; then
    (cd "$EV/proje" && ./ansi "ığ şÇ") > "$KOK/o4" 2>&1
    if [ "$(tr -d '\r' < "$KOK/o4" | head -1)" = "[ığ şÇ]" ]; then dustu "pozitif kontrol: UTF-8 istemeyen program da argumani dogru aldi — kapi olcmuyor" "$KOK/o4"
    else gecti "pozitif kontrol: programin kendi manifesti kazanir, ANSI sayfada arguman bozulur"; fi
  else dustu "pozitif kontrol programi derlenemedi" "$KOK/w4"; fi
fi
[ $fail = 0 ] && echo "turkce yol kapisi: YESIL" || { echo "turkce yol kapisi: KIRMIZI"; exit 1; }
