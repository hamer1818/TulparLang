fn bfs(g: &[Vec<u32>], bas: usize) -> i64 {
    let mut d = vec![-1i32; g.len()];
    let mut q = vec![bas as u32];
    d[bas] = 0;
    let (mut i, mut s) = (0, 0i64);
    while i < q.len() {
        let u = q[i] as usize; i += 1;
        let du = d[u]; s += du as i64;
        for &v in &g[u] { let e = &mut d[v as usize]; if *e < 0 { *e = du + 1; q.push(v); } }
    }
    s
}
fn main() {
    let n: i64 = std::env::var("BENCH_N").ok().and_then(|v| v.parse().ok()).unwrap_or(300000);
    let mut g: Vec<Vec<u32>> = vec![Vec::new(); n as usize];
    let mut x = 3i64;
    let mut r = || { x = (x * 1103515245 + 12345) % 2147483648; ((x >> 4) % n) as u32 };
    for _ in 0..n * 4 { let a = r(); let b = r(); g[a as usize].push(b); g[b as usize].push(a); }
    println!("{}", (0..5).map(|k| bfs(&g, k * 17)).sum::<i64>());
}
