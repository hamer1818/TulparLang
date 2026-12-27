#!/usr/bin/env python3
"""CALISMA ZAMANI HATASINDA SATIR KAPISI (2026-12-27).

Yakalanmayan hata `  --> dosya:satir` basmali; satir YANLIS olmaktansa hic
basilmamali (bayat satir ve is parcacigi durumlari). Bkz. hata_yeri_isaretle
(src/aot/llvm_backend.cpp) ve aot_hata_yeri (src/vm/runtime_bindings.cpp).

  python3 tests/hata_satiri.py [./tulpar]
"""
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
ORTAM.update(LC_ALL="C", TULPAR_AOT_NOCACHE="1")

# (ad, dosyalar, hata metni, beklenen "dosya:satir" | None = satir basilmamali)
DURUMLAR = [
    ("tipli_dizi", {"a.tpr": "func f(int[] a, int i): int {\n  return a[i];\n}\nint[] a = [1];\nprint(f(a, 7));\n"},
     "out of bounds", "a.tpr:2"),
    ("tipli_dizi_yazma", {"a.tpr": "int[] a = [1];\nint k = 9;\n\na[k] = 5;\nprint(a);\n"},
     "out of bounds", "a.tpr:4"),
    ("json_okuma", {"a.tpr": "func f(a, i) {\n\n  return a[i];\n}\njson j = [1];\nprint(f(j, 7));\n"},
     "out of bounds", "a.tpr:3"),
    ("bolme", {"a.tpr": "func g(int z): int {\n  int y = 1;\n  return y / z;\n}\nprint(g(0));\n"},
     "Division by zero", "a.tpr:3"),
    ("struct_dizi", {"a.tpr": "struct V { int x; }\nV[] v = [];\nprint(v[3].x);\n"},
     "out of bounds", "a.tpr:3"),
    ("throw", {"a.tpr": "func h(int n) {\n  if (n > 1) {\n    throw \"patladi\";\n  }\n}\nh(5);\n"},
     "patladi", "a.tpr:3"),
    # Dongu kosulu govdeden once: govdenin son satirini degil kosulu gostermeli.
    ("dongu_kosulu", {"a.tpr": "int[] a = [1, 1];\nint i = 0;\nwhile (a[i] == 1) {\n  i += 1;\n\n  i += 0;\n}\n"},
     "out of bounds", "a.tpr:3"),
    ("modul", {"a.tpr": "import \"m.tpr\";\nprint(mf(0));\n",
               "m.tpr": "\nfunc mf(int z): int {\n  return 1 / z;\n}\n"},
     "Division by zero", "m.tpr:3"),
    # Yakalanan hatadan sonraki hata kendi satirini verir.
    ("yakala_sonra", {"a.tpr": "int[] a = [1];\nint k = 4;\ntry { print(a[k]); } catch (e) { print(\"x\"); }\nprint(a[k]);\n"},
     "out of bounds", "a.tpr:4"),
    # BAYAT SATIR: 2. satirdaki okuma basarili, hata etiketsiz bir yerlesikten
    # geliyor -> satir yok (yanlis satir degil).
    ("bayat", {"a.tpr": "json j = [1];\nprint(j[0]);\nstr ad = \"yokki\" + j[0];\ncall(ad, 1, 2);\n"},
     "Uncaught Exception", None),
    ("is_parcacigi", {"a.tpr": "func w(x) { return x; }\nint t = thread_create(w, 1);\nprint(thread_join(t));\nint[] a = [1];\nint k = 3;\nprint(a[k]);\n"},
     "out of bounds", None),
]


def kos(durum, kok):
    ad, dosyalar, metin, yer = durum
    d = os.path.join(kok, ad)
    os.mkdir(d)
    for f, m in dosyalar.items():
        with open(os.path.join(d, f), "w", encoding="utf-8", newline="\n") as h:
            h.write(m)
    r = subprocess.run([TUL, "a.tpr"], cwd=d, capture_output=True, env=ORTAM, timeout=120)
    out = (r.stdout + r.stderr).decode("utf-8", "replace")
    m = re.search(r"Uncaught Exception: .*\r?\n(?:  --> (.*))?", out)
    if r.returncode == 0 or metin not in out or not m:
        return "%s: hata beklenen gibi degil (rc=%d): %r" % (ad, r.returncode, out[-400:])
    gelen = m.group(1).strip().replace("\\", "/").split("/")[-1] if m.group(1) else None
    if gelen != yer:
        return "%s: yer %r bekleniyordu, gelen %r" % (ad, yer, gelen)
    return None


def main():
    with tempfile.TemporaryDirectory(prefix="satir_") as d:
        with ThreadPoolExecutor(4) as ex:
            hatalar = [h for h in ex.map(lambda x: kos(x, d), DURUMLAR) if h]
        # POZITIF KONTROL: yanlis satir beklentisi kirmizi olmali.
        ad, dosyalar, metin, _ = DURUMLAR[0]
        if kos(("kontrol", dosyalar, metin, "a.tpr:1"), d) is None:
            hatalar.append("KONTROL: yanlis satir GECTI — kapi olcmuyor")
    for h in hatalar:
        print("FAIL:", h)
    if hatalar:
        return 1
    print("PASS: hata_satiri — %d durum" % len(DURUMLAR))
    return 0


if __name__ == "__main__":
    sys.exit(main())
