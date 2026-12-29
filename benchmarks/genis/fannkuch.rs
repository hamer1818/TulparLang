fn fannkuch(n: usize) -> i64 {
    let mut p: Vec<i32> = (0..n as i32).collect();
    let (mut q, mut say) = (vec![0i32; n], vec![0usize; n]);
    let (mut enb, mut top, mut sira, mut r) = (0i64, 0i64, 0i64, n);
    loop {
        while r > 1 { say[r - 1] = r; r -= 1; }
        q.copy_from_slice(&p);
        let mut c = 0;
        while q[0] != 0 { let k = q[0] as usize; q[..=k].reverse(); c += 1; }
        enb = enb.max(c);
        if sira % 2 == 0 { top += c } else { top -= c }
        loop {
            if r == n { return top * 1000 + enb; }
            p[..=r].rotate_left(1);
            say[r] -= 1;
            if say[r] > 0 { break; }
            r += 1;
        }
        sira += 1;
    }
}
fn main() { let n = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(10); println!("{}", fannkuch(n)); }
