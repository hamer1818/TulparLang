use serde_json::Value;
fn main() {
    let n: i64 = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(100);
    let satirlar: Vec<String> = (0..20000).map(|i| format!("{{\"id\":{},\"ad\":\"kisi{}\",\"yas\":{},\"puan\":{},\"sehir\":\"{}\"}}", i, i % 97, i % 80, (i * 37) % 1000, if i % 3 == 0 { "ankara" } else { "izmir" })).collect();
    let v: Value = serde_json::from_str(&format!("[{}]", satirlar.join(","))).unwrap();
    let liste = v.as_array().unwrap();
    let (mut toplam, mut ankara) = (0i64, 0i64);
    for _ in 0..n {
        for r in liste {
            if r["sehir"] == "ankara" { ankara += 1; }
            if r["yas"].as_i64().unwrap() > 18 { toplam += r["puan"].as_i64().unwrap() + r["id"].as_i64().unwrap() % 10; }
        }
    }
    println!("{} {} {}", liste.len(), toplam, ankara);
}
