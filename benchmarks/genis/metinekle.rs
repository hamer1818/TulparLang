use std::fmt::Write;
fn main() {
    let n: i64 = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(1000000);
    let mut c = String::from("id,ad,fiyat\n");
    for i in 0..n { writeln!(c, "{},urun{},{}", i, i % 100, i * 3).unwrap(); }
    let s = c.as_bytes().iter().step_by(97).fold(0i64, |s, &b| (s * 31 + b as i64) % 1000000007);
    println!("{} {}", c.len(), s);
}
