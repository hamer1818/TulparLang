#!/bin/bash
# ANDROID HEDEFI — HOST KAPISI (A8, 2026-12-12).
#
# Iddia: `tulpar build --target=android` HANGI host'ta kosarsa kossun (Linux, macOS,
# Windows/MSYS2) ayni hedefi uretir:
#   (a) iki ABI'nin libtulpargame.so'su olusur ve dogru makine icindir (ELF e_machine:
#       AArch64 = 0xb7, x86-64 = 0x3e);
#   (b) kod uretimi HEDEFIN ABI'sini kullanir, host'unkini degil: IR'de Win64 izleri yok
#       (VMValue donusu gizli ilk `ptr` parametresi [sret] degil `{ i64, i64 }`, try/catch `_setjmpex` degil 1
#       argumanli `setjmp`, modul triple'i windows/mingw degil). Eskiden bu kararlar
#       `#if PLATFORM_WINDOWS` ile HOST'a gore veriliyordu (llvm_backend.cpp
#       codegen_hedef_windows). try/catch'li programda link `_setjmpex` tanimsiz diye
#       DUSER; try'siz programda ise sret uyusmazligi linkten GECER ve uygulama cihazda
#       bozulur — (a) tek basina bunu goremez. (Olculdu 2026-12-12, Linux'ta sabotajla:
#       codegen_hedef_windows hep 1 -> (a) ve (b) kirmizi.)
#   (c) NDK arac zinciri klasoru host'un adiyla aranir (linux-x86_64 / darwin-x86_64 /
#       windows-x86_64; aot_pipeline.cpp ndk_host_tag).
#
# POZITIF KONTROLLER (kapi bir sey olcuyor mu?):
#   (b') Windows host'ta AYNI programin YEREL (Windows) derlemesinin IR'i ptr donus ve
#        _setjmpex TASIMALI — tasimiyorsa (b)'nin grep'i kordur. Linux/macOS'ta yerel
#        derleme zaten SysV, kontrol orada anlamsiz (yazilir, atlanir).
#   (c') Sahte NDK: gercek arac zinciri YANLIS host adiyla bagli -> derleme "NDK gerekir"
#        demeli (surucu yanlis adi kullansaydi GECERDI); ayni sahte yapi DOGRU adla -> gecmeli
#        (yani dusus yalniz addan).
#
# NDK ya da android/dist yoksa GORUNUR atlanir; TULPAR_ANDROID_HOST_ZORUNLU=1 iken atlama
# KIRMIZI (CI'in Windows isi arsivleri indirip bu kipte cagirir, build.yml).
set -u
cd "$(dirname "$0")/.."
TULPAR="${1:-./tulpar}"
ZORUNLU="${TULPAR_ANDROID_HOST_ZORUNLU:-0}"
[ -x "$TULPAR" ] || [ -x "$TULPAR.exe" ] || { echo "android host kapisi: $TULPAR yok"; exit 1; }

WIN=0; yol() { printf '%s' "$1"; }
case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) WIN=1; ETIKET=windows-x86_64; YANLIS=linux-x86_64
                          yol() { cygpath -m "$1"; } ;;
    Darwin*)              ETIKET=darwin-x86_64;  YANLIS=linux-x86_64 ;;
    *)                    ETIKET=linux-x86_64;   YANLIS=windows-x86_64 ;;
esac

atla() {
    if [ "$ZORUNLU" = 1 ]; then echo "android host kapisi: KIRMIZI — zorunlu kipte atlanamaz: $1"; exit 1; fi
    echo "android host kapisi: atlandi — $1"; exit 0
}
kirmizi=0
dus() { echo "  DUSTU  $1"; kirmizi=1; }
gec() { echo "  gecti  $1"; }

T=$(mktemp -d "$PWD/.tulpar-android-host-XXXXXX") || exit 1
# Windows'ta (c')'nin baglari NTFS junction: once BAGLAR kaldirilir (`rmdir` hedefe
# dokunmaz), sonra dizin — rm -rf'in bir junction'in ICINE inip gercek NDK'yi
# silmesine hic firsat verilmez.
temizle() {
    if [ "$WIN" = 1 ]; then
        for j in "$T"/ndk_*/toolchains/llvm/prebuilt/*; do
            [ -e "$j" ] && MSYS2_ARG_CONV_EXCL='*' cmd /c rmdir "$(cygpath -w "$j")" >/dev/null 2>&1
        done
    fi
    rm -rf "$T"
}
trap temizle EXIT
cp examples/10_try_catch.tpr "$T/tc.tpr"   # try/catch: setjmp yolu + VMValue donen cagrilar

derle() {  # derle <cikti tabani> [env...]: android derlemesi, cikti $T/<taban>.out
    local taban="$1"; shift
    env "$@" TULPAR_AOT_EMIT_LL=1 TULPAR_AOT_NOCACHE=1 DISPLAY= \
        "$TULPAR" build --target=android "$(yol "$T/tc.tpr")" "$(yol "$T/$taban")" >"$T/$taban.out" 2>&1
}

# Arsiv eksikligi DOSYADAN anlasilir, mesajdan degil: surucu HER Android link hatasinda
# "android/dist arsivleri gerekir" ipucunu basar — mesaja bakan bir atlama, gercek bir link
# kirigini da (or. Win64 `_setjmpex` cagrisi) "arsiv yok" diye yutardi (olculdu: sabotajli
# ikili boyle "atlandi" demisti).
for abi in arm64-v8a x86_64; do
    for a in libtulpar_runtime_android.a libtulpar_android_kabuk.a; do
        [ -s "android/dist/$abi/$a" ] || atla "android/dist/$abi/$a yok (android/build_runtime_android.sh)"
    done
done
derle tc; rc=$?
grep -qE "NDK gerekir|needs the NDK" "$T/tc.out" && atla "NDK yok"
echo "android host kapisi ($(uname -s), NDK araclari: prebuilt/$ETIKET)"

# (a) iki ABI, dogru makine
if [ "$rc" != 0 ]; then
    dus "(a) derleme cikis $rc: $(tail -5 "$T/tc.out")"
else
    for cift in arm64-v8a:b7 x86_64:3e; do
        abi="${cift%%:*}"; beklenen="${cift##*:}"
        so="$T/tc_apk/lib/$abi/libtulpargame.so"
        sihir=$(od -An -tx1 -N4 "$so" 2>/dev/null | tr -d ' \n')
        makine=$(od -An -tx1 -j18 -N1 "$so" 2>/dev/null | tr -d ' \n')
        if [ "$sihir" = 7f454c46 ] && [ "$makine" = "$beklenen" ]; then
            gec "(a) $abi: ELF, e_machine 0x$makine"
        else
            dus "(a) $abi: sihir '$sihir' makine '$makine' (beklenen 7f454c46 / $beklenen)"
        fi
    done    # Paket kimligi cikti adindan (dev.tulparlang.<taban ad>): Windows'ta yol ayraci
    # yanlis okunursa butun yol kimlige girerdi.
    grep -q 'package="dev.tulparlang.tc"' "$T/tc_apk/AndroidManifest.xml" 2>/dev/null \
        && gec "(a) manifest paket kimligi dev.tulparlang.tc" \
        || dus "(a) manifest paketi: $(grep -o 'package="[^"]*"' "$T/tc_apk/AndroidManifest.xml" 2>/dev/null)"
fi

# (b) hedef ABI'si
# Win64 izleri. VMValue donusu Win64'te `sret` OZNITELIGI TASIMAZ (llvm_values.cpp: duz ilk
# `ptr` parametresi + call-site byval): isaret `declare void @aot_get_exception(ptr`. Ilk surum
# ' sret' ariyordu ve Windows yerel IR'inde HIC bulmadi — (b') kontrolu bunu yakaladi (CI kosum
# 48984635034, 2026-12-12).
WIN64_DONUS='declare void @aot_get_exception\(ptr'
win64_izleri() {  # win64_izleri <.ll>: Win64 izlerini satir satir yaz
    grep -nE "$WIN64_DONUS|@_setjmpex|^target triple = \".*(windows|mingw|msvc)" "$1" | head -3
}
LL="$T/tc.ll"
if [ ! -s "$LL" ]; then
    dus "(b) IR dokumu yok ($LL) — TULPAR_AOT_EMIT_LL android yolunda calismadi"
else
    iz=$(win64_izleri "$LL")
    if [ -n "$iz" ]; then dus "(b) Android IR'inde Win64 izi: $iz"
    elif ! grep -q 'declare i32 @setjmp(ptr)' "$LL"; then dus "(b) 1 argumanli setjmp bildirimi yok"
    elif ! grep -q 'declare { i64, i64 } @aot_get_exception()' "$LL"; then dus "(b) aot_get_exception SysV ({ i64, i64 }) donmuyor"
    else gec "(b) IR hedefin ABI'sinde: { i64, i64 } donus, setjmp(ptr), triple $(sed -n 's/^target triple = //p' "$LL")"
    fi
fi
# (b') denetimin korlugu: Windows yerel derlemesi Win64 izlerini TASIMALI.
if [ "$WIN" = 1 ]; then
    TULPAR_AOT_EMIT_LL=1 TULPAR_AOT_NOCACHE=1 TULPAR_AOT_BOLUM=1 \
        "$TULPAR" build "$(yol "$T/tc.tpr")" "$(yol "$T/yerel")" >"$T/yerel.out" 2>&1
    d1=$(grep -cE "$WIN64_DONUS" "$T/yerel.ll" 2>/dev/null); d2=$(grep -c '@_setjmpex' "$T/yerel.ll" 2>/dev/null)
    if [ "${d1:-0}" -gt 0 ] && [ "${d2:-0}" -gt 0 ]; then
        gec "(b') ayni denetim Windows yerel IR'inde Win64 izlerini buluyor (ptr donus $d1, _setjmpex $d2 satir)"
    else
        dus "(b') Windows yerel IR'inde Win64 izi eksik (ptr donus ${d1:-0}, _setjmpex ${d2:-0}) — (b) kor: $(grep -m2 -E 'aot_get_exception|setjmp' "$T/yerel.ll" 2>/dev/null)"
    fi
else
    echo "  (b') atlandi: bu host'un yerel ABI'si zaten SysV (kontrol yalniz Windows'ta anlamli)"
fi

# (c) / (c') NDK arac zinciri adi. Surucunun buldugu NDK'yi ayni sirayla bul.
NDK="${TULPAR_ANDROID_NDK:-}"
if [ -z "$NDK" ]; then
    # find_android_ndk ile ayni sira (LOCALAPPDATA yalniz Windows'ta, en sonda).
    for d in "${ANDROID_HOME:-}" "${ANDROID_SDK_ROOT:-}" "$HOME/Android/Sdk" "$HOME/Library/Android/sdk" \
             "$( [ "$WIN" = 1 ] && [ -n "${LOCALAPPDATA:-}" ] && echo "$LOCALAPPDATA/Android/Sdk")"; do
        [ -n "$d" ] || continue
        [ "$WIN" = 1 ] && d=$(cygpath -u "$d")
        NDK=$(ls -d "$d"/ndk/* 2>/dev/null | sort -V | tail -1)
        [ -n "$NDK" ] && break
    done
fi
[ "$WIN" = 1 ] && [ -n "$NDK" ] && NDK=$(cygpath -u "$NDK")
GERCEK="$NDK/toolchains/llvm/prebuilt/$ETIKET"
if [ ! -d "$GERCEK" ]; then
    [ "$ZORUNLU" = 1 ] && dus "(c) NDK arac zinciri bulunamadi ($GERCEK)" || echo "  (c) atlandi: NDK yolu bulunamadi ($GERCEK)"
else
    bagla() {  # bagla <sahte kok> <ad>: gercek arac zincirini <ad> adiyla bagla
        mkdir -p "$1/toolchains/llvm/prebuilt"
        if [ "$WIN" = 1 ]; then
            # MSYS2_ARG_CONV_EXCL: yoksa MSYS `/J`yi `J:\` yoluna cevirir ve mklink
            # "Parameter format not correct" der — junction olusmaz, (c') BOSUNA gecer (CI
            # kosum 48984635034'te oldu; (c) yakaladi).
            MSYS2_ARG_CONV_EXCL='*' cmd /c mklink /J "$(cygpath -w "$1/toolchains/llvm/prebuilt/$2")" "$(cygpath -w "$GERCEK")" >/dev/null \
                || dus "(c) junction olusmadi: $1/toolchains/llvm/prebuilt/$2"
        else
            ln -s "$GERCEK" "$1/toolchains/llvm/prebuilt/$2"
        fi
    }
    bagla "$T/ndk_yanlis" "$YANLIS"
    bagla "$T/ndk_dogru" "$ETIKET"
    # Diger arama yerleri kapatilir: yoksa surucu sahte NDK'yi reddedip gercegine duserdi.
    BOS="$T/bos"; mkdir -p "$BOS"
    kapali=(-u ANDROID_HOME -u ANDROID_SDK_ROOT HOME="$(yol "$BOS")" LOCALAPPDATA="$(yol "$BOS")")
    derle yanlis "${kapali[@]}" TULPAR_ANDROID_NDK="$(yol "$T/ndk_yanlis")"; r1=$?
    derle dogru  "${kapali[@]}" TULPAR_ANDROID_NDK="$(yol "$T/ndk_dogru")";  r2=$?
    if [ "$r1" != 0 ] && grep -qE "NDK gerekir|needs the NDK" "$T/yanlis.out"; then
        gec "(c') arac zinciri '$YANLIS' adiyla bagliyken NDK reddedildi"
    else
        dus "(c') '$YANLIS' adli arac zinciri KABUL edildi (cikis $r1): $(tail -3 "$T/yanlis.out")"
    fi
    if [ "$r2" = 0 ] && [ -f "$T/dogru_apk/lib/arm64-v8a/libtulpargame.so" ]; then
        gec "(c) ayni sahte NDK '$ETIKET' adiyla derledi (dusus yalniz addan)"
    else
        dus "(c) '$ETIKET' adli sahte NDK derlemedi (cikis $r2): $(tail -3 "$T/dogru.out")"
    fi
fi

[ "$kirmizi" = 0 ] && echo "android host kapisi: gecti" || { echo "android host kapisi: KIRMIZI"; exit 1; }
