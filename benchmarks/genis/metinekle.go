package main

import ("fmt"; "os"; "strconv"; "strings")

func satir(i int) string { return strconv.Itoa(i) + ",urun" + strconv.Itoa(i%100) + "," + strconv.Itoa(i*3) + "\n" }
func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 1000000 }
	var b strings.Builder
	b.WriteString("id,ad,fiyat\n")
	for i := 0; i < n; i++ { b.WriteString(satir(i)) }
	c := b.String(); s := 0
	for i := 0; i < len(c); i += 97 { s = (s*31 + int(c[i])) % 1000000007 }
	fmt.Println(len(c), s)
}
