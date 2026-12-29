#!/usr/bin/env python3
"""Metin tamponu ANLAMI degistirmez: `s = s + x` yerinde buyurken baska adlarin gordugu
metin degismemeli. Rastgele programlar tampon kapali kipin (dogru cevap) ciktisiyla
karsilastirilir: normal, zehir (birakilan bellek 0xDB) ve yalniz tampon acik kipler.
Bozuk surumu yakaladigi, tamponu paylasimda birakmayan derleyiciyle sinanir:
TULPAR_METIN_SINAMA=devretme ile farkli cikti SART.

Kullanim: metin_tampon_rastgele.py [tulpar] [ilk_tohum] [son_tohum]
"""
import os
import random
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

T = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else './tulpar')


def prog(seed):
    R = random.Random(seed)
    say = [0]

    def ad(p):
        say[0] += 1
        return f'{p}{say[0]}'

    def parca(ms, iv):
        c = R.random()
        if c < .25: return f'"{R.choice("abcde")}"'
        if c < .45: return f'toString({iv})'
        if c < .55: return f'upper("u" + toString({iv}))'
        if c < .65: return R.choice(ms)
        if c < .72: return f'sar({R.choice(ms)})'
        if c < .78: return f'[{iv}, {iv} + 1]'
        if c < .84: return f'{R.choice(ms)}[0]'
        if c < .90: return f'toString(L)'
        if c < .95: return f'buyut(L, {iv})'
        return '1.5'

    def blok(d, ms, ivs, ind, fonk):
        iv = ivs[-1]
        ms = list(ms)
        pad = '    ' * ind
        o = []
        for _ in range(R.randint(2, 5)):
            c = R.random()
            m = R.choice(ms)
            if c < .34:
                o.append(f'{pad}{m} = {m} + ' + ' + '.join(parca(ms, iv) for _ in range(R.randint(1, 3))) + ';')
            elif c < .44: o.append(f'{pad}{m} += {parca(ms, iv)};')
            elif c < .52: o.append(f'{pad}{m} = {R.choice(ms)};')
            elif c < .58: o.append(f'{pad}{m} = {R.choice([chr(34) * 2, chr(34) + "sifir" + chr(34)])};')
            elif c < .64: o.append(f'{pad}push(L, {m});')
            elif c < .68: o.append(f'{pad}D["k" + toString({iv} % 3)] = {m};')
            elif c < .71: o.append(f'{pad}D[{m}] = {iv};')
            elif c < .75: o.append(f'{pad}{m} = substring({m}, 0, 5);')
            elif c < .79 and d:
                y = ad('y')
                o.append(f'{pad}str {y} = {R.choice([m, chr(34) * 2])};')
                ms.append(y)
            elif c < .86 and d:
                o.append(f'{pad}if ({R.choice([f"{iv} % 3 == 1", f"len({m}) > 12", f"sar({m}) != {chr(34)}q{chr(34)}"])}) {{')
                o += blok(d - 1, ms, ivs, ind + 1, fonk) + [pad + '}']
            elif c < .91 and d:
                e = ad('e')
                o.append(f'{pad}try {{')
                o += blok(d - 1, ms, ivs, ind + 1, fonk)
                o.append(f'{pad}    {m} = {m} + "t" + patla({iv}, {m});')
                o.append(f'{pad}}} catch ({e}) {{ push(L, {e}); {m} += {e}; }}')
            elif c < .98 and d and len(ivs) < 3:
                i = ad('i')
                o.append(f'{pad}for (int {i} = 0; {i} < {R.randint(2, 6)}; {i}++) {{')
                o += blok(d - 1, ms, ivs + [i], ind + 1, fonk) + [pad + '}']
            elif fonk: o.append(f'{pad}if ({iv} == 7) {{ return {m}; }}')
        # Uzunluk patlamasin (s = s + s).
        for m in ms:
            o.append(f'{pad}if (len({m}) > 300) {{ {m} = {R.choice([chr(34) * 2, f"substring({m}, 0, 9)"])}; }}')
        o.append(f'{pad}if (len(L) > 12) {{ print(toString(L)); while (len(L) > 0) {{ pop(L); }} }}')
        return o

    f = ['json L = []; json D = {};',
         'func sar(str a): str { return "<" + a + ">"; }',
         'func buyut(json l, int i): int { push(l, "b"); return i; }',
         'func patla(int i, str s): str { if (i % 3 == 2) { throw s; } return "p"; }']
    yb = 'h' if seed % 3 == 0 else 'b'  # program duzeyi `h`yi golgeleyen yerel
    for k in range(2):
        f += [f'func f{k}(str p, int n): str {{', f'    str a = ""; str {yb} = "bas";',
              '    for (int i = 0; i < n; i++) {'] + blok(3, ['a', yb, 'p'], ['i'], 2, True)
        f += ['    }', f'    push(L, a); push(L, {yb});', f'    return p + "|" + a + "|" + {yb};', '}']
    f += ['func isci(str x) { json w = []; ' + 'for (int i = 0; i < 9; i++) { str z = x; '
          'for (int j = 0; j < 40; j++) { z = z + toString(j); if (j == 20) { push(w, z); } } push(w, z); } return toString(w); }']
    f += ['str g = "g"; ' + ('var' if seed % 2 else 'str') + ' h = "";', 'for (int i = 0; i < 20; i++) {'] + blok(3, ['g', 'h'], ['i'], 1, False) + ['}']
    f += ['str r = "";', 'for (int q = 0; q < 6; q++) { r = r + f0("x" + toString(q), 12) + f1(g, 10); print(r); }',
          'print(g); print(h); print(toString(L)); print(toString(D));',
          'var t = thread_create("isci", "w"); print(thread_join(t));']
    return '\n'.join(f) + '\n'


def kos(yol, **ek):
    env = {k: v for k, v in os.environ.items() if not k.startswith('TULPAR_')}
    env.update(LC_ALL='C', TULPAR_AOT_NOCACHE='1', **ek)
    r = subprocess.run([T, yol], capture_output=True, env=env, timeout=120)
    return r.returncode, r.stdout


KIPLER = {'normal': {}, 'zehir': {'TULPAR_ARENA_ZEHIR': '1'}, 'yalniz tampon': {'TULPAR_NO_DONGU_GERI': '1'}}


def sina(seed):
    with tempfile.TemporaryDirectory() as d:
        yol = os.path.join(d, 'p.tpr')
        with open(yol, 'w') as f:
            f.write(prog(seed))
        dogru = kos(yol, TULPAR_NO_METIN_TAMPON='1', TULPAR_NO_DONGU_GERI='1')
        if dogru[0] != 0 or not dogru[1]:
            return seed, ['taban kosmadi'], False
        hata = [ad for ad, ek in KIPLER.items() if kos(yol, **ek) != dogru]
        return seed, hata, kos(yol, TULPAR_METIN_SINAMA='devretme') != dogru


def main():
    ilk = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    son = int(sys.argv[3]) if len(sys.argv) > 3 else 24
    with ThreadPoolExecutor(os.cpu_count()) as h:
        s = list(h.map(sina, range(ilk, son + 1)))
    kotu = [(t, k) for t, k, _ in s if k]
    for t, k in kotu:
        print(f'tohum {t}: {", ".join(k)}')
    if kotu:
        return 1
    yakalanan = sum(1 for _, _, y in s if y)
    if yakalanan * 2 < len(s):
        print(f'HATA: bozuk derleyici yalniz {yakalanan}/{len(s)} programda goruldu — bu sinama olcmuyor')
        return 1
    print(f'metin tamponu: {len(s)} program x {len(KIPLER)} kip ayni; bozuk surum {yakalanan} programda yakalandi')
    return 0


if __name__ == '__main__':
    sys.exit(main())
