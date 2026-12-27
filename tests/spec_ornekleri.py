#!/usr/bin/env python3
"""BELGE ORNEKLERI KAPISI (2026-11-26) — docs/SPEC.md calistirilabilir;
2026-12-27'den beri docs/AI_GUIDE.md de (`// output:` / `// error:` yazimiyla).

Bu belgelerdeki her ```tpr blogu derlenir:
  * `// cikti:` satirlari varsa: ardindaki `// <satir>`lar beklenen stdout
    (bayt bayt; bos satir `//`), program 0 ile cikmali.
  * `// hata: <alt dizgi>` varsa: derleme BASARISIZ olmali ve tani o alt
    dizgiyi icermeli.
  * Ikisi de yoksa blok yalniz DERLENMELI.
Belge ile derleyici ayrisirsa kirmizi — belge eskiyemez.

KONTROL: bir ornegin beklenen ciktisi bozulmus kopyasiyla kapi kirmizi
olmali (karsilastirici gercekten karsilastiriyor mu) — her kosuda yapilir.
"""
import os
import re
import subprocess
import sys
import tempfile

KOK = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BELGELER = ("SPEC.md", "AI_GUIDE.md")
TUL = os.path.join(KOK, "tulpar")


def bloklar(metin):
    out = []
    for m in re.finditer(r"```tpr\n(.*?)```", metin, re.S):
        satir = metin[:m.start()].count("\n") + 1
        out.append((satir, m.group(1)))
    return out


def ayrik(kod):
    """(program, beklenen_cikti|None, beklenen_hata|None)"""
    lines = kod.split("\n")
    cikti, hata = None, None
    prog = []
    i = 0
    while i < len(lines):
        l = lines[i]
        if l.strip() in ("// cikti:", "// output:"):
            cikti = []
            for k in lines[i + 1:]:
                if k.startswith("// "):
                    cikti.append(k[3:])
                elif k.strip() == "//":
                    cikti.append("")
                elif k.strip() == "":
                    continue
                else:
                    break
            break
        mh = re.match(r"\s*// (?:hata|error): (.*)$", l)
        if mh:
            hata = mh.group(1).strip()
            i += 1
            continue
        prog.append(l)
        i += 1
    return "\n".join(prog) + "\n", cikti, hata


def kos(prog, cikti, hata, d, ad):
    yol = os.path.join(d, ad + ".tpr")
    open(yol, "w", encoding="utf-8").write(prog)
    env = dict(os.environ, DISPLAY="", WAYLAND_DISPLAY="", LC_ALL="C")
    b = subprocess.run([TUL, "build", yol, os.path.join(d, ad)], cwd=d, capture_output=True,
                       text=True, env=env, timeout=300)
    if hata is not None:
        if b.returncode == 0:
            return "derleme BASARILI, hata bekleniyordu: " + hata
        tani = b.stdout + b.stderr
        env_tr = dict(env, LC_ALL="tr_TR.UTF-8", LANG="tr_TR.UTF-8")
        b2 = subprocess.run([TUL, "build", yol, os.path.join(d, ad)], cwd=d, capture_output=True,
                            text=True, env=env_tr, timeout=300)
        tani += b2.stdout + b2.stderr
        if hata not in tani:
            return "beklenen tani yok: '%s'\n%s" % (hata, tani[-600:])
        return None
    if b.returncode != 0:
        return "derlenmedi:\n" + (b.stdout + b.stderr)[-800:]
    if cikti is None:
        return None
    r = subprocess.run([os.path.join(d, ad)], cwd=d, capture_output=True, text=True, env=env,
                       timeout=60)
    gercek = r.stdout.rstrip("\n").split("\n") if r.stdout else []
    if r.returncode != 0:
        return "cikis kodu %d\n%s" % (r.returncode, r.stderr[-400:])
    if gercek != cikti:
        return "cikti farkli:\n  beklenen %r\n  gercek   %r" % (cikti, gercek)
    return None


def main():
    isler = []
    for belge in BELGELER:
        bl = bloklar(open(os.path.join(KOK, "docs", belge), encoding="utf-8").read())
        if not bl:
            print("FAIL: docs/%s'de ornek bulunamadi" % belge)
            return 1
        isler += [(belge, satir) + ayrik(kod) for satir, kod in bl]
    hatalar = []
    with tempfile.TemporaryDirectory(prefix="spec_") as d:
        for n, (belge, satir, prog, cikti, hata) in enumerate(isler):
            e = kos(prog, cikti, hata, d, "o%d" % n)
            if e:
                hatalar.append("%s:%d: %s" % (belge, satir, e))
        # KONTROL (belge basina): bozulmus beklenen cikti kirmizi olmali.
        for belge in BELGELER:
            ornek = next(((p, c) for b, _, p, c, _ in isler if b == belge and c is not None), None)
            if ornek is None:
                hatalar.append("KONTROL: %s'de ciktili ornek yok" % belge)
            elif kos(ornek[0], ornek[1] + ["FAZLA SATIR"], None, d, "kontrol") is None:
                hatalar.append("KONTROL: bozulmus beklenen cikti GECTI — karsilastirici olcmuyor")
    # `tulpar guide` bu agactaki kilavuzu basmali (gomulu kopya bayat olmasin).
    g = subprocess.run([TUL, "guide"], capture_output=True, text=True, encoding="utf-8")
    kilavuz = open(os.path.join(KOK, "docs", "AI_GUIDE.md"), encoding="utf-8").read()
    if g.returncode != 0 or g.stdout != kilavuz:
        hatalar.append("`tulpar guide` ciktisi docs/AI_GUIDE.md ile ayni degil")
    for h in hatalar:
        print("FAIL:", h)
    if hatalar:
        print("FAIL: spec_ornekleri — %d hata, %d ornek" % (len(hatalar), len(isler)))
        return 1
    print("PASS: spec_ornekleri — %s: %d ornegin hepsi derleyiciyle ayni "
          "(kontrol: bozuk beklenti kirmizi)" % (", ".join(BELGELER), len(isler)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
