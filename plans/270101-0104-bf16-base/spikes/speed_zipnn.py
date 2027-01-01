"""ztime.py base tuned spans threads rounds: ZipNN on the XOR, which is made by as many threads in C and counted."""
import sys, time, ctypes as C, numpy as np, zipnn
b, t = (np.fromfile(p, "u1") for p in sys.argv[1:3]); th, rounds = int(sys.argv[4]), int(sys.argv[5])
cut, at = [], 0
def add(a, n, f):
    for i in range(0, n, 1 << 20): cut.extend((a + i, min(n - i, 1 << 20), 2**64 - 1 if f is None else f + i))
for l in open(sys.argv[3]):
    a, n, f, k, _ = map(int, l.split()); add(at, a - at, None); add(a, k, f); add(a + k, n - k, None); at = a + n
add(at, len(t) - at, None); cut = np.array(cut, "u8"); L = C.CDLL("./libdtime.dylib"); P = lambda x: C.c_void_p(x.ctypes.data)
def xor(o, s): L.xor_spans(P(o), P(s), P(b), P(cut), C.c_size_t(len(cut) // 3), th)
Z = lambda: zipnn.ZipNN(input_format="byte", bytearray_dtype="bfloat16", threads=th)
for r in range(rounds + 1):
    s = time.perf_counter(); x = np.empty(len(t), "u1"); xor(x, t); m1 = time.perf_counter(); z = Z().compress(memoryview(x)); m = time.perf_counter()
    q = np.frombuffer(Z().decompress(z), "u1"); m2 = time.perf_counter(); o = np.empty(len(t), "u1"); xor(o, q); e = time.perf_counter()
    assert (o == t).all()
    if r: print("T zipnn %d %d %.4f %.4f  xor %.4f %.4f" % (th, len(z), m - s, e - m, m1 - s, e - m2), flush=True)
