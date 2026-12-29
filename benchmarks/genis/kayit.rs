struct Kisi { ad: String, yas: i64, maas: f64 }
fn main() {
    let n: usize = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(200000);
    let mut v: Vec<Kisi> = Vec::new();
    let mut x = 5i64;
    for _ in 0..n {
        x = (x * 1103515245 + 12345) % 2147483648;
        v.push(Kisi { ad: format!("kisi{}", (x >> 8) % 1000000), yas: 18 + (x >> 5) % 50, maas: (x % 10000) as f64 });
    }
    v.sort_by(|a, b| a.ad.cmp(&b.ad));
    let genc: Vec<&Kisi> = v.iter().filter(|k| k.yas < 30).collect();
    let toplam: f64 = genc.iter().map(|k| k.maas).sum();
    println!("{} {} {} {}", genc.len(), toplam, v[0].ad, v[n - 1].ad);
}
