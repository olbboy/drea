//! The little of the zstd crate that bitx_bytes.rs uses, over the installed libzstd.
pub mod stream {
    use std::io::{self, Read, Write};
    use std::os::raw::{c_int, c_void};
    #[repr(C)] struct In { p: *const c_void, n: usize, at: usize }
    #[repr(C)] struct Out { p: *mut c_void, n: usize, at: usize }
    extern "C" {
        fn ZSTD_createCCtx() -> *mut c_void; fn ZSTD_freeCCtx(c: *mut c_void) -> usize;
        fn ZSTD_CCtx_setParameter(c: *mut c_void, p: c_int, v: c_int) -> usize;
        fn ZSTD_compressStream2(c: *mut c_void, o: *mut Out, i: *mut In, end: c_int) -> usize;
        fn ZSTD_createDCtx() -> *mut c_void; fn ZSTD_freeDCtx(c: *mut c_void) -> usize;
        fn ZSTD_decompressStream(c: *mut c_void, o: *mut Out, i: *mut In) -> usize;
        fn ZSTD_isError(r: usize) -> u32;
    }
    fn ok(r: usize) -> io::Result<usize> { if unsafe { ZSTD_isError(r) } != 0 { Err(io::Error::new(io::ErrorKind::Other, "zstd")) } else { Ok(r) } }
    pub struct Encoder<W: Write> { c: *mut c_void, w: Option<W>, buf: Vec<u8> }
    impl<W: Write> Encoder<W> {
        pub fn new(w: W, level: i32) -> io::Result<Self> { unsafe { let c = ZSTD_createCCtx(); ok(ZSTD_CCtx_setParameter(c, 100, level))?; Ok(Encoder { c, w: Some(w), buf: vec![0; 1 << 17] }) } }
        pub fn multithread(&mut self, n: u32) -> io::Result<()> { unsafe { ok(ZSTD_CCtx_setParameter(self.c, 400, n as c_int)).map(|_| ()) } }
        fn run(&mut self, d: &[u8], end: c_int) -> io::Result<()> {
            let mut i = In { p: d.as_ptr() as _, n: d.len(), at: 0 };
            loop {
                let mut o = Out { p: self.buf.as_mut_ptr() as _, n: self.buf.len(), at: 0 };
                let left = ok(unsafe { ZSTD_compressStream2(self.c, &mut o, &mut i, end) })?;
                self.w.as_mut().unwrap().write_all(&self.buf[..o.at])?;
                if i.at == i.n && (end == 0 || left == 0) { return Ok(()); }
            }
        }
        pub fn finish(mut self) -> io::Result<W> { self.run(&[], 2)?; Ok(self.w.take().unwrap()) }
    }
    impl<W: Write> Write for Encoder<W> { fn write(&mut self, d: &[u8]) -> io::Result<usize> { self.run(d, 0)?; Ok(d.len()) } fn flush(&mut self) -> io::Result<()> { Ok(()) } }
    impl<W: Write> Drop for Encoder<W> { fn drop(&mut self) { unsafe { ZSTD_freeCCtx(self.c); } } }
    pub struct Decoder<'a> { c: *mut c_void, d: &'a [u8], at: usize }
    impl<'a> Decoder<'a> { pub fn new(d: &'a [u8]) -> io::Result<Self> { Ok(Decoder { c: unsafe { ZSTD_createDCtx() }, d, at: 0 }) } }
    impl<'a> Read for Decoder<'a> { fn read(&mut self, b: &mut [u8]) -> io::Result<usize> {
        let mut o = Out { p: b.as_mut_ptr() as _, n: b.len(), at: 0 };
        while o.at == 0 && o.n > 0 {
            let mut i = In { p: self.d.as_ptr() as _, n: self.d.len(), at: self.at }; let was = self.at;
            let r = ok(unsafe { ZSTD_decompressStream(self.c, &mut o, &mut i) })?; self.at = i.at;
            if o.at == 0 && (r == 0 || i.at == was) { break; }
        }
        Ok(o.at) } }
    impl<'a> Drop for Decoder<'a> { fn drop(&mut self) { unsafe { ZSTD_freeDCtx(self.c); } } }
}
