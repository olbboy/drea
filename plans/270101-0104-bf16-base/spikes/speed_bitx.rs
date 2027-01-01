#![allow(dead_code)]
// bitxtime base tuned spans threads rounds: ZipLLM's own bitx_bytes.rs, as compression.rs and restore.rs
// call it: tensors in parallel, those without a partner by zstd -3. Data is in memory before the clock starts.
mod config { pub struct C { pub threads: usize } pub static CONFIG: once_cell::sync::Lazy<C> = once_cell::sync::Lazy::new(|| C { threads: std::env::args().nth(4).unwrap().parse().unwrap() }); }
mod compression { pub use crate::bitx::bitx_bytes::zstd_compress_data; }
mod bitx;
use bitx::bitx_bytes::*; use rayon::prelude::*; use std::time::Instant;
enum P { Pair(Vec<u8>, Vec<u8>), Solo(Vec<u8>) }
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let (b, t) = (std::fs::read(&a[1]).unwrap(), std::fs::read(&a[2]).unwrap());
    let s: Vec<Vec<usize>> = std::fs::read_to_string(&a[3]).unwrap().lines().map(|l| l.split(' ').map(|x| x.parse().unwrap()).collect()).collect();
    rayon::ThreadPoolBuilder::new().num_threads(config::CONFIG.threads).build_global().unwrap();
    for r in 0..a[5].parse::<usize>().unwrap() + 1 {
        let c0 = Instant::now();
        let z: Vec<P> = s.par_iter().map(|q| { let x = &t[q[0]..q[0] + q[1]];
            if q[4] == 1 { let (e, m) = bitx_compress(&b[q[2]..q[2] + q[1]], x); P::Pair(e, m) } else { P::Solo(zstd_compress_data(x, 3)) } }).collect();
        let c = c0.elapsed().as_secs_f64(); let d0 = Instant::now();
        let o: Vec<Vec<u8>> = s.par_iter().zip(z.par_iter()).map(|(q, p)| match p { P::Pair(e, m) => bitx_decompress(&b[q[2]..q[2] + q[1]], e, m), P::Solo(v) => zstd_decompress_data(v) }).collect();
        let d = d0.elapsed().as_secs_f64();
        for (q, x) in s.iter().zip(&o) { assert!(x[..] == t[q[0]..q[0] + q[1]]); }
        let n: usize = z.iter().map(|p| match p { P::Pair(e, m) => 8 + e.len() + m.len(), P::Solo(v) => v.len() }).sum();
        if r > 0 { println!("T bitx {} {} {:.4} {:.4}", a[4], n + s[0][0], c, d); }
    }
}
