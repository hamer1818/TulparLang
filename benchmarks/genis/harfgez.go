package main

import ("fmt"; "os"; "strconv"; "strings")

func tara(t string) int {
	kelime, unlu, rakam, satir := 0, 0, 0, 0
	ic := false
	for i := 0; i < len(t); i++ {
		c := t[i]
		if c == ' ' || c == '\n' || c == ',' {
			ic = false
			if c == '\n' { satir++ }
		} else {
			if !ic { kelime++; ic = true }
			if c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u' { unlu++ } else if c >= '0' && c <= '9' { rakam++ }
		}
	}
	return kelime*7 + unlu*5 + rakam*3 + satir
}
func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 200 }
	var b strings.Builder
	for i := 0; i < 20000; i++ { b.WriteString("merhaba dunya, satir "); b.WriteString(strconv.Itoa(i)); b.WriteString(" burada\n") }
	t := b.String(); s := 0
	for k := 0; k < n; k++ { s = (s*31 + tara(t) + k) % 1000000007 }
	fmt.Println(len(t), s)
}
