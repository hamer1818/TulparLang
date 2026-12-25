#!/bin/bash
# ANDROID RUNTIME ARSIVLERI — TABAN NDK KAPISI (A8 devami, 2026-12-12).
#
# Iddia: android/dist/<abi>/*.a (kullanicinin Android kiti bunlardan paketleniyor)
# TABAN NDK ile (varsayilan 27.0.12077973) linklenir — kullanicinin makinesinde
# hangi NDK >= taban kuruluysa onunla.
#
# Neden: `tulpar build --target=android` .so'yu -static-libstdc++ ile, yani
# KULLANICININ NDK'sinin libc++_static.a'siyla linkler. Arsivi derleyen NDK daha
# yeniyse basliklari eski libc++'ta OLMAYAN semboller ister. v3.48.1 ve v3.49.0
# kitleri NDK 30.0.15729638 (clang 21) ile derlenmisti: her ABI'de 7 cozulmemis
# std::__ndk1::__hash_memory — sembol NDK 27.0/27.1/28.2'nin libc++_static.a'sinda
# YOK, yalniz 30'da var. NDK 27/29 kurulu Windows PC'de Warlords of Era linkte
# dustu; Linux gelistirici makinesinde en yeni NDK 30 oldugu icin kimse gormedi.
# (Olculdu 2026-12-12, Linux: NDK 27.0 + v3.49.0 kiti -> link "undefined symbol:
# std::__ndk1::__hash_memory"; NDK 30 + ayni kit -> gecer; NDK 27'yle uretilen
# arsiv 27.0/27.1/28.2/30'un dordunde de linklenir.)
#
# Denetimler:
#   (1) sembol: arsivlerin cozulmemis libc++ sembolleri (St6__ndk1 / __cxa_ /
#       __cxxabiv1 / __gxx_personality) arsivin kendisinde ya da taban NDK'nin
#       libc++_static.a + libc++abi.a'sinda (bir kismi icin bionic libc.so, API 34) TANIMLI olmali. Linksiz, tulpar'siz —
#       CI'in dist isi (LLVM derlemesi yok) bunu kosar.
#   (2) link: bir ornek program TULPAR_ANDROID_NDK=<taban> TULPAR_ANDROID_LIB_DIR=<dist>
#       ile gercekten `--target=android` derlenir (iki ABI, -Wl,--no-undefined).
#       `tulpar` verilmezse (ya da --yalniz-sembol) atlanir.
# Bilgi: arsivlerin .comment'indeki clang surumu basilir (taban 27.0 = clang 18.0.1).
#
# POZITIF KONTROLLER:
#   (1') yapay nesne: taban clang'iyla __hash_memory'ye cagri yapan bir nesne arsive
#        eklenmis kopya (1)'de KIRMIZI olmali — her kosumda, ag gerekmez.
#   (k)  TULPAR_ANDROID_NDK_TABAN_KOTU=<dist dizini> verilirse (CI: v3.49.0 kitinin
#        android/dist'i) o arsivler (1)'de ve (2)'de KIRMIZI olmali.
#
# Kullanim: tests/android_ndk_taban.sh [--yalniz-sembol] [dist_dizini] [tulpar]
# Taban NDK: TULPAR_ANDROID_NDK_TABAN (yol), yoksa <sdk>/ndk/$TULPAR_ANDROID_NDK_SURUM
# (varsayilan 27.0.12077973 — android/build_runtime_android.sh ile ayni).
# Taban NDK ya da arsiv yoksa GORUNUR atlanir; TULPAR_ANDROID_NDK_TABAN_ZORUNLU=1 iken KIRMIZI.
set -u
cd "$(dirname "$0")/.."
YALNIZ_SEMBOL=0
[ "${1:-}" = "--yalniz-sembol" ] && { YALNIZ_SEMBOL=1; shift; }
DIST="${1:-android/dist}"
TULPAR="${2:-./tulpar}"
ZORUNLU="${TULPAR_ANDROID_NDK_TABAN_ZORUNLU:-0}"
SURUM="${TULPAR_ANDROID_NDK_SURUM:-27.0.12077973}"

yol() { printf '%s' "$1"; }
case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) ETIKET=windows-x86_64; EXE=.exe; yol() { cygpath -m "$1"; } ;;
    Darwin*)              ETIKET=darwin-x86_64;  EXE= ;;
    *)                    ETIKET=linux-x86_64;   EXE= ;;
esac

atla() {
    if [ "$ZORUNLU" = 1 ]; then echo "android ndk taban kapisi: KIRMIZI — zorunlu kipte atlanamaz: $1"; exit 1; fi
    echo "android ndk taban kapisi: atlandi — $1"; exit 0
}
kirmizi=0
dus() { echo "  DUSTU  $1"; kirmizi=1; }
gec() { echo "  gecti  $1"; }

NDK="${TULPAR_ANDROID_NDK_TABAN:-}"
if [ -z "$NDK" ]; then
    for k in "${ANDROID_HOME:-/yok}/ndk" "${ANDROID_SDK_ROOT:-/yok}/ndk" "$HOME/Android/Sdk/ndk" "$HOME/Library/Android/sdk/ndk"; do
        [ -f "$k/$SURUM/source.properties" ] && { NDK="$k/$SURUM"; break; }
    done
fi
[ -n "$NDK" ] && [ -d "$NDK" ] || atla "taban NDK $SURUM bulunamadi (TULPAR_ANDROID_NDK_TABAN)"
BIN="$NDK/toolchains/llvm/prebuilt/$ETIKET/bin"
NM="$BIN/llvm-nm$EXE"; RE="$BIN/llvm-readelf$EXE"; AR="$BIN/llvm-ar$EXE"
[ -x "$NM" ] || atla "taban NDK'de llvm-nm yok ($NM)"
NDK_REV=$(sed -n 's/^Pkg.Revision = //p' "$NDK/source.properties")
for abi in arm64-v8a x86_64; do
    [ -f "$DIST/$abi/libtulpar_runtime_android.a" ] || atla "$DIST/$abi/libtulpar_runtime_android.a yok"
done
echo "android ndk taban kapisi (taban NDK $NDK_REV, arsivler: $DIST)"

T=$(mktemp -d "${TMPDIR:-/tmp}/tulpar-ndk-taban-XXXXXX") || exit 1
trap 'rm -rf "$T"' EXIT

ABIS=("arm64-v8a:aarch64-linux-android" "x86_64:x86_64-linux-android")
cxx_runtime() { grep -E 'St6__ndk1|^__cxa_|__cxxabiv1|^__gxx_personality|^_ZT[IVS]N10__cxxabiv1'; }

# taban_tanimli <triple>: taban libc++_static + libc++abi'nin tanimladigi semboller (onbellekli).
taban_tanimli() {
    local f="$T/taban_$1.txt"
    if [ ! -f "$f" ]; then
        local L="$NDK/toolchains/llvm/prebuilt/$ETIKET/sysroot/usr/lib/$1"
        # __cxa_atexit/__cxa_finalize gibi bir kismi bionic libc'den gelir (API 34 stub'i).
        { "$NM" --defined-only -j "$L/libc++_static.a" "$L/libc++abi.a" 2>/dev/null
          "$NM" -D --defined-only -j "$L/34/libc.so" 2>/dev/null | sed 's/@.*//'; } | sed '/:$/d;/^$/d' | LC_ALL=C sort -u > "$f"
    fi
    echo "$f"
}

# sembol_eksik <dist> <abi> <triple>: tabanda karsiligi olmayan libc++ sembollerini yazar.
sembol_eksik() {
    local d="$1" abi="$2" triple="$3" arsivler=() a
    for a in "$d/$abi"/libtulpar_runtime_android.a "$d/$abi"/libtulpar_android_kabuk.a; do
        [ -f "$a" ] && arsivler+=("$a")
    done
    "$NM" -u -j "${arsivler[@]}" 2>/dev/null | sed '/:$/d;/^$/d' | LC_ALL=C sort -u > "$T/u.txt"
    "$NM" --defined-only -j "${arsivler[@]}" 2>/dev/null | sed '/:$/d;/^$/d' | LC_ALL=C sort -u > "$T/d.txt"
    LC_ALL=C comm -23 "$T/u.txt" "$T/d.txt" | cxx_runtime | LC_ALL=C comm -23 - "$(taban_tanimli "$triple")"
}

# --- (1) sembol ------------------------------------------------------------
for e in "${ABIS[@]}"; do
    abi="${e%%:*}"; triple="${e#*:}"
    clang=$("$RE" -p .comment "$DIST/$abi/libtulpar_runtime_android.a" 2>/dev/null \
            | grep -o 'clang version [0-9.]*' | sort -u | tr '\n' ' ')
    eksik=$(sembol_eksik "$DIST" "$abi" "$triple")
    if [ -z "$eksik" ]; then
        gec "(1) $abi: libc++ sembollerinin hepsi taban NDK $NDK_REV'de var (derleyen: ${clang:-?})"
    else
        n=$(printf '%s\n' "$eksik" | wc -l)
        dus "(1) $abi: $n libc++ sembolu taban NDK $NDK_REV'de yok (derleyen: ${clang:-?}): $(printf '%s\n' "$eksik" | head -3 | "$BIN/llvm-cxxfilt$EXE" 2>/dev/null | tr '\n' ' ')"
        echo "        arsivi taban NDK ile yeniden uretin: android/build_runtime_android.sh (TULPAR_ANDROID_NDK_SURUM=$SURUM)"
    fi
done

# --- (1') yapay nesne: denetim __hash_memory'yi GORUYOR mu --------------------
mkdir -p "$T/yapay/arm64-v8a"
cp "$DIST/arm64-v8a/libtulpar_runtime_android.a" "$T/yapay/arm64-v8a/"
printf 'namespace std { inline namespace __ndk1 { unsigned long __hash_memory(const void*, unsigned long) noexcept; } }\nunsigned long tulpar_taban_yapay(const void *p) { return std::__hash_memory(p, 4); }\n' > "$T/yapay.cpp"
if "$BIN/clang++$EXE" --target=aarch64-linux-android34 -c "$(yol "$T/yapay.cpp")" -o "$(yol "$T/yapay.o")" 2>"$T/yapay.err" \
   && "$AR" q "$(yol "$T/yapay/arm64-v8a/libtulpar_runtime_android.a")" "$(yol "$T/yapay.o")"; then
    if sembol_eksik "$T/yapay" arm64-v8a aarch64-linux-android | grep -q __hash_memory; then
        gec "(1') yapay __hash_memory cagrisi eklenmis arsiv (1)'de yakalandi"
    else
        dus "(1') yapay __hash_memory cagrisi (1)'de GORULMEDI — denetim kor"
    fi
else
    dus "(1') yapay nesne derlenemedi: $(head -2 "$T/yapay.err")"
fi

# --- (2) gercek link ----------------------------------------------------------
link_dene() {  # link_dene <dist> <ad>: cikis kodu; cikti $T/<ad>.log
    local src="$T/$2.tpr"
    cp examples/10_try_catch.tpr "$src"
    TULPAR_AOT_NOCACHE=1 TULPAR_ANDROID_NDK="$(yol "$NDK")" TULPAR_ANDROID_LIB_DIR="$(yol "$1")" \
        "$TULPAR" build --target=android "$(yol "$src")" "$(yol "$T/$2")" > "$T/$2.log" 2>&1
}
LINK=1
if [ "$YALNIZ_SEMBOL" = 1 ]; then LINK=0; echo "  (2) atlandi: --yalniz-sembol"
elif ! { [ -x "$TULPAR" ] || [ -x "$TULPAR.exe" ]; }; then
    LINK=0; [ "$ZORUNLU" = 1 ] && dus "(2) $TULPAR yok" || echo "  (2) atlandi: $TULPAR yok"
fi
if [ "$LINK" = 1 ]; then
    if link_dene "$DIST" iyi && [ -f "$T/iyi_apk/lib/arm64-v8a/libtulpargame.so" ] && [ -f "$T/iyi_apk/lib/x86_64/libtulpargame.so" ]; then
        gec "(2) taban NDK $NDK_REV ile iki ABI linklendi (TULPAR_ANDROID_LIB_DIR=$DIST)"
    else
        dus "(2) taban NDK $NDK_REV ile link dustu: $(grep -m3 -E 'undefined symbol|error' "$T/iyi.log" | tr '\n' ' ')"
    fi
fi

# --- (k) bilinen kotu arsiv ---------------------------------------------------
KOTU="${TULPAR_ANDROID_NDK_TABAN_KOTU:-}"
if [ -n "$KOTU" ]; then
    if [ ! -f "$KOTU/arm64-v8a/libtulpar_runtime_android.a" ]; then
        dus "(k) kotu arsiv dizini yok: $KOTU"
    else
        ke=$(sembol_eksik "$KOTU" arm64-v8a aarch64-linux-android)
        [ -n "$ke" ] && gec "(k) bilinen kotu arsiv (1)'de KIRMIZI ($(printf '%s\n' "$ke" | wc -l) eksik sembol)" \
                     || dus "(k) bilinen kotu arsiv (1)'den GECTI — denetim bir sey olcmuyor"
        if [ "$LINK" = 1 ]; then
            if link_dene "$KOTU" kotu; then
                dus "(k) bilinen kotu arsiv taban NDK ile LINKLENDI — (2) bir sey olcmuyor (ya da arama yolu ezmeyi yok sayiyor)"
            elif grep -q 'undefined symbol' "$T/kotu.log"; then
                gec "(k) bilinen kotu arsiv (2)'de linkte dustu: $(grep -m1 -o 'undefined symbol: [^(]*' "$T/kotu.log")"
            else
                dus "(k) kotu arsivin linki BASKA sebeple dustu: $(tail -2 "$T/kotu.log" | tr '\n' ' ')"
            fi
        fi
    fi
fi

if [ "$kirmizi" = 0 ]; then echo "android ndk taban kapisi: gecti"; exit 0; fi
echo "android ndk taban kapisi: KIRMIZI"; exit 1
