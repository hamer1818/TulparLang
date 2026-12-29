#!/usr/bin/env python3
"""Gundelik kaliplar: Tulpar / C / Rust / Go yan yana (bkz. README.md).

  python3 kos.py                         # hepsi, 5 tekrar
  python3 kos.py --yalniz lcs,yigin      # secme
  python3 kos.py --tulpar X --taban Y    # iki derleyici yan yana (Rust/Go/C kosmaz)
"""
import argparse, json, os, shutil, statistics, subprocess, sys, tempfile
B = os.path.dirname(os.path.abspath(__file__)); KOK = os.path.dirname(os.path.dirname(B))
SERDE = {"jsonoku", "jsongidis", "nesnekur"}   # Rust'ta serde_json (cargo) isteyenler

def kos(cmd, **k):
    r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, **k)
    if r.returncode: sys.stderr.write(f"DERLENEMEDI {' '.join(cmd)}\n{r.stdout[-1500:]}\n")
    return r.returncode == 0

def derle(adlar, d, tpr, diller):
    ikili = {a: {} for a in adlar}
    sar = f"{d}/sar"; kos(["gcc", "-O2", "-o", sar, f"{B}/sar.c"])
    if "Rust" in diller and SERDE & set(adlar):
        os.makedirs(f"{d}/rs/src/bin", exist_ok=True)
        with open(f"{d}/rs/Cargo.toml", "w") as f:
            f.write('[package]\nname="g"\nversion="0.1.0"\nedition="2021"\n[dependencies]\nserde_json="1"\n[profile.release]\nopt-level=3\n')
        for a in SERDE & set(adlar): shutil.copy(f"{B}/{a}.rs", f"{d}/rs/src/bin/{a}.rs")
        if kos(["cargo", "build", "--release", "-q"], cwd=f"{d}/rs"):
            for a in SERDE & set(adlar): ikili[a]["Rust"] = f"{d}/rs/target/release/{a}"
    for a in adlar:
        for etiket, t in tpr.items():
            o = f"{d}/{a}.{etiket}"
            if kos([t, "build", f"{B}/{a}.tpr", o], cwd=d, env={**os.environ, "TULPAR_AOT_NOCACHE": "1"}): ikili[a][etiket] = o
        if "C" in diller and kos(["gcc", "-O2", "-w", f"-I{KOK}/runtime", "-o", f"{d}/{a}.c", f"{B}/{a}.c"]
                                 + ([f"{d}/cJSON.o"] if "cJSON.h" in open(f"{B}/{a}.c").read() and cjson(d) else []) + ["-lm", "-lpthread"]):
            ikili[a]["C"] = f"{d}/{a}.c"
        if "Rust" in diller and a not in SERDE and kos(["rustc", "-O", "-C", "target-cpu=x86-64", "-A", "warnings", "-o", f"{d}/{a}.rs", f"{B}/{a}.rs"]):
            ikili[a]["Rust"] = f"{d}/{a}.rs"
        if "Go" in diller and kos(["go", "build", "-o", f"{d}/{a}.go", f"{B}/{a}.go"], cwd=d): ikili[a]["Go"] = f"{d}/{a}.go"
    return sar, ikili

def cjson(d):
    return os.path.exists(f"{d}/cJSON.o") or kos(["gcc", "-O2", "-w", "-x", "c", "-c", "-o", f"{d}/cJSON.o", cjson_yolu()])

def cjson_yolu():
    for p in ("runtime/cJSON.c", "runtime/cJSON.cpp"):
        if os.path.exists(f"{KOK}/{p}"): return f"{KOK}/{p}"
    raise SystemExit("cJSON kaynagi yok")

def main():
    p = argparse.ArgumentParser(); p.add_argument("--tulpar", default=f"{KOK}/tulpar"); p.add_argument("--taban")
    p.add_argument("--yalniz"); p.add_argument("--tekrar", type=int, default=5); p.add_argument("--json"); p.add_argument("--dizin")
    p.add_argument("--yalniz-derle", action="store_true"); p.add_argument("--derleme", action="store_true", help="--dizin'i yeniden derle")
    x = p.parse_args()
    adlar = x.yalniz.split(",") if x.yalniz else sorted(f[:-4] for f in os.listdir(B) if f.endswith(".tpr"))
    d = x.dizin or tempfile.mkdtemp(prefix="genis_"); os.makedirs(d, exist_ok=True)
    tpr = {"Tulpar": os.path.abspath(x.tulpar)}
    if x.taban: tpr = {"taban": os.path.abspath(x.taban), "Tulpar": os.path.abspath(x.tulpar)}
    diller = [] if x.taban else ["C", "Rust", "Go"]
    kayit = f"{d}/ikili.json"
    sar, ikili = json.load(open(kayit)) if os.path.exists(kayit) and not x.derleme else (None, {})
    # --dizin: derlenmis olanlar yeniden kullanilir; tulpar'i yenilenmis olan yalniz Tulpar'da derlenir.
    yok = [a for a in adlar if a not in ikili]
    eski = [a for a in adlar if a in ikili and any(e not in ikili[a] or
            os.path.getmtime(ikili[a][e]) < os.path.getmtime(t) for e, t in tpr.items())]
    for liste, dl in ((yok, diller), (eski, [])):
        if liste:
            sar, yeni = derle(liste, d, tpr, dl)
            for a in liste: ikili.setdefault(a, {}).update(yeni[a])
    json.dump([sar, ikili], open(kayit, "w"))
    if x.yalniz_derle: return 0
    env = {**os.environ, "BENCH_TMP": d}; sutun = list(tpr) + diller; tablo = {}; bozuk = 0
    print("| kalip | " + " | ".join(sutun) + " | bellek MB (" + "/".join(sutun) + ") | oran |")
    print("|---|" + "--:|" * (len(sutun) + 2))
    for a in adlar:
        cikti, ms, kb = {}, {k: [] for k in ikili[a]}, {}
        for tur in range(x.tekrar + 1):               # ilk tur isinma, sayilmaz
            sira = list(ikili[a]); sira = sira[tur % len(sira):] + sira[:tur % len(sira)]
            for k in sira:
                r = subprocess.run([sar, ikili[a][k]], capture_output=True, text=True, env=env)
                *_, son = r.stderr.strip().splitlines() or [""]
                try: us, rss = [int(v) for v in son.split()[-2:]]
                except ValueError: raise SystemExit(f"{a} {k}: {r.returncode} {r.stderr[-300:]}")
                cikti[k] = r.stdout.strip() + (f" rc={r.returncode}" if r.returncode else ""); kb[k] = rss
                if tur: ms[k].append(us / 1000)
        ayni = len(set(cikti.values())) == 1
        if not ayni: bozuk += 1; print("CIKTI FARKLI", a, cikti, file=sys.stderr)
        o = {k: statistics.median(v) for k, v in ms.items()}
        tablo[a] = {k: dict(ortanca=o[k], en_iyi=min(ms[k]), en_kotu=max(ms[k]), kb=kb[k]) for k in ms}
        rakip = [o[k] for k in o if k != "Tulpar"]
        print(f"| {a}{'' if ayni else ' (GECERSIZ)'} | " + " | ".join(f"{o[k]:.1f} ({min(ms[k]):.0f}-{max(ms[k]):.0f})" if k in o else "-" for k in sutun)
              + " | " + "/".join(f"{kb[k]/1024:.0f}" if k in kb else "-" for k in sutun)
              + f" | {o['Tulpar']/min(rakip):.2f} |" if rakip and "Tulpar" in o else " | - |", flush=True)
    if x.json: json.dump(tablo, open(x.json, "w"), indent=1)
    if not x.dizin: shutil.rmtree(d)
    return 1 if bozuk else 0
sys.exit(main())
