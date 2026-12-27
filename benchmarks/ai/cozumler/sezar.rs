use std::io;
fn main() {
    let mut a = String::new();
    io::stdin().read_line(&mut a).unwrap();
    let mut s = String::new();
    io::stdin().read_line(&mut s).unwrap();
    let p: Vec<&str> = a.split_whitespace().collect();
    let mut k: i64 = p[1].parse().unwrap();
    if p[0] == "dec" { k = -k; }
    let k = k.rem_euclid(26) as u8;
    let out: String = s.trim_end_matches('\n').chars().map(|c| match c {
        'a'..='z' => ((c as u8 - b'a' + k) % 26 + b'a') as char,
        'A'..='Z' => ((c as u8 - b'A' + k) % 26 + b'A') as char,
        _ => c,
    }).collect();
    println!("{}", out);
}
