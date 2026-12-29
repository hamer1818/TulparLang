package main

import ("fmt"; "math"; "os"; "strconv")

func a(i, j int) float64 { return 1.0 / float64((i+j)*(i+j+1)/2+i+1) }
func av(x, y []float64) { for i := range y { t := 0.0; for j := range x { t += a(i, j) * x[j] }; y[i] = t } }
func atv(x, y []float64) { for i := range y { t := 0.0; for j := range x { t += a(j, i) * x[j] }; y[i] = t } }
func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 700 }
	u, v, w := make([]float64, n), make([]float64, n), make([]float64, n)
	for i := range u { u[i] = 1 }
	for k := 0; k < 10; k++ { av(u, w); atv(w, v); av(v, w); atv(w, u) }
	p, q := 0.0, 0.0
	for i := range u { p += u[i] * v[i]; q += v[i] * v[i] }
	fmt.Println(int(math.Sqrt(p/q) * 1000000000.0))
}
