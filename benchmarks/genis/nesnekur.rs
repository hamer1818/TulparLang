// Dinamik nesnenin Rust karsiligi: serde_json::Map.
use serde_json::{Map, Value};
fn main() {
    let n: i64 = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(500000);
    let mut l: Vec<Value> = Vec::new();
    for i in 0..n {
        let mut o = Map::new();
        o.insert("id".into(), i.into()); o.insert("ad".into(), "urun".into());
        o.insert("fiyat".into(), (i % 1000).into()); o.insert("adet".into(), (i % 7).into());
        l.push(Value::Object(o));
    }
    let g = |o: &Value, k: &str| o[k].as_i64().unwrap();
    let t: i64 = l.iter().map(|o| g(o, "fiyat") * g(o, "adet") + g(o, "id") % 3).sum();
    println!("{} {}", l.len(), t);
}
