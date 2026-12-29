package main

import ("encoding/json"; "fmt"; "os"; "strconv")

func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 100000 }
	govde := []byte(`{"id":7,"ad":"Ada Lovelace","aktif":true,"bakiye":1250.75,"etiketler":["admin","editor","kurucu"],"adres":{"sehir":"Ankara","posta":"06100","kat":4},"notlar":[1,2,3,4,5,6,7,8]}`)
	toplam := 0
	for i := 0; i < n; i++ {
		var o map[string]any
		if err := json.Unmarshal(govde, &o); err != nil { panic(err) }
		o["id"] = i
		s, _ := json.Marshal(o)
		toplam += len(s) + len(o["etiketler"].([]any)) + int(o["adres"].(map[string]any)["kat"].(float64))
	}
	fmt.Println(toplam)
}
