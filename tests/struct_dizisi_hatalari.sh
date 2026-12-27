#!/usr/bin/env bash
# Tipli struct dizisi HATA YOLLARI (P1.1, 2026-09-21): derleme (codegen)
# hatalari — `tulpar build` cikis kodu != 0 ve beklenen mesaj. Ayristirma
# hatasi olmadigi icin `typecheck` bunlari goremez; kaynak derlenmeye
# calisilir. Pozitif kontrol gecerli kaynagin derlendigini kanitlar.
#
#   tests/struct_dizisi_hatalari.sh [tulpar_yolu]
set -uo pipefail
export LC_ALL=C   # tani metinleri Ingilizce kolundan okunur
TUL="${1:-./tulpar}"
[ -x "$TUL" ] || { echo "HATA: '$TUL' calistirilabilir degil" >&2; exit 1; }
TUL="$(cd "$(dirname "$TUL")" && pwd)/$(basename "$TUL")"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
fail=0
n_gecti=0
gecti() { n_gecti=$((n_gecti + 1)); printf "  \033[0;32mgecti\033[0m  %s\n" "$1"; }
dustu() { printf "  \033[0;31mDUSTU\033[0m  %s\n" "$1"; fail=1; }
reddedilmeli() {
    local ad="$1" bekle="$2" kaynak="$3"
    printf '%s\n' "$kaynak" > "$TMP/$ad.tpr"
    local out rc
    out=$(cd "$TMP" && "$TUL" build "$ad.tpr" "$ad.out" 2>&1); rc=$?
    if [ "$rc" -eq 0 ]; then
        dustu "$ad: derleme BASARILI oldu, hata bekleniyordu"
    elif ! grep -qF -- "$bekle" <<<"$out"; then
        dustu "$ad: reddedildi ama beklenen mesaj yok: '$bekle'"
        echo "$out" | sed 's/^/         /'
    else
        gecti "$ad"
    fi
}

reddedilmeli str_alanli_eleman "yalnizca int/bool/float alanli" \
'struct Oyuncu { str ad; int can; }
Oyuncu[] o = [];'

reddedilmeli bilinmeyen_alan "has no field" \
'struct V { float x; float y; }
V[] vs = [];
V a; a.x = 1.0; push(vs, a);
float q = vs[0].z;'

reddedilmeli yanlis_tip_push "yalnizca V degeri kabul eder" \
'struct V { float x; float y; }
V[] vs = [];
push(vs, 42);'

reddedilmeli yanlis_tip_eleman_atama "yalnizca V degeri atanabilir" \
'struct V { float x; float y; }
struct W { int a; }
V[] vs = [];
W w; w.a = 1;
V v; v.x = 1.0; push(vs, v);
vs[0] = w;'

# K033: eleman tipi farkli struct'a pop — eskiden kutulu geri acma alan adina
# gore SESSIZCE sifir dolduruyordu.
reddedilmeli pop_yanlis_tip "bir V dondurur, W degil" \
'struct V { float x; float y; }
struct W { int a; }
V[] vs = [];
W w = pop(vs);'

# K004: alanda saklanan kapanisa nokta ile cagri (`o.h()`) YALNIZ kapanis
# tutabilecek alicida. Kutusuz struct / struct dizisi elemani kapanis
# tutamaz: metot adindaki yazim hatasi DERLEME hatasi kalmali.
reddedilmeli metot_yazim_struct "no function named" \
'struct V { float x; float y; }
func boy(V v): float { return v.x; }
V v; v.x = 1.0;
print(v.byo());'

reddedilmeli metot_yazim_struct_dizisi "no function named" \
'struct V { float x; float y; }
func boy(V v): float { return v.x; }
V[] vs = [];
V v; v.x = 1.0; push(vs, v);
print(vs[0].byo());'

# K062: ayni struct'ta yinelenen alan adi AYRISTIRMA hatasi. Eskiden sessiz:
# `struct C { int x; float x; }` + `c.x = 3.5; print(c.x)` "3" basiyordu.
# K062: ayni dosyada ayni adli iki struct, FARKLI yerlesim: derleme hatasi
# (eskiden ilki sessizce kazaniyordu; strict olmayan kosumda yalniz uyari).
reddedilmeli iki_yerlesim_ayni_dosya "iki farkli yerlesimle bildirilmis" \
'struct A { int x; }
struct A { float y; float z; }
A a;
a.x = 1;
print(a.x);'

reddedilmeli yinelenen_alan "alani yinelendi" \
'struct C { int x; float x; }
C c;
c.x = 3.5;
print(c.x);'

# Olmayan alan (2026-12-27): derleme hatasi. Eskiden ust duzey literal kutulu
# VMValue'yu struct yerlesimli global'in ustune yaziyor, `p.x` 10 yerine 4
# basiyordu; `p.zz = 3` sessizce kayboluyordu.
reddedilmeli olmayan_alan_literal "has no field 'zz'" \
'struct P { int x; }
P p = { x: 10, zz: 5 };
print(p.x);'

reddedilmeli olmayan_alan_kutulu_literal "has no field 'zz'" \
'struct K { str ad; }
K k = { ad: "a", zz: 5 };
print(k.ad);'

reddedilmeli olmayan_alan_yazma "has no field 'zz'" \
'struct P { int x; }
func f() { P p; p.zz = 3; }
f();'

reddedilmeli olmayan_alan_okuma "has no field 'zz'" \
'struct P { int x; }
P p;
print(p.zz);'

printf '%s\n' 'struct V { float x; float y; }
V[] vs = [];
V v; v.x = 1.5; v.y = 2.5;
push(vs, v);
vs[0].x = vs[0].x + 1.0;
V k = vs[0];
print(toString(len(vs)) + " " + toString(k.x));' > "$TMP/gecerli.tpr"
out=$(cd "$TMP" && "$TUL" build gecerli.tpr gecerli.out 2>&1 && ./gecerli.out 2>&1); rc=$?
if [ "$rc" -eq 0 ] && grep -q "^1 2.5$" <<<"$out"; then gecti "gecerli struct dizisi derlenir ve calisir (pozitif kontrol)"
else dustu "gecerli struct dizisi: rc=$rc cikti='$out'"; fi

if [ "$fail" -eq 0 ]; then echo "struct_dizisi_hatalari: $n_gecti/$n_gecti"; fi
exit $fail
