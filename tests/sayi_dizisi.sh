#!/usr/bin/env bash
# SAYI DIZILERI KUTUSUZ BASLAR (2026-12-26) — depo + anlam + pozitif kontrol.
#
# `[]` + push, `[5, 3]`, range() ve fromJson sonucu sayi dizileri eleman basina
# 4 (int32) / 8 (int64, double) bayt tutar; eskiden 16 (kutulu VMValue).
#
# Kapi:
#   1. DEPO: persist() bir dizinin deposunu oldugu gibi kopyalar, yani
#      mem_stats()["persist_bytes"] artisi eleman basina bayti verir. Her
#      kurulus bicimi beklenen boyda; `split` benzeri karisik dizi 16'da.
#   2. POZITIF KONTROL: TULPAR_NO_SAYI_DIZI=1 (calisma zamani) hepsini 16'ya
#      dondurur — olcum gercekten depoyu goruyor.
#   3. YAPI: sayi `push`i satir ici (@tulpar.push_int / push_flt) ve sabit
#      literal salt okunur tablodan; TULPAR_NO_PUSH_SATIRICI=1 ile satir ici yok.
#   4. ANLAM: tests/sayi_dizisi.test.tpr dort kipte de (kutusuz/kutulu x satir
#      ici/cagri) geciyor ve cikti ayni.
#
#   tests/sayi_dizisi.sh [tulpar_yolu]
set -uo pipefail
TUL="${1:-./tulpar}"
[ -x "$TUL" ] || { echo "HATA: '$TUL' calistirilabilir degil" >&2; exit 1; }
TUL="$(cd "$(dirname "$TUL")" && pwd)/$(basename "$TUL")"
ROOT="$(pwd)"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
fail=0
n_gecti=0
gecti() { n_gecti=$((n_gecti + 1)); printf "  \033[0;32mgecti\033[0m  %s\n" "$1"; }
dustu() { printf "  \033[0;31mDUSTU\033[0m  %s\n" "$1"; fail=1; }

cat > "$TMP/d.tpr" <<'EOF'
func boy(str ad, json a) {
    int b0 = mem_stats()["persist_bytes"];
    json k = persist(a);
    int b = mem_stats()["persist_bytes"] - b0;
    print(ad + "=" + toString(b / len(k)));
}
int n = 5000;
json i32 = [];
for (int i = 0; i < n; i++) { push(i32, i); }
boy("push32", i32);
json i64 = [];
for (int i = 0; i < n; i++) { push(i64, i * 1000000); }
boy("push64", i64);
json f = [];
for (int i = 0; i < n; i++) { push(f, toFloat(i)); }
boy("pushf", f);
boy("range", range(n));
boy("json", fromJson(toJson(i32)));
json d = [];
for (int i = 0; i < n; i++) { push(d, i); }
push(d, true);
boy("karisik", d);
json s = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40];
boy("sabit", s);
int k = 3;
json h = [k, k, k, k, k, k, k, k, k, k, k, k, k, k, k, k, k, k, k, k, k, k, k, k, k, k, k, k, k, k, k, k];
boy("hesap", h);
json z = [0.5, 1.5, 2.5, 3.5, 4.5, 5.5, 6.5, 7.5, 8.5, 9.5, 10.5, 11.5, 12.5, 13.5, 14.5, 15.5, 16.5, 17.5, 18.5, 19.5, 20.5, 21.5, 22.5, 23.5, 24.5, 25.5, 26.5, 27.5, 28.5, 29.5, 30.5, 31.5, 32.5, 33.5, 34.5, 35.5, 36.5, 37.5, 38.5, 39.5, 40.5, 41.5];
boy("sabitf", z);
EOF

derle() { # cikti kaynak [ortam...]
  local out="$1" src="$2"; shift 2
  (cd "$TMP" && env TULPAR_AOT_NOCACHE=1 "$@" "$TUL" build "$src" "$out" > "$out.log" 2>&1) &&
    [ -e "$TMP/$out" ]
}
cp "$ROOT/tests/sayi_dizisi.test.tpr" "$TMP/a.tpr"
derle d d.tpr TULPAR_AOT_EMIT_LL_PRE=1 & derle a1 a.tpr &
derle d0 d.tpr TULPAR_AOT_EMIT_LL_PRE=1 TULPAR_NO_PUSH_SATIRICI=1 &
derle a0 a.tpr TULPAR_NO_PUSH_SATIRICI=1 &
wait

# 1-2. depo. Baslik payi (dizi nesnesi, <= 48 bayt) kisa literallerde bolume
# girer: 40 x 4 + 40 = 200 -> 5; 32 x 4 + 40 -> 5; 42 x 8 + 40 -> 8.
oku() { (cd "$TMP" && env "${@:2}" "./$1" 2>&1 | tr -d '\r' | tr '\n' ' '); }
bek="push32=4 push64=8 pushf=8 range=4 json=4 karisik=16 sabit=5 hesap=5 sabitf=8 "
g=$(oku d)
[ "$g" = "$bek" ] && gecti "depo: int32 4, int64/double 8, karisik 16 bayt/eleman" ||
  { dustu "depo beklenen boyda degil"; echo "    beklenen: $bek"; echo "    gorulen : $g"; }
g=$(oku d TULPAR_NO_SAYI_DIZI=1)
bek="push32=16 push64=16 pushf=16 range=16 json=16 karisik=16 sabit=17 hesap=17 sabitf=16 "
[ "$g" = "$bek" ] && gecti "pozitif kontrol: TULPAR_NO_SAYI_DIZI=1 ile hepsi 16 bayt" ||
  { dustu "kapatma anahtari depoyu degistirmiyor"; echo "    beklenen: $bek"; echo "    gorulen : $g"; }

# 3. yapi
var() { grep -q "$2" "$TMP/$1.pre.ll" 2>/dev/null; }
if var d "call void @tulpar.push_int(" && var d "call void @tulpar.push_flt(" &&
   var d "@dizi.sabit.*constant \[40 x i32\]" && var d "@dizi.sabit.*constant \[42 x double\]"; then
  gecti "sayi push'u satir ici, sabit literal tablodan"
else
  dustu "IR'da push_int / push_flt / dizi.sabit eksik"
fi
if [ -s "$TMP/d0.pre.ll" ] && ! var d0 "@tulpar.push_"; then gecti "TULPAR_NO_PUSH_SATIRICI=1: satir ici push yok"
else dustu "kapali derlemede satir ici push var (ya da dokum yok)"; fi

# 4. anlam
ref=$(oku a1 LC_ALL=C)
if grep -q "Fail: 0" <<<"$ref"; then
  gecti "anlam testi geciyor"
  for k in "a1 TULPAR_NO_SAYI_DIZI=1" "a0 TULPAR_NO_SAYI_DIZI=0" "a0 TULPAR_NO_SAYI_DIZI=1"; do
    set -- $k
    r=$(oku "$1" LC_ALL=C "$2")
    [ "$r" = "$ref" ] && gecti "ayni cikti: $k" || dustu "cikti farkli ($k): $(grep -o "FAIL.*" <<<"$r" | head -c 300)"
  done
else
  dustu "anlam testi: $(grep -o "FAIL.*" <<<"$ref" | head -c 300)"
fi

echo
if [ $fail = 0 ]; then echo "sayi_dizisi: $n_gecti denetim gecti"; else echo "sayi_dizisi: BASARISIZ"; fi
exit $fail
