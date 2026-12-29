package main

import ("fmt"; "os"; "strconv")

func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 1000000 }
	m := map[string][]int{}
	x := 7
	for i := 0; i < n; i++ { x = (x*1103515245 + 12345) % 2147483648; k := "g" + strconv.Itoa((x>>8)%5000); m[k] = append(m[k], i) }
	s, enb := 0, 0
	for _, g := range m { if len(g) > enb { enb = len(g) }; for _, v := range g { s += v % 1000 } }
	fmt.Println(len(m), enb, s)
}
