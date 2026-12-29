package main

import ("fmt"; "os"; "strconv")

func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 1000000 }
	m := map[int]int{}
	x, cift, s := 99, 0, 0
	for i := 0; i < n; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		v := (x >> 8) % 500000
		if j, ok := m[500000-v]; ok { cift++; s += j % 100 }
		m[v] = i
	}
	fmt.Println(len(m), cift, s)
}
