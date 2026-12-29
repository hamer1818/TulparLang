fn main() {
    let n: i64 = std::env::var("BENCH_N").ok().and_then(|s| s.parse().ok()).filter(|&n| n > 0).unwrap_or(5_000_000);
    let mut h = vec![0i64; 1024];
    let mut g = vec![0i64; 1024];
    let mut f = vec![0.0f64; 64];
    let mut x: i64 = 7;
    for _ in 0..n {
        x = (x * 1103515245 + 12345) % 2147483648;
        let k = ((x >> 8) % 1024) as usize;
        h[k] += 1;
        g[(h[k] % 1024) as usize] += 1;
        f[k % 64] += k as f64 * 0.5;
    }
    let s = h.iter().zip(&g).fold(0i64, |s, (a, b)| (s * 31 + a * 7 + b) % 1000003);
    println!("{}\n{}", f.iter().sum::<f64>() as i64, s);
}
