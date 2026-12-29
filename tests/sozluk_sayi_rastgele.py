#!/usr/bin/env python3
"""Sayidan uretilen sozluk anahtari ANLAMI degistirmez (2026-12-29).

`d[toString(i)]`, `d["" + i]`, `contains(d, toString(i))` ve yalniz anahtar olarak
okunan `str k = toString(E)` metni kurmadan aranir. Rastgele programin beklenen
ciktisi burada, Python sozlugunden hesaplanir (derleyicinin eski yolu da ayrica
karsilastirilir). Anahtarlar: 0, eksi, 2^31 siniri, bastaki sifir ("007"), harfli,
gomulu NUL, buyuyen ve 16 anahtardan kucuk sozluk; dizi/dizgi/null hedef.
Pozitif kontrol: TULPAR_SAYI_ANAHTAR_SINAMA (karma birebir degil) yakalanmali.

Kullanim: sozluk_sayi_rastgele.py [tulpar] [ilk_tohum] [son_tohum]
"""
import os
import random
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

T = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else './tulpar')
OZEL = [0, 1, 7, 8, 9, 10, 99, 2147483646, 2147483647, 2147483648, 4294967295, 4294967296, 9223372036854775807,
        -1, -10, -2147483648, 1000000000, 999999999]
METIN = ['007', '00', '-0', '+1', '12a', 'a12', '', ' 1', '1 ', '1.0', '2147483648', '4294967303', '9999999999',
         '99999999999', '12\\0x', 'anahtar']


def uret(R):
    """(kaynak, beklenen satirlar)"""
    d, cikti, o, no = {}, [], ['json d = {};'], 0
    alan = R.choice([12, 40, 4000, 10 ** 6])
    if R.random() < .5:  # buyuk taban: indeksli yol
        n, carpan = R.randint(17, 400), R.choice([1, 3, 1024])
        o.append(f'for (int i = 0; i < {n}; i++) {{ d[{R.choice(["toString(i * %d)", chr(34) * 2 + " + i * %d"]) % carpan}] = i; }}')
        for i in range(n): d[str(i * carpan)] = i

    def sayi(): return R.choice(OZEL) if R.random() < .25 else R.randint(-5, alan)

    for _ in range(R.randint(20, 80)):
        no += 1
        if R.random() < .25:
            m = R.choice(METIN)
            anahtar, ifade, on = m.split('\\0')[0], f'"{m}"', ''
        else:
            v = sayi()
            anahtar, ek = str(v), R.randint(1, 9)
            bicim = R.randrange(5)
            on = f'int v{no} = {v};' if v >= -2 ** 62 else ''
            if bicim == 0: ifade = f'toString(v{no})'
            elif bicim == 1: ifade = f'"" + v{no}'
            elif bicim == 2: ifade = f'toString(v{no} + {ek} - {ek})' if v < 2 ** 62 else f'toString(v{no})'
            else:
                on += f' str k{no} = toString(v{no});'
                ifade = f'k{no}'
                if bicim == 4 and v < 2 ** 62: on = f'int v{no} = {v}; str k{no} = toString(v{no} * 1); v{no} = v{no} - 1;'
        is_ = R.randrange(6)
        if is_ < 2:
            x = R.choice(['1.5', '"m"', 'true', str(R.randint(-99, 99))])
            o.append(f'if (true) {{ {on} d[{ifade}] = {x}; }}')
            d[anahtar] = x.strip('"')
        elif is_ == 2:
            o.append(f'if (true) {{ {on} print({no}, contains(d, {ifade}), d[{ifade}]); }}')
            cikti.append(f'{no} {"true" if anahtar in d else "false"} {d.get(anahtar, 0)}')
        elif is_ == 3:
            o.append(f'if (true) {{ {on} if (contains(d, {ifade})) {{ print({no}, d[{ifade}]); }} else {{ d[{ifade}] = {no}; }} }}')
            if anahtar in d: cikti.append(f'{no} {d[anahtar]}')
            else: d[anahtar] = no
        elif is_ == 4 and ifade.startswith('k'):  # anahtar disinda da okunan ad: cevrilmez
            o.append(f'if (true) {{ {on} print({no}, d[{ifade}], len({ifade}), {ifade} + "|"); }}')
            cikti.append(f'{no} {d.get(anahtar, 0)} {len(anahtar)} {anahtar}|')
        else:
            h = R.choice(['[1, 2]', '"x12y"', 'null', '5'])
            o.append(f'if (true) {{ {on} json h = {h}; try {{ print({no}, contains(h, {ifade}), h[{ifade}]); }} catch (e) {{ print({no}, "hata", e); }} }}')
            cikti.append(None)  # yalniz eski yolla karsilastirilir
    o += ['int say = 0;', 'for (a in keys(d)) { say++; print(a, d[a]); }', 'print(say, len(d));']
    cikti += [f'{k} {v}' for k, v in d.items()] + [f'{len(d)} {len(d)}']
    return '\n'.join(o) + '\n', cikti


def kos(yol, ek):
    env = dict(os.environ, LC_ALL='C', TULPAR_AOT_NOCACHE='1', **ek)
    p = subprocess.run([T, yol], capture_output=True, text=True, env=env, timeout=120)
    return p.returncode, p.stdout, p.stderr


def bir(is_):
    seed, bozuk = is_
    kaynak, bek = uret(random.Random(seed))
    with tempfile.TemporaryDirectory() as dz:
        y = os.path.join(dz, 'p.tpr')
        with open(y, 'w') as f: f.write(kaynak)
        rc, cik, hata = kos(y, {'TULPAR_SAYI_ANAHTAR_SINAMA': '1'} if bozuk else {})
        satir = cik.rstrip('\n').split('\n')
        ok = rc == 0 and len(satir) == len(bek) and all(b is None or a == b for a, b in zip(satir, bek))
        if bozuk: return seed, not ok
        if not ok:
            fark = next((f'{a!r} != {b!r}' for a, b in zip(satir, bek) if b is not None and a != b), f'cikis {rc} {hata[:200]}')
            return seed, f'beklenen farkli: {fark}'
        eski = kos(y, {'TULPAR_NO_SAYI_ANAHTAR': '1'})
        return seed, '' if (rc, cik) == eski[:2] else 'eski yoldan farkli'


def ana():
    ilk, son = (int(x) for x in (sys.argv[2:4] + ['0', '40'][len(sys.argv[2:4]):]))
    with ThreadPoolExecutor(os.cpu_count() or 2) as h:
        s = list(h.map(bir, [(i, False) for i in range(ilk, son)]))
        for seed, hata in s:
            if hata:
                print(f'HATA: tohum {seed}: {hata}\n--- program ---\n{uret(random.Random(seed))[0]}')
                return 1
        if not any(y for _, y in h.map(bir, [(i, True) for i in range(ilk, ilk + 12)])):
            print('HATA: bozuk karma hic yakalanmadi — bu sinama olcmuyor')
            return 1
    print(f'sayidan uretilen anahtar: {len(s)} program ayni; bozuk karma yakalandi')
    return 0


if __name__ == '__main__':
    sys.exit(ana())
