package main

import ("fmt"; "os"; "strconv")

func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 500000 }
	var l []map[string]any
	for i := 0; i < n; i++ {
		o := map[string]any{}
		o["id"] = i; o["ad"] = "urun"; o["fiyat"] = i % 1000; o["adet"] = i % 7
		l = append(l, o)
	}
	t := 0
	for _, o := range l { t += o["fiyat"].(int)*o["adet"].(int) + o["id"].(int)%3 }
	fmt.Println(len(l), t)
}
