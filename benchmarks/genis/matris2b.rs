fn olustur(n: usize, k: f64) -> Vec<Vec<f64>> { (0..n).map(|i| (0..n).map(|j| (i * j % 10) as f64 * k).collect()).collect() }
fn carp(a: &[Vec<f64>], b: &[Vec<f64>], n: usize) -> Vec<Vec<f64>> {
    (0..n).map(|i| { let r = &a[i]; (0..n).map(|j| { let mut t = 0.0; for k in 0..n { t += r[k] * b[k][j]; } t }).collect() }).collect()
}
fn main() {
    let n: usize = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(300);
    let c = carp(&olustur(n, 0.5), &olustur(n, 0.25), n);
    println!("{}", (0..n).map(|i| c[i][i]).sum::<f64>());
}
