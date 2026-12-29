struct N { c: Option<(Box<N>, Box<N>)> }
fn kur(d: i32) -> Box<N> { Box::new(N { c: if d == 0 { None } else { Some((kur(d - 1), kur(d - 1))) } }) }
fn say(t: &N) -> i64 { match &t.c { None => 1, Some((l, r)) => 1 + say(l) + say(r) } }
fn main() {
    let n: i32 = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(16);
    let uzun = kur(n);
    let mut s = 0i64;
    for d in (4..=n).step_by(4) { for _ in 0..1i64 << (n - d + 4) { s += say(&kur(d)); } }
    println!("{} {}", s, say(&uzun));
}
