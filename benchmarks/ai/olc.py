#!/usr/bin/env python3
"""Yapay zeka Tulpar'i mi Rust'i mi daha kolay yaziyor? (bkz. README.md)

    python3 benchmarks/ai/olc.py --dogrula            # ucretsiz: gorevler ve denetleyici
    python3 benchmarks/ai/olc.py --tahmin             # ucretsiz: maliyet tahmini
    python3 benchmarks/ai/olc.py --kos --butce 10     # UCRETLI: Claude API

DIKKAT: `--kos` modelin yazdigi programi bu makinede calistirir (gecici dizin,
sure siniri var; kum havuzu YOK). Konteynerde kosun.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from concurrent.futures import ThreadPoolExecutor

from gorevler import GOREVLER

BURASI = os.path.dirname(os.path.abspath(__file__))
KOK = os.path.dirname(os.path.dirname(BURASI))
DENEME = 3          # ilk yazim + en fazla iki duzeltme
# $/1M belirtec (2026-12): girdi, cikti, onbellek yazma, onbellek okuma
FIYAT = {"claude-opus-5-6": (4.0, 20.0, 5.0, 0.20), "claude-sonnet-5-6": (2.0, 10.0, 2.5, 0.10)}

DILLER = {
    "tulpar": {"uzanti": "tpr", "ad": "Tulpar"},
    "rust": {"uzanti": "rs", "ad": "Rust (2021 edition, standard library only, a single file)"},
}


def sistem_metni(dil, tulpar):
    s = (f"You write complete {DILLER[dil]['ad']} programs. Reply with exactly one fenced code block that "
         "contains the whole program. The program reads standard input and writes standard output.")
    if dil == "tulpar":
        # Model Tulpar'i egitiminden bilmiyor: derleyicinin kendi kilavuzu verilir.
        s += "\n\nThe language reference:\n\n" + subprocess.run(
            [tulpar, "guide"], capture_output=True, text=True, check=True).stdout
    return s


def istem(g):
    return (f"{g['metin']}\n\nExample input:\n```\n{g['girdiler'][0]}```\nExample output:\n```\n"
            + "\n".join(g["cozum"](g["girdiler"][0])) + "\n```")


def denetle(dil, kod, g, tulpar):
    """(asama, geri bildirim): asama 'derleme' | 'calisma' | 'gecti'."""
    with tempfile.TemporaryDirectory(prefix="tulpar_ai_") as d:
        kaynak = os.path.join(d, "main." + DILLER[dil]["uzanti"])
        with open(kaynak, "w", encoding="utf-8") as f:
            f.write(kod)
        ikili = os.path.join(d, "prog")
        komut = ([tulpar, "build", kaynak, ikili] if dil == "tulpar"
                 else ["rustc", "--edition", "2021", "-O", "-o", ikili, kaynak])
        ortam = {k: v for k, v in os.environ.items() if not re.search(r"KEY|TOKEN|SECRET", k)}
        ortam["LC_ALL"] = "C"
        r = subprocess.run(komut, capture_output=True, text=True, errors="replace", cwd=d, env=ortam, timeout=120)
        if r.returncode or not os.path.exists(ikili):
            return "derleme", "The compiler rejected the program:\n```\n" + (r.stdout + r.stderr)[:4000] + "\n```"
        # Uyarilar iki dilde de geri bildirime girer.
        uyari = (r.stdout + r.stderr).strip()[:2000]
        for girdi in g["girdiler"]:
            beklenen = "\n".join(g["cozum"](girdi))
            try:
                c = subprocess.run([ikili], input=girdi, capture_output=True, text=True, errors="replace",
                                   cwd=d, env=ortam, timeout=5)
                cikti, hata = c.stdout, c.stderr[:1500] + (f"\nexit code {c.returncode}" if c.returncode else "")
            except subprocess.TimeoutExpired:
                cikti, hata = "", "timed out after 5 s"
            if [x.rstrip() for x in cikti.rstrip().split("\n")] != beklenen.split("\n") or "exit code" in hata:
                return "calisma", (f"Wrong result.\nInput:\n```\n{girdi[:1500]}```\nExpected:\n```\n{beklenen[:1500]}"
                                   f"\n```\nGot:\n```\n{cikti[:1500]}\n```\nstderr:\n```\n{hata}\n```"
                                   + (f"\nCompiler warnings:\n```\n{uyari}\n```" if uyari else ""))
        return "gecti", ""


class Butce:
    """Harcama siniri: asilinca YENI istek yapilmaz."""

    def __init__(self, sinir):
        self.sinir, self.harcanan, self.kilit = sinir, 0.0, threading.Lock()

    def ekle(self, model, u):
        g, c, yaz, oku = FIYAT[model]
        t = (u["girdi"] * g + u["cikti"] * c + u["yaz"] * yaz + u["oku"] * oku) / 1e6
        with self.kilit:
            self.harcanan += t
        return t

    def bitti(self):
        with self.kilit:
            return self.harcanan >= self.sinir


def konusma(client, a, butce, dil, ad, tur):
    """Bir gorev: yaz, derle, calistir, gerekirse hatayi geri ver."""
    import anthropic
    g = GOREVLER[ad]
    mesajlar = [{"role": "user", "content": istem(g)}]
    k = {"dil": dil, "gorev": ad, "tur": tur, "asamalar": [], "cikti_belirtec": 0, "maliyet": 0.0, "sn": 0.0}
    for _ in range(DENEME):
        if butce.bitti():
            k["yarim"] = "butce"
            return k
        t0 = time.time()
        try:
            # `fallbacks` BILEREK yok: baska modelin yaziginin olcume karismasi istenmez.
            with client.messages.stream(
                    model=a.model, max_tokens=32000, output_config={"effort": a.efor},
                    system=[{"type": "text", "text": a.sistem[dil], "cache_control": {"type": "ephemeral"}}],
                    messages=mesajlar) as s:
                m = s.get_final_message()
        except anthropic.APIStatusError as e:
            k["yarim"] = f"API {e.status_code}"
            return k
        except anthropic.APIConnectionError:
            k["yarim"] = "baglanti"
            return k
        k["sn"] += time.time() - t0
        u = {"girdi": m.usage.input_tokens, "cikti": m.usage.output_tokens,
             "yaz": m.usage.cache_creation_input_tokens or 0, "oku": m.usage.cache_read_input_tokens or 0}
        k["cikti_belirtec"] += u["cikti"]
        k["maliyet"] += butce.ekle(a.model, u)
        if m.stop_reason != "end_turn":
            k["yarim"] = f"stop_reason {m.stop_reason}"
            return k
        metin = "".join(b.text for b in m.content if b.type == "text")
        bloklar = re.findall(r"```[^\n]*\n(.*?)```", metin, re.S)
        kod = max(bloklar, key=len) if bloklar else metin
        try:
            asama, geri = denetle(dil, kod, g, a.tulpar)
        except subprocess.TimeoutExpired:
            asama, geri = "derleme", "The compiler timed out."
        k["asamalar"].append(asama)
        k["kod"] = kod
        if asama == "gecti":
            return k
        # Yalniz EKLENIR: dusunme bloklari konusmaya bagli.
        mesajlar += [{"role": "assistant", "content": m.content},
                     {"role": "user", "content": geri + "\n\nReply with the corrected full program."}]
    return k


def ozet(kayitlar):
    satir = ["| Dil | Konuşma | İlk denemede geçen | 3 denemede geçen | İlk derlemede kabul | Çıktı belirteci (ort.) | Maliyet |",
             "|---|---:|---:|---:|---:|---:|---:|"]
    for dil in DILLER:
        ks = [k for k in kayitlar if k["dil"] == dil and "yarim" not in k]
        yarim = sum(1 for k in kayitlar if k["dil"] == dil and "yarim" in k)
        if not ks:
            continue
        n = len(ks)
        ilk = sum(k["asamalar"][0] == "gecti" for k in ks)
        son = sum(k["asamalar"][-1] == "gecti" for k in ks)
        der = sum(k["asamalar"][0] != "derleme" for k in ks)
        satir.append(f"| {dil} | {n}{f' (+{yarim} yarım)' if yarim else ''} | {ilk} (%{100 * ilk // n}) | "
                     f"{son} (%{100 * son // n}) | {der} (%{100 * der // n}) | "
                     f"{sum(k['cikti_belirtec'] for k in ks) // n} | ${sum(k['maliyet'] for k in ks):.2f} |")
    return "\n".join(satir)


def dogrula(a):
    """Basvuru cozumleri gecmeli; bozuk program her asamada yakalanmali."""
    hata, rust = 0, shutil.which("rustc")
    if not rust:
        print("ATLANDI: rustc yok, Rust ayagi denetlenmedi")
    for f in sorted(os.listdir(os.path.join(BURASI, "cozumler"))):
        ad, uz = f.rsplit(".", 1)
        dil = next(d for d in DILLER if DILLER[d]["uzanti"] == uz)
        if dil == "rust" and not rust:
            continue
        with open(os.path.join(BURASI, "cozumler", f), encoding="utf-8") as h:
            asama, geri = denetle(dil, h.read(), GOREVLER[ad], a.tulpar)
        print(f"{asama:8} {f}")
        if asama != "gecti":
            hata += 1
            print(geri)
    eksik = [ad for ad in GOREVLER if not os.path.exists(os.path.join(BURASI, "cozumler", ad + ".tpr"))]
    if eksik:
        hata += 1
        print("Tulpar cozumu yok:", eksik)
    g = GOREVLER["sezar"]
    for dil, kod, bek in (("tulpar", "int x = ;", "derleme"), ("rust", "fn main() { x }", "derleme"),
                          ("tulpar", 'print("a");', "calisma"), ("rust", 'fn main(){println!("a");}', "calisma"),
                          ("tulpar", "while (true) { }", "calisma")):
        if dil == "rust" and not rust:
            continue
        asama, _ = denetle(dil, kod, g, a.tulpar)
        if asama != bek:
            hata += 1
            print(f"KONTROL: {dil} {kod!r}: {asama}, beklenen {bek}")
    print("dogrulama temiz" if not hata else f"{hata} hata")
    return 1 if hata else 0


def tahmin(a):
    """Kaba aralik. Belirtec ~ karakter/3 (olculmedi; kosuda API sayar)."""
    g, c, yaz, oku = FIYAT[a.model]
    n = len(GOREVLER) * a.tekrar
    alt = ust = 0.0
    for dil in DILLER:
        sis = len(a.sistem[dil]) / 3
        ist = sum(len(istem(x)) for x in GOREVLER.values()) / 3 / len(GOREVLER)
        # alt: tek deneme, 2.000 cikti belirteci, onbellek tutar. ust: 3 deneme, 6.000, onbellek tutmaz.
        alt += n * (sis * oku + ist * g + 2000 * c) / 1e6
        ust += n * sum((sis * yaz + (ist + i * 7000) * g + 6000 * c) / 1e6 for i in range(DENEME))
    print(f"{a.model}, {len(GOREVLER)} gorev x {a.tekrar} tekrar x 2 dil = {2 * n} konusma: "
          f"${alt:.1f} - ${ust:.1f}")
    return 0


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--dogrula", action="store_true")
    p.add_argument("--tahmin", action="store_true")
    p.add_argument("--kos", action="store_true")
    p.add_argument("--butce", type=float, help="en fazla harcama, dolar (--kos icin zorunlu)")
    p.add_argument("--model", default="claude-opus-5-6", choices=sorted(FIYAT))
    p.add_argument("--efor", default="medium")
    p.add_argument("--tekrar", type=int, default=3)
    p.add_argument("--paralel", type=int, default=4)
    p.add_argument("--tulpar", default=os.path.join(KOK, "tulpar"))
    p.add_argument("--cikti", default="ai_sonuc.json")
    a = p.parse_args()
    a.tulpar = os.path.abspath(a.tulpar)
    if a.dogrula:
        return dogrula(a)
    a.sistem = {d: sistem_metni(d, a.tulpar) for d in DILLER}
    if a.tahmin:
        return tahmin(a)
    if not a.kos:
        p.error("--dogrula, --tahmin ya da --kos")
    if not a.butce:
        p.error("--kos icin --butce <dolar> gerekli")
    import anthropic
    client, butce = anthropic.Anthropic(), Butce(a.butce)
    isler = [(d, ad, t) for t in range(a.tekrar) for ad in GOREVLER for d in DILLER]
    kayitlar = []
    with ThreadPoolExecutor(a.paralel) as h:
        for k in h.map(lambda i: konusma(client, a, butce, *i), isler):
            kayitlar.append(k)
            print(k["dil"], k["gorev"], k["asamalar"], k.get("yarim", ""), f"${butce.harcanan:.2f}", flush=True)
            with open(a.cikti, "w", encoding="utf-8") as f:
                json.dump({"model": a.model, "efor": a.efor, "kayitlar": kayitlar}, f, ensure_ascii=False, indent=1)
    print(ozet(kayitlar))
    return 0


if __name__ == "__main__":
    sys.exit(main())
