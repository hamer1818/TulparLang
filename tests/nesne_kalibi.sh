#!/usr/bin/env bash
# KALIPLI JSON NESNESI (2026-12-28) — yapi + anlam + pozitif kontrol.
#
# Sabit anahtarli `{...}` literali tek `aot_nesne_kalip` ayirmasiyla kurulur,
# `p["x"]` satir ici okunur; nesne kacmiyorsa LLVM ayirmayi da siler
# (llvm_backend.cpp "KALIPLI JSON NESNESI").
#
#   1. YAPI: literal anahtar basina ekleme cagirmiyor; kacmayan nesnenin
#      ayirmasi O3'ten sonra yok, kacaninki duruyor;
#   2. KAPATMA ANAHTARI: TULPAR_NO_NESNE_KALIP=1 ile eski yol (1'in kontrolu:
#      ayni sayac orada SIFIR DEGIL);
#   3. ANLAM: tests/nesne_kalibi.test.tpr acik/kapali/zehirli geciyor;
#   4. AYIRMA: kacmayan nesne dongusu bellek buyutmuyor, tutulan nesne eski
#      yoldan az yer tutuyor; mem_stats okuyan programda ayirma silinmiyor;
#   5. POZITIF KONTROL: TULPAR_NESNE_KALIP_SINAMA=konum (anahtar denetimi
#      atlanir) anlam testini KIRMIZIYA ceviriyor.
#
#   tests/nesne_kalibi.sh [tulpar_yolu]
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

cat > "$TMP/y.tpr" <<'EOF'
json g = [];
func p_yerel(int n): int {
    int s = 0;
    for (int i = 0; i < n; i++) { json p = {"x": i, "y": i + 1, "ad": "a"}; s = s + p["x"] + p["y"]; }
    return s;
}
func p_yaz(int n): int {
    int s = 0;
    for (int i = 0; i < n; i++) { json p = {"x": i, "y": 0}; p["y"] = i * 2; s = s + p["y"]; }
    return s;
}
func p_kacan(int n) { for (int i = 0; i < n; i++) { json p = {"x": i, "y": 1}; push(g, p); } }
func p_yinelenen(int i): int { json p = {"a": i, "a": 2}; return p["a"]; }
p_kacan(3);
print(p_yerel(10), p_yaz(10), g, p_yinelenen(5));
EOF
cat > "$TMP/b.tpr" <<'EOF'
json g = [];
int a0 = mem_stats()["heap_in_use"];
int u0 = mem_stats()["untracked_objects"];
for (int i = 0; i < 20000; i++) { json p = {"x": i, "y": i, "ad": "a", "z": 1.5}; push(g, p); }
int a1 = mem_stats()["heap_in_use"];
int u1 = mem_stats()["untracked_objects"];
int w = arena_save();
int r0 = mem_stats()["region_objects"];
for (int i = 0; i < 1000; i++) { json t = {"x": i}; }
int r1 = mem_stats()["region_objects"];
arena_drop(w);
print(a0 < 0 ? -1 : (a1 - a0) / 20000, u1 - u0 >= 20000, r1 - r0 >= 1000);
EOF

cat > "$TMP/h1.tpr" <<'EOF'
json p = {"x": [1]};
p["x"] = [1, 2];

print(p["x"]["y"]);
EOF
cat > "$TMP/h2.tpr" <<'EOF'
json p = {"x": 1};
var q = [1];

q["x"] = p["x"];
EOF

derle() { # cikti kaynak [ortam...]
  local out="$1" src="$2"; shift 2
  (cd "$TMP" && env TULPAR_AOT_NOCACHE=1 "$@" "$TUL" build "$src" "$out" > "$out.log" 2>&1) &&
    { [ -e "$TMP/$out" ] || [ -e "$TMP/$out.exe" ]; }
}
kos() { (cd "$TMP" && env LC_ALL=C "${@:2}" "./$1" 2>&1); }

cp "$ROOT/tests/nesne_kalibi.test.tpr" "$TMP/a.tpr"
derle on y.tpr TULPAR_AOT_EMIT_LL_PRE=1 TULPAR_AOT_EMIT_LL=1 &
derle off y.tpr TULPAR_AOT_EMIT_LL_PRE=1 TULPAR_AOT_EMIT_LL=1 TULPAR_NO_NESNE_KALIP=1 &
wait
derle b1 b.tpr & derle b0 b.tpr TULPAR_NO_NESNE_KALIP=1 &
wait
derle a1 a.tpr & derle a0 a.tpr TULPAR_NO_NESNE_KALIP=1 &
derle s1 a.tpr TULPAR_NESNE_KALIP_SINAMA=konum &
wait
for h in h1 h2; do derle $h.1 $h.tpr & derle $h.0 $h.tpr TULPAR_NO_NESNE_KALIP=1 & done
wait

# 1-2. yapi. say <ll> <desen> <fonksiyonlar...>: desenin gectigi fonksiyonlar.
say() {
  local ll="$1" desen="$2" f g r=""; shift 2
  for f in "$@"; do
    g=$(sed -n "/^define .*@\(tn\{0,1\}_\)\{0,1\}$f\(\.[nf]\)\{0,1\}(/,/^}/p" "$ll")
    [ -n "$g" ] || { r="$r $f:govde-yok"; continue; }
    if grep -q "$desen" <<<"$g"; then r="$r $f"; fi
  done
  echo "$r"
}
ekle="call .*@\(vm_object_set_aot_wrapper\|vm_allocate_object_aot_wrapper\)("
kalip="call .*@aot_nesne_kalip("
if [ ! -s "$TMP/on.pre.ll" ] || [ ! -s "$TMP/off.pre.ll" ] || [ ! -s "$TMP/on.ll" ]; then
  dustu "IR dokumu yok: $(tail -2 "$TMP/on.log")"
else
  r=$(say "$TMP/on.pre.ll" "$ekle" p_yerel p_yaz p_kacan); r2=$(say "$TMP/on.pre.ll" "$kalip" p_yerel p_yaz p_kacan)
  if [ -z "$r" ] && [ "$(wc -w <<<"$r2")" -eq 3 ]; then gecti "literal tek ayirmayla kuruluyor (anahtar basina cagri yok)"
  else dustu "literal eski yolda:$r / kalipli:$r2"; fi
  r=$(say "$TMP/on.ll" "$kalip\|$ekle" p_yerel p_yaz); r2=$(say "$TMP/on.ll" "$kalip" p_kacan)
  if [ -z "$r" ]; then gecti "kacmayan nesnenin ayirmasi O3'te silindi"; else dustu "ayirma duruyor:$r"; fi
  if [ "$r2" = " p_kacan" ]; then gecti "kacan nesnenin ayirmasi duruyor (sayac calisiyor)"; else dustu "kacan nesne: '$r2'"; fi
  r=$(say "$TMP/on.pre.ll" "$kalip" p_yinelenen)
  if [ -z "$r" ]; then gecti "yinelenen anahtarli literal eski yolda"; else dustu "yinelenen anahtar kalipla kuruldu:$r"; fi
  r=$(say "$TMP/off.pre.ll" "$ekle" p_yerel p_yaz p_kacan)
  if [ "$(wc -w <<<"$r")" -eq 3 ] && ! grep -q "govde-yok" <<<"$r" && ! grep -q "$kalip" "$TMP/off.pre.ll"; then
    gecti "TULPAR_NO_NESNE_KALIP=1: hepsi eski yolda (sayac calisiyor)"
  else dustu "kapali derlemede beklenen eski yol yok:$r"; fi
fi
c1=$(kos on); c0=$(kos off)
if [ -n "$c1" ] && [ "$c1" = "$c0" ]; then gecti "yapi programi: cikti ayni"; else dustu "cikti farkli: '$c1' != '$c0'"; fi

# 3. anlam
r1=$(kos a1); e1=$?
r0=$(kos a0); e0=$?
rz=$(kos a1 TULPAR_ARENA_ZEHIR=1); ez=$?
if [ $e1 = 0 ] && [ $e0 = 0 ] && [ $ez = 0 ] && [ "$r1" = "$r0" ] && [ "$r1" = "$rz" ] && grep -q "Fail: 0" <<<"$r1"; then
  gecti "anlam testi acik, kapali ve zehirli arenayla geciyor, cikti ayni"
else dustu "anlam testi (acik=$e1 kapali=$e0 zehirli=$ez): $(grep -m3 -i "fail" <<<"$r1$rz")"; fi

h=""
for i in h1 h2; do
  x1=$(kos $i.1); x0=$(kos $i.0)
  [ "$x1" = "$x0" ] && grep -q "$i.tpr:4" <<<"$x1" || h="$h $i:'$x1'"
done
if [ -z "$h" ]; then gecti "yavas yolun hatasi eski metin ve satirla"; else dustu "hata yeri:$h"; fi

# 4. ayirma
read -r b1 u1 g1 <<<"$(kos b1 | tr -d '\r')"; read -r b0 u0 g0 <<<"$(kos b0 | tr -d '\r')"
if [ "$u1 $g1" = "true true" ] && [ "$u0 $g0" = "true true" ]; then gecti "mem_stats okuyan programda nesne sayaci dogru (ayirma silinmiyor)"
else dustu "mem_stats sayaci: acik '$u1 $g1' kapali '$u0 $g0'"; fi
if [ "${b1:-x}" = "-1" ]; then echo "  atlandi  nesne basina bellek: heap_in_use bu platformda yok"
elif [ "${b1:-0}" -gt 0 ] 2>/dev/null && [ "$b1" -lt $((b0 * 6 / 10)) ]; then gecti "tutulan 4 anahtarli nesne $b0 -> $b1 bayt"
else dustu "nesne basina bellek: acik '${b1:-}' kapali '${b0:-}' (esik: %60)"; fi

# 5. pozitif kontrol
if [ ! -e "$TMP/s1" ] && [ ! -e "$TMP/s1.exe" ]; then dustu "sabotaj derlenmedi"
elif kos s1 > "$TMP/s.txt"; then dustu "sabotaj (anahtar denetimsiz konum) YAKALANMADI"
elif grep -q "FAIL konum tahmini" "$TMP/s.txt"; then gecti "pozitif kontrol: denetimsiz konum sabotaji kirmizi"
else dustu "sabotaj beklenen testi dusurmedi: $(tail -2 "$TMP/s.txt")"; fi

echo
if [ $fail = 0 ]; then echo "nesne_kalibi: $n_gecti denetim gecti"; else echo "nesne_kalibi: BASARISIZ"; fi
exit $fail
