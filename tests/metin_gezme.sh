#!/usr/bin/env bash
# METIN GEZME (2026-12-28) — yapi + anlam + pozitif kontrol.
#
# `t[i]`, `ord(t[i])`, `t[i] == "x"`, `c < "a"`, `len(t)`, `chr(k)` runtime
# cagrisi degil satir ici kod uretir (llvm_backend.cpp "METIN GEZME").
#
#   1. YAPI: `str` parametre / yerel / global / yakalanan / for-in uzerinde
#      `t[i]` dizi yoluna (arr.chk) girmiyor; ord/chr/== cagrisiz;
#   2. KAPATMA ANAHTARI: TULPAR_NO_METIN_GEZ=1 ile eski yol (1'in kontrolu:
#      ayni sayac orada SIFIR DEGIL);
#   3. ANLAM: tests/metin_gezme.test.tpr acik/kapali geciyor, cikti ayni;
#   4. AYIRMA: `t[i]` ve tek harflik substring dongusu arena buyutmuyor;
#   5. POZITIF KONTROL: TULPAR_METIN_GEZ_SINAMA=sinir (bir fazla) ve =isaret
#      (isaretli bayt) anlam testini KIRMIZIYA ceviriyor.
#
#   tests/metin_gezme.sh [tulpar_yolu]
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
str g = "global metin";
func p_deger(str t, int i): str { return t[i]; }
func p_ord(str t, int i): int { return ord(t[i]); }
func p_ord2(str t, int i): int { return ord(t, i); }
func p_esit(str t, int i): bool { return t[i] == "a"; }
func p_yerel(int i): str { str y = g + "!"; return y[i]; }
func p_global(int i): str { return g[i]; }
func p_forin(str t): int { int n = 0; for (c in t) { if (c == "a") { n = n + 1; } } return n; }
func p_kapanis(str t): str { int k = 0; var f = () => { k = k + 1; return t[k]; }; return f(); }
func p_sabit(str c): bool { return c == "abc" || c != "a"; }
func p_chr(int k): str { return chr(k); }
print(p_deger(g, 1), p_ord(g, 2), p_ord2(g, 2), p_esit(g, 4), p_yerel(3), p_global(0), p_forin(g), p_kapanis(g), p_sabit("a"), p_chr(65));
EOF
cat > "$TMP/b.tpr" <<'EOF'
str t = "abcdefghij";
int n = 0;
json s0 = mem_stats();
int once = s0["arena_used"];
for (int i = 0; i < 200000; i++) {
    str c = t[i % 10];
    if (c == "a" || substring(t, i % 10, i % 10 + 1) == "b") { n = n + 1; }
}
json s1 = mem_stats();
int sonra = s1["arena_used"];
print(n, sonra - once < 4096);
EOF

derle() { # cikti kaynak [ortam...]
  local out="$1" src="$2"; shift 2
  (cd "$TMP" && env TULPAR_AOT_NOCACHE=1 "$@" "$TUL" build "$src" "$out" > "$out.log" 2>&1) &&
    { [ -e "$TMP/$out" ] || [ -e "$TMP/$out.exe" ]; }
}
kos() { (cd "$TMP" && env LC_ALL=C "${@:2}" "./$1" 2>&1); }

cp "$ROOT/tests/metin_gezme.test.tpr" "$TMP/a.tpr"
derle on y.tpr TULPAR_AOT_EMIT_LL_PRE=1 & derle off y.tpr TULPAR_AOT_EMIT_LL_PRE=1 TULPAR_NO_METIN_GEZ=1 &
derle b1 b.tpr TULPAR_NO_DONGU_GERI=1 &   # dongu geri almasi gizlemesin
wait
derle a1 a.tpr & derle a0 a.tpr TULPAR_NO_METIN_GEZ=1 &
derle s1 a.tpr TULPAR_METIN_GEZ_SINAMA=sinir & derle s2 a.tpr TULPAR_METIN_GEZ_SINAMA=isaret &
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
erisim="p_deger p_ord p_esit p_yerel p_global p_forin"
cagrisiz="p_ord2 p_sabit p_chr"
if [ ! -s "$TMP/on.pre.ll" ] || [ ! -s "$TMP/off.pre.ll" ]; then
  dustu "IR dokumu yok: $(tail -2 "$TMP/on.log")"
else
  r=$(say "$TMP/on.pre.ll" "^arr.chk" $erisim)
  if [ -z "$r" ]; then gecti "t[i] dizi yoluna girmiyor (parametre/yerel/global/for-in)"; else dustu "t[i] hala genel yolda:$r"; fi
  r=$(say "$TMP/on.pre.ll" "call .*@\(aot_ord_ptr\|aot_chr_ptr\|vm_binary_op\)(" $cagrisiz)
  if [ -z "$r" ]; then gecti "ord(t, i), c == \"abc\", chr(k): cagri yok"; else dustu "hala runtime cagrisi:$r"; fi
  # kapanis govdesi: adi sirayla uretiliyor, butun modulde ara
  if ! grep -q "^arr.chk" "$TMP/on.pre.ll"; then gecti "kapanisin yakaladigi metin de satir ici"
  else dustu "programda hala dizi yoluna giren t[i] var (kapanis)"; fi
  # -eq: BSD wc sayiyi bosluk dolgulu yaziyor (macOS)
  r=$(say "$TMP/off.pre.ll" "^arr.chk" $erisim); r2=$(say "$TMP/off.pre.ll" "call .*@\(aot_ord_ptr\|aot_chr_ptr\|vm_binary_op\)(" $cagrisiz)
  if [ "$(wc -w <<<"$r")" -eq 6 ] && [ "$(wc -w <<<"$r2")" -eq 3 ] && ! grep -q "govde-yok" <<<"$r$r2"; then
    gecti "TULPAR_NO_METIN_GEZ=1: hepsi eski yolda (sayac calisiyor)"
  else dustu "kapali derlemede beklenen eski yol yok:$r /$r2"; fi
fi
c1=$(kos on); c0=$(kos off)
if [ -n "$c1" ] && [ "$c1" = "$c0" ]; then gecti "yapi programi: cikti ayni"; else dustu "cikti farkli: '$c1' != '$c0'"; fi

# 3. anlam
r1=$(kos a1); e1=$?
r0=$(kos a0); e0=$?
if [ $e1 = 0 ] && [ $e0 = 0 ] && [ "$r1" = "$r0" ] && grep -q "Fail: 0" <<<"$r1"; then
  gecti "anlam testi acik ve kapali geciyor, cikti ayni"
else dustu "anlam testi (acik=$e1 kapali=$e0): $(grep -m3 -i "fail" <<<"$r1")"; fi

# 4. ayirma
c=$(kos b1 | tr -d '\r')
if [ "$c" = "40000 true" ]; then gecti "200 bin harf okumasi arena buyutmuyor"; else dustu "ayirma: '$c' (beklenen '40000 true')"; fi

# 5. pozitif kontrol
for s in s1:sinir s2:isaret; do
  if [ ! -e "$TMP/${s%%:*}" ] && [ ! -e "$TMP/${s%%:*}.exe" ]; then dustu "sabotaj ${s##*:} derlenmedi"; continue; fi
  if kos "${s%%:*}" > "$TMP/s.txt"; then dustu "sabotaj ${s##*:} YAKALANMADI"
  else gecti "pozitif kontrol: ${s##*:} sabotaji kirmizi"; fi
done

echo
if [ $fail = 0 ]; then echo "metin_gezme: $n_gecti denetim gecti"; else echo "metin_gezme: BASARISIZ"; fi
exit $fail
