#!/bin/bash
# VERI YARISI DENETIMI (src/typeinfer/thread_lint.cpp): hangi bicimler tani
# verir, hangileri VERMEZ. Her ornek `tulpar typecheck` ile denetlenir (kosmaz).
#   Y <ad>  : tam olarak bir yaris tanisi, `// G: <global>` adiyla
#   T <ad>  : hicbir tani (yanlis alarm bekcisi)
#   K <ad>  : BILINEN KOR NOKTA — bugun susar; tani cikarsa belgeyi guncelle
set -u
export LC_ALL=C
cd "$(dirname "$0")/.."
TULPAR="${1:-./tulpar}"
case "$TULPAR" in /*) ;; *) TULPAR="$PWD/$TULPAR" ;; esac
TMP=$(mktemp -d)
trap 'rm -r "$TMP"' EXIT
hata=0; say=0
sina() {  # tur ad  (kaynak stdin'den)
  local tur="$1" ad="$2" f="$TMP/$2.tpr" out n g
  cat > "$f"
  out=$(cd "$TMP" && "$TULPAR" typecheck "$f" 2>&1)
  n=$(printf '%s\n' "$out" | grep -cE 'DATA RACE|is WRITTEN in thread worker' || true)
  g=$(sed -n 's|^// G: *||p' "$f")
  say=$((say + 1))
  case "$tur" in
    Y) if [ "$n" -ne 1 ] || ! printf '%s\n' "$out" | grep -F "'$g'" >/dev/null; then
         echo "  HATA $ad: 1 tani ('$g') beklendi, $n geldi"; printf '%s\n' "$out" | sed 's/^/      /'; hata=1; fi ;;
    *) if [ "$n" -ne 0 ] || printf '%s\n' "$out" | grep -E 'Type Error|parse' >/dev/null; then
         echo "  HATA $ad: tani beklenmedi, $n geldi"; printf '%s\n' "$out" | sed 's/^/      /'; hata=1; fi ;;
  esac
}
AC='int[] ts = []; for (int i = 0; i < 4; i++) { push(ts, thread_create(w, i)); }
for (int i = 0; i < 4; i++) { thread_join(ts[i]); }'

# ---- YARIS -------------------------------------------------------------
sina Y push_iki_isci <<T
// G: g
array g = [];
func w(id) { push(g, id); return 0; }
$AC
T
sina Y push_yontem <<T
// G: g
array g = [];
func w(id) { g.push(id); return 0; }
$AC
T
sina Y pop_iki_isci <<T
// G: g
array g = [1, 2, 3];
func w(id) { pop(g); return 0; }
$AC
T
sina Y sirala <<T
// G: g
int[] g = [3, 2, 1];
func w(id) { sort(g); return 0; }
$AC
T
sina Y sil <<T
// G: g
int[] g = [3, 2, 1];
func w(id) { remove_at(g, 0); return 0; }
$AC
T
sina Y json_anahtar <<T
// G: g
json g = {};
func w(id) { g["k" + toString(id)] = id; return 0; }
$AC
T
sina Y json_degisken_anahtar <<T
// G: g
json g = {};
func w(str id) { g[id] = 1; return 0; }
int a = thread_create(w, "a"); int b = thread_create(w, "b");
thread_join(a); thread_join(b);
T
sina Y json_alan <<T
// G: g
json g = {"n": 0};
func w(id) { g.n = 1; return 0; }
$AC
T
sina Y sayac <<T
// G: g
int g = 0;
func w(id) { g = g + 1; return 0; }
$AC
T
sina Y sayac_bilesik <<T
// G: g
int g = 0;
func w(id) { g += 1; return 0; }
$AC
T
sina Y sayac_artir <<T
// G: g
int g = 0;
func w(id) { g++; return 0; }
$AC
T
sina Y dizgi_atama <<T
// G: g
str g = "";
func w(id) { g = "m" + toString(id); return 0; }
$AC
T
sina Y ayni_eleman <<T
// G: g
int[] g = [0, 0];
func w(id) { g[0] = g[0] + 1; return 0; }
$AC
T
sina Y eleman_artir <<T
// G: g
int[] g = [0, 0];
func w(id) { g[1]++; return 0; }
$AC
T
sina Y yerel_indeks <<T
// G: g
int[] g = [0, 0, 0];
func w(id) { for (int i = 0; i < 3; i++) { g[i] = g[i] + 1; } return 0; }
$AC
T
sina Y ic_cagri <<T
// G: g
array g = [];
func ic(x) { push(g, x); }
func orta(x) { ic(x); }
func w(id) { orta(id); return 0; }
$AC
T
sina Y arguman_kap <<T
// G: g
array g = [];
func ekle(array a, x) { push(a, x); }
func w(id) { ekle(g, id); return 0; }
$AC
T
sina Y takma_ad <<T
// G: g
array g = [];
func w(id) { array a = g; push(a, id); return 0; }
$AC
T
sina Y ic_kap <<T
// G: g
json g = {"l": []};
func w(id) { json a = g["l"]; push(a, id); return 0; }
$AC
T
sina Y iki_farkli_isci <<T
// G: g
array g = [];
func w1(id) { push(g, id); return 0; }
func w2(id) { return len(g); }
int a = thread_create(w1, 1); int b = thread_create(w2, 2);
thread_join(a); thread_join(b);
T
sina Y ana_yazar_isci_okur <<T
// G: g
json g = {};
func w(id) { return g["a"]; }
int a = thread_create(w, 1);
g["a"] = 5;
thread_join(a);
T
sina Y ana_push_isci_push <<T
// G: g
array g = [];
func w(id) { push(g, id); return 0; }
int a = thread_create(w, 1);
push(g, 5);
thread_join(a);
T
sina Y farkli_mutex <<T
// G: g
array g = [];
int m1 = mutex_create(); int m2 = mutex_create();
func w1(id) { mutex_lock(m1); push(g, id); mutex_unlock(m1); return 0; }
func w2(id) { mutex_lock(m2); push(g, id); mutex_unlock(m2); return 0; }
int a = thread_create(w1, 1); int b = thread_create(w2, 2);
thread_join(a); thread_join(b);
T
sina Y yarisi_kilitli <<T
// G: h
int g = 0; int h = 0;
int m = mutex_create();
func w(id) { mutex_lock(m); g = g + 1; mutex_unlock(m); h = h + 1; return 0; }
$AC
T
sina Y erken_donuste_kilit <<T
// G: h
int g = 0; int h = 0;
int m = mutex_create();
func w(id) { mutex_lock(m); if (g > 5) { mutex_unlock(m); return 0; } g = g + 1; mutex_unlock(m); h = 1; return 0; }
$AC
T
sina Y cift_denetim <<T
// G: g
json g = {};
int m = mutex_create();
func w(id) { if (len(g) == 0) { mutex_lock(m); g["a"] = 1; mutex_unlock(m); } return 0; }
$AC
T
sina Y birakilan_isci <<T
// G: g
array g = [];
func w(id) { push(g, id); return 0; }
thread_detach(thread_create(w, 1));
int b = thread_create(w, 2);
thread_join(b);
push(g, 3);
T
sina Y dongude_yazan_ana <<T
// G: g
int g = 0;
func w(id) { return g; }
for (int i = 0; i < 3; i++) { g = i; thread_detach(thread_create(w, i)); }
T
sina Y dizgi_adli_isci <<T
// G: g
array g = [];
func w(id) { push(g, id); return 0; }
int a = thread_create("w", 1); int b = thread_create("w", 2);
thread_join(a); thread_join(b);
T
sina Y isci_icinde_isci <<T
// G: g
array g = [];
func ic(id) { push(g, id); return 0; }
func w(id) { int t = thread_create(ic, id); push(g, 1); thread_join(t); return 0; }
thread_join(thread_create(w, 1));
T
sina Y fonksiyon_icinden <<T
// G: g
array g = [];
func w(id) { push(g, id); return 0; }
func calistir() { int a = thread_create(w, 1); int b = thread_create(w, 2); thread_join(a); thread_join(b); }
calistir();
T
sina Y map_geri_cagri <<T
// G: g
array g = [];
func ekle(x) { push(g, x); return x; }
func w(id) { map([1, 2], ekle); return 0; }
$AC
T
cat > "$TMP/yarismodul.tpr" <<'T'
func modul_ekle(array a, x) { push(a, x); }
T
sina Y modul_fonksiyonu <<T
// G: g
import "yarismodul";
array g = [];
func w(id) { modul_ekle(g, id); return 0; }
$AC
T
sina Y modul_takma_adli <<T
// G: g
import "yarismodul" as ym;
array g = [];
func w(id) { ym.modul_ekle(g, id); return 0; }
$AC
T
sina Y wings_havuz <<'T'
// G: gorulen
import "wings";
array gorulen = [];
func ekle(req) { push(gorulen, 1); return {"n": len(gorulen)}; }
get("/", "ekle");
listen_pool(8080, 4);
T

# ---- TEMIZ -------------------------------------------------------------
sina T join_sonrasi <<T
array g = [];
func w(id) { push(g, id); return 0; }
int t = thread_create(w, 1);
thread_join(t);
print(len(g)); push(g, 2);
T
sina T dongu_join_sonrasi <<T
int g = 0;
int m = mutex_create();
func w(id) { mutex_lock(m); g = g + 1; mutex_unlock(m); return 0; }
$AC
print(g);
T
sina T ilkleme <<T
json g = {}; array h = [];
for (int i = 0; i < 9; i++) { push(h, i); g["k" + toString(i)] = i; }
func w(id) { return len(h) + g["k1"] + h[id]; }
$AC
T
sina T salt_okuma <<T
int[] g = [1, 2, 3];
func w(id) { int s = 0; for (x in g) { s += x; } return s; }
$AC
print(g[0]);
T
sina T kilitli <<T
array g = [];
int m = mutex_create();
func w(id) { mutex_lock(m); push(g, id); if (len(g) > 5) { mutex_unlock(m); return 1; } mutex_unlock(m); return 0; }
int a = thread_create(w, 1); int b = thread_create(w, 2);
mutex_lock(m); print(len(g)); mutex_unlock(m);
thread_join(a); thread_join(b);
T
sina T kilit_sarmalayici <<T
array g = [];
int m = mutex_create();
func kilitle() { mutex_lock(m); }
func coz() { mutex_unlock(m); }
func w(id) { kilitle(); push(g, id); coz(); return 0; }
$AC
T
sina T kilit_try <<T
array g = [];
int m = mutex_create();
func w(id) { mutex_lock(m); try { push(g, id); } catch (e) { print(e); } finally { mutex_unlock(m); } return 0; }
$AC
T
sina T kilit_parametre <<T
array g = [];
int m = mutex_create();
func w(json a) { mutex_lock(a["m"]); push(g, 1); mutex_unlock(a["m"]); return 0; }
int a = thread_create(w, {"m": m}); int b = thread_create(w, {"m": m});
thread_join(a); thread_join(b);
T
sina T thread_yerel <<T
@thread_local int g = 0;
func w(id) { g = g + 1; return g; }
$AC
T
sina T atomik <<T
int g = 0;
func w(id) { atomic_add(g, 1); return 0; }
$AC
print(atomic_load(g));
T
sina T atomik_yayin <<T
json veri = {}; int hazir = 0;
func w(id) { veri["a"] = 1; atomic_store(hazir, 1, "release"); return 0; }
int t = thread_create(w, 1);
while (atomic_load(hazir, "acquire") == 0) { sleep(1); }
print(veri["a"]);
thread_join(t);
T
sina T parca_parca <<T
int[] g = [0, 0, 0, 0];
func w(id) { for (int i = 0; i < 9; i++) { g[id] = g[id] + i; } return 0; }
int[] ts = [];
for (int i = 0; i < len(g); i++) { push(ts, thread_create(w, i)); }
for (int i = 0; i < len(g); i++) { thread_join(ts[i]); print(g[i]); }
T
sina T parca_aralik <<T
int[] g = array_fill(100, 0);
func w(id) { int bas = id * 25; for (int i = bas; i < bas + 25; i++) { g[i] = i; } return 0; }
$AC
T
sina T yerel_golge <<T
array g = [];
func w(id) { array g = []; push(g, id); return len(g); }
$AC
print(len(g));
T
sina T kopya_uzerinde <<T
array g = [1, 2];
func w(id) { array a = clone(g); push(a, id); return len(a); }
$AC
T
sina T sirali_isciler <<T
array g = [];
func w(id) { push(g, id); return 0; }
int a = thread_create(w, 1); thread_join(a);
int b = thread_create(w, 2); thread_join(b);
print(len(g));
T
sina T tek_isci_kendi <<T
array g = [];
func w(id) { for (int i = 0; i < 5; i++) { push(g, i); } return 0; }
int a = thread_create(w, 1);
print("bekle");
thread_join(a);
print(len(g));
T
sina T secilen_isci <<T
int g = 0;
func w(id) { if (id == 0) { g = 7; } return 0; }
$AC
print(g);
T
sina T thread_yok <<T
array g = [];
func w(id) { push(g, id); return 0; }
w(1); w(2); print(len(g));
T
sina T wings_varsayilan <<'T'
import "wings";
array gorulen = [];
func ekle(req) { push(gorulen, 1); return {"n": len(gorulen)}; }
get("/", "ekle");
listen(8080);
T

sina T wings_tek_isci <<'T'
import "wings";
array gorulen = [];
func ekle(req) { push(gorulen, 1); return {"n": len(gorulen)}; }
get("/", "ekle");
serve(8080);
T
sina Y wings_serve_havuz <<'T'
// G: gorulen
import "wings";
array gorulen = [];
func ekle(req) { push(gorulen, 1); return {"n": len(gorulen)}; }
get("/", "ekle");
serve(8080, 4);
T

# ---- BILINEN KOR NOKTALAR ----------------------------------------------
sina K ayni_hash_kovasi <<T
int[] g = [0, 0];
func w(id) { g[id % 2] = g[id % 2] + 1; return 0; }
$AC
T
sina K kapta_fonksiyon <<T
array g = [];
func ekle(x) { push(g, x); }
array fs = [ekle];
func w(id) { var f = fs[0]; f(id); return 0; }
$AC
T

if [ $hata -ne 0 ]; then echo "veri yarisi denetimi DUSTU"; exit 1; fi
echo "veri yarisi denetimi: $say ornek"
