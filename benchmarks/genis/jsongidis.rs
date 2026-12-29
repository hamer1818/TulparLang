use serde_json::Value;
fn main() {
    let n: i64 = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(100000);
    let govde = "{\"id\":7,\"ad\":\"Ada Lovelace\",\"aktif\":true,\"bakiye\":1250.75,\"etiketler\":[\"admin\",\"editor\",\"kurucu\"],\"adres\":{\"sehir\":\"Ankara\",\"posta\":\"06100\",\"kat\":4},\"notlar\":[1,2,3,4,5,6,7,8]}";
    let mut toplam = 0i64;
    for i in 0..n {
        let mut o: Value = serde_json::from_str(govde).unwrap();
        o["id"] = i.into();
        toplam += o.to_string().len() as i64 + o["etiketler"].as_array().unwrap().len() as i64 + o["adres"]["kat"].as_i64().unwrap();
    }
    println!("{}", toplam);
}
