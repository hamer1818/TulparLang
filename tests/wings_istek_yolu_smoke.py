#!/usr/bin/env python3
"""Wings istek yolundaki kisayollar DAVRANISI degistirmemeli (2026-12-27).

Istek basina ~8 sistem cagrisi ~2.4'e indi (docs/mindmap/Wings Serve Modes.md).
Her kisayolun sessizce bozulabilecegi yer burada olculur:

  1. remote_addr artik accept() sirasinda saklaniyor. fd numarasi YENIDEN
     KULLANILINCA eski baglantinin adresi donmemeli: 127.0.0.1 kapanir, ayni
     fd'yi alan 127.0.0.2 kendi adresini gormeli (rate_limit bu adrese bakar).
     Ayni fd alinmadiysa olcum bos demektir ve DUSER.
  2. Erisim logu evented'de tur sonuna ertelenir ama KAYBOLMAZ ve GECIKMEZ:
     baglantilar acik ve bostayken butun satirlar dosyada olmali, bicim ayni
     kalmali, handler'in print'i kendi log satirindan ONCE gelmeli.
  3. (Linux) `try` sinyal maskesini saklamayan `_setjmp`e inmeli; `setjmp`
     sembolu her try'a bir rt_sigprocmask ekler.
"""
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time

KOK = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TUL = os.path.join(KOK, "tulpar")
SERVER = r'''
import "wings";
func kim(req) { return {"ip": req["remote_addr"], "fd": wings_current_fd()}; }
func yaz(req) { print("ISARET"); return text("tamam"); }
get("/kim", kim);
get("/yaz", yaz);
int port = toInt(env("SMOKE_PORT"));
if (env("MODE") == "evented") { listen_evented(port); }
else { listen_pool(port, 4); }
'''
SATIR = re.compile(r"^  \[\d\d:\d\d:\d\d\] GET    200 /(kim|yaz)  → \d+(µs|\.\dms)  - \d+B$")
fails = []


def check(ad, kosul, detay=""):
    print("  %s  %s %s" % ("gecti" if kosul else "DUSTU", ad, detay))
    if not kosul:
        fails.append(ad)


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def baglan(port, kaynak="127.0.0.1"):
    return socket.create_connection(("127.0.0.1", port), timeout=5, source_address=(kaynak, 0))


def iste(s, yol):
    s.sendall(b"GET %s HTTP/1.1\r\nHost: x\r\n\r\n" % yol.encode())
    data = b""
    while b"\r\n\r\n" not in data:
        data += s.recv(65536)
    bas, _, govde = data.partition(b"\r\n\r\n")
    n = int(re.search(rb"(?i)content-length: *(\d+)", bas).group(1))
    while len(govde) < n:
        govde += s.recv(65536)
    return govde.decode()


def loopback2_var():
    try:
        s = socket.socket()
        s.bind(("127.0.0.2", 0))
        s.close()
        return True
    except OSError:   # macOS: 127.0.0.2 tanimli degil
        return False


def mod_olc(exe, mod, tmp):
    port = free_port()
    yol = os.path.join(tmp, "log_%s.txt" % mod)
    env = dict(os.environ, MODE=mod, SMOKE_PORT=str(port), NO_COLOR="1",
               TULPAR_WINGS_HOST="127.0.0.1", TULPAR_WINGS_NODOCS="1")
    env.pop("TULPAR_HTTP_QUIET", None)
    with open(yol, "wb") as log:
        p = subprocess.Popen([exe], env=env, stdin=subprocess.DEVNULL, stdout=log,
                             stderr=subprocess.STDOUT)
    try:
        for _ in range(100):
            try:
                baglan(port).close()
                break
            except OSError:
                time.sleep(0.05)
        time.sleep(0.2)
        toplam = 0
        if loopback2_var():
            # accept() fd numarasini beklerken ayirir: pool'da bir sonraki
            # baglanti ayni numarayi almayabilir, bu yuzden sekizer baglanti.
            gorulen = {}
            for kaynak in ("127.0.0.1", "127.0.0.2"):
                gorulen[kaynak] = []
                for _ in range(8):
                    c = baglan(port, kaynak)
                    gorulen[kaynak].append(json.loads(iste(c, "/kim")))
                    c.close()
                    time.sleep(0.03)
            toplam += 16
            ortak = {x["fd"] for x in gorulen["127.0.0.1"]} & {x["fd"] for x in gorulen["127.0.0.2"]}
            check("%s: fd yeniden kullanildi (olcum gecerli)" % mod, bool(ortak), "(%s)" % sorted(ortak))
            yanlis = [(k, x) for k, l in gorulen.items() for x in l if x["ip"] != k]
            check("%s: her baglanti kendi adresini goruyor" % mod, not yanlis, str(yanlis[:2]) if yanlis else "")
        else:
            print("  ATLANDI %s: 127.0.0.2 yok, fd-adres olcumu" % mod)
        acik = [baglan(port) for _ in range(3)]
        for _ in range(20):
            for s in acik:
                iste(s, "/yaz")
        toplam += 60
        time.sleep(0.3)   # baglantilar HALA acik ve bosta
        metin = open(yol, encoding="utf-8").read().splitlines()
        satirlar = [x for x in metin if SATIR.match(x)]
        check("%s: butun log satirlari yazildi, bicim ayni" % mod, len(satirlar) == toplam,
              "(%d/%d)" % (len(satirlar), toplam))
        # Tek baglantiyla sira kesin: ISARET hemen ardindan kendi log satiri.
        once = len(metin)
        for _ in range(5):
            iste(acik[0], "/yaz")
        time.sleep(0.3)
        son = open(yol, encoding="utf-8").read().splitlines()[once:]
        ok = len(son) == 10 and all(son[i] == "ISARET" and SATIR.match(son[i + 1]) for i in range(0, 10, 2))
        check("%s: print kendi log satirindan once" % mod, ok, "" if ok else repr(son[:4]))
        for s in acik:
            s.close()
    finally:
        p.kill()
        p.wait(5)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        src = os.path.join(tmp, "s.tpr")
        with open(src, "w") as f:
            f.write(SERVER)
        exe = os.path.join(tmp, "s")
        r = subprocess.run([TUL, "build", src, exe], capture_output=True, text=True)
        if r.returncode != 0:
            print(r.stdout[-800:] + r.stderr[-800:])
            print("FAIL: wings_istek_yolu_smoke — derlenmedi")
            return 1
        for mod in ("evented", "pool"):
            mod_olc(exe, mod, tmp)
        if sys.platform.startswith("linux") and shutil.which("nm"):
            und = subprocess.run(["nm", "-u", exe], capture_output=True, text=True).stdout
            adlar = {x.split()[-1].split("@")[0] for x in und.splitlines() if x.strip()}
            check("try -> _setjmp (maskesiz)", "_setjmp" in adlar and "setjmp" not in adlar)
        else:
            print("  ATLANDI setjmp sembolu (Linux + nm gerekir)")
    if fails:
        print("FAIL: wings_istek_yolu_smoke — %d dustu" % len(fails))
        return 1
    print("PASS: wings_istek_yolu_smoke — fd yeniden kullaniminda dogru adres, log eksiksiz ve sirali")
    return 0


if __name__ == "__main__":
    sys.exit(main())
