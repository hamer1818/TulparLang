use std::thread;
fn say(a: i64, b: i64) -> i64 { (a..b).filter(|&i| { if i < 2 { return false; } let mut d = 2; while d * d <= i { if i % d == 0 { return false; } d += 1; } true }).count() as i64 }
fn main() {
    let n: i64 = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(2000000);
    let t: Vec<_> = (0..16).map(|k| thread::spawn(move || say(n / 16 * k, n / 16 * (k + 1)))).collect();
    println!("{}", t.into_iter().map(|h| h.join().unwrap()).sum::<i64>());
}
