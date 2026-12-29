package main

import (
	"fmt"
	"os"
	"strconv"
)

func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N"))
	if n <= 0 {
		n = 5000000
	}
	h := make([]int, 1024)
	g := make([]int, 1024)
	f := make([]float64, 64)
	x := 7
	for i := 0; i < n; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		k := (x >> 8) % 1024
		h[k]++
		g[h[k]%1024]++
		f[k%64] += float64(k) * 0.5
	}
	s := 0
	for i := range h {
		s = (s*31 + h[i]*7 + g[i]) % 1000003
	}
	t := 0.0
	for _, v := range f {
		t += v
	}
	fmt.Printf("%d\n%d\n", int(t), s)
}
