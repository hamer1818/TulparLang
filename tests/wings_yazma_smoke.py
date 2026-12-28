#!/usr/bin/env python3
"""listen_evented YAZMA YOLU ve COK CEKIRDEK (2026-11-26) — gercek surec, gercek soket.

Slowloris'in yazma ikizi: yanitini OKUMAYAN tek istemci (buyuk yanit, kucuk
alma tamponu) bloklu `socket_send`'de olay dongusunu durduruyordu. Simdi yanit
`http_send_queued` ile bloklamadan yaziliyor, kalan `http_poll`da bosaltiliyor.

OLCULEN
  1. Yavas okuyucu 8 MB isteyip okumuyorken baska istemcinin /ping'i evented'de
     hemen gecer (< 0.8 s).
     KONTROL K1: ayni kurgu bloklu yazan `listen()` modunda /ping'i 3 s icinde
     GECIREMEMELI — gecerse kurgu kilidi uretmiyor ve 1. olcum bos.
  2. Yavas okuyucu sonra okudugunda 8 MB'in TAMAMI ve dogru geliyor, ardindan
     sunucu baglantiyi kapatiyor (Connection: close -> bosalinca kapat).
  3. Pipelining: ayni baglantida once /buyuk sonra /ping — yanitlar SIRAYLA.
  4. Cok cekirdek: TULPAR_WINGS_WORKERS=4 ile CPU yogun 4 eszamanli istek,
     tek istegin suresinin < 2.5 katinda biter (paralel).
     KONTROL K2: 1 isci ile ayni 4 istek > 3 kat surer (seri) — olcum paralellik
     goruyor mu. (4'ten az cekirdekte 4. adim GORUNUR atlanir.)
     DAGILIM: once 4 baglanti acilir, 30 ms sonra 4 istek birden gonderilir
     (20 tur). Hicbir turda bir isci 3+ istek almamali. 2026-12-27'ye dek
     turlarin ~%40'inda aliyordu: istegi gelmemis baglantiyi kabul eden dongu
     sonrakileri de kapiyordu. Bir isci mesgulken yeni baglantilar beklemez.
  5. Cok iscide 32 baglanti x 10 istek: hepsi 200.
  6. KABUL KUYRUGU: 2 isci, 240 baglanti ayni anda gelir ve yanit aldikca yeni
     istek yollar; islem 1 ms `sleep` (sure islemciden degil uykudan gelir, dolu
     makinede oran bozulmaz). Her baglantinin ILK yaniti, bir turluk isin
     (240 x 1 ms / 2 isci) birkac katinda gelmeli. 2026-12-28'e dek dongu turda
     tek baglanti aliyordu: tur uzadikca kabul yavasliyor, sonuncu baglanti
     n^2/8 islem (~7 s) bekliyordu.
"""
import json
import os
import selectors
import socket
import subprocess
import sys
import tempfile
import threading
import time

KOK = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TUL = os.path.join(KOK, "tulpar")
BUYUK = 8 * 1024 * 1024

SERVER = r'''
import "wings";
str BUYUK_METIN = "x";
while (length(BUYUK_METIN) < 8388608) { BUYUK_METIN = BUYUK_METIN + BUYUK_METIN; }
func ping() { return {"ok": 1}; }
func buyuk() { return text(BUYUK_METIN); }
func is_yap() {
    int t = 0;
    for (int i = 0; i < 40000000; i++) { t = (t + i * 7) % 1000003; }
    return {"t": t};
}
int isci_sayaci = 0;
@thread_local int isci_no = 0;
func isci() {
    if (isci_no == 0) { isci_no = atomic_add(isci_sayaci, 1) + 1; }
    int t = 0;
    for (int i = 0; i < 8000000; i++) { t = (t + i * 7) % 1000003; }
    return {"w": isci_no, "t": t};
}
func uyku() { sleep(1); return {"ok": 1}; }
get("/uyku", "uyku");
get("/isci", "isci");
get("/ping", "ping");
get("/buyuk", "buyuk");
get("/is", "is_yap");
if (env("MODE") == "evented") { listen_evented(toInt(env("SMOKE_PORT"))); }
else { listen(toInt(env("SMOKE_PORT"))); }
'''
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


def get(port, path, timeout):
    t0 = time.monotonic()
    try:
        s = socket.create_connection(("127.0.0.1", port), timeout=timeout)
        s.settimeout(timeout)
        s.sendall(b"GET %s HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n" % path.encode())
        data = b""
        while True:
            c = s.recv(65536)
            if not c:
                break
            data += c
        s.close()
        st = int(data[9:12]) if data.startswith(b"HTTP/1.1 ") else None
        return st, time.monotonic() - t0, data
    except OSError:
        return None, time.monotonic() - t0, b""


def start(binp, mode, workers=1):
    port = free_port()
    env = dict(os.environ, SMOKE_PORT=str(port), MODE=mode, TULPAR_WINGS_WORKERS=str(workers),
               TULPAR_HTTP_QUIET="1", TULPAR_WINGS_NODOCS="1", DISPLAY="")
    p = subprocess.Popen([binp], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(300):
        st, _, _ = get(port, "/ping", 1)
        if st == 200:
            return p, port
        time.sleep(0.05)
    p.kill()
    raise SystemExit("FAIL: sunucu acilmadi (%s)" % mode)


def slow_reader(port, keep=False):
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
    s.connect(("127.0.0.1", port))
    s.sendall(b"GET /buyuk HTTP/1.1\r\nHost: x\r\n%s\r\n" % (b"" if keep else b"Connection: close\r\n"))
    return s


def read_response(s, timeout=20):
    """Bir HTTP yaniti: (durum, govde). Content-Length'e gore."""
    s.settimeout(timeout)
    buf = b""
    while b"\r\n\r\n" not in buf:
        c = s.recv(65536)
        if not c:
            return None, b"", buf
        buf += c
    head, rest = buf.split(b"\r\n\r\n", 1)
    n = 0
    for ln in head.split(b"\r\n"):
        if ln.lower().startswith(b"content-length:"):
            n = int(ln.split(b":")[1])
    while len(rest) < n:
        c = s.recv(1 << 20)
        if not c:
            break
        rest += c
    return int(head[9:12]), rest[:n], rest[n:]


def isci_iste(s, out, i):
    s.sendall(b"GET /isci HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n")
    d = b""
    while True:
        b = s.recv(65536)
        if not b:
            break
        d += b
    s.close()
    out[i] = json.loads(d.split(b"\r\n\r\n", 1)[1])["w"]


def dagilim_olc(port):
    enler = []
    for _ in range(20):
        ss = [socket.create_connection(("127.0.0.1", port), timeout=20) for _ in range(4)]
        time.sleep(0.03)
        out = [None] * 4
        ths = [threading.Thread(target=isci_iste, args=(ss[i], out, i)) for i in range(4)]
        for t in ths: t.start()
        for t in ths: t.join()
        enler.append(max(out.count(w) for w in out))
    check("dagilim: 20 turda hicbir isci 3+ istek almadi", max(enler) < 3 and None not in out,
          "(turun en kalabalik iscisi: %s)" % enler)
    # Linux'ta kabul ilk bayta ertelenir (TCP_DEFER_ACCEPT): uzun sure susan
    # istemci yine de yanit almali.
    s = socket.create_connection(("127.0.0.1", port), timeout=10)
    time.sleep(4)
    gec = [None]
    isci_iste(s, gec, 0)
    check("4 sn susup sonra gonderen istemci yanit aldi", gec[0] is not None)
    # Mesgul isci dagilimda sayilmaz: uzun istek surerken yeni baglantilar beklemez.
    uzun = threading.Thread(target=lambda: get(port, "/is", 60))
    uzun.start()
    time.sleep(0.02)
    en_uzun = 0.0
    for _ in range(12):
        st, dt, _ = get(port, "/ping", 10)
        en_uzun = max(en_uzun, dt if st == 200 else 99.0)
    suruyor = uzun.is_alive()
    uzun.join()
    print("  bilgi: bir isci mesgulken 12 /ping, en uzunu %.1f ms%s" %
          (en_uzun * 1000, "" if suruyor else " (uzun istek erken bitti)"))
    check("bir isci mesgulken yeni baglanti beklemiyor", en_uzun < 0.8)


def kabul_kuyrugu_olc(port, n=240, sinir=20.0):
    """n baglanti ayni anda; en gec ilk yanit (s) ve kac baglanti yanit aldi."""
    istek = b"GET /uyku HTTP/1.1\r\nHost: x\r\n\r\n"
    sec = selectors.DefaultSelector()
    ss = []
    t0 = time.monotonic()
    for _ in range(n):
        s = socket.create_connection(("127.0.0.1", port), timeout=10)
        s.sendall(istek)
        s.setblocking(False)
        sec.register(s, selectors.EVENT_READ)
        ss.append(s)
    ilk = {}
    while len(ilk) < n and time.monotonic() - t0 < sinir:
        for k, _ in sec.select(0.5):
            s = k.fileobj
            try:
                veri = s.recv(65536)
            except OSError:
                veri = b""
            if not veri:
                sec.unregister(s)
                continue
            if s not in ilk and veri.startswith(b"HTTP/1.1 200"):
                ilk[s] = time.monotonic() - t0
            s.sendall(istek)
    for s in ss:
        s.close()
    sec.close()
    return max(ilk.values()) if ilk else sinir, len(ilk)


def main():
    d = tempfile.mkdtemp(prefix="wings_yazma_")
    src = os.path.join(d, "srv.tpr")
    open(src, "w").write(SERVER)
    binp = os.path.join(d, "srv")
    r = subprocess.run([TUL, "build", src, binp], capture_output=True, text=True,
                       env=dict(os.environ, DISPLAY=""))
    if r.returncode != 0:
        print(r.stdout + r.stderr)
        print("FAIL: sunucu derlenmedi")
        return 1

    # 1-2) yavas okuyucu, evented
    p, port = start(binp, "evented")
    try:
        sr = slow_reader(port)
        time.sleep(0.5)
        st, dt, _ = get(port, "/ping", 5)
        check("evented: yavas okuyucu varken /ping hemen", st == 200 and dt < 0.8, "(%s, %.2f s)" % (st, dt))
        st2, body, _ = read_response(sr)
        ok_body = st2 == 200 and len(body) == BUYUK and body.count(b"x") == BUYUK
        check("kuyruktaki 8 MB eksiksiz teslim", ok_body, "(%s, %d bayt)" % (st2, len(body)))
        sr.settimeout(5)
        try:
            kapandi = sr.recv(1) == b""
        except OSError:
            kapandi = True
        check("bosalinca sunucu baglantiyi kapatti (Connection: close)", kapandi)
        sr.close()
        # 3) pipelining
        s = slow_reader(port, keep=True)
        s.sendall(b"GET /ping HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n")
        a_st, a_body, rest = read_response(s)
        # ikinci yanitin bir kismi `rest`te olabilir
        s.settimeout(5)
        tail = rest
        while True:
            try:
                c = s.recv(65536)
            except OSError:
                break
            if not c:
                break
            tail += c
        s.close()
        check("pipelining: once 8 MB, sonra /ping, sirayla",
              a_st == 200 and len(a_body) == BUYUK and tail.startswith(b"HTTP/1.1 200") and b'{"ok":1}' in tail)
    finally:
        p.kill(); p.wait(5)

    # K1) kontrol: bloklu yazan listen()
    p, port = start(binp, "single")
    try:
        sr = slow_reader(port)
        time.sleep(0.5)
        st, dt, _ = get(port, "/ping", 3)
        check("KONTROL K1: bloklu listen() yavas okuyucuyla KILITLI", st is None, "(%s, %.2f s)" % (st, dt))
        sr.close()
    finally:
        p.kill(); p.wait(5)

    # 6) kabul kuyrugu (uykuyla olculur, cekirdek sayisina bagli degil)
    p, port = start(binp, "evented", 2)
    try:
        # Bir istegin bedeli: Windows'ta sleep(1) ~15 ms olabilir, sinir ona gore.
        tek = min(get(port, "/uyku", 5)[1] for _ in range(5))
        turluk = 240 * tek / 2
        en_gec, kac = kabul_kuyrugu_olc(port, 240, 16 * turluk + 5)
        check("2 isci: 240 baglantinin hepsi birkac turda ilk yanitini aldi", kac == 240 and en_gec < 12 * turluk,
              "(%d/240, en gec %.2f s, bir turluk is %.2f s, %.1fx)" % (kac, en_gec, turluk, en_gec / turluk))
    finally:
        p.kill(); p.wait(5)

    # 4-5) cok cekirdek
    cores = os.cpu_count() or 1

    def paralel_sure(port, n):
        res = []
        ths = [threading.Thread(target=lambda: res.append(get(port, "/is", 60))) for _ in range(n)]
        t0 = time.monotonic()
        for t in ths: t.start()
        for t in ths: t.join()
        return time.monotonic() - t0, [x[0] for x in res]

    if cores >= 4:
        sonuc = {}
        for w in (1, 4):
            p, port = start(binp, "evented", w)
            try:
                # Duvar saati: makine yukluyken tek ornek sapiyor (K2 2,8x).
                # Ikisi de 3 olcumun en kisasi, esikler ayni; dagilim hatasini
                # dagilim_olc sureye bakmadan yakaliyor.
                tek = min(paralel_sure(port, 1)[0] for _ in range(3))
                olc = [paralel_sure(port, 4) for _ in range(3)]
                dort = min(x[0] for x in olc)
                sts = [k for x in olc for k in x[1]]
                sonuc[w] = (tek, dort, sts)
                if w == 4:
                    ok = 0
                    lock = threading.Lock()

                    def burst():
                        nonlocal ok
                        for _ in range(10):
                            st, _, _ = get(port, "/ping", 10)
                            if st == 200:
                                with lock:
                                    ok += 1
                    ths = [threading.Thread(target=burst) for _ in range(32)]
                    for t in ths: t.start()
                    for t in ths: t.join()
                    dagilim_olc(port)
                    check("4 iscide 32 baglanti x 10 istek hepsi 200", ok == 320, "(%d/320)" % ok)
            finally:
                p.kill(); p.wait(5)
        t1, t4, sts = sonuc[4]
        check("4 isci: 4 CPU yogun istek paralel (< 2.5x)", all(x == 200 for x in sts) and t4 < 2.5 * t1,
              "(tek %.2f s, dort %.2f s, %.1fx)" % (t1, t4, t4 / t1))
        k1, k4, _ = sonuc[1]
        check("KONTROL K2: 1 isci ayni yukte seri (> 3x)", k4 > 3.0 * k1,
              "(tek %.2f s, dort %.2f s, %.1fx)" % (k1, k4, k4 / k1))
    else:
        print("  ATLANDI cok cekirdek olcumu (%d cekirdek < 4)" % cores)

    if fails:
        print("FAIL: wings_yazma_smoke — %d dustu" % len(fails))
        return 1
    print("PASS: wings_yazma_smoke — evented yavas okuyucuyla bloklamiyor (kontrol: listen kilitli), "
          "8 MB eksiksiz + kapanis, pipelining sirasi, 4 isci paralel (kontrol: 1 isci seri), kabul kuyrugu birkac turda eriyor")
    return 0


if __name__ == "__main__":
    sys.exit(main())
