#!/usr/bin/env python3
"""listen_evented TOPLU OKUMA/GONDERIM (2026-12-28): bir turun istekleri ve yanitlari birlikte.

Linux'ta keep-alive yanitlari biriktirilip tek io_uring_enter ile gonderilir
(src/common/platform_batch_send.h). Biriktirme sessizce bozulabilir: yanit
karisir, kaybolur ya da yavas bir handler'in arkasinda bekler. Ayni olcumler
halka acik ve kapali (TULPAR_HTTP_URING=0) kosar:

  0. Halka gercekten acik / kapali (/proc/<pid>/fd). Cekirdek ya da kapsayici
     io_uring'e izin vermiyorsa GORUNUR atlanir.
  1. 32 baglanti x 100 istek: herkes KENDI yanitini alir.
  2. Ayni tura dusen istekler (surec SIGSTOP'ta iken gonderilir): biri sifirla
     (RST) kapanir, digerleri yanitini alir ve sunucu yasar.
  3. Okumayan iki istemci x 300 pipelined 15 KB yanit: soket dolunca kalan
     kuyruga gecer; sonra okununca hepsi SIRAYLA ve eksiksiz.
  4. Yavas handler'dan once hazir olan yanit onu BEKLEMEZ.
  5. Ayni turda 4 KB'lik on okuma tamponunu asan POST govdeleri (biri yarim
     gelir, sonra tamamlanir) ve temiz kapanis: govde kaybolmaz, karismaz.
  6. Handler exit() cagirirsa ayni turda hazirlanmis yanit yine gider.
  7. Kendi http_poll dongusu turda yalniz BIR baglantiya bakarsa digerlerinin
     onceden okunmus istegi kaybolmaz (kaybolurdu: istemci sonsuza dek beklerdi);
     istek baska okuyucuyla (socket_receive) alinirsa da ayni.
  8. Ardisik (pipelined) istekte max_body siniri atlanmaz: 413.
  9. Halkayi acip SEND/RECV bilmeyen cekirdek (5.4/5.5, ozellik bayraklari
     taklit edilir): halka kullanilmaz, yedek yol yanit verir.
"""
import os
import re
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time

KOK = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TUL = os.path.join(KOK, "tulpar")
SERVER = r'''
import "wings";
str DOLGU = "x";
while (length(DOLGU) < 15000) { DOLGU = DOLGU + "x"; }
func yanki(req) { return text("yanki-" + req["params"]["n"]); }
func dolu(req) { return text(req["params"]["n"] + ":" + DOLGU); }
func yavas(req) { sleep(200); return text("yavas"); }
func cik(req) { exit(0); return text("cikti"); }
get("/yanki/:n", yanki);
get("/dolu/:n", dolu);
get("/yavas", yavas);
get("/cik", cik);
func govde(req) { str b = req["body"]; return text(toString(length(b)) + ":" + substring(b, 0, 1) + substring(b, length(b) - 1, length(b))); }
post("/govde", govde);
max_body(100000);
listen_evented(toInt(env("SMOKE_PORT")));
'''
# Turda yalniz listedeki SON hazir baglantiya bakar; /ham sonrasi o baglanti
# http_recv_ready yerine socket_receive ile okunur.
TEKER = r'''
int server = socket_server("127.0.0.1", toInt(env("SMOKE_PORT")));
socket_set_nonblocking(server);
json fds = [server];
str ham = ",";
while (true) {
    json r = http_poll(fds, 1000);
    if (length(r) == 0) { continue; }
    int idx = r[length(r) - 1];
    if (r[0] == 0) { idx = 0; }
    int fd = fds[idx];
    if (idx == 0) {
        int c = socket_accept(server);
        if (c >= 0) { push(fds, c); }
        continue;
    }
    str q = "";
    if (contains(ham, "," + toString(fd) + ",")) { q = socket_receive(fd, 65536); }
    else { q = http_recv_ready(fd, 100000); }
    if (length(q) == 0) { continue; }
    json req = http_parse_request(q);
    str yol = req["path"];
    if (yol == "/ham") { ham = ham + toString(fd) + ","; }
    http_send_queued(fd, http_create_response(200, "text/plain", yol, "", 1), 1);
}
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


class Istemci:
    def __init__(self, port, rcvbuf=0):
        self.s = socket.socket()
        if rcvbuf:
            self.s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, rcvbuf)
        self.s.settimeout(10)
        self.s.connect(("127.0.0.1", port))
        self.f = self.s.makefile("rb")

    def gonder(self, *yollar):
        self.s.sendall(b"".join(b"GET %s HTTP/1.1\r\nHost: x\r\n\r\n" % y.encode() for y in yollar))

    def oku(self):
        """Yanit govdesi; kapandiysa ya da 10 s icinde gelmediyse None."""
        try:
            return self._oku()
        except OSError:
            return None

    def _oku(self):
        n = None
        while True:
            satir = self.f.readline()
            if not satir:
                return None
            if satir == b"\r\n":
                break
            m = re.match(rb"(?i)content-length: *(\d+)", satir)
            if m:
                n = int(m.group(1))
        return self.f.read(n).decode()

    def kapat(self):
        self.f.close()
        self.s.close()


def ayni_turda(p, is_):
    """Surec durdurulmusken gonderilen istekler tek poll turuna duser."""
    os.kill(p.pid, signal.SIGSTOP)
    try:
        is_()
        time.sleep(0.05)
    finally:
        os.kill(p.pid, signal.SIGCONT)


def sirala(once, sonra):
    """Turda `once`nin `sonra`dan ONCE islenmesini saglar: dongu, istegi yeni
    islenen baglantiyi poll listesinin basina koyar. Yoksa sira onceki
    adimlarin turlara nasil bolundugune bagli (macOS CI'da tersti)."""
    for c in (sonra, once):
        c.gonder("/yanki/sira")
        c.oku()


def halka_acik(pid):
    d = "/proc/%d/fd" % pid
    return any("io_uring" in os.readlink(os.path.join(d, x)) for x in os.listdir(d))


def teker(exe, uring):
    ad = "halka acik" if uring else "halka kapali"
    port = free_port()
    env = dict(os.environ, SMOKE_PORT=str(port), TULPAR_HTTP_URING="1" if uring else "0")
    p = subprocess.Popen([exe], env=env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL)
    try:
        cs = []
        for _ in range(100):
            try:
                cs.append(Istemci(port))
                if len(cs) == 6:
                    break
            except OSError:
                time.sleep(0.05)
        for c in cs:
            c.s.settimeout(3)
            c.gonder("/ilk")
            c.oku()
        for tur, etiket in ((0, "turda okunmayan istek kaybolmadi"),
                            (1, "okuyucu degisince istek kaybolmadi")):
            if tur:
                for c in cs[1:4]:
                    c.gonder("/ham")
                    c.oku()
            ayni_turda(p, lambda: [c.gonder("/t%d_%d" % (tur, i)) for i, c in enumerate(cs)])
            yan = [c.oku() for c in cs]
            check("%s: %s" % (ad, etiket), yan == ["/t%d_%d" % (tur, i) for i in range(6)], str(yan))
    finally:
        p.kill()
        p.wait(5)


def olc(exe, uring):
    ad = "halka acik" if uring else "halka kapali"
    port = free_port()
    env = dict(os.environ, SMOKE_PORT=str(port), TULPAR_WINGS_HOST="127.0.0.1",
               TULPAR_WINGS_NODOCS="1", TULPAR_HTTP_QUIET="1",
               TULPAR_HTTP_URING="1" if uring else "0")
    p = subprocess.Popen([exe], env=env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL)
    try:
        for _ in range(100):
            try:
                ilk = Istemci(port)
                break
            except OSError:
                time.sleep(0.05)
        ilk.gonder("/yanki/0")
        check("%s: sunucu yanit veriyor" % ad, ilk.oku() == "yanki-0")
        if sys.platform.startswith("linux"):
            acik = halka_acik(p.pid)
            if uring and not acik:
                print("  ATLANDI %s: io_uring burada kapali, yedek yol olculuyor" % ad)
            else:
                check("%s: /proc fd" % ad, acik == uring)

        hata = []

        def isci(k):
            c = Istemci(port)
            for i in range(100):
                c.gonder("/yanki/%d_%d" % (k, i))
                y = c.oku()
                if y != "yanki-%d_%d" % (k, i):
                    hata.append((k, i, y))
                    break
            c.kapat()
        ip = [threading.Thread(target=isci, args=(k,)) for k in range(32)]
        [t.start() for t in ip]
        [t.join() for t in ip]
        check("%s: 3200 yanit dogru istemciye gitti" % ad, not hata, str(hata[:2]) if hata else "")

        cs = [Istemci(port) for _ in range(6)]
        for i, c in enumerate(cs):   # hepsi kabul edilmis olsun
            c.gonder("/yanki/k%d" % i)
            c.oku()

        def birlikte():
            for i, c in enumerate(cs):
                c.gonder("/yanki/b%d" % i)
            cs[2].s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
            cs[2].kapat()
        ayni_turda(p, birlikte)
        kalan = [(i, c.oku()) for i, c in enumerate(cs) if i != 2]
        check("%s: turda kopan istemci digerlerini bozmadi" % ad,
              all(y == "yanki-b%d" % i for i, y in kalan) and p.poll() is None)

        okumayan = [Istemci(port, rcvbuf=4096) for _ in range(2)]
        for c in okumayan:
            c.gonder(*["/dolu/%d" % i for i in range(300)])
        time.sleep(0.5)
        cs[0].gonder("/yanki/arada")
        check("%s: okumayanlar varken digerleri yanit aliyor" % ad, cs[0].oku() == "yanki-arada")
        bozuk = 0
        for c in okumayan:
            for i in range(300):
                y = c.oku()
                if y is None or not y.startswith("%d:" % i) or len(y) != len("%d:" % i) + 15000:
                    bozuk += 1
                    break
            c.kapat()
        check("%s: 600 buyuk yanit sirali ve eksiksiz" % ad, bozuk == 0, "(%d istemcide bozuk)" % bozuk)

        govdeler = [b"a" * 20000 + b"A", b"b" * 3000 + b"B", b"c" * 4096 + b"C", b"d" * 9000 + b"D"]
        ps = [Istemci(port) for _ in range(5)]
        for c in ps:
            c.gonder("/yanki/p")   # on okuma yalniz daha once istek gelmis fd'de
            c.oku()

        def posta():
            for i, (c, g) in enumerate(zip(ps, govdeler)):
                tam = b"POST /govde HTTP/1.1\r\nHost: x\r\nContent-Length: %d\r\n\r\n" % len(g) + g
                c.s.sendall(tam[:5000] if i == 3 else tam)
                if i == 3:
                    ps[i].kalan = tam[5000:]
            ps[4].kapat()
        ayni_turda(p, posta)
        time.sleep(0.05)
        ps[3].s.sendall(ps[3].kalan)
        yan = [c.oku() for c in ps[:4]]
        check("%s: ayni turda buyuk/yarim govdeler dogru" % ad,
              yan == ["%d:%s%s" % (len(g), chr(g[0]), chr(g[-1])) for g in govdeler], str(yan))

        c = Istemci(port)
        # Buyuk govde YOLLANMIYOR: sunucu Content-Length'e bakip okumadan reddeder ve
        # kapatir; govdeyi yollayan istemci macOS'ta ECONNRESET yiyordu (#561 CI).
        # Sinir denetlenmezse sunucu govdeyi bekler, 413 gelmez.
        c.s.sendall(b"".join(b"POST /govde HTTP/1.1\r\nHost: x\r\nContent-Length: %d\r\n\r\n" % n + g
                             for n, g in ((5, b"z" * 5), (200000, b""))))
        ilk_y = c.oku()
        try:
            durum = c.f.readline()
        except OSError:
            durum = b""
        check("%s: ardisik istekte govde siniri" % ad,
              ilk_y == "5:zz" and b" 413 " in durum, "%s %r" % (ilk_y, durum))
        c.kapat()

        # Listede once cs[0], sonra cs[1]: hazir yanit 200 ms'lik handler'i
        # beklerse ~200 ms, beklemezse hemen gelir. Isitma: `soguma` dolsun.
        cs[3].gonder("/yavas")
        cs[3].oku()

        sirala(cs[0], cs[1])

        def hizli_yavas():
            cs[0].gonder("/yanki/hizli")
            cs[1].gonder("/yavas")
        ayni_turda(p, hizli_yavas)
        t0 = time.time()
        y = cs[0].oku()
        dt = time.time() - t0
        check("%s: hazir yanit yavas handler'i beklemedi" % ad, y == "yanki-hizli" and dt < 0.1,
              "(%.0f ms)" % (dt * 1000))
        cs[1].oku()

        # Biriktirme yeniden acilsin (soguma 1024 istek), sonra ayni turda exit().
        for _ in range(11):
            cs[4].gonder(*["/yanki/s"] * 100)
            for _ in range(100):
                cs[4].oku()

        sirala(cs[0], cs[1])

        def cikis():
            cs[0].gonder("/yanki/son")
            cs[1].gonder("/cik")
        ayni_turda(p, cikis)
        check("%s: exit() eden turun hazir yaniti gitti" % ad, cs[0].oku() == "yanki-son")
        p.wait(5)
    finally:
        if p.poll() is None:
            p.kill()
        p.wait(5)


ESKI_CEKIRDEK = r'''
#define _GNU_SOURCE
#include <dlfcn.h>
#include <linux/io_uring.h>
#include <stdarg.h>
#include <sys/syscall.h>
long syscall(long n, ...) {
    static long (*asil)(long, ...);
    if (!asil) asil = (long (*)(long, ...))dlsym(RTLD_NEXT, "syscall");
    va_list v; va_start(v, n);
    long a[6]; for (int i = 0; i < 6; i++) a[i] = va_arg(v, long);
    va_end(v);
    long r = asil(n, a[0], a[1], a[2], a[3], a[4], a[5]);
    if (n == __NR_io_uring_setup && r >= 0)
        ((struct io_uring_params *)a[1])->features &= 7;  /* 5.5: bit 0-2 */
    return r;
}
'''


def eski_cekirdek(exe, tmp):
    c = os.path.join(tmp, "eski.c")
    with open(c, "w") as f:
        f.write(ESKI_CEKIRDEK)
    so = os.path.join(tmp, "eski.so")
    r = subprocess.run(["cc", "-shared", "-fPIC", "-o", so, c, "-ldl"], capture_output=True, text=True)
    if r.returncode != 0:
        print("  ATLANDI eski cekirdek taklidi: derlenmedi: " + r.stderr[:200])
        return
    port = free_port()
    p = subprocess.Popen([exe], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                         env=dict(os.environ, SMOKE_PORT=str(port), LD_PRELOAD=so, TULPAR_HTTP_URING="1"))
    try:
        s = None
        for _ in range(100):
            try:
                s = Istemci(port)
                break
            except OSError:
                time.sleep(0.05)
        s.gonder("/a")
        check("eski cekirdek: yanit var, halka kullanilmiyor", s.oku() == "/a" and not halka_acik(p.pid))
    finally:
        p.kill()
        p.wait(5)


def main():
    if not hasattr(signal, "SIGSTOP"):
        print("SKIP: wings_toplu_gonderim_smoke — SIGSTOP yok (Windows)")
        return 0
    with tempfile.TemporaryDirectory() as tmp:
        exeler = []
        for ad, kaynak in (("s", SERVER), ("teker", TEKER)):
            src = os.path.join(tmp, ad + ".tpr")
            with open(src, "w") as f:
                f.write(kaynak)
            exe = os.path.join(tmp, ad)
            r = subprocess.run([TUL, "build", src, exe], capture_output=True, text=True)
            if r.returncode != 0:
                print(r.stdout[-800:] + r.stderr[-800:])
                print("FAIL: wings_toplu_gonderim_smoke — %s derlenmedi" % ad)
                return 1
            exeler.append(exe)
        for uring in (True, False):
            olc(exeler[0], uring)
            teker(exeler[1], uring)
        if sys.platform.startswith("linux"):
            eski_cekirdek(exeler[1], tmp)
    if fails:
        print("FAIL: wings_toplu_gonderim_smoke — %d dustu" % len(fails))
        return 1
    print("PASS: wings_toplu_gonderim_smoke — yanitlar dogru, sirali, yavas handler'i beklemiyor")
    return 0


if __name__ == "__main__":
    sys.exit(main())
