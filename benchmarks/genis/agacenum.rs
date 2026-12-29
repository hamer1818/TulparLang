enum Agac { Yaprak, Dal(Box<(Agac, Agac)>) }
fn kur(d: i32) -> Agac { if d == 0 { Agac::Yaprak } else { Agac::Dal(Box::new((kur(d - 1), kur(d - 1)))) } }
fn say(t: &Agac) -> i64 { match t { Agac::Yaprak => 1, Agac::Dal(p) => 1 + say(&p.0) + say(&p.1) } }
fn main() {
    let n: i32 = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(16);
    let uzun = kur(n);
    let mut s = 0i64;
    for d in (4..=n).step_by(4) { for _ in 0..1i64 << (n - d + 4) { s += say(&kur(d)); } }
    println!("{} {}", s, say(&uzun));
}
