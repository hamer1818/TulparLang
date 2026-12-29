fn a(i: usize, j: usize) -> f64 { 1.0 / (((i + j) * (i + j + 1) / 2 + i + 1) as f64) }
fn av(x: &[f64], y: &mut [f64]) { for (i, o) in y.iter_mut().enumerate() { *o = x.iter().enumerate().map(|(j, v)| a(i, j) * v).sum(); } }
fn atv(x: &[f64], y: &mut [f64]) { for (i, o) in y.iter_mut().enumerate() { *o = x.iter().enumerate().map(|(j, v)| a(j, i) * v).sum(); } }
fn main() {
    let n: usize = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(700);
    let (mut u, mut v, mut w) = (vec![1.0; n], vec![0.0; n], vec![0.0; n]);
    for _ in 0..10 { av(&u, &mut w); atv(&w, &mut v); av(&v, &mut w); atv(&w, &mut u); }
    let (mut p, mut q) = (0.0, 0.0);
    for i in 0..n { p += u[i] * v[i]; q += v[i] * v[i]; }
    println!("{}", ((p / q as f64).sqrt() * 1000000000.0) as i64);
}
