#!/bin/bash
# YIGIN TASMASI KAPISI (2026-12-29) — sinirsiz ozyineleme mesajla mi bitiyor?
#
# Eskiden ana akista ve thread'de mesajsiz SIGSEGV; `async` icinde ise
# coroutine yigini koruma sayfasi olmayan bir malloc blogu oldugu icin once
# KOMSU BELLEK eziliyordu. Simdi ucu de "yigin tasmasi" yazip 1 ile cikar ve o
# ana kadarki `print` ciktisi kaybolmaz.
#
# Kontrol: tasma OLMAYAN derin ozyineleme calismali; baska bir SIGSEGV
# (disaridan gonderilen) tasma diye raporlanmamali.
set -u
cd "$(dirname "$0")/.."
TULPAR="${1:-./tulpar}"
[ -x "$TULPAR" ] || { echo "yigin tasmasi kapisi: $TULPAR yok"; exit 1; }
case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) echo "yigin tasmasi kapisi: ATLANDI (Windows'ta yakalayici yok)"; exit 0 ;;
esac
export LC_ALL=C
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
HATA=0

cat > "$TMP/ana.tpr" <<'T'
func yig(json x, int n): json { if (n == 0) { return x; } json y = yig([x], n - 1); push(y, n); return y; }
print("once", length(yig(1, 2000)));
print(length(yig(1, 100000000)));
T
cat > "$TMP/thread.tpr" <<'T'
func yig(json x, int n): json { if (n == 0) { return x; } json y = yig([x], n - 1); push(y, n); return y; }
func isci(json a): int { return length(yig(1, a)); }
print("once", thread_join(thread_create("isci", 2000)));
print(thread_join(thread_create("isci", 100000000)));
T
cat > "$TMP/async.tpr" <<'T'
func yig(json x, int n): json { if (n == 0) { return x; } json y = yig([x], n - 1); push(y, n); return y; }
async func is(int n): int { await sleep_async(1); return length(yig(1, n)); }
print("once", await is(500));
print(await is(100000000));
T

for ad in ana thread async; do
    "$TULPAR" build "$TMP/$ad.tpr" "$TMP/$ad" > "$TMP/$ad.log" 2>&1 || { cat "$TMP/$ad.log"; HATA=1; continue; }
    "$TMP/$ad" > "$TMP/$ad.cik" 2> "$TMP/$ad.hata"
    KOD=$?
    if [ $KOD -ne 1 ] || ! grep -q "stack overflow" "$TMP/$ad.hata" || ! grep -q "^once" "$TMP/$ad.cik"; then
        echo "yigin tasmasi: $ad — cikis $KOD (beklenen 1)"; cat "$TMP/$ad.cik" "$TMP/$ad.hata"; HATA=1
    fi
done

# Disaridan gelen SIGSEGV tasma degildir.
cat > "$TMP/bekleyen.tpr" <<'T'
print("hazir");
sleep(5000);
T
if "$TULPAR" build "$TMP/bekleyen.tpr" "$TMP/bekleyen" > "$TMP/b.log" 2>&1; then
    "$TMP/bekleyen" > /dev/null 2> "$TMP/b.hata" &
    P=$!
    sleep 0.5
    kill -SEGV $P
    wait $P 2>/dev/null
    KOD=$?
    if [ $KOD -ne 139 ] || grep -q "stack overflow" "$TMP/b.hata"; then
        echo "yigin tasmasi: baska SIGSEGV yanlis raporlandi (cikis $KOD)"; HATA=1
    fi
else
    cat "$TMP/b.log"; HATA=1
fi
[ $HATA -eq 0 ] && echo "yigin tasmasi kapisi: tamam (ana, thread, async; baska SIGSEGV'ye karismiyor)"
exit $HATA
