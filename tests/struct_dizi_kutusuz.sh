#!/usr/bin/env bash
# Struct dizisi kaliplari KUTULAMADAN derleniyor mu (2026-12-25)?
#
# `f(ps[i])` elemani string anahtarli nesneye kutulayip geri aciyordu (C'nin
# 146 kati), `ps[i].x += e` her islemde vm_binary_op cagiriyordu. Ikisinin de
# CIKTISI dogruydu; anlam testi bunu goremez. Burada O3 sonrasi IR'da ilgili
# fonksiyonun govdesi okunur. Pozitif kontrol: `var` dizisinde ayni kaliplar
# KUTULU kalir — tarayici onlari gormuyorsa hicbir sey olcmuyor demektir.
#   tests/struct_dizi_kutusuz.sh [tulpar_yolu]
set -u
cd "$(dirname "$0")/.."
T="${1:-./tulpar}"
W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
export LC_ALL=C TULPAR_AOT_NOCACHE=1 TULPAR_AOT_EMIT_LL=1
cat > "$W/k.tpr" <<'TPR'
struct P { float x; float y; int k; }
func uz(P a, P b): float { float dx = a.x - b.x; float dy = a.y - b.y; return dx * dx + dy * dy; }
func cagri(P[] ps): float { float t = 0.0; for (int i = 1; i < len(ps); i++) { t = t + uz(ps[i], ps[i - 1]); } return t; }
func bilesik(P[] ps): float { for (int i = 0; i < len(ps); i++) { ps[i].x += 0.5; ps[i].k++; ps[i].y *= 2; } return ps[0].x; }
func gez(P[] ps): float { float t = 0.0; for (p in ps) { t = t + p.x * p.y; } return t; }
func kutulu(json ds): float { float t = 0.0; for (int i = 0; i < len(ds); i++) { P p = ds[i]; ds[i].x += 0.5; t = t + p.x; } return t; }
P[] ps = []; var ds = [];
for (int i = 0; i < 10; i++) { P p = { x: 1.0, y: 2.0, k: i }; push(ps, p); push(ds, p); }
print(cagri(ps), bilesik(ps), gez(ps), kutulu(ds));
TPR
"$T" build "$W/k.tpr" "$W/k" > "$W/log" 2>&1 || { echo "FAIL: derlenmedi"; cat "$W/log"; exit 1; }
[ -f "$W/k.ll" ] || { echo "FAIL: IR dosyasi yok ($W/k.ll)"; exit 1; }
CIKTI="$("$W/k")"
[ "$CIKTI" = "0 1.5 60 10" ] || { echo "FAIL: cikti '$CIKTI' (beklenen '0 1.5 60 10')"; exit 1; }
# Fonksiyonun butun govdeleri (kutulu giris, .f, .n).
govde() { awk -v n="@t_$1" '/^define /{p = index($0, n "(") || index($0, n ".")} p{print} /^}/{p = 0}' "$W/k.ll"; }
KUTU='aot_struct_obj_new|vm_object_set|vm_binary_op|vm_get_element|vm_set_element|aot_struct_unpack'
hata=0
for f in cagri bilesik gez; do
  g="$(govde $f)"
  [ -n "$g" ] || { echo "FAIL: $f govdesi IR'da bulunamadi"; hata=1; continue; }
  n=$(printf '%s\n' "$g" | grep -E 'call ' | grep -cE "$KUTU")
  if [ "$n" = 0 ]; then echo "PASS $f: kutulu cagri yok"; else echo "FAIL $f: $n kutulu cagri"; hata=1; fi
done
n=$(govde kutulu | grep -E 'call ' | grep -cE "$KUTU")
if [ "$n" -gt 0 ]; then echo "PASS pozitif kontrol: var dizisinde $n kutulu cagri goruldu"; else echo "FAIL pozitif kontrol: tarayici kutulu cagriyi gormuyor"; hata=1; fi
exit $hata
