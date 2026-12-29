fn uzaklik(a: &[u8], b: &[u8]) -> i64 {
    let mut once: Vec<i64> = (0..=b.len() as i64).collect();
    let mut simdi = vec![0i64; b.len() + 1];
    for (i, ca) in a.iter().enumerate() {
        simdi[0] = i as i64 + 1;
        for (j, cb) in b.iter().enumerate() { simdi[j + 1] = (once[j + 1] + 1).min(simdi[j] + 1).min(once[j] + (ca != cb) as i64); }
        std::mem::swap(&mut once, &mut simdi);
    }
    once[b.len()]
}
fn main() {
    let n: usize = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(1000);
    let mut x = 23i64;
    let mut r = || { x = (x * 1103515245 + 12345) % 2147483648; x >> 8 };
    let ks: Vec<String> = (0..n).map(|_| { let boy = 5 + r() % 8; (0..boy).map(|_| (97 + (r() % 6) as u8) as char).collect() }).collect();
    let (mut s, mut yakin) = (0i64, 0i64);
    for i in 0..n { for j in i + 1..n { let u = uzaklik(ks[i].as_bytes(), ks[j].as_bytes()); s += u; if u <= 3 { yakin += 1; } } }
    println!("{} {}", s, yakin);
}
