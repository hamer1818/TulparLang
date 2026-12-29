#!/bin/bash
# KILITSIZ VERI YARISI BELLEGI BOZMAMALI (runtime_bindings.cpp "PAYLASILAN
# KAPLAR", src/aot/llvm_paylasim.cpp). Her program mutex'siz yarisir; hicbir
# kosumda cokmemeli, yapiyi degistiren islemler (push, json ekleme, sb_append)
# kayipsiz olmali. Yaris zamanlamaya bagli: her program KOSUM kez kosar.
#   POZITIF KONTROL: TULPAR_KAP_KORUMA_SINAMA=kapat isci sayacini 0 tutar (kilit
#   ve yayin sirasi yok), TULPAR_NO_PAYLASIM=1 kodgen payini kapatir; ikisi
#   birlikte kapaliyken en az uc program DUSMELI, yoksa kapi hicbir sey olcmuyor.
# KOSUM=60 bash tests/yaris_bellek.sh   (varsayilan 15)
set -u
export LC_ALL=C TULPAR_NO_TYPECHECK=1
TULPAR="${1:-./tulpar}"
case "$TULPAR" in /*) ;; *) TULPAR="$PWD/$TULPAR" ;; esac
KOSUM="${KOSUM:-15}"
TMP=$(mktemp -d)
trap 'cd /; rm -r "$TMP"' EXIT
cd "$TMP"  # eski derleyiciyle kosarken bu agacin runtime'i baglanmasin
hata=0

# `func isci(int id)`i dort kez baslatip bekler, sonra denetim kosar.
BAS='int[] ts = []; for (int i = 0; i < 4; i++) { push(ts, thread_create(isci, i)); }'
BIT='for (int i = 0; i < 4; i++) { thread_join(ts[i]); }'
yaz() { cat > "$TMP/$1.tpr"; ADLAR="$ADLAR $1"; }
ADLAR=""

yaz push_int <<T
array g = [];
func isci(int id) { for (int i = 0; i < 20000; i++) { push(g, i); } return 0; }
$BAS
$BIT
int s = 0; for (x in g) { s = s + x; }
if (len(g) != 80000 || s != 799960000) { print("KAYIP", len(g), s); exit(3); }
T
yaz push_karisik <<T
array g = [];
func isci(int id) {
    for (int i = 0; i < 5000; i++) {
        if (id == 0) { push(g, i); } else if (id == 1) { push(g, "m" + toString(i)); }
        else if (id == 2) { push(g, i * 0.5); } else { push(g, {"a": i}); }
    }
    return 0;
}
$BAS
$BIT
int s = 0; for (x in g) { s = s + len(toString(x)); }
if (len(g) != 20000 || s < 20000) { print("KAYIP", len(g)); exit(3); }
T
yaz json_ekle <<T
json g = {};
func isci(int id) { for (int i = 0; i < 3000; i++) { g["k" + toString(id * 10000 + i)] = i; } return 0; }
$BAS
$BIT
int s = 0;
for (int t = 0; t < 4; t++) { for (int i = 0; i < 3000; i++) { s = s + g["k" + toString(t * 10000 + i)]; } }
if (len(g) != 12000 || s != 17994000) { print("KAYIP", len(g), s); exit(3); }
T
yaz json_ayni_anahtar <<T
json g = {"a": 0, "b": 0};
func isci(int id) {
    int s = 0;
    for (int i = 0; i < 20000; i++) {
        if (id == 0) { g["a"] = i; } else if (id == 1) { g["a"] = "metin" + toString(i % 10); }
        else if (id == 2) { g["n" + toString(i % 40)] = [i]; } else { s = s + len(toString(g["a"])) + len(toString(g["n7"])); }
    }
    return s;
}
$BAS
$BIT
if (len(g) != 42) { print("KAYIP", len(g)); exit(3); }
T
yaz okuyan_buyuyen <<T
array g = [1]; json h = {"k0": 0};
func isci(int id) {
    int s = 0;
    for (int i = 0; i < 20000; i++) {
        if (id == 0) { push(g, "s" + toString(i)); }
        else if (id == 1) { if (i < 2000) { h["k" + toString(i)] = "d" + toString(i); } }
        else { int n = len(g); s = s + len(toString(g[n - 1])) + len(toString(h["k" + toString(i % 2000)])); }
    }
    return s;
}
$BAS
$BIT
if (len(g) != 20001 || len(h) != 2000) { print("KAYIP", len(g), len(h)); exit(3); }
T
yaz pop_push <<T
array g = [];
func isci(int id) {
    int s = 0;
    for (int i = 0; i < 20000; i++) {
        if (id < 2) { push(g, "x" + toString(i)); } else { s = s + len(toString(pop(g))); }
    }
    return s;
}
$BAS
$BIT
for (x in g) { if (len(toString(x)) > 8) { exit(3); } }
T
yaz sil_sirala <<T
array g = []; for (int i = 0; i < 400; i++) { push(g, "e" + toString(i)); }
func isci(int id) {
    for (int i = 0; i < 300; i++) {
        try {
            if (id == 0) { sort(g); } else if (id == 1) { remove_at(g, 0); push(g, "y" + toString(i)); }
            else if (id == 2) { g[i] = "z" + toString(i); } else { str t = toString(g); }
        } catch (e) { }
    }
    return 0;
}
$BAS
$BIT
if (len(g) != 400) { print("KAYIP", len(g)); exit(3); }
T
yaz yirtik_global <<T
json g = 0;
func isci(int id) {
    int s = 0;
    for (int i = 0; i < 200000; i++) {
        if (id == 0) { g = i; } else if (id == 1) { g = "metin"; } else { s = s + len(toString(g)); }
    }
    return s;
}
$BAS
$BIT
T
yaz yirtik_eleman <<T
array g = [0, "a", 2.5, 3];
func isci(int id) {
    int s = 0;
    for (int i = 0; i < 200000; i++) {
        if (id == 0) { g[i % 4] = i; } else if (id == 1) { g[i % 4] = "metin"; } else { s = s + len(toString(g[i % 4])); }
    }
    return s;
}
$BAS
$BIT
T
yaz yirtik_alan <<T
json g = {"x": 0, "y": 0};
func isci(int id) {
    int s = 0;
    for (int i = 0; i < 200000; i++) {
        if (id == 0) { g["y"] = i; } else if (id == 1) { g["y"] = "metin"; } else { s = s + len(toString(g["y"])); }
    }
    return s;
}
$BAS
$BIT
T
yaz butunu_okuyan <<T
json g = {"x": 0, "y": 0};
func isci(int id) {
    int s = 0;
    for (int i = 0; i < 60000; i++) {
        if (id == 0) { g["y"] = i; g["x"] = "uzun metin"; }
        else if (id == 1) { g["y"] = "metin"; g["x"] = i; if (i < 300) { g["n" + toString(i)] = [i]; } }
        else if (i % 40 == 0) {
            if (id == 2) { s = s + len(toString(g)) + len(values(g)); }
            else { s = s + len(toJson(g)); if (g == {"x": 1}) { s++; } }
        }
    }
    return s;
}
$BAS
$BIT
if (len(g) != 302) { print("KAYIP", len(g)); exit(3); }
T
yaz kapanis_ortami <<T
func kur() { array yerel = []; return (int i) => { push(yerel, i); return len(yerel); }; }
var f = kur();
func is(var g) { int s = 0; for (int i = 0; i < 20000; i++) { s = g(i); } return s; }
int[] ts = []; for (int i = 0; i < 4; i++) { push(ts, thread_create(is, f)); }
$BIT
if (f(1) != 80001) { print("KAYIP"); exit(3); }
T
yaz stringbuilder <<T
var g = StringBuilder();
func isci(int id) { for (int i = 0; i < 20000; i++) { sb_append(g, "abcde"); } return 0; }
$BAS
$BIT
if (len(sb_tostring(g)) != 400000) { print("KAYIP", len(sb_tostring(g))); exit(3); }
T
yaz struct_dizisi <<T
struct P { int x; float y; }
P[] g;
func isci(int id) { for (int i = 0; i < 20000; i++) { P p = { x: i, y: 1.5 }; push(g, p); } return 0; }
$BAS
$BIT
int s = 0; for (int i = 0; i < len(g); i++) { s = s + g[i].x; }
if (len(g) != 80000 || s != 799960000) { print("KAYIP", len(g), s); exit(3); }
T

# Yaris YOK (hep mutex altinda): fromJson/split degeri global'de ana akisin
# arenasindaydi, iscinin oraya yazdigi deger isci bitince sarkiyordu (SIGSEGV).
yaz arenadaki_global <<T
json g = fromJson("{\"a\": 1, \"liste\": [1, 2]}");
array d = split("x,y,z", ",");
var kilit = mutex_create();
func isci(int id) {
    for (int i = 0; i < 300; i++) {
        mutex_lock(kilit);
        g["t" + toString(id * 1000 + i)] = "deger" + toString(i);
        push(g["liste"], "e" + toString(i));
        push(d, "p" + toString(i));
        mutex_unlock(kilit);
    }
    return 0;
}
$BAS
$BIT
array cop = []; for (int i = 0; i < 20000; i++) { push(cop, "COPCOP" + toString(i)); }
int hata = 0;
for (int t = 0; t < 4; t++) { for (int i = 0; i < 300; i++) {
    if (g["t" + toString(t * 1000 + i)] != "deger" + toString(i)) { hata++; } } }
for (int i = 3; i < len(d); i++) { if (startsWith(d[i], "p") == false) { hata++; } }
for (int i = 2; i < len(g["liste"]); i++) { if (startsWith(g["liste"][i], "e") == false) { hata++; } }
if (hata != 0 || len(g) != 1202 || len(d) != 1203) { print("BOZUK", hata, len(g), len(d)); exit(3); }
T

for ad in $ADLAR; do
  if ! "$TULPAR" build "$TMP/$ad.tpr" "$TMP/$ad" > "$TMP/$ad.log" 2>&1; then
    echo "  HATA $ad derlenmedi"; sed 's/^/      /' "$TMP/$ad.log"; hata=1; continue
  fi
  TULPAR_NO_PAYLASIM=1 "$TULPAR" build "$TMP/$ad.tpr" "$TMP/$ad.k" > /dev/null 2>&1
  dustu=0; i=0; son=0
  while [ $i -lt "$KOSUM" ]; do
    "$TMP/$ad" > "$TMP/$ad.cikti" 2>&1; k=$?
    [ $k -ne 0 ] && { dustu=$((dustu + 1)); son=$k; }
    i=$((i + 1))
  done
  if [ $dustu -ne 0 ]; then
    echo "  HATA $ad: $dustu/$KOSUM kosum dustu (son cikis $son)"; tail -2 "$TMP/$ad.cikti" | cut -c1-200 | sed 's/^/      /'; hata=1
  fi
done 2>/dev/null

# Pozitif kontrol: koruma kapaliyken en az UC program dusmeli (yaris zamanlamaya
# bagli: yuklu makinede her kosum cakismaz, program basina 30 kosuma kadar dene).
cokenler=0; toplam=0
for ad in $ADLAR; do
  toplam=$((toplam + 1))
  [ "$ad" = arenadaki_global ] && continue  # yaris degil
  [ $cokenler -ge 3 ] && [ -z "${AYRINTI:-}" ] && continue
  i=1
  while [ $i -le 30 ]; do
    TULPAR_KAP_KORUMA_SINAMA=kapat "$TMP/$ad.k" > /dev/null 2>&1 || break
    i=$((i + 1))
  done
  [ $i -le 30 ] && cokenler=$((cokenler + 1))
  [ -n "${AYRINTI:-}" ] && if [ $i -le 30 ]; then echo "    korumasiz $ad: $i. kosumda dustu"; else echo "    korumasiz $ad: 30 kosumda dusmedi"; fi
done 2>/dev/null
if [ $cokenler -lt 3 ]; then
  echo "  HATA pozitif kontrol: korumasiz yalniz $cokenler program dustu (kapi olcmuyor)"; hata=1
fi
if [ $hata -ne 0 ]; then echo "yaris bellek guvenligi DUSTU"; exit 1; fi
echo "yaris bellek guvenligi: $toplam program x $KOSUM kosum cokmedi; korumasiz en az $cokenler program dustu"
