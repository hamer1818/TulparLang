#!/bin/bash
# ============================================================
# Tulpar Android — AAB paketleyici (staging dizini -> imzalı .aab)
#
# Play Store'a YÜKLENEBİLİR Android App Bundle üretir. APK'nın kardeşi
# (package_apk.sh) ama çıktı bundletool ile .aab. Play, AAB'den cihaza özel
# APK'lar üretir (ABI/dpi split) → indirme boyutu küçülür; Play artık yeni
# uygulamalarda AAB zorunlu.
#
# Girdi:  `tulpar build --target=android` staging dizini (<out>_apk/).
# Çıktı:  <out>.aab (bundletool build-bundle + jarsigner ile imzalı).
#
# Kullanım:
#   android/package_aab.sh <out>_apk [<out>.aab]
#
# WSL notu: package_apk.sh ile aynı — aapt2/java Windows tarafında (interop),
# bundletool jar'ı gradle önbelleğinden bulunur, iş Windows temp'inde yürür.
# Windows (Git Bash / MSYS2) kipi de package_apk.sh ile aynı (A8, 2026-12-12).
# ============================================================
set -e

# --- Ana makine kipi (package_apk.sh ile aynı) -----------------------------
KIP=unix
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) KIP=msys ;; esac

STAGE="${1:?kullanim: package_aab.sh <out>_apk [<out>.aab]}"
STAGE="${STAGE%/}"
OUT_AAB="${2:-${STAGE%_apk}.aab}"

if [ ! -f "$STAGE/AndroidManifest.xml" ]; then
    echo "HATA: $STAGE/AndroidManifest.xml yok — once 'tulpar build --target=android' calistirin."
    exit 1
fi

# --- SDK / araç konumları (package_apk.sh ile aynı) ------------------------
SDK="${TULPAR_ANDROID_SDK:-}"
if [ -z "$SDK" ] && [ "$KIP" = msys ]; then
    for c in "${ANDROID_HOME:-}" "${ANDROID_SDK_ROOT:-}" "${LOCALAPPDATA:+$LOCALAPPDATA/Android/Sdk}"; do
        [ -n "$c" ] && [ -d "$(cygpath -u "$c")" ] && SDK="$c" && break
    done
fi
if [ -z "$SDK" ]; then
    for c in "$HOME/Android/Sdk" /mnt/c/Users/*/AppData/Local/Android/Sdk; do
        [ -d "$c" ] && SDK="$c" && break
    done
fi
[ -z "$SDK" ] && { echo "HATA: Android SDK bulunamadi (TULPAR_ANDROID_SDK ayarla)."; exit 1; }
[ "$KIP" = msys ] && SDK="$(cygpath -u "$SDK")"

BT=$(ls -d "$SDK"/build-tools/* 2>/dev/null | sort -V | tail -1)
[ -z "$BT" ] && { echo "HATA: build-tools yok ($SDK/build-tools)."; exit 1; }
ANDROID_JAR=$(ls "$SDK"/platforms/*/android.jar 2>/dev/null | sort -V | tail -1)
[ -z "$ANDROID_JAR" ] && { echo "HATA: android.jar yok ($SDK/platforms/*/)."; exit 1; }

EXE=""
if [ -f "$BT/aapt2.exe" ]; then EXE=".exe"; fi
AAPT2="$BT/aapt2$EXE"

# Java + jarsigner (Linux PATH ya da Android Studio jbr).
JAVA=""; JARSIGNER=""; KEYTOOL=""
if command -v java >/dev/null 2>&1; then
    JAVA=java; JARSIGNER=jarsigner; KEYTOOL=keytool
elif [ "$KIP" = msys ]; then
    for j in "${JAVA_HOME:+$(cygpath -u "$JAVA_HOME")/bin}" \
             "$(cygpath -u "${PROGRAMFILES:-C:/Program Files}")/Android/Android Studio/jbr/bin"; do
        [ -n "$j" ] && [ -f "$j/java.exe" ] && JAVA="$j/java.exe" && JARSIGNER="$j/jarsigner.exe" && KEYTOOL="$j/keytool.exe" && break
    done
else
    for j in "/mnt/c/Program Files/Android/Android Studio/jbr/bin" \
             "/mnt/c/Program Files/Java"/*/bin; do
        [ -f "$j/java.exe" ] && JAVA="$j/java.exe" && JARSIGNER="$j/jarsigner.exe" && KEYTOOL="$j/keytool.exe" && break
    done
fi
[ -z "$JAVA" ] && { echo "HATA: java bulunamadi."; exit 1; }

# Python (package_apk.sh ile aynı seçim).
PY=python3
if [ "$KIP" = msys ]; then
    PY=""
    for c in "${TULPAR_PYTHON:-}" python3 python py; do
        [ -n "$c" ] && "$c" -c 'import zipfile' >/dev/null 2>&1 && PY="$c" && break
    done
    [ -z "$PY" ] && { echo "HATA: python bulunamadi (zip adimlari icin gerekli; TULPAR_PYTHON ile gosterin)."; exit 1; }
fi
pyyol() { if [ "$KIP" = msys ] && [ -n "$1" ]; then cygpath -m "$1"; else echo "$1"; fi; }

# bundletool: Google'in resmi aracı (github.com/google/bundletool/releases).
# Arama sırası:
#   1) TULPAR_BUNDLETOOL_ALL / TULPAR_BUNDLETOOL — jar yolu
#   2) bu betiğin yanı: bundletool-all*.jar (kurulum düzeni: <tulpar>/android/)
#   3) PATH'te `bundletool` komutu (Homebrew / paket yöneticisi sarmalayıcısı)
#   4) gradle önbelleği (kütüphane jar'ı — classpath önbellekten kurulur)
# Jar'ın kendi başına çalışıp çalışmadığı Main-Class'tan anlaşılır: GitHub'daki
# "bundletool-all" çalışır (tek jar, bağımlılıklar gömülü); gradle önbelleğindeki
# kütüphane jar'ında Main-Class yok, eski 1.9.0'da manifest bile eksik.
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
jar_runnable() {
    "$PY" -c '
import sys, zipfile
try:
    with zipfile.ZipFile(sys.argv[1]) as z:
        m = z.read("META-INF/MANIFEST.MF").decode("utf-8", "replace")
    sys.exit(0 if "Main-Class:" in m else 1)
except Exception:
    sys.exit(1)
' "$(pyyol "$1")"
}
BT_MODE=""     # jar | cmd | cp
BUNDLETOOL=""
for cand in "${TULPAR_BUNDLETOOL_ALL:-}" "${TULPAR_BUNDLETOOL:-}" $(ls -1 "$SCRIPT_DIR"/bundletool-all*.jar 2>/dev/null | sort -V | tail -1); do
    [ -n "$cand" ] || continue
    if [ ! -f "$cand" ]; then echo "HATA: bundletool jar yok: $cand"; exit 1; fi
    if jar_runnable "$cand"; then BUNDLETOOL="$cand"; BT_MODE=jar; break; fi
    # Kütüphane jar'ı verildiyse gradle classpath yoluna düş.
    BUNDLETOOL="$cand"; BT_MODE=cp; break
done
if [ -z "$BT_MODE" ] && command -v bundletool >/dev/null 2>&1; then
    BUNDLETOOL="$(command -v bundletool)"; BT_MODE=cmd
fi
if [ -z "$BT_MODE" ]; then
    BUNDLETOOL=$(ls -1 \
        "$HOME"/.gradle/caches/modules-2/files-2.1/com.android.tools.build/bundletool/*/*/bundletool-*.jar \
        /mnt/c/Users/*/.gradle/caches/modules-2/files-2.1/com.android.tools.build/bundletool/*/*/bundletool-*.jar \
        2>/dev/null | sed 's#.*/bundletool-\([0-9.]*\)\.jar#\1 &#' | sort -V | tail -1 | cut -d' ' -f2-)
    [ -n "$BUNDLETOOL" ] && BT_MODE=cp
fi
[ -z "$BT_MODE" ] && { echo "HATA: bundletool bulunamadi. https://github.com/google/bundletool/releases adresinden bundletool-all-<surum>.jar indirip TULPAR_BUNDLETOOL_ALL ile gosterin (ya da $SCRIPT_DIR/ altina koyun)."; exit 1; }

echo "SDK:         $SDK"
echo "build-tools: $BT"
echo "bundletool:  $(basename "$BUNDLETOOL") ($BT_MODE)"
echo "java:        $JAVA"

winpath() {
    if [ "$KIP" = msys ]; then cygpath -m "$1"
    elif [ -n "$EXE" ]; then wslpath -w "$1"
    else echo "$1"; fi
}

if [ -n "$EXE" ] && [ "$KIP" != msys ]; then
    WINTMP=$(cmd.exe /c "echo %LOCALAPPDATA%\\Temp" 2>/dev/null | tr -d '\r')
    WORK="$(wslpath -u "$WINTMP")/tulpar_aab_$$"
else
    WORK=$(mktemp -d)
fi
rm -rf "$WORK"; mkdir -p "$WORK"
trap 'rm -rf "$WORK"' EXIT

# min/target SDK burada aapt2 bayragiyla VERILMEZ: manifestteki <uses-sdk>
# tek kaynak (package_apk.sh ile ayni; eskiden sabit 34 vardi).
# --- 1) aapt2 link --proto-format: bundletool proto APK'sı -----------------
# AAB, protobuf kodlu manifest + resources.pb ister (ikili XML değil). aapt2
# --proto-format bunu üretir; APK yolundan tek fark bu bayrak.
PROTO="$WORK/proto.apk"
RES_FLAT=()
if [ -d "$STAGE/res" ]; then
    echo ""
    echo "[1/5] aapt2 compile (res/) + link --proto-format"
    COMPILED="$WORK/res_flat"; mkdir -p "$COMPILED"
    "$AAPT2" compile --dir "$(winpath "$STAGE/res")" -o "$(winpath "$COMPILED")"
    for fl in "$COMPILED"/*.flat; do
        [ -f "$fl" ] && RES_FLAT+=("$(winpath "$fl")")
    done
else
    echo ""
    echo "[1/5] aapt2 link --proto-format (manifest)"
fi
# Android kutuphaneleri (STAGE/android_lib/; package_apk.sh ile AYNI duzen — or. tulpar-engine
# tools/android_google.py: Credential Manager, Play Oyunlar): res/*.zip -> -R, paketler.txt -> --extra-packages
# (R siniflari BU link'in son kimlikleriyle), classes*.dex -> R dex'iyle birlestirilip base/dex/'e.
# Eskiden yalniz APK yolu biliyordu: AAB'de kutuphane kaynaklari ve dex'i SESSIZCE duserdi (manifest
# hasCode=true + bilesenler kalir, siniflar yok -> cihazda ClassNotFoundException).
LIB="$STAGE/android_lib"
LIB_ARGS=()
if [ -d "$LIB" ]; then
    for z in "$LIB"/res/*.zip; do [ -f "$z" ] && LIB_ARGS+=(-R "$(winpath "$z")"); done
    [ ${#LIB_ARGS[@]} -gt 0 ] && LIB_ARGS+=(--auto-add-overlay)
    if [ -s "$LIB/paketler.txt" ]; then
        mkdir -p "$WORK/gen"
        LIB_ARGS+=(--extra-packages "$(grep -v '^$' "$LIB/paketler.txt" | paste -sd: -)" --java "$(winpath "$WORK/gen")")
    fi
    echo "      android_lib: $(ls "$LIB"/res/*.zip 2>/dev/null | wc -l) kaynak paketi, $(ls "$LIB"/classes*.dex 2>/dev/null | wc -l) dex"
fi
"$AAPT2" link --proto-format -o "$(winpath "$PROTO")" \
    --manifest "$(winpath "$STAGE/AndroidManifest.xml")" \
    -I "$(winpath "$ANDROID_JAR")" \
    ${LIB_ARGS[@]+"${LIB_ARGS[@]}"} \
    ${RES_FLAT[@]+"${RES_FLAT[@]}"}

# Kutuphane R siniflari (son kimlikler) -> dex; kutuphane dex'iyle birlestir (package_apk.sh ile ayni)
DEX_OUT=""
if [ -d "$LIB" ] && ls "$LIB"/classes*.dex >/dev/null 2>&1; then
    JAVAC="$(dirname "$JAVA")/javac"; [ -x "$JAVAC" ] || JAVAC="$(command -v javac || true)"
    [ -n "$JAVAC" ] || { echo "HATA: javac yok (android_lib R siniflari icin JDK gerekir)"; exit 1; }
    D8JAR="$BT/lib/d8.jar"
    [ -f "$D8JAR" ] || { echo "HATA: d8.jar yok: $D8JAR"; exit 1; }
    DEX_IN=()
    for d in "$LIB"/classes*.dex; do DEX_IN+=("$(winpath "$d")"); done
    if [ -d "$WORK/gen" ] && [ -n "$(find "$WORK/gen" -name '*.java' -print -quit)" ]; then
        mkdir -p "$WORK/rcls"
        find "$WORK/gen" -name '*.java' > "$WORK/rliste.txt"
        "$JAVAC" --release 11 -nowarn -d "$WORK/rcls" @"$WORK/rliste.txt" || { echo "HATA: R siniflari derlenemedi"; exit 1; }
        (cd "$WORK/rcls" && find . -name '*.class') > "$WORK/rcls.txt"
        while read -r c; do DEX_IN+=("$(winpath "$WORK/rcls/${c#./}")"); done < "$WORK/rcls.txt"
    fi
    mkdir -p "$WORK/dex"
    "$JAVA" -cp "$(winpath "$D8JAR")" com.android.tools.r8.D8 --release --min-api 26 \
        --lib "$(winpath "$ANDROID_JAR")" --output "$(winpath "$WORK/dex")" "${DEX_IN[@]}" \
        || { echo "HATA: d8 (android_lib dex birlestirme)"; exit 1; }
    DEX_OUT="$WORK/dex"
    echo "      android_lib dex: $(ls "$WORK/dex" | tr '\n' ' ')"
fi

# --- 2) bundletool modül düzeni: base/ ------------------------------------
# proto APK içinden AndroidManifest.xml (proto) + resources.pb + res/ alınır;
# bundletool "base" modülü şu düzeni ister:
#   base/manifest/AndroidManifest.xml, base/resources.pb, base/res/**,
#   base/lib/**, base/assets/**
echo "[2/5] bundletool modul duzeni (base/) hazirlaniyor"
MOD="$WORK/mod"; mkdir -p "$MOD"
"$PY" - "$(pyyol "$PROTO")" "$(pyyol "$MOD")" <<'PY'
import sys, zipfile
proto, mod = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(proto) as z:
    z.extractall(mod)
PY
BASE="$WORK/base"; mkdir -p "$BASE/manifest"
mv "$MOD/AndroidManifest.xml" "$BASE/manifest/AndroidManifest.xml"
[ -f "$MOD/resources.pb" ] && mv "$MOD/resources.pb" "$BASE/resources.pb"
[ -d "$MOD/res" ] && mv "$MOD/res" "$BASE/res"
# native kütüphaneler + (varsa) dex + oyun asset'leri. Düzen:
#   base/lib/<abi>/*.so, base/dex/classes.dex, base/assets/**
# symbols/ (striplenmemiş kopyalar) GİRMEZ — Play'e ayrı yüklenir.
"$PY" - "$(pyyol "$BASE")" "$(pyyol "$STAGE")" "$(pyyol "$DEX_OUT")" <<'PY'
import os, sys, shutil
base, stage = sys.argv[1], sys.argv[2]
dex_out = sys.argv[3] if len(sys.argv) > 3 else ""
libroot = os.path.join(stage, "lib")
n_so = 0
if os.path.isdir(libroot):
    for abi in sorted(os.listdir(libroot)):
        for name in sorted(os.listdir(os.path.join(libroot, abi))):
            if not name.endswith(".so"):
                continue
            d = os.path.join(base, "lib", abi); os.makedirs(d, exist_ok=True)
            shutil.copy2(os.path.join(libroot, abi, name), os.path.join(d, name))
            n_so += 1
            print("  +", "lib/%s/%s" % (abi, name))
if n_so == 0:
    print("HATA: staging'de hic lib/<abi>/*.so yok"); sys.exit(1)
dex = os.path.join(stage, "classes.dex")
if dex_out:  # android_lib: kutuphane + R dex'leri (classes.dex, classes2.dex ...)
    os.makedirs(os.path.join(base, "dex"), exist_ok=True)
    for fn in sorted(os.listdir(dex_out)):
        if fn.endswith(".dex"):
            shutil.copy2(os.path.join(dex_out, fn), os.path.join(base, "dex", fn))
            print("  + dex/%s (%d bytes)" % (fn, os.path.getsize(os.path.join(dex_out, fn))))
elif os.path.isfile(dex):
    os.makedirs(os.path.join(base, "dex"), exist_ok=True)
    shutil.copy2(dex, os.path.join(base, "dex", "classes.dex"))
    print("  + dex/classes.dex")
aroot = os.path.join(stage, "assets")
if os.path.isdir(aroot):
    dst = os.path.join(base, "assets")
    shutil.copytree(aroot, dst, dirs_exist_ok=True)
    n = sum(len(f) for _d, _s, f in os.walk(dst))
    print("  + assets/ (%d dosya)" % n)
PY

# base.zip: base/ içeriğini KÖKTEN zip'le (manifest/, res/, lib/, resources.pb)
echo "[3/5] base.zip"
BASEZIP="$WORK/base.zip"
"$PY" - "$(pyyol "$BASE")" "$(pyyol "$BASEZIP")" <<'PY'
import os, sys, zipfile
base, out = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    for dirpath, _dirs, files in os.walk(base):
        for fn in files:
            full = os.path.join(dirpath, fn)
            arc = os.path.relpath(full, base).replace(os.sep, "/")
            z.write(full, arc)
PY

# --- 4) bundletool build-bundle -------------------------------------------
echo "[4/5] bundletool build-bundle -> .aab"
RAW_AAB="$WORK/raw.aab"
# Gradle önbelleğindeki bundletool jar'ı kütüphane jarıdır (Main-Class + gömülü
# bağımlılık YOK). Fat "bundletool-all" jar'ı yoksa classpath'i önbellekten
# kur: bundletool + transitif bağımlılıkları. CPSEP: Windows java ';', Linux ':'.
# bt <args...>: seçilen bundletool'u çalıştır (jar | cmd | gradle classpath).
bt() {
    case "$BT_MODE" in
        jar) "$JAVA" -jar "$(winpath "$BUNDLETOOL")" "$@" ;;
        cmd) "$BUNDLETOOL" "$@" ;;
        cp)  "$JAVA" -cp "$BT_CP" com.android.tools.build.bundletool.BundleToolMain "$@" ;;
    esac
}
if [ "$BT_MODE" = cp ]; then
    # Fat jar yok → classpath'i gradle önbelleğinden kur. TÜM bağımlılık
    # jar'larını tek dizine kopyalayıp `-cp "dir/*"` joker'i ile ver: komut
    # satırı uzunluk sınırına takılmaz, eksik bir jar kalırsa NoClassDefFound
    # verir (o zaman aşağıdaki listeye ekle). Bundletool jar'ından geriye doğru
    # gradle modules-2 kökü bulunur.
    GRADLE_ROOT="${BUNDLETOOL%%/com.android.tools.build/bundletool/*}"
    CPDIR="$WORK/cp"; mkdir -p "$CPDIR"
    cp "$BUNDLETOOL" "$CPDIR/"
    add_dep() {  # $1 = grup/artifact göreli yolu; en yüksek sürüm jar'ı kopyala
        local j
        j=$(ls -1 "$GRADLE_ROOT/$1"/*/*/*.jar 2>/dev/null | sort -V | tail -1)
        [ -n "$j" ] && cp "$j" "$CPDIR/"
    }
    add_dep com.google.protobuf/protobuf-java
    add_dep com.google.guava/guava
    add_dep com.google.guava/failureaccess
    add_dep net.sf.jopt-simple/jopt-simple
    add_dep com.android.tools.build/aapt2-proto
    add_dep com.google.dagger/dagger
    add_dep javax.inject/javax.inject
    add_dep com.android/zipflinger
    add_dep com.android.tools.build/apksig
    add_dep com.google.errorprone/error_prone_annotations
    add_dep com.google.code.gson/gson
    add_dep org.bouncycastle/bcprov-jdk18on
    add_dep org.bouncycastle/bcpkix-jdk18on
    add_dep org.bitbucket.b_c/jose4j
    add_dep com.google.auto.value/auto-value-annotations
    add_dep com.google.code.findbugs/jsr305
    add_dep org.slf4j/slf4j-api
    BT_CP="$(winpath "$CPDIR")"
    if [ -n "$EXE" ]; then BT_CP="$BT_CP\\*"; else BT_CP="$BT_CP/*"; fi
fi
bt build-bundle --modules="$(winpath "$BASEZIP")" --output="$(winpath "$RAW_AAB")"
# Kendi çıktımızı hemen doğrula: bozuk modül düzeni Play Console'da değil
# burada kırmızı olsun.
bt validate --bundle="$(winpath "$RAW_AAB")" >/dev/null || { echo "HATA: bundletool validate reddetti"; exit 1; }

# --- 5) imzala: jarsigner (AAB, apksigner değil) --------------------------
# Play upload key ile imza: TULPAR_ANDROID_KEYSTORE + _KS_PASS + _KEY_ALIAS
# (+ ops. _KEY_PASS). Verilmezse debug keystore ile imzalanır (yerel doğrulama;
# Play'e yüklemeden önce kendi upload anahtarınla imzala).
if [ -n "${TULPAR_ANDROID_KEYSTORE:-}" ]; then
    KS="$TULPAR_ANDROID_KEYSTORE"
    [ -f "$KS" ] || { echo "HATA: keystore yok: $KS"; exit 1; }
    : "${TULPAR_ANDROID_KS_PASS:?HATA: TULPAR_ANDROID_KS_PASS gerekli}"
    KEY_ALIAS="${TULPAR_ANDROID_KEY_ALIAS:?HATA: TULPAR_ANDROID_KEY_ALIAS gerekli}"
    # Parola KOMUT SATIRINA girmez: jarsigner'a `-storepass:env AD` ile değişkenin
    # ADI verilir, değeri değil. `-storepass "$P"` biçimi parolayı imza boyunca
    # /proc/<pid>/cmdline'da (ps, top, süreç izleyicileri) herkese açık bırakıyordu.
    KP_VAR=TULPAR_ANDROID_KEY_PASS
    [ -n "${TULPAR_ANDROID_KEY_PASS:-}" ] || KP_VAR=TULPAR_ANDROID_KS_PASS
    export TULPAR_ANDROID_KS_PASS "$KP_VAR"
    # WSL interop: Windows .exe'ye ortam değişkeni yalnız WSLENV'de adı varsa geçer.
    case "$JARSIGNER" in *.exe) export WSLENV="${WSLENV:+$WSLENV:}TULPAR_ANDROID_KS_PASS:$KP_VAR" ;; esac
    echo "[5/5] jarsigner (RELEASE: $(basename "$KS"), alias: $KEY_ALIAS)"
    cp "$RAW_AAB" "$OUT_AAB"
    "$JARSIGNER" -keystore "$(winpath "$KS")" \
        -storepass:env TULPAR_ANDROID_KS_PASS -keypass:env "$KP_VAR" \
        -sigalg SHA256withRSA -digestalg SHA-256 \
        "$(winpath "$OUT_AAB")" "$KEY_ALIAS"
else
    KS_DIR="$HOME/.android"; mkdir -p "$KS_DIR"
    KS="$KS_DIR/debug.keystore"
    if [ ! -f "$KS" ]; then
        echo "[5/5] debug.keystore uretiliyor"
        "$KEYTOOL" -genkeypair -v -keystore "$(winpath "$KS")" \
            -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000 \
            -storepass android -keypass android \
            -dname "CN=Android Debug,O=Android,C=US" >/dev/null 2>&1 || true
    fi
    echo "[5/5] jarsigner (debug)"
    echo "UYARI: DEBUG anahtariyla imzalaniyor — Play Console debug imzali paketi REDDEDER."
    echo "       Yukleme anahtari: TULPAR_ANDROID_KEYSTORE + _KS_PASS + _KEY_ALIAS (+ _KEY_PASS)."
    cp "$RAW_AAB" "$OUT_AAB"
    "$JARSIGNER" -keystore "$(winpath "$KS")" \
        -storepass android -keypass android \
        -sigalg SHA256withRSA -digestalg SHA-256 \
        "$(winpath "$OUT_AAB")" androiddebugkey
fi

echo ""
echo "Tamam: $OUT_AAB"
ls -lh "$OUT_AAB"
echo "Cihaz APK'lari:  java -jar bundletool-all.jar build-apks --bundle=$OUT_AAB --output=x.apks --mode=universal"
echo "Not: Play Console'a yuklemeden once kendi upload anahtarinla imzala."
