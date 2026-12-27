"""Yapay zeka yazim olcumunun gorevleri: dilden bagimsiz metin + Python basvuru
cozumu. Beklenen cikti basvuru cozumunden uretilir; girdiler sabit tohumlu.

Her gorev stdin okur, stdout'a yazar. Ilk girdi istemde ORNEK olarak gorunur,
digerleri gizlidir (cevabi ezberden basan program gecemez).
"""
import json
import random

GOREVLER = {}


def gorev(ad, metin, girdiler):
    def ekle(f):
        GOREVLER[ad] = {"metin": " ".join(metin.split()), "girdiler": girdiler, "cozum": f}
        return f
    return ekle


def _satirlar(*xs):
    return "\n".join(str(x) for x in xs) + "\n"


R = random.Random(20261227)


@gorev("kelime_sayimi", """The first line is n, followed by n lines of lowercase words separated by
single spaces. Print each distinct word and its count as `word count`, ordered by count descending,
then by word ascending.""",
       [_satirlar(2, "b a b", "c a b")] +
       [_satirlar(20, *(" ".join(R.choice("el al ek su on ay ev iz".split()) for _ in range(9)) for _ in range(20)))])
def _(g):
    say = {}
    for s in g.split("\n")[1:]:
        for w in s.split():
            say[w] = say.get(w, 0) + 1
    return [f"{w} {c}" for w, c in sorted(say.items(), key=lambda t: (-t[1], t[0]))]


@gorev("parantez", """The first line is n, followed by n lines made only of the characters ()[]{}.
For each line print `ok` if the brackets are balanced and properly nested, otherwise print the
0-based index of the first character that makes it invalid, or `open` if the line ends with
unclosed brackets.""",
       [_satirlar(4, "([])", "(]", "((", "{}[]")] +
       [_satirlar(30, *("".join(R.choice("()[]{}") for _ in range(R.randint(1, 6))) for _ in range(30)))])
def _(g):
    out = []
    for s in g.split("\n")[1:-1]:
        y, r = [], None
        for i, c in enumerate(s):
            if c in "([{":
                y.append(c)
            elif y and y[-1] + c in ("()", "[]", "{}"):
                y.pop()
            else:
                r = str(i)
                break
        out.append(r or ("open" if y else "ok"))
    return out


@gorev("envanter", """The first line is n, followed by n commands: `add NAME QTY PRICE` (integers; adds
QTY to the stock of NAME and sets its price), `remove NAME QTY` (print `error NAME` and change nothing
if NAME is unknown or its stock is lower than QTY), and `total` (print the sum of stock times price
over all items).""",
       [_satirlar(5, "add nut 5 3", "total", "remove nut 9", "remove nut 2", "total")] +
       [_satirlar(60, *(R.choice([
           lambda: f"add {R.choice('abcd')} {R.randint(1, 9)} {R.randint(1, 50)}",
           lambda: f"remove {R.choice('abcde')} {R.randint(1, 12)}",
           lambda: "total"])() for _ in range(60)))])
def _(g):
    stok, out = {}, []
    for s in g.split("\n")[1:]:
        p = s.split()
        if not p:
            continue
        if p[0] == "add":
            stok[p[1]] = (stok.get(p[1], (0, 0))[0] + int(p[2]), int(p[3]))
        elif p[0] == "remove":
            q, f = stok.get(p[1], (-1, 0))
            if q < int(p[2]):
                out.append(f"error {p[1]}")
            else:
                stok[p[1]] = (q - int(p[2]), f)
        else:
            out.append(str(sum(q * f for q, f in stok.values())))
    return out


@gorev("json_ozet", """The only input line is a JSON array of objects, each with a string `team`, an
integer `score` and an optional boolean `active` (missing means true). For every team that has at
least one active entry print `team total count` over its active entries, ordered by total descending,
then team ascending. You may only use the language's standard library.""",
       ['[{"team": "red", "score": 5}, {"team": "blue", "score": 9, "active": false}, '
        '{"team": "red", "score": -2, "active": true}]\n'] +
       [json.dumps([dict({"team": R.choice(["red", "blue", "green", "gold"]), "score": R.randint(-9, 30)},
                         **({"active": R.random() < .5} if R.random() < .6 else {})) for _ in range(40)]) + "\n"])
def _(g):
    t = {}
    for o in json.loads(g):
        if o.get("active", True):
            a, b = t.get(o["team"], (0, 0))
            t[o["team"]] = (a + o["score"], b + 1)
    return [f"{k} {a} {b}" for k, (a, b) in sorted(t.items(), key=lambda x: (-x[1][0], x[0]))]


@gorev("en_kisa_yol", """The first line is `n m`: n nodes numbered from 0 and m directed edges. Each of
the next m lines is `u v w` with a positive integer weight w. Print the shortest distance from node 0
to every node on one line separated by spaces, using -1 for unreachable nodes.""",
       [_satirlar("4 3", "0 1 5", "0 2 1", "2 1 2")] +
       [_satirlar("40 120", *(f"{R.randrange(40)} {R.randrange(40)} {R.randint(1, 99)}" for _ in range(120)))])
def _(g):
    s = [list(map(int, x.split())) for x in g.strip().split("\n")]
    n = s[0][0]
    d = [0] + [10**15] * (n - 1)
    for _ in range(n):
        for u, v, w in s[1:]:
            d[v] = min(d[v], d[u] + w) if d[u] < 10**15 else d[v]
    return [" ".join(str(x if x < 10**15 else -1) for x in d)]


@gorev("hesap_makinesi", """The first line is n, followed by n arithmetic expressions with non-negative
integers, + - * / and parentheses, and arbitrary spaces. Division truncates toward zero. Print each
result on its own line, or `error` if a division by zero occurs. All expressions are well formed.""",
       [_satirlar(4, "1 + 2 * 3", "(1+2)*3", "7 / (3 - 3)", "(2 - 9) / 2")] +
       [_satirlar(5, "2*(3+4)*5-6/4", "((8))", "100/7/2 - 3*(2-5)", "1/(2-1-1)", "3 - 4 - 5")])
def _(g):
    def coz(s):
        t, i = [c for c in s.replace(" ", "")], [0]

        def atom():
            if t[i[0]] == "(":
                i[0] += 1
                v = top()
                i[0] += 1
                return v
            v = 0
            while i[0] < len(t) and t[i[0]].isdigit():
                v = v * 10 + int(t[i[0]])
                i[0] += 1
            return v

        def car():
            v = atom()
            while i[0] < len(t) and t[i[0]] in "*/":
                o = t[i[0]]
                i[0] += 1
                w = atom()
                v = v * w if o == "*" else (abs(v) // abs(w) * (1 if (v < 0) == (w < 0) else -1))
            return v

        def top():
            v = car()
            while i[0] < len(t) and t[i[0]] in "+-":
                o = t[i[0]]
                i[0] += 1
                w = car()
                v = v + w if o == "+" else v - w
            return v
        try:
            return str(top())
        except ZeroDivisionError:
            return "error"
    return [coz(s) for s in g.split("\n")[1:-1]]


@gorev("matris_dondur", """The first line is `r c`, followed by r rows of c integers. Print the matrix
rotated 90 degrees clockwise, one row per line with values separated by single spaces.""",
       [_satirlar("2 3", "1 2 3", "4 5 6")] +
       [_satirlar("7 5", *(" ".join(str(R.randint(-50, 50)) for _ in range(5)) for _ in range(7)))])
def _(g):
    m = [x.split() for x in g.strip().split("\n")[1:]]
    return [" ".join(r) for r in zip(*m[::-1])]


@gorev("araliklar", """The first line is n, followed by n lines `a b` with integers a <= b describing
closed intervals. Merge the intervals that overlap or touch at an endpoint and print the merged
intervals as `a b`, ordered by a. Finally print `length L` where L is the sum of b - a.""",
       [_satirlar(3, "5 8", "1 3", "3 4")] +
       [_satirlar(40, *(f"{a} {a + R.randint(0, 12)}" for a in (R.randint(-200, 200) for _ in range(40))))])
def _(g):
    out = []
    for a, b in sorted(tuple(map(int, s.split())) for s in g.strip().split("\n")[1:]):
        if out and a <= out[-1][1]:
            out[-1][1] = max(out[-1][1], b)
        else:
            out.append([a, b])
    return [f"{a} {b}" for a, b in out] + [f"length {sum(b - a for a, b in out)}"]


@gorev("sekiller", """The first line is n, followed by n shapes: `circle r`, `rect w h` or `square a`
(integers). Use pi = 3 so that every area is an integer. Print the total area per kind as `kind area`
in the order circle, rect, square, skipping the kinds that did not occur, then `largest KIND AREA` for
the single shape with the largest area (the first one on a tie).""",
       [_satirlar(3, "rect 2 5", "circle 2", "rect 1 1")] +
       [_satirlar(25, *(R.choice([lambda: f"circle {R.randint(1, 9)}", lambda: f"square {R.randint(1, 15)}",
                                  lambda: f"rect {R.randint(1, 20)} {R.randint(1, 20)}"])() for _ in range(25)))])
def _(g):
    t, best = {}, None
    for s in g.strip().split("\n")[1:]:
        k, *a = s.split()
        a = list(map(int, a))
        v = 3 * a[0] * a[0] if k == "circle" else a[0] * a[-1]
        t[k] = t.get(k, 0) + v
        if best is None or v > best[1]:
            best = (k, v)
    return [f"{k} {t[k]}" for k in ("circle", "rect", "square") if k in t] + [f"largest {best[0]} {best[1]}"]


@gorev("lru", """The first line is `cap n`: an LRU cache with capacity cap, then n commands. `put K V`
stores a value and evicts the least recently used key when the capacity is exceeded; `get K` prints the
value or `-`. Both put and get of an existing key make it the most recently used one. After all
commands print the keys from the least to the most recently used, separated by spaces.""",
       [_satirlar("2 5", "put a 1", "put b 2", "get a", "put c 3", "get b")] +
       [_satirlar("4 80", *(R.choice([lambda: f"put k{R.randint(1, 8)} {R.randint(1, 99)}",
                                      lambda: f"get k{R.randint(1, 8)}"])() for _ in range(80)))])
def _(g):
    s = g.strip().split("\n")
    cap, d, out = int(s[0].split()[0]), {}, []
    for x in s[1:]:
        p = x.split()
        if p[0] == "put":
            d.pop(p[1], None)
            d[p[1]] = p[2]
            if len(d) > cap:
                del d[next(iter(d))]
        elif p[1] in d:
            d[p[1]] = d.pop(p[1])
            out.append(d[p[1]])
        else:
            out.append("-")
    return out + [" ".join(d)]


@gorev("sezar", """The first line is `mode k` where mode is `enc` or `dec` and k is an integer that may be
negative or larger than 26. The second line is a text of ASCII characters. Shift the letters by k
positions in the alphabet (backwards for dec), keep the case, leave other characters unchanged, and
print the result.""",
       [_satirlar("enc 3", "Hello, xyz!"), _satirlar("dec 29", "Khoor, abc! 42"), _satirlar("enc -5", "aAzZ mM")])
def _(g):
    a, metin = g.split("\n")[:2]
    k = int(a.split()[1]) * (1 if a.startswith("enc") else -1)
    return ["".join(chr((ord(c) - b + k) % 26 + b) if c.isalpha() else c
                    for c in metin for b in [65 if c.isupper() else 97])]


@gorev("hayat", """The first line is `r c steps`, followed by r rows of c characters, `#` for a live cell
and `.` for a dead one. Run Conway's Game of Life for the given number of steps on a grid that wraps
around at the edges. Print the final grid, then `alive N`.""",
       [_satirlar("4 5 1", ".....", ".###.", ".....", ".....")] +
       [_satirlar("12 15 9", *("".join(R.choice("#..") for _ in range(15)) for _ in range(12)))])
def _(g):
    s = g.strip().split("\n")
    r, c, n = map(int, s[0].split())
    m = s[1:]
    for _ in range(n):
        m = ["".join("#" if (k := sum(m[(i + a) % r][(j + b) % c] == "#" for a in (-1, 0, 1) for b in (-1, 0, 1)
                                      if a or b)) == 3 or (k == 2 and m[i][j] == "#") else "."
                     for j in range(c)) for i in range(r)]
    return m + [f"alive {sum(x.count('#') for x in m)}"]
