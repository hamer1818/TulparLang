package main

import ("fmt"; "os"; "strconv")

func Map(a []int, f func(int) int) []int { r := make([]int, len(a)); for i, x := range a { r[i] = f(x) }; return r }
func Filter(a []int, f func(int) bool) []int { var r []int; for _, x := range a { if f(x) { r = append(r, x) } }; return r }
func Reduce(a []int, f func(int, int) int, t int) int { for _, x := range a { t = f(t, x) }; return t }
func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 20 }
	xs := make([]int, 1000000); for i := range xs { xs[i] = i }
	s := 0
	for k := 0; k < n; k++ {
		carp := k + 3
		s = (s + Reduce(Filter(Map(xs, func(x int) int { return x*carp + 1 }), func(x int) bool { return x%3 != 0 }), func(t, x int) int { return t + x%1000 }, 0)) % 1000000007
	}
	fmt.Println(s)
}
