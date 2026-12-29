package main

import ("bufio"; "fmt"; "os"; "strconv"; "strings")

func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 500000 }
	yol := os.Getenv("BENCH_TMP") + "/genis_dosya_go.txt"
	f, _ := os.Create(yol); w := bufio.NewWriter(f)
	for i := 0; i < n; i++ {
		if i > 0 { w.WriteByte('\n') }
		w.WriteString("2026-01-"); w.WriteString(strconv.Itoa(10 + i%20)); w.WriteString(" GET /urun/"); w.WriteString(strconv.Itoa(i % 500)); w.WriteByte(' '); w.WriteString(strconv.Itoa(i % 900))
	}
	w.Flush(); f.Close()
	f, _ = os.Open(yol); sc := bufio.NewScanner(f)
	c, sure, hatali := 0, 0, 0
	for sc.Scan() {
		p := strings.Split(sc.Text(), " ")
		v, _ := strconv.Atoi(p[3]); c++; sure += v
		if strings.HasPrefix(p[2], "/urun/4") { hatali++ }
	}
	f.Close(); os.Remove(yol)
	fmt.Println(c, sure, hatali)
}
