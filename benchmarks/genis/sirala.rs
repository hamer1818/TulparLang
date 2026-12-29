fn main() {
    let n: usize = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(300000);
    let (mut a, mut b, mut c) = (Vec::new(), Vec::new(), Vec::new());
    let mut x = 17i64;
    for _ in 0..n { x = (x * 1103515245 + 12345) % 2147483648; a.push(x >> 4); c.push(x >> 6); b.push(format!("k{}", x >> 8)); }
    a.sort(); b.sort(); c.sort_by(|p, q| q.cmp(p));
    println!("{} {} {} {} {} {}", a[0], a[n / 2], b[0], b[n / 2], c[0], c[n / 2]);
}
