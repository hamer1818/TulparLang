// Deyimsel Rust: tembel yineleyici zinciri, ara dizi yok.
fn main() {
    let n: i64 = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(20);
    let xs: Vec<i64> = (0..1000000).collect();
    let mut s = 0i64;
    for k in 0..n {
        let carp = k + 3;
        s = (s + xs.iter().map(|x| x * carp + 1).filter(|x| x % 3 != 0).fold(0, |t, x| t + x % 1000)) % 1000000007;
    }
    println!("{}", s);
}
