#!/usr/bin/env bash
# Dongu geri almasi (2026-12-27): paket zehir kipinde de gecer (birakilan
# bellegi okuyan deger bozuk gorunur) ve geri alma KAPALIYKEN bellek testi
# duser — yani o test gercekten bu ozelligi olcuyor.
set -u
T="${1:-./tulpar}"
P=tests/dongu_geri.test.tpr
TULPAR_ARENA_ZEHIR=1 "$T" "$P" > /dev/null 2>&1 || { echo "HATA: zehir kipinde dustu"; exit 1; }
if cikti=$(TULPAR_NO_DONGU_GERI=1 "$T" "$P" 2>&1); then
  echo "HATA: geri alma kapaliyken bellek testi yine gecti"; exit 1
fi
[ "$(printf '%s\n' "$cikti" | grep -c '^  FAIL')" = 2 ] || { echo "HATA: kapaliyken yalniz iki bellek testi dusmeliydi"; exit 1; }
if cikti=$(TULPAR_NO_METIN_TAMPON=1 "$T" "$P" 2>&1); then
  echo "HATA: metin tamponu kapaliyken bellek testi yine gecti"; exit 1
fi
[ "$(printf '%s\n' "$cikti" | grep -c '^  FAIL')" = 1 ] || { echo "HATA: tampon kapaliyken yalniz metin bellek testi dusmeliydi"; exit 1; }
echo "dongu geri almasi: zehir temiz, kapali kipte bellek testleri kirmizi"
