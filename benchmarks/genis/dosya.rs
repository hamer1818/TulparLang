use std::{fs, io::Write};
fn main() {
    let n: i64 = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(500000);
    let yol = format!("{}/genis_dosya_rs.txt", std::env::var("BENCH_TMP").unwrap());
    let mut w = std::io::BufWriter::new(fs::File::create(&yol).unwrap());
    for i in 0..n { write!(w, "{}2026-01-{} GET /urun/{} {}", if i > 0 { "\n" } else { "" }, 10 + i % 20, i % 500, i % 900).unwrap(); }
    drop(w);
    let (mut c, mut sure, mut hatali) = (0i64, 0i64, 0i64);
    for satir in fs::read_to_string(&yol).unwrap().lines() {
        let mut p = satir.split(' ').skip(2);
        let (u, s) = (p.next().unwrap(), p.next().unwrap());
        c += 1; sure += s.parse::<i64>().unwrap();
        if u.starts_with("/urun/4") { hatali += 1; }
    }
    fs::remove_file(&yol).unwrap();
    println!("{} {} {}", c, sure, hatali);
}
