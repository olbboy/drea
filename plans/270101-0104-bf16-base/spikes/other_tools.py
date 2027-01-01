"""other_tools.py base.safetensors tuned.safetensors dir: a fine-tuned model by other ways that use its base.

bitx    what ZipLLM does (src/bitx/bitx_bytes.rs at 612924f): tensors of one name and shape are XORed,
        exponents and sign+fraction split, each by zstd -3, a tensor at a time; the others by zstd -3
bitx+   the same, and tensors that differ in rows only are XORed as far as both have rows
planes  the XOR of bitx+, all exponents and then all sign+fraction, written to dir for xz and zstd
xor     the same XOR as bfloat16 in file order, for ZipNN
Whatever is coded is decoded again and compared. Sizes include the header as it is."""
import ctypes as C, json, struct, sys, time, numpy as np
bp, tp, D = sys.argv[1:4]
Z = C.CDLL("/opt/homebrew/lib/libzstd.dylib")
for f in ("ZSTD_compressBound", "ZSTD_compress", "ZSTD_decompress"): getattr(Z, f).restype = C.c_size_t
def zstd(a):
    a = np.ascontiguousarray(a); n = C.c_size_t(a.nbytes); cap = Z.ZSTD_compressBound(n); o = np.empty(cap, "u1")
    r = Z.ZSTD_compress(o.ctypes.data_as(C.c_void_p), C.c_size_t(cap), a.ctypes.data_as(C.c_void_p), n, 3)
    assert r <= cap
    b = np.empty(max(a.nbytes, 1), "u1")
    assert Z.ZSTD_decompress(b.ctypes.data_as(C.c_void_p), n, o.ctypes.data_as(C.c_void_p), C.c_size_t(r)) == a.nbytes and (b[:a.nbytes] == a.view("u1").ravel()).all()
    return r
def rd(p):
    d = np.memmap(p, "u1", "r"); n = struct.unpack("<Q", d[:8].tobytes())[0]; h = json.loads(d[8:8 + n].tobytes()); h.pop("__metadata__", None)
    return d, 8 + n, h
def split(x): return (x >> 7 & 255).astype("u1"), (x >> 8 & 128 | x & 127).astype("u1")
def join(e, s): s = s.astype("<u2"); return (s & 128) << 8 | e.astype("<u2") << 7 | s & 127
bd, b0, bh = rd(bp); td, t0, th = rd(tp)
size = {"bitx": t0, "bitx+": t0}; E, M, X, paired, alone = [], [], [], 0, []
for k, v in sorted(th.items(), key=lambda q: q[1]["data_offsets"][0]):
    assert v["dtype"] == "BF16"
    a, e = v["data_offsets"]; t = td[t0 + a:t0 + e].view("<u2"); b = bh.get(k); x = np.array(t); n = 0
    if b and b["dtype"] == "BF16" and b["shape"][1:] == v["shape"][1:]:
        p, q = b["data_offsets"]; w = bd[b0 + p:b0 + q].view("<u2"); n = min(len(w), len(t)); x[:n] ^= w[:n]
        assert ((x[:n] ^ w[:n]) == t[:n]).all()
    same = b and b["shape"] == v["shape"]
    ex, sm = split(x); assert (join(ex, sm) == x).all()
    plus = (zstd(ex[:n]) + zstd(sm[:n]) if n else 0) + (zstd(t[n:]) if n < len(t) else 0)
    size["bitx+"] += plus; size["bitx"] += plus if same else zstd(t)
    if same: paired += t.nbytes
    else: alone.append((k, v["shape"], b and b["shape"]))
    E.append(ex); M.append(sm); X.append(x)
with open(D + "/planes", "wb") as f:
    for a in E + M: f.write(a.tobytes())
np.concatenate(X).tofile(D + "/xor")
print("file", td.size, "header", t0, "same name and shape", paired, "others", alone)
for k, v in size.items(): print("RESULT", k, v, "%.2f%%" % (100 - 100 * v / td.size))
