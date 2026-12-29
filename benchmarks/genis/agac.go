package main

import ("fmt"; "os"; "strconv")

type N struct { l, r *N }
func kur(d int) *N { if d == 0 { return &N{} }; return &N{kur(d - 1), kur(d - 1)} }
func (t *N) say() int { if t.l == nil { return 1 }; return 1 + t.l.say() + t.r.say() }
func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 16 }
	uzun := kur(n); s := 0
	for d := 4; d <= n; d += 4 { for i := 0; i < 1<<(n-d+4); i++ { s += kur(d).say() } }
	fmt.Println(s, uzun.say())
}
