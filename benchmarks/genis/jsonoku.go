package main

import ("encoding/json"; "fmt"; "os"; "strconv"; "strings")

func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 100 }
	satirlar := make([]string, 0, 20000)
	for i := 0; i < 20000; i++ {
		s := "izmir"; if i%3 == 0 { s = "ankara" }
		satirlar = append(satirlar, fmt.Sprintf(`{"id":%d,"ad":"kisi%d","yas":%d,"puan":%d,"sehir":"%s"}`, i, i%97, i%80, (i*37)%1000, s))
	}
	var liste []map[string]any
	if err := json.Unmarshal([]byte("["+strings.Join(satirlar, ",")+"]"), &liste); err != nil { panic(err) }
	toplam, ankara := 0, 0
	for k := 0; k < n; k++ {
		for _, r := range liste {
			if r["sehir"].(string) == "ankara" { ankara++ }
			if r["yas"].(float64) > 18 { toplam += int(r["puan"].(float64)) + int(r["id"].(float64))%10 }
		}
	}
	fmt.Println(len(liste), toplam, ankara)
}
