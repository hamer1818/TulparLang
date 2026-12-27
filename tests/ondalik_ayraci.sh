#!/usr/bin/env bash
# ONDALIK AYRACI KAPISI (2026-12-26).
#
# Derleyici ve calisma zamani acilista setlocale(LC_ALL, ".UTF8") cagiriyor.
# Windows'ta bu, kullanicinin bolge ayarini alir; Turkce'de ayrac virgul oldugu
# icin strtod "0.35"i 0 okuyordu. Derleme basarili, program yanlis.
#
# Hata yalniz ayraci virgul olan Windows'ta gorunur. TULPAR_VIRGUL_ZORUNLU=1
# ortam virgullu degilse kapiyi dusurur (Windows CI, tr-TR adimi).
# Pozitif kontrol (olculdu 2026-12-26, tr-TR): yayinlanan v3.50.7 bu kapida DUSER.
#
#   tests/ondalik_ayraci.sh [tulpar_yolu]
set -uo pipefail
TUL="${1:-./tulpar}"
[ -x "$TUL" ] || { echo "HATA: '$TUL' calistirilabilir degil" >&2; exit 1; }
TUL="$(cd "$(dirname "$TUL")" && pwd)/$(basename "$TUL")"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

ayrac="."
case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*)
        ayrac="$(powershell -NoProfile -Command '(Get-Culture).NumberFormat.NumberDecimalSeparator' | tr -d '\r\n')" ;;
esac
echo "ondalik ayraci kapisi: sistem ayraci '$ayrac'"
if [ "${TULPAR_VIRGUL_ZORUNLU:-0}" = 1 ] && [ "$ayrac" != "," ]; then
    echo "HATA: virgullu bolge ayari istendi ama ayrac '$ayrac' — hata bu ortamda olculemez" >&2
    exit 1
fi

cat > "$TMP/ondalik.tpr" <<'TPREOF'
float g = 0.35;
func iki_kat(float x): float { return x * 2.0; }
func main() {
    float a = 9.5;
    print(g);
    print(a);
    print(iki_kat(0.25));
    print(1.0e-3);
    print(toFloat("2.75"));
    print("a=" + toString(a));
    print(t"{g}");
    json j = fromJson("{\"x\": 1.25}");
    print(j["x"]);
    print(toJson(j));
}
main();
TPREOF
cat > "$TMP/beklenen" <<'EOF'
0.35
9.5
0.5
0.001
2.75
a=9.5
0.35
1.25
{"x":1.25}
EOF
# Onbellek kapali: hatali bir surumun onbellekteki ikilisi olcumu bozmasin.
if ! (cd "$TMP" && TULPAR_AOT_NOCACHE=1 "$TUL" ondalik.tpr) > "$TMP/ham" 2> "$TMP/hata"; then
    echo "HATA: program derlenemedi ya da calismadi" >&2; cat "$TMP/ham" "$TMP/hata" >&2; exit 1
fi
tr -d '\r' < "$TMP/ham" | grep -v '^\[AOT\]' > "$TMP/cikti"
if diff "$TMP/beklenen" "$TMP/cikti"; then
    echo "ondalik ayraci kapisi: TAMAM"
else
    echo "ondalik ayraci kapisi: DUSTU (< beklenen, > gelen)" >&2; exit 1
fi
