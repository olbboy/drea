#!/usr/bin/env python3
"""gen_base.py <dir> [small]: pairs of safetensors files, NAME.base and NAME.tuned, the
second a model trained on from the first, or something that only claims to be.
`small` makes one little pair, for cross.py. Nothing here is a real model."""
import json
import os
import random
import struct
import sys
from array import array

out = sys.argv[1]
small = len(sys.argv) > 2 and sys.argv[2] == "small"
os.makedirs(out, exist_ok=True)
r = random.Random(11)


def bits(vals):
    return struct.pack("<%dH" % len(vals), *vals)


def words(vals):
    a = array("f", vals)
    if sys.byteorder == "big":
        a.byteswap()
    b = a.tobytes()
    w = bytearray(len(vals) * 2)
    w[0::2], w[1::2] = b[2::4], b[3::4]
    return bytes(w)


def gauss(n, scale=0.02):
    return [r.gauss(0, scale) for _ in range(n)]


def moved(v, by=0.01):
    """The weights after some more training: each a little off, by as much on average
    whether it is large or small."""
    return [x + r.gauss(0, 0.02 * by) for x in v]


def put(name, tensors, pad=0):
    head, at = {"__metadata__": {"format": "pt"}}, 0
    for n, dtype, shape, data in tensors:
        head[n] = {"dtype": dtype, "shape": list(shape), "data_offsets": [at, at + len(data)]}
        at += len(data)
    h = json.dumps(head, separators=(",", ":")).encode()
    h += b" " * (-len(h) % 8 + pad)
    with open(os.path.join(out, name), "wb") as f:
        f.write(struct.pack("<Q", len(h)) + h + b"".join(t[3] for t in tensors))


def bf(name, shape, data):
    return (name, "BF16", shape, data)


def pair(name, base, tuned, pad=0):
    put(name + ".base", base)
    put(name + ".tuned", tuned, pad)


g = gauss(40 * 130)
if small:
    pair("pair", [bf("a.weight", (40, 130), words(g)), bf("v", (40,), words(g[:40]))],
         [bf("a.weight", (43, 130), words(moved(g) + gauss(3 * 130))), ("f", "F32", (5,), r.randbytes(20)),
          bf("v", (40,), words(moved(g[:40])))])
    sys.exit()

a = gauss(300 * 256)
pair("nudged", [bf("a.weight", (300, 256), words(a))], [bf("a.weight", (300, 256), words(moved(a)))])
pair("same", [bf("a.weight", (300, 256), words(a))], [bf("a.weight", (300, 256), words(a))])
pair("unrelated", [bf("a.weight", (300, 256), words(a))], [bf("a.weight", (300, 256), words(gauss(300 * 256)))])
pair("other-names", [bf("a.weight", (300, 256), words(a))], [bf("b.weight", (300, 256), words(moved(a)))])
pair("other-shape", [bf("a.weight", (300, 256), words(a))], [bf("a.weight", (256, 300), words(moved(a)))])
every = list(range(65536))
pair("every-value", [bf("a", (256, 256), bits(every))], [bf("a", (256, 256), bits(every[::-1]))])
shuffled = every[:]
r.shuffle(shuffled)
pair("any-value", [bf("a", (256, 256), bits(every))], [bf("a", (256, 256), bits(shuffled))])
near = [min(65535, max(0, x + r.choice((-1, 0, 0, 1)))) for x in every]            # beside every value
pair("beside", [bf("a", (256, 256), bits(every))], [bf("a", (256, 256), bits(near))])
pair("pruned", [bf("a.weight", (300, 256), words(a))],
     [bf("a.weight", (300, 256), words([0.0 if r.random() < 0.9 else x for x in moved(a)]))])
pair("three-values", [bf("a.weight", (300, 256), words(a))],               # better off without the base
     [bf("a.weight", (300, 256), words([0.02 * max(-1, min(1, round(x / 0.02))) for x in a]))])
pair("steps", [bf("a.weight", (300, 256), words(a))], [bf("a.weight", (300, 256), words([0.01 * round(x / 0.01) for x in a]))])
odd = [x if r.random() < 0.9 else r.choice((float("inf"), float("nan"), -0.0, 0.0)) for x in a]
pair("odd-values", [bf("a.weight", (300, 256), words(odd))], [bf("a.weight", (300, 256), words(moved(odd)))])
pair("more-rows", [bf("a.weight", (300, 256), words(a))], [bf("a.weight", (330, 256), words(moved(a) + gauss(30 * 256)))])
pair("fewer-rows", [bf("a.weight", (300, 256), words(a))], [bf("a.weight", (270, 256), words(moved(a[:270 * 256])))])
b, v = gauss(100 * 128), gauss(700)
pair("mixed", [bf("gone", (100, 128), words(b)), bf("a", (300, 256), words(a)), bf("v", (700,), words(v)), bf("b", (100, 128), words(b))],
     [bf("b", (100, 128), words(moved(b))), ("f", "F32", (30, 30), r.randbytes(3600)), bf("a", (300, 256), words(moved(a))),
      ("i", "U8", (3,), b"abc"), bf("v", (700,), words(moved(v))), bf("new", (20, 128), words(gauss(20 * 128)))], pad=1)
big = [x for k in range(16) for x in moved(a, 0.5)]
pair("several-blocks", [bf("z", (50,), words(v[:50])), bf("a", (4800, 256), words(big))],
     [bf("a", (4800, 256), words(moved(big))), bf("z", (50,), words(moved(v[:50])))], pad=1)
