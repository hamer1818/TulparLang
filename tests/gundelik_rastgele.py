#!/usr/bin/env python3
"""Gundelik kaliplarin hizli yollari ANLAMI degistirmez (2026-12-29).

Her tohum tek programda uc kaynak kullanir:
  * sozluk: rastgele anahtarlarla yazma/okuma/contains — dogru cevap Python dict'i;
  * harf kiyasi `t[i] op u[j]` ve map/filter/reduce — dogru cevap Python;
  * ic ice dizi okumasi `d[i][j]` (bildirimle uyusmayan icerik, sinir disi, araya giren
    push/pop/satir degistirme) — dogru cevap ayni derleyicinin satir ipucu kapali kipi
    ya da GUNDELIK_TABAN=<eski tulpar>.
Pozitif kontrol: depo turunu sinamayan derleyici (TULPAR_SATIR_SINAMA=1) yakalanmali.

Kullanim: gundelik_rastgele.py [tulpar] [ilk_tohum] [son_tohum]
"""
import os
import random
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

T = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else './tulpar')
TABAN = os.environ.get('GUNDELIK_TABAN')


def tirnak(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'


def modelli(R):
    """(program, beklenen satirlar) — beklenen Python'da hesaplanir."""
    o, bek = ['func sozluk() {', '    json d = {}; json e = {}; int t = 0; str k = "";'], []
    alfabe = R.choice(['ab', 'abcdefgh', '0123456789', 'k'])
    havuz = [''.join(R.choice(alfabe) for _ in range(R.randint(0, R.choice([3, 9, 40])))) for _ in range(60)]
    kap = {'d': {}, 'e': {}}
    for _ in range(R.randint(80, 220)):
        a, h, c = R.choice(havuz), R.choice('de'), R.random()
        o.append(f'    k = {tirnak(a[:len(a) // 2])} + {tirnak(a[len(a) // 2:])};')
        if c < .5:
            v = R.randint(0, 99)  # negatif % iki dilde farkli
            kap[h][a] = v
            o.append(f'    {h}[k] = {v};')
            if R.random() < .4:
                o.append(f'    t = t * 7 % 1000003 + {h}[k]; if (contains(e, k)) {{ t++; }}')
                kap['t'] = kap.get('t', 0) * 7 % 1000003 + v + (a in kap['e'])
        else:
            o.append(f'    print(contains(d, k), contains(e, k), {h}[k]);')
            bek.append(f'{str(a in kap["d"]).lower()} {str(a in kap["e"]).lower()} {kap[h].get(a, 0)}')
    o += ['    print(t, join("|", keys(d))); print(len(keys(e)));', '}', 'sozluk();']
    bek += [f'{kap.get("t", 0)} {"|".join(kap["d"])}', str(len(kap['e']))]

    t, u = (''.join(R.choice('abZ 0') for _ in range(R.randint(1, 12))) for _ in range(2))
    op = R.choice(['==', '!=', '<', '<=', '>', '>='])
    o += [f'func harf(str t, str u): int {{ int s = 0; for (int i = 0; i < len(t); i++) {{ '
          f'for (int j = 0; j < len(u); j++) {{ if (t[i] {op} u[len(u) - 1 - j]) {{ s = s * 2 % 1000003 + i + j; }} }} }} return s; }}',
          f'print(harf({tirnak(t)}, {tirnak(u)}));']
    s = 0
    for i in range(len(t)):
        for j in range(len(u)):
            if eval(f'a {op} b', {'a': t[i], 'b': u[len(u) - 1 - j]}): s = s * 2 % 1000003 + i + j
    bek.append(str(s))

    xs = [R.randint(-50, 50) for _ in range(R.randint(0, 30))]
    c, m = R.randint(1, 9), R.randint(2, 5)
    o += [f'int[] xs = {xs};', f'int c = {c};',
          f'print(reduce(filter(map(xs, (x) => x * c + 1), (x) => x > {m}), (t, x) => t * 3 % 10007 + x, 1));']
    r = 1
    for x in (x * c + 1 for x in xs):
        if x > m: r = r * 3 % 10007 + x
    bek.append(str(r))
    return o, bek


def satir(R):
    tip = R.choice(['int', 'int', 'int', 'float', 'str', 'bool'])

    def eleman(t):
        if R.random() < .06: t = R.choice(['int', 'float', 'str', 'null'])
        return {'int': lambda: str(R.choice([R.randint(-9, 9), 5000000000])), 'float': lambda: f'{R.randint(-9, 9)}.5',
                'str': lambda: f'"{R.choice("abc")}"', 'bool': lambda: R.choice(['true', 'false']),
                'null': lambda: 'null'}[t]()

    def dizi(t, n):
        return '[' + ', '.join(eleman(t) for _ in range(n)) + ']'
    n, m = R.randint(1, 5), R.randint(1, 6)
    satirlar = [dizi(tip if R.random() < .75 else R.choice(['int', 'float', 'str', 'bool']),
                     R.choice([m, m, R.randint(0, 6)])) for _ in range(n)]
    if R.random() < .15: satirlar.append(R.choice(['7', '"xy"', '{"a": 1}']))
    kaynak = '[' + ', '.join(satirlar) + ']'
    o = [f'{tip}[][] kur() {{ return fromJson("{kaynak.replace(chr(34), chr(92) + chr(34))}"); }}'.replace(f'{tip}[][] kur()', f'func kur(): {tip}[][]')]
    o += [f'func yerel({tip}[][] p, int n, int m) {{', f'    {tip}[][] d = kur(); json L = [];',
          '    for (int i = 0; i < n; i++) { for (int j = 0; j < m; j++) {', '        try {']
    for _ in range(R.randint(2, 5)):
        x = R.choice(['d', 'd', 'p', 'g'])
        i, j = R.choice(['i', 'i', 'j', '0', 'i - 1', 'n - 1 - i']), R.choice(['j', 'j', 'i', '0', 'j + 1', 'm - 1 - j'])
        c = R.random()
        if c < .5: o.append(f'            print({x}[{i}][{j}]);')
        elif c < .65: o.append(f'            {x}[{i}][{j}] = {eleman(tip)}; print({x}[{i}][{j}], p[i][j]);')
        elif c < .75: o.append(f'            json r = {x}[{i}]; push(r, {eleman(tip)}); print(len({x}[{i}]), {x}[{i}][len(r) - 1]);')
        elif c < .85: o.append(f'            {x}[{i}] = {dizi(tip, m)}; print({x}[{i}][{j}]);')
        else: o.append(f'            if (len({x}) > 1 && i == 1) {{ pop({x}); }} print({x}[{i}][{j}]);')
    o += ['        } catch (e) { print("H", e); }', '    } }', '    print(toString(d), toString(p));', '}',
          f'{tip}[][] g = kur();', f'yerel(kur(), {n + 1}, {m + 1});', f'yerel(g, {n}, {m});']
    return o


def kos(t, yol, **ek):
    env = {k: v for k, v in os.environ.items() if not k.startswith('TULPAR_')}
    env.update(LC_ALL='C', TULPAR_AOT_NOCACHE='1', TULPAR_NO_TYPECHECK='1', **ek)
    r = subprocess.run([t, yol], capture_output=True, env=env, timeout=120, cwd=os.path.dirname(yol))
    return r.returncode, r.stdout.decode('utf-8', 'replace')


def sina(seed):
    R = random.Random(seed)
    m, bek = modelli(R)
    with tempfile.TemporaryDirectory() as d:
        a, b = os.path.join(d, 'm.tpr'), os.path.join(d, 's.tpr')
        open(a, 'w').write('\n'.join(m) + '\n')
        open(b, 'w').write('\n'.join(satir(R)) + '\n')
        hata = []
        r = kos(T, a)
        if r != (0, '\n'.join(bek) + '\n'):
            f = next((f'{x!r} != {y!r}' for x, y in zip(r[1].splitlines(), bek) if x != y), f'rc {r[0]}')
            hata.append(f'model: {f}')
        c = kos(TABAN or T, b, TULPAR_NO_SATIR_IPUCU='1')
        if c[0] != 0 or not c[1]: return seed, hata + ['taban kosmadi'], False
        if kos(T, b) != c: hata.append('satir okuma')
        return seed, hata, kos(T, b, TULPAR_SATIR_SINAMA='1') != c


def main():
    ilk = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    son = int(sys.argv[3]) if len(sys.argv) > 3 else 24
    with ThreadPoolExecutor(os.cpu_count()) as h:
        s = list(h.map(sina, range(ilk, son + 1)))
    kotu = [(t, k) for t, k, _ in s if k]
    for t, k in kotu: print(f'tohum {t}: {"; ".join(k)}')
    if kotu: return 1
    y = sum(1 for _, _, v in s if v)
    if y == 0:
        print('HATA: bozuk derleyici hic yakalanmadi — bu sinama olcmuyor')
        return 1
    print(f'gundelik kaliplar: {len(s)} program ayni; bozuk surum {y} programda yakalandi')
    return 0


if __name__ == '__main__':
    sys.exit(main())
