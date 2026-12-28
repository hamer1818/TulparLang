#!/usr/bin/env python3
"""Hız gerileme denetimi: iki derleyiciyi aynı makinede yan yana ölçer.

    python3 gerileme.py --taban <eski/tulpar> --yeni <yeni/tulpar>
    python3 gerileme.py --yeni <tulpar> --oz-sinama      # denetimin denetimi

Çıkış: 0 gerileme yok (ya da hepsi kabul edilmiş), 1 gerileme var, 2 ölçülemedi.

KABUL: kazancı açıkça büyük bir PR bir programı yavaşlatıyorsa, PR açıklamasına
program başına bir satır yazılır ve iş yeniden koşturulur:

    Hız-kabul: <program>: <gerekçe, kazanç ve kayıp ölçüleriyle>

Yalnız adı yazılan program kabul edilir; başka bir gerileme yine kırmızıdır.

NEDEN KAYITLI BİR SAYIYLA KARŞILAŞTIRMIYOR: CI koşucusunun işlemcisi koşumdan
koşuma değişiyor. Taban ile yeni AYNI koşumda, dönüşümlü ölçülür.

NEDEN TEK İKİLİ YETMİYOR: `callfn` 2026-12-26'da yalnız kod yerleşimi
değiştiği için 91 ms'den 157 ms'ye çıktı (docs/mindmap/Performance.md "split
dilimleri"). Aynı ikiliyi çok koşmak bunu göstermez, yerleşim ikilide sabit.
Bu yüzden her program her derleyiciyle birkaç kez, linkte öne farklı boyda
dolgu konarak kurulur.

KARAR iki koşulu birden ister:
  * yerleşimlerin ORTANCASI eşikten fazla yavaş, VE
  * EN İYİ yerleşim de eşikten fazla yavaş (yerleşim şansı en iyiyi oynatmaz;
    gerçek bir gerileme bütün yerleşimleri yavaşlatır).
Eşiği aşan program BAŞKA yerleşimlerle baştan ölçülür; yalnız ikisinde de
yavaşsa gerileme sayılır.

GÖRMEDİĞİ: eşiğin altında kalan yavaşlama (PR başına %3 birikebilir) ve
benchmarks/fair dışındaki kod.
"""
import argparse, os, re, shutil, statistics, subprocess, sys, tempfile
from pathlib import Path

import run

HERE = Path(__file__).resolve().parent

# run.py'nin iş yükleri, süresi birkaç ms olanlar büyütülerek: 0,4 ms'lik bir
# koşumda ölçülen süreç başlatmadır.
N = {k: n for k, (n, _) in run.BENCH.items()}
N.update({"fib": "42", "sieve": "20000000", "strcat": "8000000",
          "arrayiter": "40000000"})

# Dolgu boyları (bayt). İki tur ORTAK yerleşim kullanmaz.
TUR1 = (0, 48, 208, 400, 592, 848)
TUR2 = (16, 112, 176, 304, 336, 464, 528, 656, 720, 912)


class Olculemedi(Exception):
    pass


def kabulleri_oku(metin):
    """PR açıklamasındaki `Hız-kabul:` satırları: {program: gerekçe}.

    Bozuk satır sessizce atlanmaz: yazım hatası "neden hâlâ kırmızı" diye
    aratırdı."""
    kabul = {}
    for satir in metin.splitlines():
        m = re.match(r"\s*H[ıi]z-kabul\s*:(.*)", satir, re.I)
        if not m:
            continue
        program, _, gerekce = (x.strip() for x in m.group(1).partition(":"))
        if program not in N:
            raise Olculemedi(f"Hız-kabul satırında bilinmeyen program: {program!r} "
                             f"(bilinenler: {', '.join(N)})")
        if len(gerekce) < 20:
            raise Olculemedi(f"Hız-kabul: {program} için gerekçe yok ya da çok kısa")
        kabul[program] = gerekce
    return kabul


class Derleyici:
    def __init__(self, ad, yol, ortam=None):
        self.ad, self.yol, self.ortam = ad, Path(yol).resolve(), ortam or {}
        if not os.access(self.yol, os.X_OK):
            raise Olculemedi(f"{ad} derleyici yok ya da çalıştırılamıyor: {self.yol}")

    def kur(self, kaynak, hedef, dolgu_o):
        # Dolgu nesnesi link satırının BAŞINDA: hem programın hem runtime'ın
        # adresleri kayar. TULPAR_CC verilince derleyici lld'yi kendisi
        # eklemiyor; varsayılan link satırı burada aynen yazılır.
        surucu = "clang++"
        if shutil.which("ld.lld"):
            surucu += " -fuse-ld=lld -Wl,-z,keep-text-section-prefix"
        env = dict(os.environ, TULPAR_AOT_NOCACHE="1",
                   TULPAR_CC=f"{surucu} {dolgu_o}", **self.ortam)
        # cwd ŞART: derleyici runtime arşivini çalışma dizinindeki build/ ve
        # build-linux/ altında da arıyor, oradaki daha yeniyse onu seçiyor.
        # Depo kökünden koşunca TABAN da yeni runtime'a bağlanıyordu ve
        # runtime'daki hiçbir gerileme görünmüyordu (2026-12-28).
        p = subprocess.run([str(self.yol), "build", str(kaynak), str(hedef)],
                           capture_output=True, text=True, env=env, cwd=hedef.parent)
        if p.returncode != 0 or not hedef.exists():
            return (p.stdout + p.stderr).strip()[-400:] or "çıktı yok"
        return None


def dolgu_nesnesi(d, bayt):
    """`bayt` kadar NOP içeren nesne; linker'ın ayırdığı her kod grubuna.

    Bölüm bayrağındaki R (retain) şart: link `--gc-sections` ile yapılıyor ve
    R olmadan dolgu, hiçbir uyarı vermeden atılıyordu."""
    s, o = d / f"dolgu{bayt}.s", d / f"dolgu{bayt}.o"
    if not o.exists():
        s.write_text("".join(
            f'.section {b}.dolgu,"axR",@progbits\n.p2align 4\n.zero {bayt}, 0x90\n'
            for b in (".text", ".text.hot", ".text.unlikely", ".text.startup"))
            + '.section .note.GNU-stack,"",@progbits\n')
        p = subprocess.run(["clang", "-c", str(s), "-o", str(o)], capture_output=True, text=True)
        if p.returncode != 0:
            raise Olculemedi(f"dolgu nesnesi derlenemedi: {p.stderr.strip()[:300]}")
    return o


def main_adresi(ikili):
    p = subprocess.run(["nm", str(ikili)], capture_output=True, text=True)
    for s in p.stdout.splitlines():
        if s.endswith(" T main"):
            return s.split()[0]
    raise Olculemedi(f"{ikili.name}: `main` adresi okunamadı ({p.stderr.strip()[:200]})")


def olc(program, taban, yeni, yerlesimler, tekrar, d):
    """{ad: [yerleşim başına en iyi ms]} ya da None (taban derleyemiyor)."""
    kaynak = HERE / f"{program}.tpr"
    env = dict(os.environ, BENCH_N=N[program], LC_ALL="C")
    sure = {taban.ad: [], yeni.ad: []}
    ciktilar, adresler = {}, {taban.ad: set(), yeni.ad: set()}
    for y in yerlesimler:
        ikili = {}
        for der in (taban, yeni):
            ikili[der.ad] = d / f"{program}_{der.ad}_{y}"
            hata = der.kur(kaynak, ikili[der.ad], dolgu_nesnesi(d, y))
            if hata and der is taban:
                print(f"{program}: ATLANDI, taban derleyici derleyemiyor: {hata}")
                return None
            if hata:
                raise Olculemedi(f"{program}: {der.ad} derleyici derleyemedi: {hata}")
            adresler[der.ad].add(main_adresi(ikili[der.ad]))
        en_iyi = {}
        for t in range(tekrar + 1):  # ilk tur ısıtma
            sira = (taban, yeni) if t % 2 else (yeni, taban)
            for der in sira:
                r = run._run1([str(ikili[der.ad])], env, run.TIMEOUT_S)
                if r is None or r[1] != 0:
                    raise Olculemedi(f"{program}: {der.ad} ikilisi "
                                     + ("zaman aşımı" if r is None else f"çıkış {r[1]}: {r[3][:200]}"))
                ciktilar[der.ad] = r[2].strip()
                if t:
                    en_iyi[der.ad] = min(en_iyi.get(der.ad, r[0]), r[0])
        # Yanlış sonucu hızlı basan derleyici kıyas değildir.
        if ciktilar[taban.ad] != ciktilar[yeni.ad]:
            raise Olculemedi(f"{program}: çıktılar farklı: "
                             f"{ciktilar[taban.ad]!r} / {ciktilar[yeni.ad]!r}")
        for ad, ms in en_iyi.items():
            sure[ad].append(ms)
        for p in ikili.values():
            p.unlink()
    # Dolgu etkisizse "birkaç yerleşim" aslında tek ikilidir.
    for ad, kume in adresler.items():
        if len(kume) != len(yerlesimler):
            raise Olculemedi(f"{program}: dolgu kodu kaydırmadı ({ad}: "
                             f"{len(yerlesimler)} yerleşim, {len(kume)} farklı adres)")
    return sure


def oranlar(sure, taban, yeni):
    t, y = sure[taban.ad], sure[yeni.ad]
    return statistics.median(y) / statistics.median(t), min(y) / min(t)


def denetle(taban, yeni, programlar, esik, tekrar):
    """(satırlar, gerileyen programlar)."""
    satirlar, gerileyen, olculen = [], [], 0
    with tempfile.TemporaryDirectory(prefix="tulpar_gerileme_") as g:
        d = Path(g)
        for p in programlar:
            karar, sinir = "", 1 + esik / 100
            for tur, yer in enumerate((TUR1, TUR2), 1):
                sure = olc(p, taban, yeni, yer, tekrar, d)
                if sure is None:
                    satirlar.append((p, "", "", "", "", "atlandı: taban derleyemiyor"))
                    break
                olculen += tur == 1
                ort, iyi = oranlar(sure, taban, yeni)
                yavas = ort > sinir and iyi > sinir
                karar = ("GERİLEME" if tur == 2 else "yeniden ölçülüyor") if yavas else (
                    "tamam" if tur == 1 else "tamam (ilk tur doğrulanmadı)")
                a = lambda ad: "%.1f (%.1f–%.1f)" % (
                    statistics.median(sure[ad]), min(sure[ad]), max(sure[ad]))
                satirlar.append((p, a(taban.ad), a(yeni.ad), "%+.1f%%" % ((ort - 1) * 100),
                                 "%+.1f%%" % ((iyi - 1) * 100), karar))
                print("%-11s %-24s %-24s %8s %8s  %s" % satirlar[-1], flush=True)
                if not yavas:
                    break
                if tur == 2:
                    gerileyen.append(p)
    if not olculen:
        raise Olculemedi("hiçbir program ölçülemedi")
    return satirlar, gerileyen


def ozet_yaz(satirlar, gerileyen, esik, kabul):
    yol = os.environ.get("GITHUB_STEP_SUMMARY")
    if not yol:
        return
    with open(yol, "a") as f:
        f.write("## Hız gerileme denetimi\n\n" + (
            "**Gerileme: %s**" % ", ".join(gerileyen) if gerileyen else "Gerileme yok.")
            + f" Eşik %{esik:g}. Süreler ms: yerleşimlerin ortancası (en iyi–en kötü).\n\n"
            "| Program | taban | yeni | ortanca farkı | en iyi farkı | karar |\n"
            "|---|---:|---:|---:|---:|---|\n")
        for s in satirlar:
            f.write("| %s | %s | %s | %s | %s | %s |\n" % s)
        for p in gerileyen:
            if p in kabul:
                f.write(f"\nKabul edildi: `{p}`. {kabul[p]}\n")


def oz_sinama(yol, esik, tekrar):
    """Denetim ölçüyor mu? Gerçek bir gerileme KIRMIZI, aynı derleyici YEŞİL.

    Gerileme yapay bekleme değil: `split` dilimleri (#530) kendi anahtarıyla
    kapatılır, `parse` %70 kadar yavaşlar. Boyu eşikten BÜYÜK olmalı: ilk sürüm
    #534'ü (nbody) kullanıyordu, geliştirme makinesinde +%16, bir GitHub
    koşucusunda +%7,8 çıktı ve öz sınama boş yere düştü.
    """
    ornek = "metin\r\nHız-kabul: nbody: nbody +%16, on program -%30\r\nson"
    if set(kabulleri_oku(ornek)) != {"nbody"} or kabulleri_oku("Hız-kabul yok"):
        print("::error::öz sınama: kabul satırı yanlış okundu")
        return 2
    for bozuk in ("Hız-kabul: nbdy: yeterince uzun bir gerekçe", "Hız-kabul: nbody: olur"):
        try:
            kabulleri_oku(bozuk)
        except Olculemedi:
            continue
        print(f"::error::öz sınama: bozuk kabul satırı geçti: {bozuk}")
        return 2
    taban = Derleyici("taban", yol)
    print("[öz sınama] #530 kapalı: parse gerilemeli")
    _, g = denetle(taban, Derleyici("yeni", yol, {"TULPAR_NO_DILIM": "1"}),
                   ["parse"], esik, tekrar)
    if g != ["parse"]:
        print("::error::öz sınama: bilinen gerileme YAKALANMADI, denetim bir şey ölçmüyor")
        return 2
    print("[öz sınama] aynı derleyici iki kez: callfn gerilememeli")
    _, g = denetle(taban, Derleyici("yeni", yol), ["callfn"], esik, tekrar)
    if g:
        print("::error::öz sınama: aynı derleyici kendisine göre gerilemiş göründü")
        return 2
    print("[öz sınama] tamam")
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--taban")
    ap.add_argument("--yeni", required=True)
    ap.add_argument("--program", action="append", choices=list(N))
    ap.add_argument("--esik", type=float, default=8.0, help="yüzde (varsayılan 8)")
    ap.add_argument("--tekrar", type=int, default=5, help="yerleşim başına koşum")
    ap.add_argument("--kabul-dosyasi", help="PR açıklaması; `Hız-kabul:` satırları okunur")
    ap.add_argument("--oz-sinama", action="store_true")
    a = ap.parse_args()
    try:
        if a.oz_sinama:
            return oz_sinama(a.yeni, a.esik, a.tekrar)
        if not a.taban:
            ap.error("--taban gerekli")
        kabul = {}
        if a.kabul_dosyasi:
            kabul = kabulleri_oku(Path(a.kabul_dosyasi).read_text(encoding="utf-8"))
        satirlar, gerileyen = denetle(Derleyici("taban", a.taban), Derleyici("yeni", a.yeni),
                                      a.program or list(N), a.esik, a.tekrar)
    except (Olculemedi, OSError) as e:  # 1 yalnız "gerileme" demek; araç eksikliği 2
        print(f"::error::hız denetimi ölçemedi: {e}")
        return 2
    ozet_yaz(satirlar, gerileyen, a.esik, kabul)
    for p in gerileyen:
        if p in kabul:
            print(f"::warning::hız gerilemesi kabul edildi: {p}: {kabul[p]}")
    kalan = [p for p in gerileyen if p not in kabul]
    if kalan:
        print("::error::hız gerilemesi: " + ", ".join(kalan))
        return 1
    print("kabul edilmemiş gerileme yok" if gerileyen else "gerileme yok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
