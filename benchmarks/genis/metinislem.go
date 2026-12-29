package main

import ("fmt"; "os"; "strconv"; "strings")

func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 400000 }
	ornek := []string{" ali veli, 34, ankara ", "ayse yilmaz, 27, izmir", " mehmet can, 41, bursa  ", "zeynep kaya, 19, antalya"}
	toplam := 0
	for i := 0; i < n; i++ {
		p := strings.Split(strings.TrimSpace(ornek[i%4]), ", ")
		ad := strings.ToUpper(strings.ReplaceAll(p[0], " ", "_"))
		c := strings.Join([]string{ad, p[2], p[1]}, ";")
		if strings.HasPrefix(c, "A") { toplam += 3 }
		if strings.Contains(c, "KAYA") { toplam += 5 }
		y, _ := strconv.Atoi(p[1])
		toplam += len(c) + y
	}
	fmt.Println(toplam)
}
