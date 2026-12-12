#!/usr/bin/env bash
# TABAN NDK — CI'da Android runtime arsivlerini ureten NDK'yi SABITLER (2026-12-12).
#
# NIYE: arsivler (kullanicinin Android kiti) `${ANDROID_NDK_LATEST_HOME}` ile, yani
# kosucunun EN YENI NDK'siyla derleniyordu. v3.48.1 / v3.49.0 kitleri NDK 30.0
# (clang 21) ile cikti ve NDK 30'un libc++'inda olup 27/28/29'da olmayan
# std::__ndk1::__hash_memory'yi istiyordu: NDK 27/29 kurulu Windows PC'de link dustu.
# Eski NDK ile uretilen arsiv yeni NDK'nin libc++'ina linklenir, tersi linklenmez —
# o yuzden kit kullanici TABANI olan NDK ile uretilir (tulpar-engine kiti de 27.0'la,
# onun release.yml "NDK (sabit surum)" adimi bu betigin ornegi).
#
#   tools/ci_ndk_taban.sh  -> stdout son satir: NDK yolu; GITHUB_ENV varsa
#                             TULPAR_ANDROID_NDK=<yol> yazar. Surum: TULPAR_ANDROID_NDK_SURUM
#                             (varsayilan 27.0.12077973 — android/build_runtime_android.sh ile ayni).
set -euo pipefail
SURUM="${TULPAR_ANDROID_NDK_SURUM:-27.0.12077973}"
SDK="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}"
[ -n "$SDK" ] && [ -d "$SDK" ] || { echo "::error::Android SDK yok (ANDROID_HOME)" >&2; exit 1; }
NDK="$SDK/ndk/$SURUM"
if [ ! -f "$NDK/source.properties" ]; then
  # `yes | sdkmanager` pipefail DISINDA: sdkmanager bitince yes SIGPIPE alir (141), ariza
  # degil — yalniz sdkmanager'in kodu sayilir. Cikti gunluge; hata olursa son satirlar
  # basilir. Indirme yarida kesilebildigi icin bir kez daha denenir (motorda olculdu).
  SDKM=""
  for c in "$SDK/cmdline-tools/latest/bin/sdkmanager" "$SDK"/cmdline-tools/*/bin/sdkmanager; do
    [ -x "$c" ] && { SDKM="$c"; break; }
  done
  [ -n "$SDKM" ] || { echo "::error::sdkmanager yok ($SDK/cmdline-tools)" >&2; exit 1; }
  GUNLUK="${RUNNER_TEMP:-/tmp}"
  for deneme in 1 2; do
    set +o pipefail
    if yes 2>/dev/null | "$SDKM" --install "ndk;$SURUM" > "$GUNLUK/ndk_kur_$deneme.log" 2>&1; then
      kur_rc=0
    else
      kur_rc=$?
    fi
    set -o pipefail
    [ "$kur_rc" = 0 ] && [ -f "$NDK/source.properties" ] && break
    echo "::warning::sdkmanager deneme $deneme: cikis $kur_rc" >&2
    tail -40 "$GUNLUK/ndk_kur_$deneme.log" >&2
  done
fi
# Kurulan NDK GERCEKTEN istenen surum mu (dizin adi degil, NDK'nin kendi beyani).
grep -qx "Pkg.Revision = $SURUM" "$NDK/source.properties" \
  || { echo "::error::NDK $SURUM kurulamadi: $(cat "$NDK/source.properties" 2>/dev/null)" >&2; exit 1; }
test -x "$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-ar" \
  || { echo "::error::NDK $SURUM arac zinciri eksik" >&2; exit 1; }
[ -n "${GITHUB_ENV:-}" ] && echo "TULPAR_ANDROID_NDK=$NDK" >> "$GITHUB_ENV"
[ -n "${GITHUB_STEP_SUMMARY:-}" ] && echo "Android runtime NDK: $SURUM (taban)" >> "$GITHUB_STEP_SUMMARY"
echo "$NDK"
