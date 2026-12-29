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
DIZIN=$(cd "$(dirname "$0")" && pwd)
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

# --- satir ici hizli yollar (hiz turlari): her deger 7, baska deger gorulurse
# eski kisa tampona yeni uzunlukla bakilmistir ---
yaz ham_matris <<T
int[][] d = []; int[] x = []; float[][] e = [];
for (int i = 0; i < 40; i++) { push(d, [7]); push(x, 7); push(e, [7.0]); }
func isci(int id) {
    int kotu = 0;
    for (int t = 0; t < 1500; t++) {
        if (id == 0) { for (int r = 0; r < 40; r++) { push(d[r], 7); push(e[r], 7.0); } }
        else if (id == 1) { push(x, 7); push(d, [7]); d[t % 40] = [7, 7, 7]; }
        else {
            int i = t % 40; int j = len(d[39]) - 1; int s = 0; int n = len(x);
            try {
                for (int k = 0; k < len(x); k++) { s = s + (d[i][k % 1] - 7) + (x[k] - 7); }
                for (int k = 0; k < 40; k++) { s = s + (d[k][j] - 7) + (x[k] - 7); }
            } catch (h) { }
            int m = len(d[i]);
            try { for (int k = 0; k < m; k++) { s = s + (d[i][k] - 7); } for (int k = 0; k < m; k++) { s = s + (d[i][k] - 7) * x[k]; } } catch (h) { }
            float fs = 0.0; int fm = len(e[i]);
            try { for (int k = 0; k < fm; k++) { fs = fs + (e[i][k] - 7.0); } } catch (h) { }
            if (s != 0 || fs != 0.0) { kotu++; }
        }
    }
    return kotu;
}
$BAS
int kotu = 0; for (int i = 0; i < 4; i++) { kotu = kotu + thread_join(ts[i]); }
if (kotu != 0) { print("BOZUK", kotu); exit(3); }
T
yaz satir_yazma <<T
int[][] d = []; json q = [];
for (int i = 0; i < 16; i++) { push(d, [7, 7, 7, 7]); push(q, [7, 7]); }
func isci(int id) {
    int s = 0;
    for (int t = 0; t < 6000; t++) {
        int i = t % 16;
        if (id == 0) { push(d[i], 7); if (t % 7 == 0) { d[i] = [7, 7, 7, 7]; } }
        else if (id == 1) { if (t % 2 == 0) { q[i] = "metin"; } else { q[i] = [7, 7]; } push(q, 7); }
        else {
            try { for (int k = 0; k < 4; k++) { d[i][k] = d[i][k] + 0; d[i][k] += 1; d[i][k] -= 1; s = s + d[i][k]; } } catch (h) { }
            try { s = s + len(toString(q[i])); s = s + len(toString(q[i][1])); } catch (h) { }
        }
    }
    return s;
}
$BAS
$BIT
if (len(q) != 6016) { print("KAYIP", len(q)); exit(3); }
T
yaz seq_lambda <<T
json g = []; float[] f = []; for (int i = 0; i < 8; i++) { push(g, 7); push(f, 7.0); }
func isci(int id) {
    int kotu = 0;
    for (int t = 0; t < 3000; t++) {
        if (id == 0) { push(g, 7); push(f, 7.0); }
        else if (id == 1) { if (t == 1500) { g[0] = "metin"; } push(f, 7.0); }
        else {
            if (reduce(f, (a, b) => a + (b - 7.0), 0.0) != 0.0) { kotu++; }
            if (len(filter(g, (a) => a == 7)) < 7) { kotu++; }
            var m = map(f, (a) => a - 7.0);
            for (int i = 0; i < len(m); i++) { if (m[i] != 0.0) { kotu++; } }
        }
    }
    return kotu;
}
$BAS
int kotu = 0; for (int i = 0; i < 4; i++) { kotu = kotu + thread_join(ts[i]); }
if (kotu != 0 || len(g) != 3008 || len(f) != 6008) { print("BOZUK", kotu, len(g), len(f)); exit(3); }
T
yaz eleman_acilim <<T
int[] g = [7]; float[] f = [7.0]; json j = [7, "a", 2.5];
func isci(int id) {
    int s = 0;
    for (int t = 0; t < 20000; t++) {
        if (id == 0) { push(g, 7); push(f, 7.0); push(j, "s" + toString(t)); }
        else if (id == 1) { j[t % 3] = "metin"; }
        else {
            int n = len(g) - 1; g[n] += 0; g[n]++; g[n]--;
            int m = len(f) - 1; f[m] += 0.5; f[m] -= 0.5;
            try { j[t % 3] = t; j[t % 3] += 1; j[t % 3]++; } catch (h) { }
            s = s + g[n];
        }
    }
    return s;
}
$BAS
$BIT
if (len(g) != 20001 || len(f) != 20001 || len(j) != 20003) { print("KAYIP", len(g), len(f), len(j)); exit(3); }
// ++/-- ortak mutex siz kayabilir (en cok 2 x 20000); cop deger degil.
for (x in g) { if (x < -40000 || x > 40007) { print("BOZUK", x); exit(3); } }
T
yaz metin_ekle <<T
str g = "";
func isci(int id) {
    int s = 0;
    for (int t = 0; t < 1500; t++) {
        g = g + "abcdefgh"; g += "ijkl";
        str c = g; s = s + len(c);
        if (id == 3 && t % 20 == 0) { for (int i = 0; i < len(c); i++) { if (c[i] < "a" || c[i] > "l") { return -1; } } }
    }
    return s;
}
$BAS
for (int t = 0; t < 1500; t++) { g = g + "abcdefgh"; }
int kotu = 0; for (int i = 0; i < 4; i++) { if (thread_join(ts[i]) < 0) { kotu++; } }
if (kotu != 0) { print("BOZUK", kotu); exit(3); }
T
yaz sort_anahtar <<T
array g = []; int[] n = []; array m = [];
for (int i = 0; i < 1100; i++) { push(n, (i * 7919) % 1000); if (i < 60) { push(g, {"yas": i * 7 % 13, "ad": "a" + toString(i)}); push(m, "m" + toString(i * 31 % 60)); } }
func isci(int id) {
    int s = 0;
    for (int t = 0; t < 250; t++) {
        try {
            if (id == 0) { sort(g, (a, b) => a["yas"] - b["yas"]); sort(n, (a, b) => b - a); sort(m); }
            else if (id == 1) { push(g, {"yas": t, "ad": "yeni" + toString(t)}); push(n, t); push(m, "y" + toString(t)); }
            else if (id == 2) { g[t % 60]["yas"] = t; g[t % 60]["ek" + toString(t)] = [t]; n[t] = t; m[t % 60] = "z" + toString(t); }
            else { sort(g, (a, b) => a["ad"] < b["ad"]); sort(n); s = s + len(toString(g[t % 60]["ad"])) + len(m[t % 60]); }
        } catch (h) { }
    }
    return s;
}
$BAS
$BIT
for (x in g) { if (len(toString(x["ad"])) < 2) { print("BOZUK", x); exit(3); } }
if (len(g) != 310 || len(n) != 1350 || len(m) != 310) { print("KAYIP", len(g), len(n), len(m)); exit(3); }
T
yaz kalipli_nesne <<T
json g = {"x": 1, "y": "bir"};
func isci(int id) {
    int s = 0;
    for (int t = 0; t < 40000; t++) {
        if (id == 0) { g = {"x": t, "y": "metin" + toString(t % 9)}; }
        else if (id == 1) { g["x"] = "dizgi"; g["y"] = t; if (t % 50 == 0) { g["z" + toString(t % 7)] = t; } }
        else { s = s + len(toString(g["x"])) + len(toString(g["y"])); if (g["y"] == "metin3") { s++; } }
    }
    return s;
}
$BAS
$BIT
T
# Kucuk blok havuzu: paylasilan dizinin eski tamponu havuza donerse baska bir
# dizi onu alir, okuyan yabanci deger gorur.
yaz kucuk_havuz <<T
array d = []; for (int i = 0; i < 64; i++) { push(d, []); }
func isci(int id) {
    int kotu = 0;
    for (int t = 0; t < 8000; t++) {
        int i = t % 64;
        if (id == 0) { var a = d[i]; if (len(a) > 24) { d[i] = []; } push(d[i], 7); push(d[i], 7); }
        else if (id == 1) { int[] y = []; for (int k = 0; k < 20; k++) { push(y, 9000 + k); } kotu = kotu + len(y) - 20; }
        else { for (x in d[i]) { if (x != 7) { kotu++; } } }
    }
    return kotu;
}
$BAS
int[] ana = []; for (int t = 0; t < 4000; t++) { int[] y = []; for (int k = 0; k < 20; k++) { push(y, 5000 + k); } push(d[t % 64], 7); }
int kotu = 0; for (int i = 0; i < 4; i++) { kotu = kotu + thread_join(ts[i]); }
if (kotu != 0) { print("BOZUK", kotu); exit(3); }
T
yaz sozluk_ipucu <<T
json g = {}; array ad = []; for (int i = 0; i < 200; i++) { push(ad, "anahtar" + toString(i)); g["ilk" + toString(i)] = 0; }
func isci(int id) {
    int s = 0;
    for (int t = 0; t < 12000; t++) {
        str k = ad[t % 200];
        if (id == 0) { if (contains(g, k) == false) { g[k] = "d" + toString(t); } else { g[k] = t; } g["yeni" + toString(t)] = t; }
        else { if (contains(g, k)) { s = s + len(toString(g[k])); } if (g["ilk" + toString(t % 200)] != 0) { return -1; } }
    }
    return s;
}
$BAS
int kotu = 0; for (int i = 0; i < 4; i++) { if (thread_join(ts[i]) < 0) { kotu++; } }
if (kotu != 0 || len(g) != 12400) { print("BOZUK", kotu, len(g)); exit(3); }
T
yaz push_dongusu <<T
int[] g = [7]; array k = [7];
func isci(int id) {
    int kotu = 0;
    for (int t = 0; t < 60; t++) {
        int[] y = g;
        for (int i = 0; i < 100; i++) {
            if (id < 2) { push(y, 7); push(k, 7); if (i == 50 && t == 30) { push(k, "metin"); } }
            kotu = kotu + y[len(y) - 1] - 7 + y[i % len(y)] - 7;
        }
        int n = 0;
        for (v in y) { if (v != 7) { kotu++; } n++; if (n > 3000) { break; } }
        for (v in k) { if (v != 7 && v != "metin") { kotu++; } n++; if (n > 6000) { break; } }
    }
    return kotu;
}
$BAS
int kotu = 0; for (int i = 0; i < 4; i++) { kotu = kotu + thread_join(ts[i]); }
if (kotu != 0 || len(g) != 12001 || len(k) != 12003) { print("BOZUK", kotu, len(g), len(k)); exit(3); }
T
yaz sayi_anahtari <<T
json g = {}; for (int i = 0; i < 200; i++) { g[toString(i)] = 0 - 100; }
func isci(int id) {
    int kotu = 0;
    for (int i = 0; i < 20000; i++) {
        int j = 100 + i % 100;
        if (id == 0) { g[toString(1000 + i)] = "d" + toString(i); g["" + (i % 100)] = "metin" + toString(i % 9); }
        else if (id == 1) {
            // Bu anahtarlara yalniz bu isci yazar: nesne buyurken yazilan deger kaybolmamali.
            if (i >= 100) { if (g[toString(j)] != i - 100) { kotu++; } }
            g[toString(j)] = i;
        } else {
            str k = toString(i % 200);
            if (contains(g, k) == false) { kotu++; }
            if (len(toString(g[toString(i % 200)])) > 6) { kotu++; }
            if (contains(g, toString(1000 + i))) { if (g[toString(1000 + i)] != "d" + toString(i)) { kotu++; } }
        }
    }
    return kotu;
}
$BAS
int kotu = 0; for (int i = 0; i < 4; i++) { kotu = kotu + thread_join(ts[i]); }
for (int i = 0; i < 20000; i++) { if (g[toString(1000 + i)] != "d" + toString(i)) { kotu++; } }
if (kotu != 0 || len(g) != 20200) { print("BOZUK", kotu, len(g)); exit(3); }
T
yaz seq_metin_zinciri <<T
json g = []; float[] f = []; for (int i = 0; i < 8; i++) { push(g, 7); push(f, 7.0); }
json o = {"x": 1};
func isci(int id) {
    int kotu = 0;
    for (int t = 0; t < 3000; t++) {
        if (id == 0) { push(g, 7); push(f, 7.0); o["x"] = t; }
        else if (id == 1) { if (t == 1500) { g[0] = "metin"; } push(f, 7.0); o["x"] = "metin"; o["n" + toString(t % 50)] = [t]; }
        else {
            if (reduce(map(filter(f, (a) => a > 1.0), (a) => a - 7.0), (a, b) => a + b, 0.0) != 0.0) { kotu++; }
            if (len(filter(map(g, (a) => a), (a) => a == 7)) < 7) { kotu++; }
            str s = "<" + o["x"] + "|" + t + "|" + o["x"] + ">";
            if (startsWith(s, "<") == false || endsWith(s, ">") == false) { kotu++; }
        }
    }
    return kotu;
}
$BAS
int kotu = 0; for (int i = 0; i < 4; i++) { kotu = kotu + thread_join(ts[i]); }
if (kotu != 0 || len(g) != 3008 || len(f) != 6008 || len(o) != 51) { print("BOZUK", kotu, len(g), len(f), len(o)); exit(3); }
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

# OKUMA SIRASI (uretilen IR): tampon, uzunluktan once okunmamali. Zamanlamaya
# bagli degil; thread acmayan test programlari da denetlenir.
denetle() {
  if ! grep "\[paylasim\] 0 ihlal" "$1" > /dev/null; then
    echo "  HATA $2: uretilen kodda okuma sirasi"; grep "\[paylasim\]" "$1" | head -5 | sed 's/^/      /'; hata=1
  fi
}
for f in gundelik_kaliplar sort_map_filter; do
  TULPAR_PAYLASIM_DENETLE=1 "$TULPAR" build "$DIZIN/$f.test.tpr" "$TMP/$f" > "$TMP/$f.log" 2>&1
  denetle "$TMP/$f.log" $f
done
TULPAR_PAYLASIM_DENETLE=ham "$TULPAR" build "$DIZIN/gundelik_kaliplar.test.tpr" "$TMP/ham" > "$TMP/ham.log" 2>&1
if grep "\[paylasim\] 0 ihlal" "$TMP/ham.log" > /dev/null || ! grep "ihlal" "$TMP/ham.log" > /dev/null; then
  echo "  HATA pozitif kontrol: sira denetimi duzeltilmemis IR'de ihlal bulmadi"; hata=1
fi

for ad in $ADLAR; do
  if ! TULPAR_PAYLASIM_DENETLE=1 "$TULPAR" build "$TMP/$ad.tpr" "$TMP/$ad" > "$TMP/$ad.log" 2>&1; then
    echo "  HATA $ad derlenmedi"; sed 's/^/      /' "$TMP/$ad.log"; hata=1; continue
  fi
  denetle "$TMP/$ad.log" $ad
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
