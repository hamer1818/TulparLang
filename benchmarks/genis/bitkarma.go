package main

import ("fmt"; "math/bits"; "os"; "strconv")

func main() {
	n, _ := strconv.Atoi(os.Getenv("BENCH_N")); if n <= 0 { n = 20000000 }
	x, h, b := uint64(88172645463325252), uint64(1469598103934665603), 0
	for i := 0; i < n; i++ { x ^= x << 13; x ^= x >> 7; x ^= x << 17; h = (h ^ (x & 255)) * 1099511628211; b += bits.OnesCount64(x) }
	fmt.Println(int64(h), b)
}
