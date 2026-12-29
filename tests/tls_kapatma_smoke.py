"""Bir thread tls_recv'de beklerken otekinin tls_close cagirmasi (2026-12-29).

Eskiden SSL nesnesi okuyanin altindan birakiliyordu: bekleyen okuma hic
uyanmiyor, istemci kapaninca da birakilmis bellege dokunuyordu. Simdi okuyan
uyanir (bos dizgi) ve baglantiyi son kullanan birakir. Istemciler susar; 40
baglantinin hepsinde okuyan thread'in bittigi olculur.

SKIP (cikis 0): openssl yok ya da ikili TLS'siz derlenmis.
"""
import os
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
import threading

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from wings_tls_smoke import find_tulpar_exe, gen_self_signed  # noqa: E402

PORT = 30457
TUR = 40
KAYNAK = """
func oku(int ssl) {
    try { return len(tls_recv(ssl, 4096)); } catch (e) { return 0; }
}
int ctx = tls_init("__CERT__", "__KEY__");
if (ctx == 0) { print("TLSYOK"); exit(0); }
int s = socket_server("127.0.0.1", __PORT__);
print("HAZIR");
int okunan = 0;
for (int i = 0; i < __TUR__; i++) {
    int ssl = tls_accept(ctx, socket_accept(s));
    int t = thread_create(oku, ssl);
    sleep(i % 4);
    tls_close(ssl);
    okunan = okunan + thread_join(t);
}
print("BITTI", okunan);
"""


def istemciler() -> None:
    b = ssl.create_default_context()
    b.check_hostname = False
    b.verify_mode = ssl.CERT_NONE
    acik = []  # acik tut: okuyani yalniz tls_close uyandirsin
    for _ in range(TUR):
        try:
            h = socket.create_connection(("127.0.0.1", PORT), timeout=10)
            acik.append(b.wrap_socket(h))
        except OSError:
            return


def main() -> int:
    exe = find_tulpar_exe()
    d = tempfile.mkdtemp()
    try:
        ck = gen_self_signed(d)
        if not ck:
            print("SKIP: openssl yok")
            return 0
        src = os.path.join(d, "tlsk.tpr")
        ikili = os.path.join(d, "tlsk")
        with open(src, "w", encoding="utf-8") as f:
            f.write(KAYNAK.replace("__CERT__", ck[0].replace("\\", "/"))
                    .replace("__KEY__", ck[1].replace("\\", "/"))
                    .replace("__PORT__", str(PORT)).replace("__TUR__", str(TUR)))
        r = subprocess.run([exe, "build", src, ikili], capture_output=True, text=True, timeout=120)
        if r.returncode != 0:
            print("FAIL: derlenmedi\n" + r.stdout[-800:] + r.stderr[-800:])
            return 1
        p = subprocess.Popen([ikili], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        ilk = p.stdout.readline().strip()
        if ilk != "HAZIR":
            p.kill()
            if ilk == "TLSYOK":
                print("SKIP: TLS'siz derleme")
                return 0
            print("FAIL: sunucu acilmadi: " + ilk)
            return 1
        threading.Thread(target=istemciler, daemon=True).start()
        try:
            cikti, _ = p.communicate(timeout=30)
        except subprocess.TimeoutExpired:
            p.kill()
            print("FAIL: tls_close, tls_recv'de bekleyen thread'i uyandirmadi (30 sn)")
            return 1
        if p.returncode != 0 or "BITTI 0" not in cikti:
            print(f"FAIL: cikis {p.returncode}: {cikti[-400:]}")
            return 1
        print(f"tls_kapatma OK: {TUR} baglanti okunurken kapatildi")
        return 0
    finally:
        shutil.rmtree(d, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
