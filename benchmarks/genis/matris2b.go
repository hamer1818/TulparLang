package main

import ("fmt"; "os"; "strconv")

func olustur(n int, k float64) [][]float64 { m := make([][]float64, n); for i := range m { m[i] = make([]float64, n); for j := range m[i] { m[i][j] = float64(i*j%10) * k } }; return m }
func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 300 }
	a, b := olustur(n, 0.5), olustur(n, 0.25)
	c := make([][]float64, n)
	for i := range c { c[i] = make([]float64, n); for j := range c[i] { t := 0.0; for k := 0; k < n; k++ { t += a[i][k] * b[k][j] }; c[i][j] = t } }
	iz := 0.0
	for i := range c { iz += c[i][i] }
	fmt.Println(strconv.FormatFloat(iz, 'f', -1, 64))
}
