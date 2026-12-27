#!/usr/bin/env python3
"""`tulpar check --json` KAPISI (2026-12-27).

Yapay zeka araclari ve CI hatalari buradan okuyor: cikti gecerli JSON olmali,
her tani dogru dosya / satir / sutunu tasimali, cikis kodu `ok` ile ayni sozu
soylemeli ve stdout'a baska hicbir sey karismamali.

Ayrica: baska dillerden tasinan adlar tablosu (kForeignNames,
src/aot/llvm_backend.cpp) — onerilen her Tulpar adi gercekten var, tablodaki
her yabanci ad gercekten yok.

  python3 tests/check_json.py [./tulpar]
"""
import json
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

KOK = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TUL = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(KOK, "tulpar"))
if not os.path.exists(TUL) and os.path.exists(TUL + ".exe"):
    TUL += ".exe"
ORTAM = {k: v for k, v in os.environ.items() if not k.startswith("TULPAR_")}
ORTAM["LC_ALL"] = "C"

# (ad, dosyalar, bayraklar, cikis, [(severity, kind, dosya, satir, sutun, metin)])
# sutun None = beklenmiyor/bakilmiyor.
DURUMLAR = [
    ("temiz", {"a.tpr": 'int x = 1;\nprint(x);\n'}, [], 0, []),
    ("bilinmeyen_ad", {"a.tpr": 'int cnt = 1;\nprint(cntt);\n'}, [], 1,
     [("error", "compile", "a.tpr", 2, 7, "undefined variable 'cntt'")]),
    ("sozdizimi", {"a.tpr": 'print(1);\nint x = 5\nprint(x);\n'}, [], 1,
     [("error", "compile", "a.tpr", 2, None, "Expected ';'")]),
    ("kapanmayan_dizgi", {"a.tpr": 'print(1);\nstr s = "abc;\n'}, [], 1,
     [("error", "compile", "a.tpr", 2, 9, "string not terminated"),
      ("error", "compile", "a.tpr", 2, None, "Expected ';'")]),
    ("tip_uyari", {"a.tpr": '\nint x = "a";\n'}, [], 0,
     [("warning", "type", "a.tpr", 2, 5, "expected int, got str")]),
    ("tip_strict", {"a.tpr": '\nint x = "a";\n'}, ["--strict"], 1,
     [("error", "type", "a.tpr", 2, 5, "expected int, got str")]),
    # Kodgen ve tip denetimi ayni sorunu bulur: TEK tani.
    ("alan_tek_tani", {"a.tpr": 'struct P { int x; }\nP p = { x: 1 };\nprint(p.zz);\n'},
     ["--strict"], 1, [("error", "compile", "a.tpr", 3, 9, "struct 'P' has no field 'zz'")]),
    ("import_yok", {"a.tpr": 'import "yok/b.tpr";\nprint(1);\n'}, [], 1,
     [("error", "compile", "a.tpr", 1, None, "Could not import file 'yok/b.tpr'")]),
    # Modulun hatasi modulun adi ve satiriyla.
    ("modul_hatasi", {"a.tpr": 'import "m.tpr";\nprint(f());\n',
                      "m.tpr": '\n\nfunc f(): int { return olmayan; }\n'}, [], 1,
     [("error", "compile", "m.tpr", 3, 24, "undefined variable 'olmayan'")]),
    ("thread_create", {"a.tpr": 'int t = thread_create(yokf, 1);\n'}, [], 1,
     [("error", "compile", "a.tpr", 1, 23, "no function named 'yokf'")]),
    # Calisma zamaninin ic C adi kullanici fonksiyonu degil (eskiden SIGSEGV).
    ("ic_c_adi", {"a.tpr": 'printf("a");\naot_print_value(1);\n'}, [], 1,
     [("error", "compile", "a.tpr", 1, 1, "no function named 'printf'"),
      ("error", "compile", "a.tpr", 2, 1, "no function named 'aot_print_value'")]),
    ("yerlesik_deger", {"a.tpr": 'json s = map(["a"], upper);\n'}, [], 1,
     [("error", "compile", "a.tpr", 1, 21, "undefined variable 'upper'")]),
    ("utf8_yol", {"şehir.tpr": 'str s = "ğ\\"";\nprint(yokk);\n'}, [], 1,
     [("error", "compile", "şehir.tpr", 2, 7, "undefined variable 'yokk'")]),
]


def kos(dizin, dosya, bayraklar=()):
    r = subprocess.run([TUL, "check", "--json", *bayraklar, dosya], cwd=dizin,
                       capture_output=True, env=ORTAM, timeout=120)
    return r.returncode, r.stdout.decode("utf-8"), r.stderr.decode("utf-8", "replace")


def denetle(durum, kok):
    ad, dosyalar, bayraklar, cikis, beklenen = durum
    d = os.path.join(kok, ad)
    os.mkdir(d)
    for f, m in dosyalar.items():
        with open(os.path.join(d, f), "w", encoding="utf-8", newline="\n") as h:
            h.write(m)
    rc, out, err = kos(d, next(iter(dosyalar)), bayraklar)
    try:
        j = json.loads(out)
    except ValueError as e:
        return "%s: stdout JSON degil (%s): %r %r" % (ad, e, out[:200], err[:200])
    ds = j["diagnostics"]
    hata = sum(x["severity"] == "error" for x in ds)
    if rc != cikis or j["ok"] != (cikis == 0) or j["errors"] != hata or \
            j["warnings"] != len(ds) - hata:
        return "%s: cikis/ok/sayac tutmuyor (rc=%d): %s" % (ad, rc, out)
    if len(ds) != len(beklenen):
        return "%s: %d tani bekleniyordu: %s" % (ad, len(beklenen), out)
    for x, (sev, tur, dosya, satir, sutun, metin) in zip(ds, beklenen):
        if x["severity"] != sev or x["kind"] != tur or os.path.basename(x["file"]) != dosya or \
                x.get("line") != satir or metin not in x["message"] or \
                (sutun is not None and x.get("column") != sutun):
            return "%s: beklenen %r, gelen %r" % (ad, (sev, tur, dosya, satir, sutun, metin), x)
    return None


def yabanci_adlar(kok):
    kaynak = open(os.path.join(KOK, "src/aot/llvm_backend.cpp"), encoding="utf-8").read()
    tablo = kaynak.split("kForeignNames[] = {", 1)[1].split("};", 1)[0]
    ciftler = re.findall(r'\{"(\w+)", (?:"(\w+)"|nullptr)\}', tablo)
    yerlesik = set(re.findall(r'^\s*\{"(\w+)",', open(
        os.path.join(KOK, "src/lsp/builtins.cpp"), encoding="utf-8").read(), re.M))
    hatalar = [] if len(ciftler) > 20 else ["kForeignNames okunamadi (%d)" % len(ciftler)]
    hatalar += ["onerilen '%s' yerlesik degil" % t for _, t in ciftler if t and t not in yerlesik]
    yol = os.path.join(kok, "yabanci.tpr")
    with open(yol, "w", encoding="utf-8") as h:
        h.write("".join("%s(1);\n" % y for y, _ in ciftler))
    ds = json.loads(kos(kok, "yabanci.tpr")[1])["diagnostics"]
    ipucu = {x["line"]: x.get("hint", "") for x in ds if x["severity"] == "error"}
    for i, (y, t) in enumerate(ciftler, 1):
        bek = "in Tulpar use: %s()" % t if t else "no such built-in"
        if bek not in ipucu.get(i, ""):
            hatalar.append("'%s': '%s' ipucu yok (gelen: %r)" % (y, bek, ipucu.get(i)))
    return hatalar


def main():
    with tempfile.TemporaryDirectory(prefix="check_") as d:
        with ThreadPoolExecutor(4) as ex:
            hatalar = [h for h in ex.map(lambda x: denetle(x, d), DURUMLAR) if h]
        hatalar += yabanci_adlar(d)
        # POZITIF KONTROL: yanlis satir beklentisi kirmizi olmali.
        ad, dosyalar, b, c, bek = DURUMLAR[1]
        bozuk = [(bek[0][0], bek[0][1], bek[0][2], 1) + bek[0][4:]]
        if denetle(("kontrol", dosyalar, b, c, bozuk), d) is None:
            hatalar.append("KONTROL: yanlis satir GECTI — kapi olcmuyor")
        if subprocess.run([TUL, "check", "--json", "yok.tpr"], cwd=d, env=ORTAM,
                          capture_output=True).returncode != 2:
            hatalar.append("olmayan dosya cikis 2 vermeli")
    for h in hatalar:
        print("FAIL:", h)
    if hatalar:
        return 1
    print("PASS: check_json — %d durum + yabanci ad tablosu" % len(DURUMLAR))
    return 0


if __name__ == "__main__":
    sys.exit(main())
