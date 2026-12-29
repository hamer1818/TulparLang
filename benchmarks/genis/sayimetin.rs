fn main() {
    let n: i64 = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(1000000);
    let (mut s, mut f) = (0i64, 0f64);
    for i in 0..n {
        let a = (i * 7919).to_string();
        s += a.parse::<i64>().unwrap() % 1000 + a.len() as i64;
        let b = (i as f64 / 8.0).to_string();
        f += b.parse::<f64>().unwrap(); s += b.len() as i64;
    }
    println!("{} {}", s, f as i64);
}
