package main

import ("fmt"; "os"; "strconv")

func bfs(g [][]int32, bas int32) int {
	d := make([]int32, len(g)); for i := range d { d[i] = -1 }
	q := []int32{bas}; d[bas] = 0; s := 0
	for i := 0; i < len(q); i++ { u := q[i]; s += int(d[u]); for _, v := range g[u] { if d[v] < 0 { d[v] = d[u] + 1; q = append(q, v) } } }
	return s
}
func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 300000 }
	g := make([][]int32, n); x := 3
	for i := 0; i < n*4; i++ {
		x = (x*1103515245 + 12345) % 2147483648; a := (x >> 4) % n
		x = (x*1103515245 + 12345) % 2147483648; b := (x >> 4) % n
		g[a] = append(g[a], int32(b)); g[b] = append(g[b], int32(a))
	}
	t := 0
	for k := 0; k < 5; k++ { t += bfs(g, int32(k*17)) }
	fmt.Println(t)
}
