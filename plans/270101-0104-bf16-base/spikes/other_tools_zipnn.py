import sys, time, zipnn
b, t, x = sys.argv[1:4]
def run(name, data, **k):
    best = {}
    for r in range(3):
        kw = {"delta_second_data": b} if k.get("delta_compressed_type") else {}
        d = bytearray(data); s = time.time(); c = zipnn.ZipNN(input_format="byte", **k).compress(d, **kw); m = time.time()
        o = zipnn.ZipNN(input_format="byte", **k).decompress(c, **kw); e = time.time()
        assert bytes(o) == data
        best.setdefault("c", []).append(m - s); best.setdefault("d", []).append(e - m)
    print("RESULT", name, len(c), "%.2f%%" % (100 - 100 * len(c) / len(data)), "median s in memory", *(round(sorted(v)[1], 2) for v in best.values()), flush=True)
raw = open(t, "rb").read(); xor = open(x, "rb").read()
import os
if os.path.getsize(b) == len(raw):
    run("zipnn-own-delta", raw, bytearray_dtype="bfloat16", delta_compressed_type="file")
run("zipnn-aligned-xor", xor, bytearray_dtype="bfloat16")
