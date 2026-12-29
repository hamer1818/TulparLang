#!/usr/bin/env bash
# SABIT BOYLU GLOBAL FLOAT DIZISI (2026-12-26) — yapi + anlam + pozitif kontrol.
#
# `float[] x = array_fill(5, 0.0);` ust duzeyde kuruluyor ve programin hicbir
# kullanimi deposunu degistiremiyorsa (llvm_num_types.cpp
# num_static_float_arrays) eleman deposu `@tpr_sd_x` LLVM global'i oluyor:
# erisimde dizi bicimi sinanmiyor, tek sinir sinavi var.
#
# Kapi:
#   1. YAPI: uygun dizilerde @tpr_sd_ var; depoyu degistirebilecek, turu kesin
#      olmayan ya da bildirimden once anilan dizilerde YOK;
#   2. ERISIM: sabit dizi kullanan govdede bicim sinavi (f64_probe) kalmiyor;
#   3. KAPATMA ANAHTARI: TULPAR_NO_SABIT_DIZI=1 ile hic yok;
#   4. MODUL: import sirasinda ana dosyaya geri giren modul varken (ust duzey
#      kodu ana programdan ONCE kosar) hicbir bildirim aday degil;
#   5. ANLAM: tests/sabit_dizi.test.tpr acik/kapali geciyor, cikti ayni;
#      yumusak kipte de cikti ayni;
#   6. POZITIF KONTROL: TULPAR_SABIT_DIZI_SINAMA=sinir (sinav bir fazla) anlam
#      testini KIRMIZIYA ceviriyor.
#
#   tests/sabit_dizi.sh [tulpar_yolu]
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
float g_top = 0.0;
print(len(h_once));
float[] e_sifir = array_fill(5, 0.0);
float[] e_dolgu = array_fill(4, 2.5);
float[] e_liste = [1.0, -2.0];
float[] h_once = array_fill(3, 0.0);
float[] h_int = array_fill(3, 0.0);
float[] h_push = array_fill(3, 0.0);
float[] h_arg = array_fill(3, 0.0);
float[] h_ata = array_fill(3, 0.0);
float[] h_kacar = array_fill(3, 0.0);
float[] h_golge = array_fill(3, 0.0);
float[] h_param = array_fill(3, 0.0);
float[] h_lambda = array_fill(3, 0.0);
float[] h_forin = array_fill(3, 0.0);
float[] e_artir = array_fill(3, 0.0);
float[] h_buyuk = array_fill(5000000, 0.0);
func adim(float dt) {
    for (int i = 0; i < 5; i++) {
        for (int j = i + 1; j < 5; j++) { float d = e_sifir[i] - e_sifir[j]; e_sifir[i] = e_sifir[i] + d * dt; e_sifir[j] -= d * dt; }
        e_sifir[i] = e_sifir[i] + dt * e_dolgu[i % 4] + e_liste[i % 2];
    }
}
func al(float[] p) { p[0] = 1.0; }
func golge(json h_golge) { h_golge[0] = "x"; }
func param(float v) { h_param[0] = v; }
adim(0.5); print(e_sifir); print(e_dolgu, len(e_liste));
h_int[0] = 1; push(h_push, 1.0); al(h_arg); h_ata = [1.0]; var b = h_kacar; b[0] = "y";
golge([1]); call("param", "z");
var f = () => { h_lambda[0] = 1.0; }; f();
for (v in h_forin) { g_top += v; }
e_artir[0]++; h_buyuk[4999999] = 1.0; h_once[0] = 1.0;
print(h_once, h_int, h_push, h_arg, h_ata, h_kacar, h_golge, h_param, h_lambda, e_artir, h_buyuk[4999999], g_top);
EOF
# modul ust duzeyde ana dosyanin fonksiyonuna giriyor
cat > "$TMP/geri.tpr" <<'EOF'
func modul_ici() { ana_yaz(); }
modul_ici();
EOF
cat > "$TMP/m.tpr" <<'EOF'
float[] m_once = array_fill(3, 0.0);
import "geri";
float[] m_sonra = array_fill(3, 0.0);
func ana_yaz() { try { m_sonra[0] = 5.0; } catch (e) { print("kurulmamis"); } try { m_once[0] = 1.0; } catch (e) { print("kurulmamis"); } }
print(m_once, m_sonra);
EOF

derle() { # cikti kaynak [ortam...]
  local out="$1" src="$2"; shift 2
  (cd "$TMP" && env TULPAR_AOT_NOCACHE=1 "$@" "$TUL" build "$src" "$out" > "$out.log" 2>&1) &&
    [ -e "$TMP/$out" ]
}
kos() { (cd "$TMP" && env LC_ALL=C "${@:2}" "./$1" 2>&1); }

cp "$ROOT/tests/sabit_dizi.test.tpr" "$TMP/a.tpr"
derle on y.tpr TULPAR_AOT_EMIT_LL_PRE=1 & derle off y.tpr TULPAR_AOT_EMIT_LL_PRE=1 TULPAR_NO_SABIT_DIZI=1 &
derle m1 m.tpr TULPAR_AOT_EMIT_LL_PRE=1 & derle m0 m.tpr TULPAR_NO_SABIT_DIZI=1 &
wait
derle a1 a.tpr & derle a0 a.tpr TULPAR_NO_SABIT_DIZI=1 & derle s1 a.tpr TULPAR_SABIT_DIZI_SINAMA=sinir &
wait

# 1-2. yapi
LL="$TMP/on.pre.ll"
if [ ! -s "$LL" ]; then
  dustu "IR dokumu yok: $(tail -2 "$TMP/on.log")"
else
  var=$(sed -n 's/^@tpr_sd_\([a-z_]*\) = .*/\1/p' "$LL" | sort | tr '\n' ' ')
  if [ "$var" = "e_artir e_dolgu e_liste e_sifir " ]; then gecti "yalniz kanitlanan diziler sabit depoda (4; elenen 11)"
  else dustu "sabit depodaki diziler beklenen gibi degil: $var"; fi
  g=$(sed -n '/^define .*@t_adim\.[nf](/,/^}/p' "$LL")
  if [ -n "$g" ] && grep -q "@tpr_sd_e_sifir" <<<"$g" && ! grep -q "call .*f64_probe" <<<"$g"; then
    gecti "sabit dizi kullanan govdede bicim sinavi yok"
  else dustu "adim() hala bicim sinavi yapiyor (ya da sabit depoyu kullanmiyor)"; fi
fi

# 3. anahtar
if [ -s "$TMP/off.pre.ll" ] && ! grep -q "tpr_sd_" "$TMP/off.pre.ll"; then gecti "TULPAR_NO_SABIT_DIZI=1: sabit depo yok"
else dustu "kapali derlemede sabit depo var (ya da dokum yok)"; fi
c1=$(kos on); c0=$(kos off)
if [ -n "$c1" ] && [ "$c1" = "$c0" ]; then gecti "yapi programi: cikti ayni"; else dustu "yapi programi: cikti farkli"; fi

# 4. modul
if [ -s "$TMP/m1.pre.ll" ] && ! grep -q "tpr_sd_" "$TMP/m1.pre.ll"; then gecti "ana dosyaya geri giren modul: aday yok"
else dustu "geri giren modul varken sabit depo (ya da dokum yok: $(tail -2 "$TMP/m1.log"))"; fi
c1=$(kos m1); c0=$(kos m0)
if [ -n "$c1" ] && [ "$c1" = "$c0" ]; then gecti "modul programi: cikti ayni"; else dustu "modul programi: '$c1' != '$c0'"; fi

# 5-6. anlam
r1=$(kos a1); e1=$?
r0=$(kos a0); e0=$?
if [ $e1 = 0 ] && [ $e0 = 0 ] && [ "$r1" = "$r0" ] && grep -q "Fail: 0" <<<"$r1"; then
  gecti "anlam testi acik ve kapali geciyor, cikti ayni"
else dustu "anlam testi (acik=$e1 kapali=$e0): $(grep -m3 -i "fail" <<<"$r1")"; fi
y1=$(kos a1 TULPAR_SOFT_RUNTIME=1); y0=$(kos a0 TULPAR_SOFT_RUNTIME=1)
if [ -n "$y1" ] && [ "$y1" = "$y0" ] && [ "$y1" != "$r1" ]; then gecti "yumusak kip: cikti ayni"
else dustu "yumusak kipte cikti farkli (ya da kip etkisiz)"; fi
if [ ! -x "$TMP/s1" ]; then dustu "sabotaj derlenmedi"
else
  kos s1 > "$TMP/s1.txt"; c=$?
  if [ $c != 0 ]; then gecti "pozitif kontrol: sinir sabotaji kirmizi"
  else dustu "sinir sabotaji YAKALANMADI — anlam testi sabit yolu olcmuyor"; fi
fi

echo
if [ $fail = 0 ]; then echo "sabit_dizi: $n_gecti denetim gecti"; else echo "sabit_dizi: BASARISIZ"; fi
exit $fail
