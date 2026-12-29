package main

import ("cmp"; "fmt"; "os"; "slices"; "strconv")

func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 300000 }
	var a, c []int; var b []string
	x := 17
	for i := 0; i < n; i++ { x = (x*1103515245 + 12345) % 2147483648; a = append(a, x>>4); c = append(c, x>>6); b = append(b, "k"+strconv.Itoa(x>>8)) }
	slices.Sort(a); slices.Sort(b); slices.SortStableFunc(c, func(p, q int) int { return cmp.Compare(q, p) })
	fmt.Println(a[0], a[n/2], b[0], b[n/2], c[0], c[n/2])
}
