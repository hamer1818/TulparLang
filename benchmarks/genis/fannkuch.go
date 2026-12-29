package main

import ("fmt"; "os"; "strconv")

func fannkuch(n int) int {
	p, q, say := make([]int32, n), make([]int32, n), make([]int, n)
	for i := range p { p[i] = int32(i) }
	enb, top, sira, r := 0, 0, 0, n
	for {
		for r > 1 { say[r-1] = r; r-- }
		copy(q, p)
		c := 0
		for q[0] != 0 { for a, b := 0, int(q[0]); a < b; a, b = a+1, b-1 { q[a], q[b] = q[b], q[a] }; c++ }
		if c > enb { enb = c }
		if sira%2 == 0 { top += c } else { top -= c }
		for {
			if r == n { return top*1000 + enb }
			ilk := p[0]; copy(p[:r], p[1:r+1]); p[r] = ilk
			say[r]--
			if say[r] > 0 { break }
			r++
		}
		sira++
	}
}
func main() { n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 10 }; fmt.Println(fannkuch(n)) }
