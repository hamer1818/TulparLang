package main

import ("fmt"; "os"; "strconv")

func say(a, b int) int {
	c := 0
	for i := a; i < b; i++ { if i < 2 { continue }; asal := true; for d := 2; d*d <= i; d++ { if i%d == 0 { asal = false; break } }; if asal { c++ } }
	return c
}
func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 2000000 }
	ch := make(chan int, 16)
	for k := 0; k < 16; k++ { go func() { ch <- say(n/16*k, n/16*(k+1)) }() }
	s := 0
	for k := 0; k < 16; k++ { s += <-ch }
	fmt.Println(s)
}
