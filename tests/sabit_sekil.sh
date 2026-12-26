#!/usr/bin/env bash
# SABIT SEKILLI GOVDE `t_<ad>.s` (2026-12-26) — yapi + anlam + pozitif kontrol.
#
# `int[]` parametresinin kutusuz 32-bit depoda oldugu bir kez, giriste
# sinaniyor; govde ve kendi cagrilari diziyi degistiremeyecegi kanitliysa
# (llvm_num_types.cpp num_pin_plan) `.s` kosuyor: her erisimde tek sinir
# sinavi (bkz. llvm_backend.cpp "SABIT SEKILLI GOVDE").
#
# Kapi:
#   1. YAPI (optimizasyon oncesi IR): uygun govdelerde `.s` var ve `.s` kendini
#      DOGRUDAN cagiriyor; sekli degistirebilecek govdelerde `.s` YOK;
#   2. KAPATMA ANAHTARI: TULPAR_NO_SABIT_SEKIL=1 ile hicbir `.s` yok;
#   3. ANLAM: tests/sabit_sekil.test.tpr acik/kapali geciyor, cikti ayni;
#   4. YUMUSAK KIP (TULPAR_SOFT_RUNTIME=1: sinir disi hata geri doner): cikti
#      `.s`siz derlemeyle ayni;
#   5. POZITIF KONTROL: TULPAR_SABIT_SEKIL_SINAMA=sinir (sinav bir fazla) ve
#      =genislik (64-bit depo da `.s`ye) anlam testini KIRMIZIYA ceviriyor.
#
#   tests/sabit_sekil.sh [tulpar_yolu]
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
int g_say = 0;
func oz(int[] a, int lo, int hi) { if (lo < hi) { a[lo] = a[hi]; oz(a, lo + 1, hi - 1); } }
func tekpar(int[] a) { for (int i = 1; i < len(a); i++) { int t = a[i]; a[i] = a[i - 1]; a[i - 1] = t; } }
func cagiran(int[] a, int n) { for (int i = 0; i < n; i++) { oz(a, 0, i); } }
func buyur(int[] a, int n) { for (int i = 0; i < n; i++) { a[i] = a[i] * 3; } }
func iter(int[] a, int n) { for (int i = 0; i < n; i++) { push(a, a[i]); } }
func kacar(int[] a, int n) { var b = a; for (int i = 0; i < n; i++) { b[i] = 5000000000; g_say = g_say + a[i]; } }
func param(int[] a, int n, int v) { for (int i = 0; i < n; i++) { a[i] = v; } }
func aracili(int[] a, int n) { for (int i = 0; i < n; i++) { g_say = g_say + a[i]; buyur(a, 1); } }
int[] a = array_fill(8, 2);
oz(a, 0, 7); tekpar(a); cagiran(a, 8); buyur(a, 8); param(a, 8, 5); aracili(a, 3); iter(a, 3); kacar(a, 8);
print(a, g_say);
EOF

derle() { # cikti kaynak [ortam...]
  local out="$1" src="$2"; shift 2
  (cd "$TMP" && env TULPAR_AOT_NOCACHE=1 "$@" "$TUL" build "$src" "$out" > "$out.log" 2>&1) &&
    [ -e "$TMP/$out" ]
}

# 1. yapi
derle on y.tpr TULPAR_AOT_EMIT_LL_PRE=1
LL="$TMP/on.pre.ll"
if [ ! -s "$LL" ]; then
  dustu "IR dokumu yok: $(tail -2 "$TMP/on.log")"
else
  eksik=""
  for f in oz tekpar cagiran; do grep -q "^define internal .*@t_$f\.s(" "$LL" || eksik="$eksik $f"; done
  [ -z "$eksik" ] && gecti "uygun govdelerde .s var (oz, tekpar, cagiran)" || dustu ".s eksik:$eksik"
  fazla=""
  for f in buyur iter kacar param aracili; do grep -q "@t_$f\.s(" "$LL" && fazla="$fazla $f"; done
  [ -z "$fazla" ] && gecti "sekli degistirebilecek govdelerde .s yok" || dustu "olmamasi gereken .s:$fazla"
  govde() { sed -n "/^define internal .*@t_$1\.s(/,/^}/p" "$LL"; }
  g_oz=$(govde oz); g_cag=$(govde cagiran)
  if grep -q "call .*@t_oz\.s(" <<<"$g_oz" && grep -q "call .*@t_oz\.s(" <<<"$g_cag" &&
     ! grep -q "call .*@t_oz\.[nf](" <<<"$g_oz"; then
    gecti ".s icinden cagri dogrudan .s'ye (yeniden sinav yok)"
  else
    dustu ".s icindeki cagri genel govdeye gidiyor"
  fi
fi

# 2. anahtar
derle off y.tpr TULPAR_AOT_EMIT_LL_PRE=1 TULPAR_NO_SABIT_SEKIL=1
if [ -s "$TMP/off.pre.ll" ] && ! grep -q "^define internal .*\.s(" "$TMP/off.pre.ll"; then
  gecti "TULPAR_NO_SABIT_SEKIL=1: .s yok"
else
  dustu "kapali derlemede .s var (ya da dokum yok)"
fi
if [ "$("$TMP/on" 2>&1)" = "$("$TMP/off" 2>&1)" ]; then gecti "yapi programi: cikti ayni"
else dustu "yapi programi: cikti farkli"; fi

# 3-5. anlam (derlemeler birbirinden bagimsiz: paralel)
cp "$ROOT/tests/sabit_sekil.test.tpr" "$TMP/a.tpr"
derle a1 a.tpr & derle a0 a.tpr TULPAR_NO_SABIT_SEKIL=1 &
derle s1 a.tpr TULPAR_SABIT_SEKIL_SINAMA=sinir & derle s2 a.tpr TULPAR_SABIT_SEKIL_SINAMA=genislik &
wait
kos() { (cd "$TMP" && env LC_ALL=C "${@:2}" "./$1" 2>&1); }
r1=$(kos a1); c1=$?
r0=$(kos a0); c0=$?
if [ $c1 = 0 ] && [ $c0 = 0 ] && [ "$r1" = "$r0" ] && grep -q "Fail: 0" <<<"$r1"; then
  gecti "anlam testi acik ve kapali geciyor, cikti ayni"
else
  dustu "anlam testi (acik=$c1 kapali=$c0): $(grep -m3 -i "fail" <<<"$r1")"
fi
y1=$(kos a1 TULPAR_SOFT_RUNTIME=1); y0=$(kos a0 TULPAR_SOFT_RUNTIME=1)
if [ -n "$y1" ] && [ "$y1" = "$y0" ] && [ "$y1" != "$r1" ]; then
  gecti "yumusak kip: cikti .s'siz derlemeyle ayni"
else
  dustu "yumusak kipte cikti farkli (ya da kip etkisiz)"
fi
for s in "s1 sinir" "s2 genislik"; do
  set -- $s
  if [ ! -x "$TMP/$1" ]; then dustu "sabotaj ($2) derlenmedi"; continue; fi
  kos "$1" > "$TMP/$1.txt"; c=$?
  if [ $c != 0 ]; then gecti "pozitif kontrol: $2 sabotaji kirmizi"
  else dustu "$2 sabotaji YAKALANMADI — anlam testi .s'yi olcmuyor"; fi
done

echo
if [ $fail = 0 ]; then echo "sabit_sekil: $n_gecti denetim gecti"; else echo "sabit_sekil: BASARISIZ"; fi
exit $fail
