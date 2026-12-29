use std::{cmp::Reverse, collections::BinaryHeap};
fn main() {
    let n: i64 = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(1000000);
    let mut h = BinaryHeap::new();
    let (mut x, mut s) = (11i64, 0i64);
    for i in 0..n {
        x = (x * 1103515245 + 12345) % 2147483648;
        h.push(Reverse((x >> 8) % 1000000));
        if i % 3 == 2 { s = (s * 31 + h.pop().unwrap().0) % 1000000007; }
    }
    while let Some(Reverse(v)) = h.pop() { s = (s * 31 + v) % 1000000007; }
    println!("{}", s);
}
