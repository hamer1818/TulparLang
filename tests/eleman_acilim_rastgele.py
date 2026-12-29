#!/usr/bin/env python3
"""`a[i] += e` / `a[i]++` satir ici acilimi ANLAMI degistirmez.

Rastgele programlar acilim kapali kipin (dogru cevap) ciktisiyla karsilastirilir:
int[] / float[] / bool[] / str[] / json / int[][] / struct alani hedefleri, dizide
beklenmeyen tur (float[] icinde int, int[] icinde dizgi), i32 tasmasi, sinir disi
indeks, sifira bolme, yan etkili sag taraf. Pozitif kontrol: isaretlerini bilerek
atlayan derleyici (TULPAR_ELEMAN_SINAMA=adim|float) farkli cikti VERMEK ZORUNDA.

Kullanim: eleman_acilim_rastgele.py [tulpar] [ilk_tohum] [son_tohum]
ELEMAN_TABAN=<eski tulpar> ile dogru cevap baska bir derleyiciden alinir.
"""
import os
import random
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

T = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else './tulpar')
TABAN = os.environ.get('ELEMAN_TABAN')


def prog(seed):
    R = random.Random(seed)

    def indeks(d=0):
        c = R.random()
        if c < .35: return R.choice(['i', 'j'])
        if c < .6: return f'{R.choice(["i", "j", "i * 3 + j"])} % {R.randint(2, 9)}'
        if c < .75: return str(R.randint(0, 8))
        if c < .85 and d < 2: return f'ix[{indeks(d + 1)}]'
        if c < .92: return f'{R.choice("ij")} + {R.randint(0, 4)}'
        return f'{R.choice("ij")} - {R.randint(0, 2)}'

    def sag(d=0):
        c = R.random()
        if c < .25: return R.choice(['1', '2', '3', '0', '-1', '2000000000', '7'])
        if c < .35: return R.choice(['0.5', '1.25', '2.0'])
        if c < .5: return R.choice(['i', 'j', 'g', 'x'])
        if c < .65: return f'{R.choice(["a", "f", "ix", "m"])}[{indeks()}]'
        if c < .7: return R.choice(['true', 'b[1]', '"s"', 'null'])
        if c < .76: return f'etki({R.choice(["i", "j"])})'
        if c < .82: return f'{R.choice(["len(a)", "abs(i - 3)", "toInt(x)", "max(i, j)"])}'
        if d < 2: return f'({sag(d + 1)} {R.choice("+-*")} {sag(d + 1)})'
        return '1'

    def hedef():
        c = R.random()
        if c < .3: return f'a[{indeks()}]'
        if c < .55: return f'f[{indeks()}]'
        if c < .62: return f'b[{indeks()}]'
        if c < .68: return f's[{indeks()}]'
        if c < .76: return f'm[{indeks()}]'
        if c < .82: return f'o["{R.choice("kl")}"]'
        if c < .86: return f'o["d"][{indeks()}]'
        if c < .94: return f'dd[{indeks()}][{indeks()}]'
        if c < .97: return f'kk[{R.randint(0, 2)}].n'
        return 'ps.q'

    def deyim():
        h = hedef()
        if R.random() < .3: return f'{h}{R.choice(["++", "--"])};'
        op = R.choice(['+=', '+=', '+=', '-=', '*=', '/=', '%=', '&=', '|=', '^=', '<<=', '>>='])
        return f'{h} {op} {sag()};'

    def blok(ind, d=0):
        p = '    ' * ind
        o = []
        for _ in range(R.randint(1, 4)):
            c = R.random()
            if c < .62: o.append(p + deyim())
            elif c < .7: o.append(f'{p}if (i % 2 == 0) {deyim()} else {deyim()}')
            elif c < .75: o.append(f'{p}{R.choice(["a", "f"])}[{indeks()}] = {sag()};')
            elif c < .78: o.append(f'{p}{R.choice(["a", "m", "s"])}[{indeks()}] = "z";')
            elif c < .82: o.append(f'{p}if (len(a) < 14) {{ push(a, {R.choice("ij")}); }}')
            elif c < .9 and d < 1:
                o.append(f'{p}for (int j = 0; j < {R.choice(["5", "len(a)", "len(f)"])}; j++) {{')
                o += blok(ind + 1, d + 1) + [p + '}']
            else:
                o.append(f'{p}try {{ {deyim()} {deyim()} }} catch (e) {{ print(e); }}')
        return o

    son = 'print(toString(a), toString(f), toString(b), toString(s), toString(m), toString(ix), ' \
          'toString(o), toString(dd), toString(kk[0].n), toString(kk[1].n), toString(ps.q), g);'
    kur = ['int[] a = [1, 2, 2147483600, 4, 5, 6, -7, 8, 9];',
           'float[] f = [0.5, 1.0, 2.5, 3.0, 4.0, 5.5, 6.0, 7.25, 8.0];',
           'bool[] b = [true, false, true, true, false, false];',
           'str[] s = ["p", "q", "r", "t", "u", "v"];',
           'json m = [1, 2.5, "x", true, null, [1, 2], 7, 8, 9];',
           'int[] ix = [0, 1, 2, 3, 4, 5, 1, 2, 3];',
           'json o = {"k": 1, "l": "w", "d": [1, 2, 3, 4, 5]};',
           'int[][] dd = [[1, 2, 3, 4, 5], [5, 6, 7, 8, 9], [1, 1, 1, 1, 1], [2, 2, 2, 2, 2], [0, 0, 0, 0, 0]];',
           'Kap[] kk = []; Kap k1 = {"n": 1}; Kap k2 = {"n": 2}; push(kk, k1); push(kk, k2); push(kk, k1);',
           'Say ps = {"q": 5};']
    f = ['type Kap { int n; }', 'type Say { int q; }', 'int g = 1;',
         'func etki(int k): int { g = g + k; return g % 11; }']
    for k in range(3):
        f += [f'func f{k}(int n, float x): int {{'] + ['    ' + z for z in kur]
        if R.random() < .4:
            t = R.randint(0, 8)
            f.append(f'    f[{t}] = 7; f[{t}] {R.choice(["/= 2", "+= 2000000000", "/= 3"])}; f[{t}] /= 4;')
        if R.random() < .3: f.append('    a[3] = "z"; try { a[3]++; } catch (e) { print(e); }')
        f += ['    try {', '    for (int i = 0; i < n; i++) {', '        int j = i % 4;']
        dene = R.random() < .6  # hatadan sonra dongu surer
        f += (['        try {'] if dene else []) + blok(2)
        f += (['        } catch (e) { print(i, e); }'] if dene else [])
        f += ['    }', '    } catch (e) { print("dis", e); }', '    ' + son, '    return 0;', '}']
        f += [f'try {{ f{k}({R.randint(3, 9)}, 1.5); }} catch (e) {{ print("disari", e); }}']
    if R.random() < .7:
        f += kur + ['float x = 0.5;', 'try {', '    for (int i = 0; i < 6; i++) {', '        int j = 2;'] + \
            blok(2) + ['    }', '} catch (e) { print("ust", e); }', son]
    return '\n'.join(f) + '\n'


def kos(yol, derleyici=None, **ek):
    env = {k: v for k, v in os.environ.items() if not k.startswith('TULPAR_')}
    env.update(LC_ALL='C', TULPAR_AOT_NOCACHE='1', TULPAR_NO_TYPECHECK='1', **ek)
    r = subprocess.run([derleyici or T, yol], capture_output=True, env=env, timeout=120,
                       cwd=os.path.dirname(yol))
    return r.returncode, r.stdout, r.stderr


def sina(is_):
    seed, bozuk_mu = is_
    with tempfile.TemporaryDirectory() as d:
        yol = os.path.join(d, 'p.tpr')
        with open(yol, 'w') as f:
            f.write(prog(seed))
        dogru = kos(yol, TABAN) if TABAN else kos(yol, TULPAR_NO_ELEMAN_ACILIM='1')
        bozuk = [bozuk_mu and kos(yol, TULPAR_ELEMAN_SINAMA=b) != dogru for b in ('adim', 'float')]
        return (seed, kos(yol) != dogru, len(dogru[1]) > 0, *bozuk)


def main():
    ilk = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    son = int(sys.argv[3]) if len(sys.argv) > 3 else 24
    with ThreadPoolExecutor(os.cpu_count()) as h:
        s = list(h.map(sina, [(t, t < ilk + 12) for t in range(ilk, son + 1)]))
    kotu = [t for t, k, *_ in s if k]
    if kotu:
        print('eleman acilimi: ciktisi degisen tohumlar', kotu)
        return 1
    kosan = sum(1 for x in s if x[2])
    adim, flt = sum(1 for x in s if x[3]), sum(1 for x in s if x[4])
    if kosan * 10 < len(s) * 9 or adim == 0 or flt == 0:
        print(f'HATA: kosan {kosan}/{len(s)}, bozuk surum adim {adim}, float {flt} — bu sinama olcmuyor')
        return 1
    print(f'eleman acilimi: {len(s)} program ayni; bozuk surum adim {adim}, float {flt} programda yakalandi')
    return 0


if __name__ == '__main__':
    sys.exit(main())
