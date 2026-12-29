fn main() {
    let n: usize = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(400000);
    let ornek = [" ali veli, 34, ankara ", "ayse yilmaz, 27, izmir", " mehmet can, 41, bursa  ", "zeynep kaya, 19, antalya"];
    let mut toplam = 0i64;
    for i in 0..n {
        let p: Vec<&str> = ornek[i % 4].trim().split(", ").collect();
        let ad = p[0].replace(' ', "_").to_ascii_uppercase();
        let cikti = [ad.as_str(), p[2], p[1]].join(";");
        if cikti.starts_with('A') { toplam += 3; }
        if cikti.contains("KAYA") { toplam += 5; }
        toplam += cikti.len() as i64 + p[1].parse::<i64>().unwrap();
    }
    println!("{}", toplam);
}
