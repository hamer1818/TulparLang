#!/usr/bin/env bash
# Tipsiz struct dizisi onerisi (`tulpar analyze`, 2026-12-27).
#
# `var ps = []` icinde struct tutan dizi `P[] ps`e gore onlarca kat yavas.
# Oneri iki yonde yanlis olabilir, ikisi de olculuyor:
#   UYAR: oneri CIKAR; raporun soyledigi satirlar makineyle P[]'e cevrilir ve
#         program yine derlenip AYNI ciktiyi verir (yanlis oneri burada duser).
#   SUS:  oneri CIKMAZ. FARK olanlarda pozitif kontrol: dizi yine de P[]
#         yazilinca cikti degisir ya da derleme duser, yani susmak dogruydu.
#
#   tests/struct_dizi_oneri.sh [tulpar_yolu]
set -uo pipefail
export LC_ALL=C TULPAR_AOT_NOCACHE=1
TUL="${1:-./tulpar}"
[ -x "$TUL" ] || { echo "HATA: '$TUL' calistirilabilir degil" >&2; exit 1; }
TUL="$(cd "$(dirname "$TUL")" && pwd)/$(basename "$TUL")"
TMP=$(mktemp -d); trap 'rm -rf "$TMP"' EXIT
fail=0; n=0
gecti() { n=$((n + 1)); printf "  \033[0;32mgecti\033[0m  %s\n" "$1"; }
dustu() { printf "  \033[0;31mDUSTU\033[0m  %s\n" "$1"; fail=1; }

ON='struct P { float x; float y; int k; bool b; }
struct Ad { str ad; int k; }
struct Dar { f32 u; int k; }
func mk(int i): P { P p = { x: toFloat(i), y: 0.5, k: i, b: i > 2 }; return p; }
func alan(P p): float { return p.x * p.y; }'

# Raporun "Write: ..." / "together with: ..." satirlarini kaynaga uygula.
uygula() {   # uygula <rapor> <kaynak> <cikti>
    cp "$2" "$3"
    local s
    while IFS= read -r s; do
        [ -n "$s" ] || continue
        sed -E "$s" "$3" > "$3.y" && mv "$3.y" "$3"
    done < <(sed -nE \
        -e 's/^  .*:([0-9]+): performance hint: `([A-Za-z_]+)` only holds `([A-Za-z_]+)` .*/\1s,(var|json|array) \2 ,\3[] \2 ,/p' \
        -e 's/^    together with: line ([0-9]+) variable `([A-Za-z_]+)\[\] ([A-Za-z_]+)`$/\1s,(var|json|array) \3 ,\2[] \3 ,/p' \
        -e 's/^    together with: line ([0-9]+) parameter of `[A-Za-z_]+`: `([A-Za-z_]+)\[\] ([A-Za-z_]+)`$/\1s#([(,] ?)(json |array )?\3([,)])#\\1\2[] \3\\3#/p' \
        -e 's/^    together with: line ([0-9]+) return type of `[A-Za-z_]+`: `: ([A-Za-z_]+)\[\]`$/\1s,\\)(: array)? \\{,): \2[] {,/p' "$1")
}
kos() { "$TUL" "$1" > "$1.cikti" 2> "$1.hata"; }

uyar() {   # uyar <ad> <birlikte sayisi>   (govde stdin)
    local f="$TMP/u.tpr" c="$TMP/c.tpr" r="$TMP/r"
    { echo "$ON"; cat; } > "$f"
    "$TUL" analyze "$f" > "$r" 2>&1 || { dustu "uyar/$1: analyze rc!=0"; sed 's/^/      /' "$r"; return; }
    grep -q '1 struct-array hints' "$r" || { dustu "uyar/$1: oneri yok"; return; }
    local b; b=$(grep -c 'together with:' "$r")
    [ "$b" -eq "$2" ] || { dustu "uyar/$1: birlikte $b, beklenen $2"; sed 's/^/      /' "$r"; return; }
    uygula "$r" "$f" "$c"
    local degisen; degisen=$(diff "$f" "$c" | grep -c '^>')
    [ "$degisen" -ge 1 ] || { dustu "uyar/$1: oneri uygulanamadi"; return; }
    kos "$f" || { dustu "uyar/$1: asil program dustu"; cat "$f.hata"; return; }
    kos "$c" || { dustu "uyar/$1: P[] hali dustu"; cat "$c.hata"; return; }
    cmp -s "$f.cikti" "$c.cikti" || { dustu "uyar/$1: P[] hali FARKLI cikti"; diff "$f.cikti" "$c.cikti"; return; }
    "$TUL" analyze "$c" > "$TMP/r2" 2>&1
    grep -q '0 struct-array hints' "$TMP/r2" || { dustu "uyar/$1: P[] yazilinca oneri surdu"; return; }
    gecti "uyar/$1: oneri var, uygulaninca cikti ayni, sonra oneri yok"
}
sus() {   # sus <ad> <FARK|->   (govde stdin; @T = dizinin tipi)
    local f="$TMP/s.tpr" c="$TMP/k.tpr" g; g=$(cat)
    printf '%s\n%s\n' "$ON" "${g//@T/var}" > "$f"
    "$TUL" analyze "$f" > "$TMP/r" 2>&1
    grep -q '0 struct-array hints' "$TMP/r" || { dustu "sus/$1: YANLIS oneri"; sed 's/^/      /' "$TMP/r"; return; }
    if [ "$2" = FARK ]; then
        printf '%s\n%s\n' "$ON" "${g//@T/P[]}" > "$c"
        kos "$f" || { dustu "sus/$1: asil program dustu"; cat "$f.hata"; return; }
        if kos "$c" && cmp -s "$f.cikti" "$c.cikti"; then dustu "sus/$1: kontrol bir sey olcmuyor (P[] ayni ciktiyi verdi)"; return; fi
        gecti "sus/$1: oneri yok, P[] gercekten baska davraniyor"
    else gecti "sus/$1: oneri yok"; fi
}

DOLDUR='for (int i = 0; i < 4; i++) { push(ps, mk(i)); }'
echo "== uyarmasi gerekenler =="
uyar var 0 <<E
var ps = []; $DOLDUR
for (int i = 0; i < len(ps); i++) { ps[i].x += ps[i].y * 2.0; ps[i].k = ps[i].k + 1; }
print(ps);
E
uyar json 0 <<E
json ps = []; $DOLDUR
float t = 0.0; for (p in ps) { t += p.x + alan(p); } print(t);
E
uyar array_yerel 0 <<E
func f(): float { array ps = [mk(7)]; $DOLDUR float t = 0.0; int i = 0; while (i < len(ps)) { P q = ps[i]; q.k = 90; t += q.x; i++; } print(ps); return t; }
print(f());
E
uyar kaynakta_sonra 0 <<E
var ps = [];
func ilerlet(float dt) { for (int i = 0; i < len(ps); i++) { ps[i].x = ps[i].x + ps[i].y * dt; } }
$DOLDUR
ilerlet(0.5); print(ps);
E
uyar fonksiyonlar 3 <<E
func kur(int n) {
  var r = [];
  for (int i = 0; i < n; i++) { push(r, mk(i)); }
  return r;
}
func adim(d, float dt) {
  for (int i = 0; i < len(d); i++) { d[i].x += d[i].y * dt; }
}
var ps = kur(5);
adim(ps, 2.0); print(ps);
E
uyar salt_okunur_ad 0 <<E
var ps = []; $DOLDUR
func f() { for (int i = 0; i < len(ps); i++) { var e = ps[i]; print(e.x, e); } }
f(); for (int i = 0; i < 4; i++) { ps[i].k++; } print(ps);
E

echo "== susmasi gerekenler =="
sus zaten_tipli - <<E
P[] ps = []; $DOLDUR print(ps);
E
sus dongu_degiskenine_yazma FARK <<E
@T ps = []; $DOLDUR for (e in ps) { e.k = 9; } print(ps);
E
sus takma_ada_yazma FARK <<E
@T ps = []; $DOLDUR func f() { var e = ps[0]; e.k = 9; } f(); print(ps);
E
sus takma_ad_eskir FARK <<E
@T ps = []; $DOLDUR func f() { var e = ps[0]; ps[0].k = 9; print(e.k); } f();
E
sus eleman_iki_dizide FARK <<E
@T ps = []; @T qs = []; $DOLDUR for (int i = 0; i < 4; i++) { push(qs, ps[i]); } ps[0].k = 9; print(qs);
E
sus float_alana_int FARK <<E
@T ps = []; $DOLDUR for (int i = 0; i < 4; i++) { ps[i].x = 3; } print(ps[0].x / 2);
E
sus yeni_alan FARK <<E
@T ps = []; $DOLDUR ps[0].yeni = 1; print(ps);
E
sus tipsiz_deger FARK <<E
@T ps = []; for (int i = 0; i < 4; i++) { var p = mk(i); push(ps, p); } print(ps);
E
sus karisik_eleman FARK <<E
@T ps = []; $DOLDUR push(ps, 5); print(len(ps));
E
sus bos_pop FARK <<E
@T ps = []; $DOLDUR ps = []; pop(ps); print("tamam");
E
sus tipsiz_diziye_baglama FARK <<E
@T ps = []; $DOLDUR json o = ps; push(o, mk(9)); o[0].k = 5; print(o);
E
sus dolayli_cagri - <<E
func f(d) { for (int i = 0; i < len(d); i++) { d[i].k = 7; } }
var ps = []; $DOLDUR call("f", ps); print(ps);
E
sus kapanis - <<E
var ps = []; $DOLDUR var f = () => ps[0].k; print(f());
E
sus dizgi_alanli_struct - <<E
var as = []; for (int i = 0; i < 4; i++) { Ad a = { ad: "a", k: i }; push(as, a); } print(as);
E
sus f32_alana_yazma - <<E
var ds = []; for (int i = 0; i < 4; i++) { Dar d = { u: 0.5, k: i }; push(ds, d); ds[i].u = 0.1; } print(ds);
E
sus sayi_dizisi - <<E
var a = []; for (int i = 0; i < 4; i++) { push(a, i); } print(a);
E
sus nesne_dizisi - <<E
var a = []; for (int i = 0; i < 4; i++) { push(a, { "x": 1.0, "k": i }); } print(a[0].k);
E
sus dongusuz - <<E
var ps = []; push(ps, mk(1)); print(ps[0].k);
E

if [ $fail -ne 0 ]; then echo "struct dizisi onerisi kapisi DUSTU"; exit 1; fi
echo "struct dizisi onerisi kapisi temiz ($n denetim)"
