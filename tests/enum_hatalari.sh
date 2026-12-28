#!/usr/bin/env bash
# `enum` HATA YOLLARI (P0.2, 2026-09-21): yanlis kullanim SESSIZCE gecmemeli.
#
# Neden .test.tpr degil: bunlar AYRISTIRMA hatalari. `tests/typeinfer/fail`
# fixture'lari `[typecheck]` satiri ister (tip denetimi), .test.tpr paketleri
# ise derlenemeyen kaynagi kosturamaz. Tek yol derleyiciyi disaridan
# cagirmak: her fixture `tulpar typecheck` ile kosulur, cikis kodu 2
# (ayristirma hatasi) VE beklenen mesaj parcasi aranir. Pozitif kontrol
# (gecerli dosya -> 0) harness'in "her seyi reddediyor" olmadigini kanitlar.
#
#   tests/enum_hatalari.sh [tulpar_yolu]
set -uo pipefail
export LC_ALL=C   # beklenen metinler Ingilizce (eski enum mesajlari iki dilli)
TUL="${1:-./tulpar}"
[ -x "$TUL" ] || { echo "HATA: '$TUL' calistirilabilir degil" >&2; exit 1; }
TUL="$(cd "$(dirname "$TUL")" && pwd)/$(basename "$TUL")"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
fail=0
gecti() { printf "  \033[0;32mgecti\033[0m  %s\n" "$1"; }
dustu() { printf "  \033[0;31mDUSTU\033[0m  %s\n" "$1"; fail=1; }

# reddedilmeli <ad> <beklenen-mesaj-parcasi> <kaynak>
reddedilmeli() {
    local ad="$1" bekle="$2" kaynak="$3"
    printf '%s\n' "$kaynak" > "$TMP/$ad.tpr"
    local out rc
    out=$(cd "$TMP" && "$TUL" typecheck "$ad.tpr" 2>&1); rc=$?
    if [ "$rc" -ne 2 ]; then
        dustu "$ad: cikis 2 (ayristirma hatasi) bekleniyordu, $rc geldi"
        echo "$out" | sed 's/^/         /'
    elif ! grep -qF -- "$bekle" <<<"$out"; then
        dustu "$ad: reddedildi ama beklenen mesaj yok: '$bekle'"
        echo "$out" | sed 's/^/         /'
    else
        gecti "$ad"
    fi
}

reddedilmeli bilinmeyen_uye "adli uye yok" \
'enum Ekran { MENU, OYUN }
int x = Ekran.MENUU;'

reddedilmeli yeniden_tanim "yeniden tanimlandi" \
'enum Ekran { MENU }
enum Ekran { OYUN }'

reddedilmeli fonksiyon_icinde "ust duzeyde" \
'func f() {
    enum Ekran { MENU }
    return 0;
}'

reddedilmeli tamsayi_olmayan_deger "TAMSAYI sabiti" \
'enum Ekran { MENU = "menu" }'

reddedilmeli yinelenen_uye "uyesi yinelendi" \
'enum Ekran { MENU, OYUN, MENU }'

# VERI TASIYAN ENUM (2026-12-28).
V='enum S { D(float r), K(int a, str b), N }
S s = S.N;
'
reddedilmeli veri_eksik_kol "members not covered: K" "${V}match s { S.D(r) => { print(r); } S.N => { print(0); } }"
reddedilmeli veri_sabit_kol_tam_degil "members not covered: D" \
"${V}match s { S.D(1.0) => { print(1); } S.N => { print(0); } S.K(_, _) => { print(2); } }"
reddedilmeli veri_ulasilamaz_kol "arm is unreachable" "${V}match s { S.D(r) => { print(1); } S.D(1.0) => { print(2); } _ => { print(3); } }"
reddedilmeli veri_yabanci_desen "only patterns of this enum" "${V}match s { S.D(r) => { print(1); } 5 => { print(2); } _ => { print(3); } }"
reddedilmeli veri_desen_alan_sayisi "pattern needs 1 field(s), got 2" "${V}match s { S.D(r, q) => { print(1); } _ => { print(3); } }"
reddedilmeli veri_desen_ifade "only a name" "${V}match s { S.K(a + 1, _) => { print(1); } _ => { print(3); } }"
reddedilmeli veri_yinelenen_ad "bound twice" "${V}match s { S.K(a, a) => { print(1); } _ => { print(3); } }"
reddedilmeli veri_veya "not supported between" "${V}match s { S.D(_) | S.N => { print(1); } _ => { print(3); } }"
reddedilmeli veri_kurucu_verisiz "needs its data: S.D(float r)" "${V}s = S.D;"
reddedilmeli veri_kurucu_sayi "1 value(s) expected, got 2" "${V}s = S.D(1.0, 2.0);"
reddedilmeli veri_kurucu_parantez "carries no data" "${V}s = S.N();"
reddedilmeli veri_bilinmeyen_uye "adli uye yok" "${V}s = S.Q(1);"
reddedilmeli veri_baslaticisiz "needs an initial value" "${V}S t;"
reddedilmeli veri_adsiz_alan "payload field needs a name" 'enum S { D(float), N }'
reddedilmeli veri_bos_yuk "empty payload" 'enum S { D(), N }'
reddedilmeli veri_sayili_uye "cannot be given numbers" 'enum S { D(float r) = 3, N }'
reddedilmeli veri_jenerik "generic enums are not supported" 'enum S<T> { D(T r), N }'
reddedilmeli veri_struct_cakisma "both as a struct and as an enum" 'struct S { int x; }
enum S { D(float r), N }'

# Pozitif kontrol: gecerli enum + bildirimden once kullanim -> 0.
printf '%s\n' 'func f(Ekran e): int { return e + 1; }
enum Ekran { MENU, OYUN = 5, AYAR }
int x = f(Ekran.AYAR);' > "$TMP/gecerli.tpr"
out=$(cd "$TMP" && "$TUL" typecheck gecerli.tpr 2>&1); rc=$?
if [ "$rc" -eq 0 ]; then gecti "gecerli enum kabul (pozitif kontrol)"
else dustu "gecerli enum reddedildi (rc=$rc)"; echo "$out" | sed 's/^/         /'; fi

# `match` TAMLIGI (K027): eksik uye + `_` yok -> UYARI (sayilmaz, cikis 0);
# tam ya da `_`li match -> uyari yok. Eskiden eksik kol SESSIZDI: eslesmeyen
# degerde hicbir kol calismiyordu.
printf '%s\n' 'enum Renk { KIRMIZI, YESIL, MAVI }
Renk r = Renk.MAVI;
str ad = match r {
    Renk.KIRMIZI => "k",
    Renk.YESIL => "y",
};
print(ad);' > "$TMP/eksik_match.tpr"
out=$(cd "$TMP" && LC_ALL=C "$TUL" typecheck eksik_match.tpr 2>&1); rc=$?
if [ "$rc" -eq 0 ] && grep -qF "enum 'Renk' members not covered: MAVI" <<<"$out"; then
    gecti "eksik match kolu: uyari (MAVI), sayilmiyor"
else dustu "eksik match kolu uyarisi (rc=$rc)"; echo "$out" | sed 's/^/         /'; fi
printf '%s\n' 'enum Renk { KIRMIZI, YESIL, MAVI }
Renk r = Renk.MAVI;
str a = match r { Renk.KIRMIZI => "k", Renk.YESIL => "y", Renk.MAVI => "m" };
str b = match r { Renk.KIRMIZI => "k", _ => "d" };
print(a + b);' > "$TMP/tam_match.tpr"
out=$(cd "$TMP" && LC_ALL=C "$TUL" typecheck tam_match.tpr 2>&1); rc=$?
if [ "$rc" -eq 0 ] && ! grep -q "not covered" <<<"$out"; then
    gecti "tam / \`_\`li match: uyari yok (pozitif kontrol)"
else dustu "tam match uyari verdi (rc=$rc)"; echo "$out" | sed 's/^/         /'; fi

if [ "$fail" -eq 0 ]; then echo "enum_hatalari: 26/26"; fi
exit $fail
