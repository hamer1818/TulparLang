#!/bin/bash
# ============================================================
# Android runtime — NDK statik arşivini üretir
#
# Çıktılar (android/dist/<abi>/):
#   libtulpar_runtime_android.a — Tulpar runtime'ının bionic derlemesi
#   libtulpar_android_kabuk.a   — NativeActivity kabuğu (runtime/android_kabuk.c
#                                 + NDK native_app_glue); yalnız eklenti
#                                 KULLANMAYAN programlara bağlanır
#
# 2026-11-30'a kadar adı build_tame_android.sh idi ve libtulpar_tame_android.a
# (raylib + native_app_glue + aot_tm_*) da üretiyordu; tame hattı kaldırıldı,
# raylib'in sağladığı NativeActivity kabuğu libtulpar_android_kabuk.a'ya geçti.
#
# ABI'ler: arm64-v8a (gerçek cihazlar) + x86_64 (Android Studio emülatörü).
# Bunlar `tulpar build --target=android oyun.tpr` link adımında kullanılır
# (bkz. src/aot/aot_pipeline.cpp android yolu). Ana CMake build'ine dokunmaz.
#
# NDK: TULPAR_ANDROID_NDK env'i, yoksa SDK içi (~/Android/Sdk/ndk/*,
#      $ANDROID_HOME/ndk/*) ve tek başına indirilen (~/Android/android-ndk-*)
#      kurulumlar aranır — Android Studio ilkini kuruyor.
# wasm/build_runtime_web.sh'nin birebir kardeşi. Notlar:
# - tulpar_async.cpp DERLENIYOR (2026-09-28, K233): bionic'te
#   makecontext/swapcontext yok, ama async artık x86_64/AArch64'te el yazımı
#   bağlam geçişi kullanıyor (runtime/tulpar_async.cpp, TULPAR_ASYNC_ASM) —
#   iki Android ABI'sinin ikisi de o yolda. Eskiden burada async'i abort
#   eden android_stubs.cpp vardı; kaldırıldı.
# - Android 15+ 16KB sayfa imajları için .so linkinde
#   -Wl,-z,max-page-size=16384 gerekir — o bayrak Faz 2'nin link
#   satırında (buradaki arşivler etkilenmez).
# ============================================================
set -e
cd "$(dirname "$0")"

API=34

# NDK ARAMASI birkaç yere birden bakıyor. Eskiden yalnız
# `~/Android/android-ndk-*` (tek başına indirilen NDK) aranıyordu; Android
# Studio ise NDK'yı SDK'nın içine, `<sdk>/ndk/<sürüm>` altına koyuyor. Sonuç:
# makinede çalışır bir NDK dururken betik "bulunamadı" diyordu ve arşivler
# tazelenmeden kalıyordu (ölçüldü — bu makinede tam olarak bu oldu).
NDK="${TULPAR_ANDROID_NDK:-}"
if [ -z "$NDK" ]; then
    # `sort -V` sürüm sırası: düz `sort` 9.x'i 30.x'in üstüne koyardı.
    NDK=$(ls -d "${ANDROID_HOME:-/nonexistent}"/ndk/*                        "${ANDROID_SDK_ROOT:-/nonexistent}"/ndk/*                        "$HOME"/Android/Sdk/ndk/*                        "$HOME"/Library/Android/sdk/ndk/*                        "$HOME"/Android/android-ndk-* 2>/dev/null | sort -V | tail -1)
fi

# Ana bilgisayar etiketi: NDK araç zinciri klasörü platforma göre adlanıyor.
HOSTTAG="linux-x86_64"
case "$(uname -s)" in
    Darwin*) HOSTTAG="darwin-x86_64" ;;
esac

TC="$NDK/toolchains/llvm/prebuilt/$HOSTTAG/bin"
if [ ! -x "$TC/llvm-ar" ]; then
    echo "HATA: NDK bulunamadı."
    echo "  arandi: \$TULPAR_ANDROID_NDK, \$ANDROID_HOME/ndk/*,"
    echo "          \$ANDROID_SDK_ROOT/ndk/*, ~/Android/Sdk/ndk/*,"
    echo "          ~/Library/Android/sdk/ndk/*, ~/Android/android-ndk-*"
    [ -n "$NDK" ] && echo "  bulunan ama kullanilamayan: $NDK ($HOSTTAG yok)"
    echo "  Android Studio kuruluysa: SDK Manager > SDK Tools > NDK"
    exit 1
fi
echo "NDK: $NDK (API $API)"

ROOT=".."
GLUE="$NDK/sources/android/native_app_glue"

build_abi() {
    local abi="$1" triple="$2"
    local CC="$TC/${triple}${API}-clang"
    local CXX="$TC/${triple}${API}-clang++"
    local AR="$TC/llvm-ar"
    local OUT="dist/$abi"
    local OBJ="$OUT/obj"
    # YALNIZ KENDI CIKTILARINI SIL. Eskiden `rm -rf "$OUT"` vardi ve bu, ayni
    # dizinde yasayan BASKA uretilerin arsivlerini de her kosumda yok ediyordu.
    # Olculdu 2026-09-16: bu betik kosturuldu, o gun dizini paylasan motorun 11
    # arsivi silindi ve motoru kullanan her android derlemesi link'te olur hale
    # geldi; masaustunde hicbir sey kizarmazdi. Motor 2026-09-20'de ayri depoya
    # tasindi, yani dizin su an paylasimli degil — ama hedefli silme yine de
    # dogru olan: bir sonraki paylasimda ayni tuzaga dusmeyelim.
    rm -rf "$OBJ"
    # libtulpar_tame_android.a: eski (tame'li) surumlerden kalmis olabilir.
    rm -f "$OUT/libtulpar_runtime_android.a" "$OUT/libtulpar_android_kabuk.a" \
          "$OUT/libtulpar_tame_android.a"
    mkdir -p "$OBJ/kabuk"

    local CXXFLAGS="-O2 -std=c++17 -fPIC -I$ROOT/src -I$ROOT/runtime -DTULPAR_RUNTIME_ONLY -DPLATFORM_LINUX -Wno-deprecated-declarations"
    local CFLAGS="-O2 -fPIC -I$ROOT/src -DTULPAR_RUNTIME_ONLY"

    echo ""
    echo "=== ABI: $abi ($triple) ==="
    echo "[1/3] Tulpar runtime (android) derleniyor..."
    local RUNTIME_CPP=(
        "$ROOT/src/common/localization.cpp"
        "$ROOT/src/common/diagnostics.cpp"
        "$ROOT/src/common/http_fetch.cpp"
        "$ROOT/src/vm/runtime_bindings.cpp"
        "$ROOT/src/vm/runtime_net.cpp"
        "$ROOT/src/vm/runtime_db.cpp"
        "$ROOT/src/vm/runtime_server.cpp"
        "$ROOT/src/vm/vm.cpp"
        "$ROOT/src/vm/bytecode.cpp"
        "$ROOT/runtime/tulpar_arc.cpp"
        "$ROOT/runtime/tulpar_native.cpp"
        "$ROOT/runtime/tulpar_gzip.cpp"
        "$ROOT/src/lexer/lexer.cpp"
        "$ROOT/src/parser/parser.cpp"
        "$ROOT/src/parser/import_alias.cpp"
        "$ROOT/src/pkg/sha256.cpp"
        "$ROOT/runtime/tulpar_async.cpp"
    )
    for f in "${RUNTIME_CPP[@]}"; do
        local o="$OBJ/$(basename "${f%.*}").o"
        echo "  CXX $(basename "$f")"
        "$CXX" $CXXFLAGS -c "$f" -o "$o"
    done
    echo "  CC  cJSON.c"
    "$CC" $CFLAGS -c "$ROOT/runtime/cJSON.c" -o "$OBJ/cJSON.o"
    echo "  CC  sqlite3.c"
    "$CC" -O2 -fPIC -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_THREADSAFE=1 \
        -Wno-unused-but-set-variable \
        -c "$ROOT/lib/sqlite3/sqlite3.c" -o "$OBJ/sqlite3.o"

    "$AR" rcs "$OUT/libtulpar_runtime_android.a" "$OBJ"/*.o
    echo "  -> $OUT/libtulpar_runtime_android.a"

    # NativeActivity kabugu: eklenti KULLANMAYAN programlarin android_main'i
    # (runtime/android_kabuk.c + NDK native_app_glue). Ayri arsiv, cunku kendi
    # kabugunu getiren bir eklenti (tulpar-engine) kullanildiginda surucu bunu
    # baglamaz — iki android_main olmasin (aot_pipeline.cpp, android yolu).
    # Nesneler obj/kabuk/ altinda: yukaridaki "$OBJ"/*.o yalniz ust duzeyi alir.
    echo "[2/3] NativeActivity kabugu derleniyor..."
    echo "  CC  android_native_app_glue.c"
    "$CC" -O2 -fPIC -I"$GLUE" -c "$GLUE/android_native_app_glue.c" -o "$OBJ/kabuk/android_native_app_glue.o"
    echo "  CC  android_kabuk.c"
    "$CC" -O2 -fPIC -I"$GLUE" -c "$ROOT/runtime/android_kabuk.c" -o "$OBJ/kabuk/android_kabuk.o"
    "$AR" rcs "$OUT/libtulpar_android_kabuk.a" "$OBJ"/kabuk/*.o
    echo "  -> $OUT/libtulpar_android_kabuk.a"
}

build_abi "arm64-v8a" "aarch64-linux-android"
build_abi "x86_64"    "x86_64-linux-android"

echo ""
echo "[3/3] Özet"
ls -lh dist/*/*.a
echo ""
echo "Tamam. 'tulpar build --target=android prog.tpr' bu arşivleri android/dist/<abi>/ altında arar."
