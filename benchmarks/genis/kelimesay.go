package main

import ("fmt"; "os"; "strconv")

func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 5000000 }
	w := make([]string, 1000)
	for i := range w { w[i] = "kelime" + strconv.Itoa(i*13) }
	m := map[string]int{}
	x := 42
	for i := 0; i < n; i++ { x = (x*1103515245 + 12345) % 2147483648; m[w[(x>>8)%1000]]++ }
	s := 0
	for _, k := range w { s = (s*31 + m[k]) % 1000000007 }
	fmt.Println(len(m), s)
}
