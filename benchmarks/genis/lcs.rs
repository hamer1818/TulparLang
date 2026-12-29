fn uret(n: usize, mut x: i64) -> Vec<u8> { (0..n).map(|_| { x = (x * 1103515245 + 12345) % 2147483648; (97 + (x >> 8) % 4) as u8 }).collect() }
fn main() {
    let n: usize = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(5000);
    let (a, b) = (uret(n, 1), uret(n, 2));
    let mut d = vec![vec![0i32; n + 1]; n + 1];
    for i in 1..=n {
        let (ust, alt) = d.split_at_mut(i);
        let (o, s) = (&ust[i - 1], &mut alt[0]);
        for j in 1..=n { s[j] = if a[i - 1] == b[j - 1] { o[j - 1] + 1 } else { o[j].max(s[j - 1]) }; }
    }
    println!("{}", d[n][n]);
}
