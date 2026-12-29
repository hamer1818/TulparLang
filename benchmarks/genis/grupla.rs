use std::collections::HashMap;
fn main() {
    let n: i64 = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(1000000);
    let mut m: HashMap<String, Vec<i64>> = HashMap::new();
    let mut x = 7i64;
    for i in 0..n { x = (x * 1103515245 + 12345) % 2147483648; m.entry(format!("g{}", (x >> 8) % 5000)).or_default().push(i); }
    let enb = m.values().map(|g| g.len()).max().unwrap_or(0);
    let s: i64 = m.values().flatten().map(|v| v % 1000).sum();
    println!("{} {} {}", m.len(), enb, s);
}
