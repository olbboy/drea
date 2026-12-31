#!/usr/bin/env python3
"""gen_bf16.py <dir> [small] — safetensors files of bfloat16 weights, hard ones on
purpose: every kind of value, tensors of every shape, data that begins at an odd
byte, and headers that are untidy, wrong or cut short. `small` makes a few little
ones, for the fuzzers and for cross.py. Nothing here is a real model."""
import json
import os
import random
import struct
import sys
from array import array

out = sys.argv[1]
small = len(sys.argv) > 2 and sys.argv[2] == "small"
os.makedirs(out, exist_ok=True)
r = random.Random(7)


def words(vals):
    """Floats as bfloat16, little-endian: the upper half of a float32."""
    a = array("f", vals)
    if sys.byteorder == "big":
        a.byteswap()
    b = a.tobytes()
    w = bytearray(len(vals) * 2)
    w[0::2] = b[2::4]
    w[1::2] = b[3::4]
    return bytes(w)


def bits(vals):
    return struct.pack("<%dH" % len(vals), *vals)


def gauss(rows, cols, scale=0.02):
    return words([r.gauss(0, scale) for _ in range(rows * cols)])


def scaled(rows, cols, of_row, of_col):
    return words([r.gauss(0, 1) * of_row(i) * of_col(j) for i in range(rows) for j in range(cols)])


def sprinkle(data, share, among):
    """A share of the words replaced by ones from `among`."""
    w = list(struct.unpack("<%dH" % (len(data) // 2), data))
    for i in range(len(w)):
        if r.random() < share:
            w[i] = r.choice(among)
    return bits(w)


def header(tensors, meta=True):
    """The usual header, and the data that goes with it. tensors: (name, dtype, shape, bytes)."""
    head, at = ({"__metadata__": {"format": "pt"}} if meta else {}), 0
    for name, dtype, shape, data in tensors:
        head[name] = {"dtype": dtype, "shape": list(shape), "data_offsets": [at, at + len(data)]}
        at += len(data)
    return json.dumps(head, separators=(",", ":")).encode(), b"".join(t[3] for t in tensors)


def put(name, head, data, pad=8, length=None):
    if pad:
        head += b" " * (-len(head) % pad)
    with open(os.path.join(out, name + ".safetensors"), "wb") as f:
        f.write(struct.pack("<Q", len(head) if length is None else length) + head + data)


def model(name, tensors, **how):
    put(name, *header(tensors), **how)


def bf(name, rows, cols, data):
    return (name, "BF16", (rows, cols), data)


if small:
    model("normal", [bf("a.weight", 40, 128, gauss(40, 128))])
    model("mixed", [bf("b.weight", 30, 160, gauss(30, 160)), ("v.bias", "BF16", (30,), gauss(1, 30)),
                    ("f.weight", "F32", (4, 8), r.randbytes(128)), bf("c.weight", 9, 256, gauss(9, 256))])
    model("specials", [bf("a.weight", 24, 128, sprinkle(gauss(24, 128), 0.03, [0, 0x8000, 0x7F80, 0xFF80, 0x7FC1, 0xFFFF, 1, 0x807F]))])
    head, data = header([bf("a.weight", 33, 130, gauss(33, 130))])
    put("odd-start", head + b" " * (len(head) % 2 == 0), data, pad=0)
    model("tall", [bf("a.weight", 300, 128, scaled(300, 128, lambda i: 0.02, lambda j: 2.0 ** (j % 7 - 3)))])     # scales for its columns
    model("rows-and-columns", [bf("a.weight", 200, 128, scaled(200, 128, lambda i: 2.0 ** (i % 9 - 4), lambda j: 2.0 ** (j % 5)))])
    model("tiny", [bf("a", 3, 130, gauss(3, 130))])                 # a block that the fuzzers can hold
    model("tiny-mixed", [bf("a", 2, 128, gauss(2, 128)), ("v", "BF16", (40,), gauss(1, 40)), ("f", "F32", (5,), r.randbytes(20)),
                         ("c", "BF16", (2, 3, 30), gauss(6, 30))])
    sys.exit(0)

# --- what a model may hold ---
model("normal", [bf("a.weight", 700, 512, gauss(700, 512))])
model("one-row", [bf("a.weight", 1, 256, gauss(1, 256))])
model("several-blocks", [bf("a.weight", 900, 1536, gauss(900, 1536))])
model("row-scales", [bf("a.weight", 400, 256, scaled(400, 256, lambda i: 10.0 ** -(i % 13), lambda j: 1))])
model("column-scales", [bf("a.weight", 700, 512, scaled(700, 512, lambda i: 0.02, lambda j: 2.0 ** ((j * 7) % 41 - 20)))])
model("both-scales", [bf("a.weight", 500, 512, scaled(500, 512, lambda i: 2.0 ** ((i * 5) % 11 - 8), lambda j: 2.0 ** ((j * 3) % 9 / 2)))])
model("few-rows", [bf("a.weight", 40, 8192, scaled(40, 8192, lambda i: 0.02, lambda j: 2.0 ** ((j * 7) % 9 - 4)))])
model("above-two", [bf("a.weight", 300, 512, scaled(300, 512, lambda i: 2.0 ** (i % 12 - 4), lambda j: 1)),      # a scale may go past 1023
                    ("n.weight", "BF16", (2048,), words([r.uniform(1.5, 9) for _ in range(2048)]))])
model("least-and-most", [bf("a.weight", 300, 512, scaled(300, 512, lambda i: 1e-34 if i < 150 else 1e37, lambda j: 1))])      # a step of several rows
model("zero-rows", [bf("a.weight", 3000, 512, gauss(1500, 512) + bytes(1024) + gauss(1499, 512))])
model("zeros", [bf("a.weight", 300, 256, bytes(300 * 256 * 2))])
model("minus-zeros", [bf("a.weight", 300, 256, bits([0x8000]) * (300 * 256))])
model("specials", [bf("a.weight", 600, 512, sprinkle(gauss(600, 512), 0.03, [0, 0x8000, 0x7F80, 0xFF80, 0x7FC1, 0xFFFF, 1, 0x807F]))])
model("inf-nan", [bf("a.weight", 300, 256, bits([r.choice([0x7F80, 0xFF80, 0x7FC0, 0xFFFF]) for _ in range(300 * 256)]))])
model("random-words", [bf("a.weight", 600, 512, r.randbytes(600 * 512 * 2))])
model("sparse", [bf("a.weight", 600, 512, sprinkle(gauss(600, 512), 0.95, [0]))])
model("every-value", [bf("a.weight", 256, 256, bits(list(range(65536))))])
model("wide", [bf("a.weight", 9, 65536, gauss(9, 65536))])
model("long-row", [bf("a.weight", 1, 600000, gauss(1, 600000))])
model("narrow-100", [bf("a.weight", 321, 100, gauss(321, 100))])
model("narrow-101", [bf("a.weight", 321, 101, gauss(321, 101))])
model("thin", [bf("a.weight", 50000, 3, gauss(50000, 3))])
model("long-vector", [("a.bias", "BF16", (300000,), gauss(1, 300000))])
model("four-dimensions", [("conv.weight", "BF16", (64, 32, 3, 3), gauss(64, 288)), bf("b.weight", 512, 300, gauss(512, 300))])
model("mixed", [bf("b.weight", 300, 768, gauss(300, 768)), ("v.bias", "BF16", (300,), gauss(1, 300)),
                ("f.weight", "F32", (40, 64), r.randbytes(40 * 64 * 4)), ("z.weight", "BF16", (0, 256), b""),
                bf("c.weight", 77, 1024, gauss(77, 1024)), ("s", "BF16", (), gauss(1, 1))])

# weights next to as much of something else, which the general codec is good at
model("half-zeros", [bf("a.weight", 256, 1024, gauss(256, 1024)), ("f.weight", "F32", (125000,), bytes(500000))])

# tensors of the right type that were never trained: a constant, a mask, weights
# brought up from fewer bits, a handful of values. Their low bits are no noise.
model("ones", [bf("a.weight", 300, 512, bits([0x3F80]) * (300 * 512))])
model("mask", [bf("a.weight", 400, 400, bits([0x3F80 if j <= i else 0 for i in range(400) for j in range(400)]))])
model("coarse", [bf("a.weight", 300, 512, bits([w & 0xFFE0 for w in struct.unpack("<153600H", gauss(300, 512))]))])
model("few-values", [bf("a.weight", 300, 512, words([r.choice([0.5 ** k * s for k in range(8) for s in (0.75, -1.25)])
                                                     for _ in range(300 * 512)]))])
model("ones-and-weights", [bf("a.weight", 300, 512, gauss(300, 512)), ("n.weight", "BF16", (60000,), bits([0x3F80]) * 60000),
                           bf("b.weight", 200, 512, gauss(200, 512))])

# --- headers that are right, but not as one would write them ---
head, data = header([bf("a.weight", 1500, 512, gauss(1500, 512))])
put("odd-start", head + b" " * (len(head) % 2 == 0), data, pad=0)          # the data begins at an odd byte
a, b = gauss(300, 256), gauss(200, 384)
put("untidy-header", (
    b' {\n "second" : { "data_offsets" : [ %d , %d ] ,\n  "shape":[200,384], "note": {"deep": [1, {"x": "}"}, "]"]}, "dtype" : "BF16" } ,\n'
    b' "__metadata__": {"a": "{\\"dtype\\":\\"BF16\\",\\"shape\\":[9,9],\\"data_offsets\\":[0,162]}", "b\\\\": "\\u00e9\\"}"},\n'
    b' "fir\\"st\\\\ \xc3\xa9": {"shape": [300, 256], "dtype": "BF16", "data_offsets": [0, %d]}\n}\n' % (len(a), len(a) + len(b), len(a))), a + b)
c = gauss(250, 512)
put("order-of-data", json.dumps({"z": {"dtype": "BF16", "shape": [250, 512], "data_offsets": [len(a) + len(b), len(a) + len(b) + len(c)]},
                                 "y": {"dtype": "BF16", "shape": [200, 384], "data_offsets": [len(a), len(a) + len(b)]},
                                 "x": {"dtype": "BF16", "shape": [300, 256], "data_offsets": [0, len(a)]}}).encode(), a + b + c)
# mostly something else: left to the general codec
model("mostly-float32", [("f.weight", "F32", (300, 256), r.randbytes(300 * 256 * 4)), bf("a.weight", 64, 256, gauss(64, 256))])
model("no-matrix", [("v", "BF16", (9,), gauss(1, 9))])
put("nothing", *header([], meta=False))

# --- headers that are wrong: the file still has to come back ---
data = gauss(200, 256)
n = len(data)


def lie(name, text, **how):
    put("wrong-" + name, text if isinstance(text, bytes) else json.dumps(text).encode(), data, **how)


def one(**changes):
    t = {"dtype": "BF16", "shape": [200, 256], "data_offsets": [0, n]}
    t.update(changes)
    return t


lie("past-the-end", {"a": one(shape=[400, 256], data_offsets=[0, 2 * n])})
lie("from-past-the-end", {"a": one(data_offsets=[10 * n, 11 * n])})
lie("overlap", {"a": one(), "b": one(shape=[100, 256], data_offsets=[n // 4, n // 4 + n // 2])})
lie("twice", {"a": one(), "b": one()})
lie("shape", {"a": one(shape=[200, 257])})
lie("backwards", {"a": one(data_offsets=[n, 0])})
lie("negative", b'{"a":{"dtype":"BF16","shape":[-200,-256],"data_offsets":[-5,%d]}}' % n)
lie("huge", b'{"a":{"dtype":"BF16","shape":[99999999999999999999999,256],"data_offsets":[0,99999999999999999999999999]}}')
lie("overflow", b'{"a":{"dtype":"BF16","shape":[4294967296,4294967296,4294967296],"data_offsets":[0,%d]}}' % n)
lie("fractions", b'{"a":{"dtype":"BF16","shape":[2e2,256.0],"data_offsets":[0,%d]}}' % n)
lie("types", {"a": one(shape="200x256"), "b": {"dtype": 16, "shape": [[200], 256], "data_offsets": {"from": 0}}, "c": [1, 2], "d": None, "e": True})
lie("zero-wide", {"a": one(shape=[25600, 0])})
lie("one-wide", {"a": one(shape=[51200, 1])})
lie("cut", json.dumps({"a": one()}).encode()[:-9])
lie("no-end", b'{"a":{"dtype":"BF16","shape":[200,256],"data_offsets":[0,%d]' % n)
lie("string-open", b'{"a":{"dtype":"BF16","shape":[200,256],"data_offsets":[0,%d]},"b' % n)
lie("deep", b'{"a":' + b"[" * 5000 + b"]" * 5000 + b',"b":' + json.dumps(one()).encode() + b"}")
lie("not-an-object", b"[1,2,3]")
lie("after-the-end", json.dumps({"a": one()}).encode() + b"}}}} trailing")
lie("same-key", b'{"a":{"dtype":"F32","dtype":"BF16","shape":[1],"shape":[200,256],"data_offsets":[0,%d]}}' % n)
lie("length-too-long", {"a": one()}, length=10 ** 12)
lie("length-all-ones", {"a": one()}, length=2 ** 64 - 1)
lie("length-into-data", {"a": one()}, length=5000)
lie("length-zero", {"a": one()}, length=0)
lie("real-noise", {"a": one(shape=[200, 256])})
with open(os.path.join(out, "wrong-real-noise.safetensors"), "r+b") as f:        # says bf16 weights, holds anything
    f.seek(-n, 2)
    f.write(r.randbytes(n))
with open(os.path.join(out, "wrong-seven-bytes.safetensors"), "wb") as f:
    f.write(b"\x10\0\0\0\0\0\0")

# --- what the table and -x have to get right ---
row = gauss(1, 512)
model("same-rows", [bf("a.weight", 600, 512, row * 600)])       # noise that comes again: only the models for bytes see it
twin = gauss(300, 512)
model("twins", [bf("a.weight", 300, 512, twin), bf("b.weight", 300, 512, twin)])
few = list(struct.unpack("<65536H", gauss(64, 1024)))
for i in range(64):
    few[i * 1024 + 7] = 0
model("specials-few", [bf("a.weight", 64, 1024, bits(few))])    # one weight in 1024 is zero: the table still serves
few[5] = 0x7F80
model("specials-one-more", [bf("a.weight", 64, 1024, bits(few))])
# 64 values of the exponent and the top fraction bits are frequent, 400 occur once:
# more states go to the rare ones than the most frequent one can give up
often = [(110 + k // 4) << 7 | (k % 4) << 5 for k in range(64)]
w = [r.choice(often) for _ in range(100000)]
for k, at in enumerate(r.sample(range(100000), 400)):
    w[at] = (1 + k // 4) << 7 | (k % 4) << 5
model("many-rare", [bf("a.weight", 100, 1000, bits([v | r.getrandbits(5) | r.getrandbits(1) << 15 for v in w]))])
