use std::collections::HashMap;
fn main() {
    let n: i64 = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(5000000);
    let w: Vec<String> = (0..1000).map(|i| format!("kelime{}", i * 13)).collect();
    let mut m: HashMap<&str, i64> = HashMap::new();
    let mut x = 42i64;
    for _ in 0..n { x = (x * 1103515245 + 12345) % 2147483648; *m.entry(&w[((x >> 8) % 1000) as usize]).or_insert(0) += 1; }
    let mut s = 0i64;
    for k in &w { s = (s * 31 + m[k.as_str()]) % 1000000007; }
    println!("{} {}", m.len(), s);
}
