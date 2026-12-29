package main

import ("fmt"; "os"; "strconv")

// container/heap arayuz cagrisi yuzunden yavas; elle yazilan yigin Go'nun hizli yolu.
type Yigin []int
func (p *Yigin) ekle(v int) {
	*p = append(*p, v); h := *p; i := len(h) - 1
	for i > 0 { u := (i - 1) / 2; if h[u] <= h[i] { return }; h[u], h[i] = h[i], h[u]; i = u }
}
func (p *Yigin) cikar() int {
	h := *p; enk := h[0]; n := len(h) - 1; son := h[n]; h = h[:n]; *p = h
	if n == 0 { return enk }
	h[0] = son; i := 0
	for { k := 2*i + 1; if k >= n { break }; if k+1 < n && h[k+1] < h[k] { k++ }; if h[i] <= h[k] { break }; h[k], h[i] = h[i], h[k]; i = k }
	return enk
}
func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 1000000 }
	var h Yigin
	x, s := 11, 0
	for i := 0; i < n; i++ { x = (x*1103515245 + 12345) % 2147483648; h.ekle((x >> 8) % 1000000); if i%3 == 2 { s = (s*31 + h.cikar()) % 1000000007 } }
	for len(h) > 0 { s = (s*31 + h.cikar()) % 1000000007 }
	fmt.Println(s)
}
