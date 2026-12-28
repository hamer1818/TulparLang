#!/usr/bin/env bash
# BOOL DIZILERI KUTUSUZ (2026-12-28) — depo + yapi + anlam + pozitif kontrol.
#
# Butun elemanlari bool olan dizi eleman basina 1 bayt tutar (ARR_ELEM_BOOL;
# eskiden 16, kutulu VMValue); okuma, yazma ve push satir ici.
#
#   1. DEPO: persist() deposunu oldugu gibi kopyalar, mem_stats()
#      ["persist_bytes"] artisi eleman basina bayti verir; karisik dizi 16'da.
#   2. KAPATMA: TULPAR_NO_BOOL_DIZI=1 calisirken hepsini 16'ya dondurur (1'in
#      kontrolu), derlerken satir ici yollari kaldirir (3'un kontrolu).
#   3. YAPI: kanitli dongude tek i8 erisimi, bekcili erisimde arr.bool /
#      set.bool, `bool[]` parametreli govdenin `.s`si, push_bool, i8 tablo;
#      `int[]` bildirilmis adda bool blogu YOK (sicak int kodu buyumesin).
#   4. ANLAM: tests/bool_dizisi.test.tpr derleme x calisma dort kipte ayni.
#   5. POZITIF KONTROL: TULPAR_BOOL_DIZI_SINAMA=etiket / =takma anlam testini
#      KIRMIZIYA ceviriyor.
#
#   tests/bool_dizisi.sh [tulpar_yolu]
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
bool[] p = [];
for (int i = 0; i < n; i++) { push(p, i % 3 == 0); }
boy("push", p);
boy("fill", array_fill(n, false));
boy("json", fromJson(toJson(p)));
bool[] d = [];
for (x in p) { push(d, x); }
boy("forin", d);
bool[] w = array_fill(n, true);
for (int i = 0; i < len(w); i++) { w[i] = p[i]; }
w[4] = p[5];
boy("yazma", w);
boy("sort", sort(w));
json k = [];
for (int i = 0; i < n; i++) { push(k, true); }
k[7] = 1;
boy("karisik", k);
EOF
cat > "$TMP/y.tpr" <<'EOF'
func y_kanit(int n): int {
    bool[] a = array_fill(n, false);
    int c = 0;
    for (int i = 0; i < len(a); i++) { a[i] = i > 3; }
    for (int i = 0; i < len(a); i++) { if (a[i]) { c++; } }
    return c;
}
func y_param(bool[] g, int[] s, int i): int { if (g[i]) { return 0; } g[i] = true; return 1 + y_param(g, s, s[i]); }
func y_bekci(json g, int i, bool v): bool { g[i] = v; return g[i]; }
func y_int(int i, int v): int { int[] q = [4, 5, 6]; q[i] = v; return q[i]; }
func y_push(int n): int { bool[] b = []; for (int i = 0; i < n; i++) { push(b, i % 2 == 0); } return len(b); }
func y_tablo(): bool { bool[] t = [true, false, true]; return t[1]; }
print(y_kanit(10), y_param([false, false, false], [1, 2, 0], 0), y_bekci([true, true], 1, false), y_int(1, 9), y_push(7), y_tablo());
EOF

derle() { # cikti kaynak [ortam...]
  local out="$1" src="$2"; shift 2
  (cd "$TMP" && env TULPAR_AOT_NOCACHE=1 "$@" "$TUL" build "$src" "$out" > "$out.log" 2>&1) &&
    { [ -e "$TMP/$out" ] || [ -e "$TMP/$out.exe" ]; }
}
kos() { (cd "$TMP" && env LC_ALL=C "${@:2}" "./$1" 2>&1 | tr -d '\r'); }

cp "$ROOT/tests/bool_dizisi.test.tpr" "$TMP/a.tpr"
derle d d.tpr & derle on y.tpr TULPAR_AOT_EMIT_LL_PRE=1 &
derle off y.tpr TULPAR_AOT_EMIT_LL_PRE=1 TULPAR_NO_BOOL_DIZI=1 &
wait
derle a1 a.tpr & derle a0 a.tpr TULPAR_NO_BOOL_DIZI=1 &
derle s1 a.tpr TULPAR_BOOL_DIZI_SINAMA=etiket & derle s2 a.tpr TULPAR_BOOL_DIZI_SINAMA=takma &
wait

# 1-2. depo
bek="push=1 fill=1 json=1 forin=1 yazma=1 sort=1 karisik=16 "
g=$(kos d | tr '\n' ' ')
[ "$g" = "$bek" ] && gecti "depo: 1 bayt/eleman, karisik dizi 16" ||
  { dustu "depo beklenen boyda degil"; echo "    beklenen: $bek"; echo "    gorulen : $g"; }
bek="push=16 fill=16 json=16 forin=16 yazma=16 sort=16 karisik=16 "
g=$(kos d TULPAR_NO_BOOL_DIZI=1 | tr '\n' ' ')
[ "$g" = "$bek" ] && gecti "pozitif kontrol: TULPAR_NO_BOOL_DIZI=1 ile hepsi 16 bayt" ||
  { dustu "kapatma anahtari depoyu degistirmiyor"; echo "    beklenen: $bek"; echo "    gorulen : $g"; }

# 3. yapi. govde <ll> <fonksiyon.ek>
govde() { sed -n "/^define .*@$2(/,/^}/p" "$TMP/$1.pre.ll"; }
if [ ! -s "$TMP/on.pre.ll" ] || [ ! -s "$TMP/off.pre.ll" ]; then
  dustu "IR dokumu yok: $(tail -2 "$TMP/on.log")"
else
  k=$(govde on "t_y_kanit\.n")
  if grep -q "pbl[0-9]* = load i8" <<<"$k" && grep -q "store i8" <<<"$k"; then gecti "kanitli dongu: sinavsiz i8 okuma ve yazma"
  else dustu "kanitli dongude i8 erisimi yok"; fi
  s=$(govde on "t_y_param\.s")
  if grep -q "pin.zx" <<<"$s" && ! grep -q "arr.slow\|set.slow" <<<"$s"; then gecti "bool[] parametre: sabit sekilli govde (.s), genel yol yok"
  else dustu "t_y_param.s yok ya da genel yol iceriyor"; fi
  b=$(sed -n '/@t_y_bekci/,/^}/p' "$TMP/on.pre.ll")
  if grep -q "^arr.bool" <<<"$b" && grep -q "^set.bool" <<<"$b"; then gecti "bekcili erisim (json): satir ici bool dali"
  else dustu "bekcili yolda bool dali yok"; fi
  i=$(sed -n '/^define .*y_int/,/^}/p' "$TMP/on.pre.ll")
  if [ -n "$i" ] && ! grep -q "^arr.bool\|^set.bool" <<<"$i"; then gecti "int[] adinda bool blogu yok"
  else dustu "int[] erisimi bool blogu tasiyor (ya da govde yok)"; fi
  if grep -q "call void @tulpar.push_bool(" "$TMP/on.pre.ll" && grep -q '@dizi.sabit.*constant \[3 x i8\]' "$TMP/on.pre.ll"; then
    gecti "push satir ici, sabit literal i8 tablodan"
  else dustu "push_bool / i8 tablo eksik"; fi
  if ! grep -q "push_bool\|arr.bool\|set.bool\|pbl[0-9]* = load\|\[3 x i8\] c\"\\\\01\\\\00\\\\01\"\|t_y_param\.s" "$TMP/off.pre.ll"; then
    gecti "TULPAR_NO_BOOL_DIZI=1: hicbiri yok"
  else dustu "kapali derlemede bool yolu var"; fi
fi
c1=$(kos on); c0=$(kos off)
if [ "$c1" = "6 3 false 9 7 false" ] && [ "$c1" = "$c0" ]; then gecti "yapi programi: cikti dogru ve ayni"
else dustu "yapi programi: '$c1' / '$c0'"; fi

# 4. anlam
ref=$(kos a1)
if grep -q "Fail: 0" <<<"$ref"; then
  gecti "anlam testi geciyor"
  for k in "a1 TULPAR_NO_BOOL_DIZI=1" "a1 TULPAR_NO_SAYI_DIZI=1" "a0 TULPAR_NO_BOOL_DIZI=0" "a0 TULPAR_NO_BOOL_DIZI=1"; do
    set -- $k
    r=$(kos "$1" "$2")
    [ "$r" = "$ref" ] && gecti "ayni cikti: $k" || dustu "cikti farkli ($k): $(grep -o "FAIL.*" <<<"$r" | head -c 300)"
  done
else
  dustu "anlam testi: $(grep -o "FAIL.*" <<<"$ref" | head -c 300)"
fi

# 5. pozitif kontrol
for s in s1:etiket s2:takma; do
  if [ ! -e "$TMP/${s%%:*}" ] && [ ! -e "$TMP/${s%%:*}.exe" ]; then dustu "sabotaj ${s##*:} derlenmedi"; continue; fi
  if kos "${s%%:*}" > "$TMP/s.txt"; then dustu "sabotaj ${s##*:} YAKALANMADI"
  else gecti "pozitif kontrol: ${s##*:} sabotaji kirmizi"; fi
done

echo
if [ $fail = 0 ]; then echo "bool_dizisi: $n_gecti denetim gecti"; else echo "bool_dizisi: BASARISIZ"; fi
exit $fail
