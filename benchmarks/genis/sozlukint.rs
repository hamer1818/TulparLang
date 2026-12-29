use std::collections::HashMap;
fn main() {
    let n: i64 = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(1000000);
    let mut m: HashMap<i64, i64> = HashMap::new();
    let (mut x, mut cift, mut s) = (99i64, 0i64, 0i64);
    for i in 0..n {
        x = (x * 1103515245 + 12345) % 2147483648;
        let v = (x >> 8) % 500000;
        if let Some(j) = m.get(&(500000 - v)) { cift += 1; s += j % 100; }
        m.insert(v, i);
    }
    println!("{} {} {}", m.len(), cift, s);
}
