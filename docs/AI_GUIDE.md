# Tulpar in one page — a guide for AI assistants

Read this before writing Tulpar (`.tpr`) code. Do not guess from other languages: Tulpar looks
like C/Java with JavaScript-style lambdas and JSON, but the differences below matter. Every
example here is compiled and run by the test suite, so the outputs are real.
`tulpar guide` prints this page for the installed version.

## Workflow

```bash
tulpar app.tpr                # compile and run (native, ahead-of-time; no interpreter, no REPL)
tulpar --strict app.tpr       # same, but [typecheck] warnings are errors: ALWAYS use this
tulpar check --json app.tpr   # every error and warning as JSON, without running (exit 1 on errors)
tulpar build app.tpr app      # standalone binary
tulpar fmt app.tpr            # format
tulpar analyze app.tpr        # allocation report and speed hints
```

Loop: write the file, run `tulpar check --json --strict app.tpr`, fix each entry of `diagnostics`
(`severity`, `file`, `line`, `column`, `message`, `hint`, `source`), repeat until `"ok": true`, then run it.

Without `--strict` a type mismatch is only a warning and the program still runs with a wrong
value. Set `strict = true` in `tulpar.toml` to make it permanent.

## Core syntax

Statements end with `;`. Types come before names. Top-level code runs in order; there is no
`main`. Comments are `//` and `/* */`.

```tpr
int n = 7;
float f = 2.5;
str name = "Ada";
bool ok = true;
var guessed = n + 1;            // type inferred once, then fixed
const int LIMIT = 3;

func add(int a, int b): int { return a + b; }
func log_it(str msg) { print("log:", msg); }     // no return type: returns nothing useful

print(add(n, 1), f * 2, guessed, LIMIT);
print(t"{name} has {n + 1} items, ok={ok}");     // interpolation: t"...", not f"..." or `...`
print("n = " + n);
print(7 / 2, 7 / 2.0, 7 % 3);                    // int / int truncates
log_it(ok ? "yes" : "no");
// output:
// 8 5 8 3
// Ada has 8 items, ok=true
// n = 7
// 3 3.5 1
// log: yes
```

Control flow: `if / else if / else`, `while`, `for (int i = 0; i < n; i++)`, `for (x in xs)`,
`break`, `continue`.

```tpr
for (i in range(3)) { print(i); }      // also range(start, end) and range(start, end, step)
int n = 5;
str size = match n {
    1 | 2 => "small",
    3..6  => "medium",          // inclusive range
    _     => "large"
};
print(size);
// output:
// 0
// 1
// 2
// medium
```

## Arrays, strings, JSON

```tpr
int[] a = [3, 1, 2];            // also float[], str[], bool[], json[]
push(a, 9);
print(len(a), pop(a), a[0], contains(a, 2), indexOf(a, 1));
float[] zeros = array_fill(3, 0.0);
print(len(zeros));

print(split("a,b", ","), join("-", ["a", "b"]));          // join(separator, array)
print(substring("abcdef", 1, 3), replace("a.b", ".", "/"), trim("  x "), upper("abc"));
print(toInt("42") + 1, toFloat("1.5"), toString(5) + "!");
// output:
// 4 9 3 true 1
// 3
// ["a", "b"] a-b
// bc a/b x ABC
// 43 1.5 5!
```

`xs.length` does not exist: use `len(xs)`. Arithmetic on a string throws (`"5" * 2`), so convert values that
come from JSON or input with `toInt`/`toFloat`. `[1] + [2]` throws too: use `push`.

An out-of-range index throws (there is no `a[-1]`). `len` and indexing on strings count
**bytes**, not characters: `len("ş")` is 2.

`json` is the dynamic type and the only dictionary. Keys are strings.

```tpr
json user = { "name": "Ada", "tags": ["x", "y"] };
user["age"] = 36;
print(user.name, user["tags"][1], len(user));
for (k in keys(user)) { print(k, user[k]); }
print(contains(user, "email"), json_get(user, "email", "none"));
json counts = {};
int[] nums = [5, 5, 7];
for (x in nums) {
    str key = toString(x);      // int keys are not allowed
    counts[key] = json_get(counts, key, 0) + 1;
}
print(counts);
json parsed = fromJson("{\"a\": [1, 2]}");
print(parsed["a"][0], toJson(parsed));
// output:
// Ada y 3
// name Ada
// tags ["x", "y"]
// age 36
// false none
// {"5": 2, "7": 1}
// 1 {"a":[1,2]}
```

A missing key reads as `0`, not null and not an error. Use `contains` or `json_get`.
`fromJson` does not throw on invalid text; it returns the part it could read (`{}` for `{oops`).

## Structs, methods, enums

```tpr
struct Vec { float x; float y; }
func Vec.len2(): float { return self.x * self.x + self.y * self.y; }
enum Color { RED, GREEN = 5, BLUE }

Vec v = { x: 3.0, y: 4.0 };     // no `new`, no constructor, no `Vec { ... }`
print(v.len2());
Vec[] many = [];                // write the type: `var many = []` is about 50x slower
push(many, v);
many[0].x = 1.5;
print(many[0].x, v.x, len(many));
Color c = Color.BLUE;
print(c, match c { Color.RED => "r", Color.GREEN => "g", Color.BLUE => "b" });
// output:
// 25
// 1.5 3 1
// 6 b
```

Enum members can carry data (like Rust). Every field needs a type and a name. Read the data with `match`,
which must cover every member or have `_`:

```tpr
enum Expr { Num(int v), Add(Expr a, Expr b), Zero }
func eval(Expr e): int {
    return match e {
        Expr.Num(v) => v,
        Expr.Add(a, b) => eval(a) + eval(b),
        Expr.Zero => 0
    };
}
Expr e = Expr.Add(Expr.Num(2), Expr.Num(3));
print(eval(e), e, Expr.Zero);
// output:
// 5 Expr.Add(Expr.Num(2), Expr.Num(3)) Expr.Zero
```

`Expr[]` works only if all payload fields are `int`/`float`/`bool`; otherwise use `array`.

A field that does not exist is a compile error:

```tpr
struct Vec { float x; float y; }
Vec v = { x: 1.0, z: 2.0 };
// error: struct 'Vec' has no field 'z'
```

- `Name[]` works only when every field is `int`, `float` or `bool`. For structs with strings or
  arrays, keep the elements in a `json` array.
- Passing a struct to a function **copies** it when all fields are `int`/`float`/`bool`.
  Structs with string or array fields, arrays and `json` are **shared**: the callee's changes
  are visible to the caller.
- Any free function can be called as a method: `area(r)` and `r.area()` are the same.

## Functions as values, tuples, generics

```tpr
var twice = (x) => x * 2;
func apply(fn, int n): int { return fn(n); }     // a function parameter has no type
print(twice(4), apply(twice, 5));

func divmod(int a, int b): (int, int) { return a / b, a % b; }
int q, r = divmod(17, 5);
print(q, r);

func first<T>(T[] xs): T { return xs[0]; }
print(first(["a", "b"]));
// output:
// 8 10
// 3 2
// a
```

## Errors

Every path of a function with a return type must `return` or `throw`.

```tpr
import "result";
func parse_age(str s): int {
    int n = toInt(s);           // toInt does not throw: bad input gives 0
    if (n <= 0) { throw "bad age: " + s; }
    return n;
}
try { print(parse_age("x")); } catch (e) { print("caught", e); } finally { print("done"); }

func half(int n): json {
    if (n % 2 != 0) { return err("odd"); }
    return ok(n / 2);
}
func quarter(int n): json {
    int h = half(n)?;           // `?` returns the error early; only at the end of a statement
    return half(h);
}
print(unwrap(quarter(8)), unwrap_err(quarter(6)));
// output:
// caught bad age: x
// done
// 2 odd
```

Division by zero and bad indexes throw. Uncaught exceptions print the message and
`--> file.tpr:line` to stderr, then exit with code 1.

## Memory

There is no garbage collector. Temporaries built inside a loop are freed every iteration; what the loop
stores in an outer list or dict stays, and is shared, not copied. If the loop also grows an outer string or
creates a lambda, nothing is freed: then put the work into a function marked `@frame`, whose temporaries
are freed on return while the return value is kept. The web server does this per request.

```tpr
@frame func work(int i): int {
    json tmp = { "id": i, "text": "item-" + i };
    return len(tmp["text"]);
}
int total = 0;
for (int i = 0; i < 1000; i++) { total += work(i); }
print(total);
// output:
// 7890
```

## Default parameters

The default must be a constant (number, string, bool, `null`, enum member, or an array/object of those). It is
rebuilt on every call, so `[]` is never shared between calls. Lambdas cannot have defaults.

```tpr
func connect(str host, int port = 80, json opts = {}): str { return host + ":" + port + " " + len(opts); }
print(connect("a.com"), connect("b.com", 443, { "tls": true }));
// output:
// a.com:80 0 b.com:443 1
```

## Sorting and transforming arrays

`sort(xs)` sorts **in place** (ascending, stable) and returns the same array. `sort(xs, cmp)` takes a
comparator returning a number (negative = `a` first) or a bool (`true` = `a` first).
`map(xs, fn)` and `filter(xs, fn)` return a new array; `reduce(xs, fn, init)` takes `(acc, x)`.
All four also work as methods. Callbacks get only the element (no index), and a built-in must be
wrapped: `map(names, (s) => upper(s))`.

```tpr
struct User { str name; int age; }
int[] xs = [5, 2, 9];
sort(xs);
print(xs, sort(xs, (a, b) => b - a));
json us = [];
User u1 = { name: "Ada", age: 36 };
User u2 = { name: "Can", age: 20 };
push(us, u1);
push(us, u2);
sort(us, (a, b) => a.age - b.age);
print(us[0].name, map(us, (u) => u.name));
print(xs.filter((x) => x > 2).map((x) => x * 10));
print(reduce(xs, (sum, x) => sum + x, 0));
// output:
// [2, 5, 9] [9, 5, 2]
// Can ["Can", "Ada"]
// [90, 50]
// 16
```

## Concurrency

```tpr
async func job(int id): int { await sleep_async(1); return id * 10; }
var results = await gather(job(1), job(2));      // concurrent, one thread
print(results);

func square(n) { return n * n; }
int t = thread_create(square, 12);               // OS thread; argument and result are copied
print(thread_join(t));
// output:
// [10, 20]
// 144
```

Shared mutable globals need `mutex_create/lock/unlock` or `atomic_add`; the compiler warns otherwise (`DATA RACE`,
an error with `--strict`).

## Files, HTTP, database, tests

`read_file(path)`, `write_file(path, text)`, `append_file`, `file_exists`, `file_glob(pattern)`,
`delete_file(path)`, `move_file(from, to)` (also renames, also directories), `copy_file(from, to)`,
`make_dirs(path)`, `list_dir(path)` (sorted names; `null` if unreadable), `is_dir`, `is_file`,
`file_size`, `file_mtime` (`-1` if missing), `delete_dir` (empty only), `delete_tree` (recursive),
`current_dir()`, `temp_dir()`. They return `false` on failure and never throw. Also
`args()`, `env(name)`, `input(prompt)`, `exit(code)`, `sys_run(command)`.

A JSON API backed by SQLite (compiles as is; serves CRUD, validation and `/docs`):

```tpr
import "wings";
import "orm";
database("app.db");
json Note = model("notes", { "id": "pk", "title": "str!", "done": "bool" });
resource("/notes", Note);
func hello(req) { return ok({ "hello": req.query("name", "world") }); }
get("/hello", hello);
serve(8080);
```

Always pass SQL values as parameters: `db_query(db, "SELECT * FROM t WHERE id = ?", [id])`.

Tests need `test_summary()` at the end, otherwise a failure does not change the exit code:

```tpr
import "test";
func adds() { assert_eq_int(1 + 1, 2); assert(contains("abc", "b"), "has b"); }
test("adds", adds);
test_summary();
```

Import your own file `utils.tpr` with `import "utils";`, or `import "utils" as u;` and call
`u.helper()`.

## Things you may expect that do NOT exist

| You want | Write instead |
|---|---|
| `sorted`, `find`, `some`, `every`, `zip`, comprehensions | `sort`, `filter`, `reduce` or a loop |
| `class`, `interface`, `trait`, inheritance | `struct` + methods + free functions |
| Named or variadic parameters; overloading | Default parameters (`int b = 5`) or separate function names |
| `a[1:3]`, `slice`, `x in xs` as a test, `...spread` | Loop with `push`, `contains(xs, x)` |
| `??`, `?.`, `int?` | `json_get(o, "k", fallback)`, `contains(o, "k")` |
| `Map<K, V>`, `Set` | `json` with string keys |
| `switch`, `do ... while`, `for (;;)`, labelled `break` | `match`, `while (true) { ... break; }` |
| Generic enums, `A(x) \| B(x)` in one `match` arm | A `json` payload; one arm per member |
| `private`, `defer`, macros, `yield` | Not available |
| `format("%.2f", x)`, `toFixed` | Not available; `round(x * 100.0) / 100.0` rounds |

## Reserved words that surprise

Turkish keywords are reserved too, so these cannot be variable, function or unquoted field names:
`dur`, `don`, `devam`, `dene`, `yakala`, `firlat`, `sonunda`, `tip`, `sayim`, `metin`, `dizi`,
`ondalik`, `tamsayi`, `mantiksal`, `icin`, `iken`, `tekrar`, `eger`, `yoksa`, `degilse`, `icinde`,
`fonksiyon`, `fonk`, `islev`, `degisken`, `tasi`, `esle`, `bekle`, `dogru`, `yanlis`. Also `type`,
`move`, `array`, `json`, `str`, `match`, `in`.
