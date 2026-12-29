#!/usr/bin/env python3
"""Dongu/siralama surumleri ANLAMI degistirmez (2026-12-29).

Uc program ailesi rastgele uretilir; dogru cevap ayni derleyicinin bu yollari
kapali kipi (ya da SURUM_TABAN=<eski tulpar>):
  * matris: `d[i][j]` okuma/yazma, sutun gezme, satira takma ad, araya giren
    push / satir degistirme, bildirimle uyusmayan ve kisa satirlar;
  * seq: lambda'li map/filter/reduce — lambda diziyi buyutur/kucultur/genisletir,
    firlatir, yakalar; int/float/str/bool/karisik/struct girdi;
  * sirala: `a.x < b.x`, `b.x - a.x`, `a - b` — eksik alan, karisik tur, buyuk
    int, -0.0, ortak on ekli dizgi, kararlilik.
Pozitif kontrol: bes bozuk kipin her biri en az bir programda yakalanmali.

Kullanim: dongu_surum_rastgele.py [tulpar] [ilk_tohum] [son_tohum]
"""
import os
import random
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

T = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else './tulpar')
TABAN = os.environ.get('SURUM_TABAN')
KAPALI = {k: '1' for k in ('TULPAR_NO_SATIR_DISARI', 'TULPAR_NO_HAM_MATRIS', 'TULPAR_NO_SEQ_SATIRICI',
                           'TULPAR_NO_ANAHTAR_SIRALA')}
BOZUK = {'matris': [('TULPAR_SATIR_DISARI_SINAMA', 'takma'), ('TULPAR_SATIR_DISARI_SINAMA', 'bagla'),
                    ('TULPAR_HAM_MATRIS_SINAMA', '1')],
         'seq': [('TULPAR_SEQ_SATIRICI_SINAMA', '1')], 'sirala': [('TULPAR_ANAHTAR_SIRALA_SINAMA', '1')]}


def json_yaz(s):
    return 'fromJson("' + s.replace('\\', '\\\\').replace('"', '\\"') + '")'


def matris(R):
    tip = R.choice(['int', 'int', 'float'])
    salt = R.random() < .4  # yalniz okuyan govde (ham matris dongusu; en az 8 tur ister)
    n, m = (R.randint(9, 14), R.randint(9, 14)) if salt else (R.randint(2, 14), R.randint(2, 14))

    def el(t=tip):
        if R.random() < .01: t = R.choice(['int', 'float', 'str', 'null', 'buyuk'])
        return {'int': lambda: str(R.randint(-9, 9)), 'float': lambda: f'{R.randint(-9, 9)}.5', 'str': lambda: '"q"',
                'null': lambda: 'null', 'buyuk': lambda: '5000000000'}[t]()

    def satir(u): return '[' + ', '.join(el() for _ in range(u)) + ']'
    duz = R.random() < .5
    ms = ['[' + ', '.join(satir(m if duz or R.random() < .85 else R.randint(0, m)) for _ in range(n)) + ']'
          for _ in range(2)]
    if duz and tip == 'int': ms = [x.replace('.5', '').replace('null', '0').replace('"q"', '1') for x in ms]
    ix = lambda *a: R.choice(a)
    d = lambda: R.choice(['d', 'd', 'e'])
    o = [f'func f({tip}[][] d, {tip}[][] e, {tip}[] x, int n, int m): str {{',
         f'    {tip} t = 0; {tip}[] r = []; str iz = "";', '    int p = 1;']

    def oku():
        c = R.random() * (.6 if salt else 1) + (.2 if salt else 0)
        if c < .4: return f'{d()}[{ix("i", "i", "i - 1", "p", "0")}][{ix("j", "j", "j", "j - 1", "j + 1")}]'
        if c < .75: return f'{d()}[{ix("j", "j", "j - 1")}][{ix("i", "i", "p", "0")}]'
        if c < .9: return f'x[{ix("j", "i", "p")}]'
        return R.choice(['i', 'j', '2'])

    def deyim():
        c = R.random() * (.5 if salt else 1)
        if c < .4: return f't {R.choice(["+=", "-=", "+="])} {oku()} * {oku()};'
        if c < .5: return f'if ({oku()} {R.choice("<>")} {oku()}) {{ t += {oku()}; }}'
        if c < .62: return f'{d()}[{ix("i", "i", "p")}][j] = {oku()}{R.choice(["", " + 1", " * 100000"])};'
        if c < .68: return f'{d()}[i][j] += {oku()};'
        if c < .76: return f'x[{ix("j", "i")}] = {oku()};'
        if c < .84: return f'push(r, {oku()});'
        if c < .88: return 'p = j % 2;'
        if c < .92: return f'{d()}[{ix("i", "p")}] = x;'
        if c < .95: return f'if (j == {R.randint(0, 5)}) {{ {R.choice(["break;", "continue;"])} }}'
        return f'push({R.choice(["x", "r", "d[0]", "e[p]"])}, {oku()});'
    for _ in range(R.randint(1, 3)):
        b1, b2 = R.choice(['n', 'len(d)', 'm']), R.choice(['m', 'm', 'len(x)', 'n', 'len(d)'])
        a1, a2 = R.choice(['0', '1']), R.choice(['0', '0', '1'])
        ic = [deyim() for _ in range(R.choice([1, 1, 2, 3]))]
        if not salt and R.random() < .3:  # e, d'nin takma adi olabilir
            s1 = R.choice(['i', 'p'])
            ic += [f't += d[{s1}][j];', f'if (j == {R.randint(0, 3)}) {{ e[{s1}] = x; }}']
        o.append(f'    try {{ for (int i = {a1}; i < {b1}; i++) {{')
        if R.random() < .3: o.append('        t += i;')
        if R.random() < .75:
            o.append(f'        for (int j = {a2}; j {R.choice(["<", "<", "<="])} {b2}; j++) {{ {" ".join(ic)} }}')
        else:
            o.append(f'        int j = {a2}; while (j < {b2}) {{ {" ".join(ic).replace("continue;", "")} j++; }}')
        if R.random() < .4: o.append('        push(r, t);')
        o += ['    } } catch (h) { iz += "H" + toString(h); }', '    iz += toString(t) + ";";']
    o += ['    return iz + toString(r) + toString(d) + toString(e) + toString(x);', '}']
    ty = f'{tip}[][]'
    o += [f'func k1(): {ty} {{ return {json_yaz(ms[0])}; }}', f'func k2(): {ty} {{ return {json_yaz(ms[1])}; }}',
          f'func k3(): {tip}[] {{ return {json_yaz(satir(max(n, m) + 1))}; }}',
          'print(f(k1(), k2(), k3(), %d, %d));' % (n, m),
          f'{ty} g = k1(); {ty} h = k2(); print(f(g, g, k3(), {n}, {m})); g = k1();',
          f'print(f(g, h, g[0], {n}, {m})); print(f(h, g, h[1], {n}, {m}));']
    return o


def seq(R):
    o = ['struct P { int x; float y; }', 'json G = []; int sayi = 0;',
         'func iki(int v): int { if (v == 7) { throw "yedi"; } return v * 2; }']
    for s in range(R.randint(2, 4)):
        tur = R.choice(['int', 'int', 'float', 'json', 'str', 'bool'])
        u = R.choice([0, 1, R.randint(2, 40), R.randint(2, 40)])
        ele = {'int': lambda: str(R.randint(-20, 20)), 'float': lambda: f'{R.randint(-9, 9)}.25',
               'str': lambda: f'"{R.choice("abc")}{R.randint(0, 9)}"', 'bool': lambda: R.choice(['true', 'false']),
               'json': lambda: R.choice(['1', '2.5', '"a"', 'true', 'null', '7'])}[tur]
        a = f'a{s}'
        o.append(f'func dene{s}() {{ int c = {R.randint(1, 5)}; int say = 0;')
        o.append(f'    {"json" if tur == "json" else tur + "[]"} {a} = [{", ".join(ele() for _ in range(u))}]; json ref = {a};')
        say = tur in ('int', 'float')
        for _ in range(R.randint(1, 4)):
            boz = R.choice(['', '', '', f'if (say == {R.randint(0, 9)}) {{ push(ref, {R.choice(["5000000000", "1", "2.5", chr(34) + "s" + chr(34)])}); }}',
                            f'if (say == {R.randint(0, 9)}) {{ pop(ref); pop(ref); }}',
                            f'if (say == {R.randint(0, 5)} && len(ref) > 0) {{ ref[len(ref) - 1] = {R.choice(["5000000000", "3.5", "4"])}; }}',
                            f'if (say == {R.randint(3, 30)}) {{ throw "dur"; }}'])
            g = (R.choice(['x * c + 1', 'x', 'x * 1.5', 'x > c', 'toString(x)', 'x * 1000000000', 'x % 3 == 0 ? x : 0.5',
                           'x % 3 != 0', '[x, c]', 'x - 2']) if say
                 else R.choice(['x', 'toString(x) + c', 'x == true', 'c', '[x]', '1.5', 'say % 3 == 0 ? 1 : "z"']))
            al = R.choice(['json r', 'json r', 'json r', 'int[] r', 'G'])
            if al == 'int[] r' and not (say and g in ('x', 'x - 2')): al = 'json r'
            ad = R.choice(['map', 'filter', 'reduce'])
            gov = f'{{ say = say + 1; {boz} return {g}; }}' if boz else g
            if ad == 'reduce':
                gt = R.choice(['t + x', 't * 3 % 1000 + x', 't + 1', 'x']) if say else R.choice(['t + toString(x)', 't + 1', 'x'])
                gov = f'{{ say = say + 1; {boz} return {gt}; }}' if boz else gt
                e = f'reduce({a}, (t, x) => {gov}, {R.choice(["0", "1.5"])})'
                al = 'json r'
            else:
                e = f'{ad}({a}, (x) => {gov})'
                if R.random() < .3: e = f'{R.choice(["map", "filter"])}({e}, (z) => {R.choice(["z", "z == 2", "[z]"])})'
            o.append(f'    say = 0; try {{ {al} = {e}; print(toString({al.split()[-1]}), say); }} catch (h) {{ print("H", h, say); }}')
            o.append(f'    print(toString({a}));')
        o.append('}')
        o.append(R.choice([f'dene{s}();', f'{{ int cp = arena_save(); dene{s}(); arena_drop(cp); print(toString(G)); }}',
                           f'for (int q = 0; q < 3; q++) {{ dene{s}(); }} print(toString(G));']))
    o += ['P[] ps = [];', f'for (int i = 0; i < {R.randint(0, 9)}; i++) {{ P p = {{x: i, y: i * 0.5}}; push(ps, p); }}',
          'print(toString(map(ps, (p) => p.x * 2)), reduce(ps, (t, p) => t + p.y, 0.0));',
          'try { print(toString(map([1, 7, 3], (v) => iki(v)))); } catch (e) { print(e); }']
    return o


def sirala(R):
    o = ['struct K { str ad; int yas; float maas; }']
    for s in range(R.randint(2, 5)):
        tur = R.choice(['int', 'float', 'str', 'str', 'karisik', 'buyuk', 'bool'])
        b = R.choice(['', 'ortak_on_ek_', 'kisi'])

        def an(t=tur):
            if t == 'karisik': t = R.choice(['int', 'float'])
            return {'int': lambda: str(R.randint(-5, 5)), 'float': lambda: R.choice(['0.0', '-0.0', f'{R.randint(-4, 4)}.5']),
                    'str': lambda: f'"{b}{"".join(R.choice("abAz0") for _ in range(R.randint(0, 3)))}"',
                    'bool': lambda: R.choice(['true', 'false']),
                    'buyuk': lambda: str(R.choice([R.randint(-9, 9), 9000000000000000000, -9000000000000000000]))}[t]()
        n = R.choice([0, 1, 2, R.randint(3, 40)])
        alan = R.choice(['k', 'k', 'len'])
        el = []
        for i in range(n):
            eksik = R.random() < .01
            el.append('{' + (f'"no": {i}' if eksik else f'"no": {i}, "{alan}": {an()}' if R.random() < .7
                             else f'"{alan}": {an()}, "no": {i}') + '}')
        op = R.choice(['a.{0} < b.{0}', 'a.{0} > b.{0}', 'b.{0} < a.{0}', 'b.{0} > a.{0}', 'a.{0} - b.{0}', 'b.{0} - a.{0}'])
        if tur in ('str', 'bool'): op = R.choice(['a.{0} < b.{0}', 'a.{0} > b.{0}', 'b.{0} < a.{0}'])
        kr = op.format(alan)
        if R.random() < .3: kr = '{ return ' + kr + '; }'
        o += [f'json d{s} = [{", ".join(el)}]; json t{s} = d{s};',
              f'try {{ json r = sort(d{s}, (a, b) => {kr}); print(toString(r) == toString(t{s})); }} catch (h) {{ print("H", h); }}',
              f'print(toString(d{s}));']
        c = R.choice(['a - b', 'b - a', 'a < b', 'a > b'])
        if tur in ('str', 'bool'): c = R.choice(['a < b', 'b < a'])
        pt = R.choice(['a, b', 'a, b', 'int a, int b']) if tur not in ('str', 'bool') else 'a, b'
        o += [f'{R.choice(["json", {"karisik": "json", "buyuk": "int[]"}.get(tur, tur + "[]")])} v{s} = [{", ".join(an() for _ in range(n))}];',
              f'try {{ sort(v{s}, ({pt}) => {c}); }} catch (h) {{ print("H", h); }} print(toString(v{s}));']
    o += ['json ks = [];', f'for (int i = 0; i < {R.randint(2, 60)}; i++) {{ K k = {{ad: "kisi" + (i * 7919 % 100), yas: i * 31 % 7, maas: i * 0.5}}; push(ks, k); }}',
          f'sort(ks, (a, b) => {R.choice(["a.ad < b.ad", "b.ad < a.ad", "a.yas - b.yas", "b.yas - a.yas", "b.maas - a.maas"])}); print(ks);']
    return o


def kos(t, yol, **ek):
    env = {k: v for k, v in os.environ.items() if not k.startswith('TULPAR_')}
    env.update(LC_ALL='C', TULPAR_AOT_NOCACHE='1', TULPAR_NO_TYPECHECK='1', **ek)
    r = subprocess.run([t, yol], capture_output=True, env=env, timeout=120, cwd=os.path.dirname(yol))
    return r.returncode, r.stdout.decode('utf-8', 'replace')


def sina(is_):
    """bozuk None: (aile, tohum, hata). Degilse: bozuk kip yakalandi mi."""
    aile, seed, bozuk = is_
    R = random.Random(f'{aile}{seed}')
    with tempfile.TemporaryDirectory() as d:
        y = os.path.join(d, 'p.tpr')
        with open(y, 'w') as f: f.write('\n'.join(globals()[aile](R)) + '\n')
        bek = kos(TABAN or T, y, **({} if TABAN else KAPALI))
        if bozuk: return kos(T, y, **{bozuk[0]: bozuk[1]}) != bek
        if bek[0] != 0 or not bek[1]: return aile, seed, 'taban kosmadi'
        return aile, seed, '' if kos(T, y) == bek else 'cikti degisti'


def main():
    ilk = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    son = int(sys.argv[3]) if len(sys.argv) > 3 else 20
    ozet = []
    with ThreadPoolExecutor(os.cpu_count()) as h:
        s = list(h.map(sina, [(a, t, None) for a in BOZUK for t in range(ilk, son + 1)]))
        kotu = [x for x in s if x[2]]
        for a, t, k in kotu: print(f'{a} tohum {t}: {k}')
        if kotu: return 1
        for a in BOZUK:
            for b in BOZUK[a]:
                for t in range(200, 296, 12):  # yakalanana kadar, sabit tohumlar
                    y = sum(h.map(sina, [(a, u, b) for u in range(t, t + 12)]))
                    if y: break
                else:
                    print(f'HATA: bozuk kip {b[0]}={b[1]} hic yakalanmadi — bu sinama olcmuyor')
                    return 1
                ozet.append(f'{b[0]}={b[1]}')
    print(f'dongu surumleri: {len(s)} program ayni; yakalanan bozuk kipler: {", ".join(ozet)}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
