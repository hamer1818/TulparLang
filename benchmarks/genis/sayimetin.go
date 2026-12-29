package main

import ("fmt"; "os"; "strconv")

func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 1000000 }
	s, f := 0, 0.0
	for i := 0; i < n; i++ {
		a := strconv.Itoa(i * 7919); v, _ := strconv.Atoi(a); s += v%1000 + len(a)
		b := strconv.FormatFloat(float64(i)/8.0, 'f', -1, 64); g, _ := strconv.ParseFloat(b, 64); f += g; s += len(b)
	}
	fmt.Println(s, int(f))
}
