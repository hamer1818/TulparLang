package main

import ("fmt"; "os"; "strconv")

func uzaklik(a, b string) int {
	once, simdi := make([]int, len(b)+1), make([]int, len(b)+1)
	for j := range once { once[j] = j }
	for i := 1; i <= len(a); i++ {
		simdi[0] = i
		for j := 1; j <= len(b); j++ { c := 1; if a[i-1] == b[j-1] { c = 0 }; simdi[j] = min(once[j]+1, simdi[j-1]+1, once[j-1]+c) }
		once, simdi = simdi, once
	}
	return once[len(b)]
}
func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 1000 }
	x := 23
	r := func() int { x = (x*1103515245 + 12345) % 2147483648; return x >> 8 }
	ks := make([]string, n)
	for i := range ks { b := make([]byte, 5+r()%8); for j := range b { b[j] = byte(97 + r()%6) }; ks[i] = string(b) }
	s, y := 0, 0
	for i := 0; i < n; i++ { for j := i + 1; j < n; j++ { u := uzaklik(ks[i], ks[j]); s += u; if u <= 3 { y++ } } }
	fmt.Println(s, y)
}
