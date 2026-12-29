package main

import ("cmp"; "fmt"; "os"; "slices"; "strconv")

type Kisi struct { ad string; yas int; maas float64 }
func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 200000 }
	var v []Kisi
	x := 5
	for i := 0; i < n; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		v = append(v, Kisi{"kisi" + strconv.Itoa((x>>8)%1000000), 18 + (x>>5)%50, float64(x % 10000)})
	}
	slices.SortStableFunc(v, func(a, b Kisi) int { return cmp.Compare(a.ad, b.ad) })
	var genc []Kisi
	for _, k := range v { if k.yas < 30 { genc = append(genc, k) } }
	t := 0.0
	for _, k := range genc { t += k.maas }
	fmt.Println(len(genc), strconv.FormatFloat(t, 'f', -1, 64), v[0].ad, v[n-1].ad)
}
