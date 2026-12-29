package main

import ("fmt"; "os"; "strconv")

func uret(n, x int) string { s := make([]byte, n); for i := range s { x = (x*1103515245 + 12345) % 2147483648; s[i] = byte(97 + (x>>8)%4) }; return string(s) }
func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 5000 }
	a, b := uret(n, 1), uret(n, 2)
	d := make([][]int32, n+1); for i := range d { d[i] = make([]int32, n+1) }
	for i := 1; i <= n; i++ { for j := 1; j <= n; j++ {
		if a[i-1] == b[j-1] { d[i][j] = d[i-1][j-1] + 1 } else if d[i-1][j] >= d[i][j-1] { d[i][j] = d[i-1][j] } else { d[i][j] = d[i][j-1] }
	} }
	fmt.Println(d[n][n])
}
