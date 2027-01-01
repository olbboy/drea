import json, struct, sys
def rd(p):
    with open(p, "rb") as f: n = struct.unpack("<Q", f.read(8))[0]; h = json.loads(f.read(n)); h.pop("__metadata__", None); return 8 + n, h
(b0, b), (t0, t) = rd(sys.argv[1]), rd(sys.argv[2])
for k, v in sorted(t.items(), key=lambda q: q[1]["data_offsets"]):
    a, e = v["data_offsets"]; w = b.get(k); m = 0; f = 0
    if w and w["shape"][1:] == v["shape"][1:]: p, q = w["data_offsets"]; m = min(q - p, e - a); f = b0 + p
    print(t0 + a, e - a, f, m, int(bool(w) and w["shape"] == v["shape"]))
