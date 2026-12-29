fn main() {
    let n: i64 = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(20000000);
    let (mut x, mut h, mut b) = (88172645463325252u64, 1469598103934665603u64, 0i64);
    for _ in 0..n {
        x ^= x << 13; x ^= x >> 7; x ^= x << 17;
        h = (h ^ (x & 255)).wrapping_mul(1099511628211);
        b += x.count_ones() as i64;
    }
    println!("{} {}", h as i64, b);
}
