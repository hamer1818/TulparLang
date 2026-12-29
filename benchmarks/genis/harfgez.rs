use std::fmt::Write;
fn tara(t: &str) -> i64 {
    let (mut kelime, mut unlu, mut rakam, mut satir) = (0i64, 0i64, 0i64, 0i64);
    let mut ic = false;
    for c in t.bytes() {
        match c {
            b' ' | b'\n' | b',' => { ic = false; if c == b'\n' { satir += 1; } }
            _ => {
                if !ic { kelime += 1; ic = true; }
                match c { b'a' | b'e' | b'i' | b'o' | b'u' => unlu += 1, b'0'..=b'9' => rakam += 1, _ => {} }
            }
        }
    }
    kelime * 7 + unlu * 5 + rakam * 3 + satir
}
fn main() {
    let n: i64 = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(200);
    let mut t = String::new();
    for i in 0..20000 { write!(t, "merhaba dunya, satir {} burada\n", i).unwrap(); }
    let mut s = 0i64;
    for k in 0..n { s = (s * 31 + tara(&t) + k) % 1000000007; }
    println!("{} {}", t.len(), s);
}
