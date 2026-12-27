#!/usr/bin/env python3
"""Dongu geri almasi ANLAMI degistirmez: rastgele programlar uc kipte ayni ciktiyi verir.

Kipler: geri alma kapali (TULPAR_NO_DONGU_GERI=1) = dogru cevap; zehir kipi (birakilan
bellek 0xDB); normal. Uretilen donguler turda kurduklarini dis listeye, sozluge, yerele
ve globale yazar, sonra degistirir (paylasim gorunur), firlatir ve dondurur.
Bozuk surumu yakaladigi olculdu: tur_sabitle atlaninca 40 programin 22'si dustu.

Kullanim: dongu_geri_rastgele.py [tulpar] [ilk_tohum] [son_tohum]
"""
import os
import random
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

T = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else './tulpar')


def prog(seed):
    R=random.Random(seed); n=[0]
    def ad(p): n[0]+=1; return f"{p}{n[0]}"
    def anahtar(iv): return R.choice(['"a"','"b"','"c"',f'"k" + toString({iv} % 7)'])
    def strx(iv): return R.choice([f'"s" + toString({iv})',f'upper("x" + toString({iv}))',f'kucuk({iv})','"sabit"',f'split("p,q,r" + toString({iv}), ",")[2]'])
    def deger(iv,ys):
        c=R.random()
        if c<.2: return iv
        if c<.4: return strx(iv)
        if c<.65 and ys: return R.choice(ys)
        if c<.75: return f'[{deger(iv,ys)}, {deger(iv,ys)}]'
        if c<.9: return f'{{"a": {deger(iv,ys)}, "b": {iv}}}'
        return R.choice([f'fromJson("{{\\"a\\": [1, \\"z\\"], \\"b\\": " + toString({iv}) + "}}")',f'split("p,q," + toString({iv}), ",")',f'yap({iv})',f'keys({{"a": {iv}}})'])
    L=[]
    def blok(d,ivs,ys,ind,dongude):
        iv=ivs[-1]; ys=list(ys); pad='    '*ind
        for _ in range(R.randint(2,5)):
            c=R.random()
            if c<.3:
                v=ad('o'); ilk = f'{{"a": {deger(iv,ys)}, "b": {strx(iv)}}}' if R.random() < .75 else f'fromJson("{{\\"a\\": [1, \\"z\\"], \\"b\\": " + toString({iv}) + "}}")'; L.append(f'{pad}json {v} = {ilk};'); ys.append(v)
            elif c<.42: L.append(f'{pad}push({R.choice(["dl","dl2"])}, {deger(iv,ys)});')
            elif c<.55: L.append(f'{pad}{R.choice(["dm","dm2"])}[{anahtar(iv)}] = {deger(iv,ys)};')
            elif c<.68 and ys: L.append(f'{pad}{R.choice(ys)}[{anahtar(iv)}] = {deger(iv,[])};')
            elif c<.73: L.append(f'{pad}ekle({R.choice(["dl","dl2"])}, {deger(iv,ys)});')
            elif c<.78: L.append(f'{pad}son = {deger(iv,ys)};')
            elif c<.83: L.append(f'{pad}sakla({deger(iv,ys)});')
            elif c<.87 and d>0:
                L.append(f'{pad}if ({iv} % {R.randint(2,5)} == 0) {{'); blok(d-1,ivs,ys,ind+1,True); L.append(pad+'}')
            elif c<.91 and d>0:
                L.append(f'{pad}try {{'); blok(d-1,ivs,ys,ind+1,True)
                L.append(f'{pad}    if ({iv} % 3 == 1) {{ throw {deger(iv,ys)}; }}')
                e=ad('e'); L.append(f'{pad}}} catch ({e}) {{ push(dl, {e}); }}')
            elif d>0 and len(ivs)<3:
                j=ad('i'); L.append(f'{pad}for (int {j} = 0; {j} < {R.randint(2,9)}; {j}++) {{'); blok(d-1,ivs+[j],ys,ind+1,True); L.append(pad+'}')
        if dongude and R.random()<.12 and ys: L.append(f'{pad}if ({iv} == {R.randint(3,90)}) {{ return {{"r": {R.choice(ys)}}}; }}')
    fs=[]
    for k in range(3):
        L.clear(); R.random()
        blok(3,['i'],[],2,True); g='\n'.join(L); N=R.choice([20,70,150])
        fs.append(f'''func f{k}(json dl, json dm) {{
    json dl2 = []; json dm2 = {{}}; json son = null;
    for (int i = 0; i < {N}; i++) {{
{g}
    }}
    push(dl, dl2); dm["dm2"] = dm2; dm["son"] = son;
    return son;
}}''')
    return '''json G = []; json GM = {};
func kucuk(int i): str { return "k" + toString(i); }
func ekle(json kap, json v) { push(kap, v); }
func sakla(json v) { push(G, v); GM["g" + toString(len(G) % 5)] = v; }
func yap(int i) { json ic = []; for (int q = 0; q < 3; q++) { json t = {"q": q, "s": "t" + toString(q + i)}; if (q != 1) { push(ic, t); } t["q"] = q * 10; } return ic; }
'''+'\n'.join(fs)+'''
func cop() { int t = 0; for (int i = 0; i < 2000; i++) { json c = {"c": "cop" + toString(i)}; t = t + len(c["c"]); } return t; }
func ana() {
    json l = []; json m = {};
    json h = [];
'''+'\n'.join(f'''    json r{k} = f{k}(l, m); cop(); push(h, r{k}); print(len(toString(r{k})), toString(r{k}));
    print(toString(l)); print(toString(m));''' for k in range(3))+'''
    print(toString(h)); print(toString(G)); print(toString(GM));
    json ms = mem_stats(); print(ms["checkpoint_depth"]);
}
'''+('ana();\n' if R.random()<.6 else 'int w = arena_save(); ana(); arena_drop(w);\nprint(toString(G));\n')


def kos(seed, dizin):
    kaynak = os.path.join(dizin, f'p{seed}.tpr')
    with open(kaynak, 'w') as d:
        d.write(prog(seed))
    r = []
    for i, ek in enumerate(({'TULPAR_NO_DONGU_GERI': '1'}, {'TULPAR_ARENA_ZEHIR': '1'}, {})):
        ortam = dict(os.environ, TULPAR_AOT_NOCACHE='1', LC_ALL='C', **ek)
        ikili = os.path.join(dizin, f'p{seed}_{i}.exe')
        c = subprocess.run([T, 'build', kaynak, ikili], env=ortam, capture_output=True)
        if not os.path.exists(ikili):
            return f'tohum {seed}: derlenmedi\n' + (c.stdout + c.stderr).decode(errors='replace')[-800:]
        p = subprocess.run([ikili], env=ortam, capture_output=True, timeout=120)
        r.append((p.returncode, p.stdout))
        os.remove(ikili)
    if r[0][0] != 0:
        return f'tohum {seed}: kapali kipte cikis {r[0][0]}'
    if not r[0] == r[1] == r[2]:
        return f'tohum {seed}: cikti farkli, cikis {[x[0] for x in r]} boy {[len(x[1]) for x in r]}'
    return None


def main():
    ilk = int(sys.argv[2]) if len(sys.argv) > 2 else 100
    son = int(sys.argv[3]) if len(sys.argv) > 3 else ilk + 24
    with tempfile.TemporaryDirectory() as dizin, ThreadPoolExecutor(os.cpu_count() or 2) as ex:
        hatalar = [h for h in ex.map(lambda s: kos(s, dizin), range(ilk, son)) if h]
    for h in hatalar[:5]:
        print('HATA:', h)
    print(f'dongu geri almasi: {son - ilk} rastgele program, {len(hatalar)} farkli')
    return 1 if hatalar else 0


if __name__ == '__main__':
    sys.exit(main())
