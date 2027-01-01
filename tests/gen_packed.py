#!/usr/bin/env python3
"""gen_packed.py <dir> [small] — JPEG, zip, gzip, PNG and GIF files and colour
profiles, whole and damaged; with `small`, a few hundred bytes each, for fuzzers.

Standard library only, so the JPEGs come from a little encoder below. It is not
libjpeg, which is the point: it can be told to do what libjpeg never does."""
import base64
import gzip
import heapq
import io
import math
import os
import random
import struct
import sys
import zipfile
import zlib

td = sys.argv[1]
SMALL = len(sys.argv) > 2
rng = random.Random(21)


def put(name, data):
    with open(os.path.join(td, name), "wb") as f:
        f.write(data)


# ---------------- JPEG ----------------

ZZ = sorted(range(64), key=lambda i: (i // 8 + i % 8, i % 8 if (i // 8 + i % 8) % 2 == 0 else i // 8))
COS = [[math.cos((2 * x + 1) * u * math.pi / 16) * (math.sqrt(.125) if u == 0 else .5) for x in range(8)] for u in range(8)]


def picture(w, h, c):
    def at(x, y):
        v = 90 + 60 * math.sin(x / 9 + c) + 30 * math.cos(y / 7) + (45 if (x // 13 + y // 11) % 3 == 0 else 0)
        return v + ((x * 7919 + y * 104729 + c) % 13)
    return [[at(min(x, w - 1), min(y, h - 1)) - 128 for x in range((w + 47) // 8 * 8)] for y in range((h + 47) // 8 * 8)]


def blocks(pix, bw, bh, q):
    out = []
    for by in range(bh):
        for bx in range(bw):
            rows = [[sum(pix[by * 8 + y][bx * 8 + x] * COS[u][x] for x in range(8)) for u in range(8)] for y in range(8)]
            f = [sum(rows[y][u] * COS[v][y] for y in range(8)) for v in range(8) for u in range(8)]
            out.append([round(f[ZZ[k]] / q[k]) for k in range(64)])
    return out


def code_lengths(freq):
    freq = dict(freq)
    freq[256] = 0                                    # reserves the code of all ones
    while True:
        heap = [(n, s, (s,)) for s, n in freq.items()]
        heapq.heapify(heap)
        depth = dict.fromkeys(freq, 0)
        while len(heap) > 1:
            a, b = heapq.heappop(heap), heapq.heappop(heap)
            for s in a[2] + b[2]:
                depth[s] += 1
            heapq.heappush(heap, (a[0] + b[0], min(a[1], b[1]), a[2] + b[2]))
        if max(depth.values()) <= 16:
            break
        freq = {s: (n + 1) // 2 for s, n in freq.items()}
    last = max(depth.values())                       # the reserved one goes to the very end
    order = sorted((s for s in depth if s != 256), key=lambda s: (depth[s], s))
    lens = sorted(depth.values())[:-1] if len(order) else []
    counts = [0] * 17
    for n in lens:
        counts[max(n, 1)] += 1
    assert last <= 16
    return counts[1:], order


def codes(counts, order):
    c, k, out = 0, 0, {}
    for n in range(1, 17):
        for _ in range(counts[n - 1]):
            out[order[k]] = (c, n)
            c += 1
            k += 1
        c <<= 1
    return out


def scan_ops(comps, mx, my, w, h, hm, vm, scan, prog, ri, maxrun):
    """The scan as a list of (table, symbol), (None, value, bits) and 'R'."""
    cs, ss, se, ah, al = scan
    ops, pred, run, tail = [], dict.fromkeys(cs, 0), 0, []

    def mag(v):
        n = abs(v).bit_length()
        return n, (v if v >= 0 else v + (1 << n) - 1)

    def flush():
        nonlocal run, tail
        if run:
            n = run.bit_length() - 1
            ops.append(("a%d" % (cs[0] > 0), n << 4))
            if n:
                ops.append((None, run - (1 << n), n))
            ops.extend((None, b, 1) for b in tail)
        run, tail = 0, []

    def block(c, b):
        nonlocal run, tail
        k0, t = ss, "a%d" % (c > 0)
        if ss == 0:
            if ah:
                ops.append((None, b[0] >> al & 1, 1))
            else:
                v = b[0] >> al
                n, e = mag(v - pred[c])
                pred[c] = v
                ops.append(("d%d" % (c > 0), n))
                if n:
                    ops.append((None, e, n))
            k0 = 1
        if se == 0:
            return
        zeros = 0
        if not ah:
            for k in range(k0, se + 1):
                v = int(math.copysign(abs(b[k]) >> al, b[k]))
                if not v:
                    zeros += 1
                    continue
                flush()
                while zeros > 15:
                    ops.append((t, 0xF0))
                    zeros -= 16
                n, e = mag(v)
                ops.append((t, zeros << 4 | n))
                ops.append((None, e, n))
                zeros = 0
            if zeros:
                if prog:
                    run += 1
                    if run == maxrun:
                        flush()
                else:
                    ops.append((t, 0))
            return
        a = [abs(b[k]) >> al for k in range(64)]
        eob = max([k for k in range(k0, se + 1) if a[k] == 1], default=0)
        fix = []
        for k in range(k0, se + 1):
            if not a[k]:
                zeros += 1
                continue
            while zeros > 15 and k <= eob:
                flush()
                ops.append((t, 0xF0))
                ops.extend((None, x, 1) for x in fix)
                fix = []
                zeros -= 16
            if a[k] > 1:
                fix.append(a[k] & 1)
                continue
            flush()
            ops.append((t, zeros << 4 | 1))
            ops.append((None, int(b[k] >= 0), 1))
            ops.extend((None, x, 1) for x in fix)
            fix, zeros = [], 0
        if zeros or fix:
            run += 1
            tail += fix
            if run == maxrun or len(tail) > 900:
                flush()

    if len(cs) > 1:
        units = [(x, y) for y in range(my) for x in range(mx)]
    else:
        c = comps[cs[0]]
        nw, nh = (-(-w * c["h"] // hm) + 7) // 8, (-(-h * c["v"] // vm) + 7) // 8
        units = [(x, y) for y in range(nh) for x in range(nw)]
    for i, (x, y) in enumerate(units):
        if ri and i and i % ri == 0:
            flush()
            ops.append("R")
            pred = dict.fromkeys(cs, 0)
        for n in cs:
            c = comps[n]
            if len(cs) == 1:
                block(n, c["b"][y * mx * c["h"] + x])
                continue
            for v in range(c["v"]):
                for u in range(c["h"]):
                    block(n, c["b"][(y * c["v"] + v) * mx * c["h"] + x * c["h"] + u])
    flush()
    return ops


def jpeg(w, h, samp, scans=None, ri=0, quality=6, pad=1, maxrun=32767, extra=b"", eoi=True):
    if SMALL:
        w, h = (w + 2) // 3, (h + 2) // 3
    hm, vm = max(s[0] for s in samp), max(s[1] for s in samp)
    mx, my = -(-w // (8 * hm)), -(-h // (8 * vm))
    q = [min(255, 2 + (k + 3) * quality // 6) for k in range(64)]
    comps = [{"h": a, "v": b, "b": blocks(picture(mx * 8 * a, my * 8 * b, n), mx * a, my * b, q)} for n, (a, b) in enumerate(samp)]
    prog = scans is not None
    scans = scans or [(list(range(len(samp))), 0, 63, 0, 0)]
    seg = lambda m, d: bytes([255, m]) + struct.pack(">H", len(d) + 2) + d
    out = b"\xff\xd8" + extra + seg(0xDB, b"\0" + bytes(q))
    out += seg(0xC2 if prog else 0xC0, struct.pack(">BHHB", 8, h, w, len(samp))
               + b"".join(bytes([n + 1, a << 4 | b, 0]) for n, (a, b) in enumerate(samp)))
    if ri:
        out += seg(0xDD, struct.pack(">H", ri))
    for scan in scans:
        ops = scan_ops(comps, mx, my, w, h, hm, vm, scan, prog, ri, maxrun)
        freq = {}
        for o in ops:
            if o != "R" and o[0]:
                t = freq.setdefault(o[0], {})
                t[o[1]] = t.get(o[1], 0) + 1
        table = {}
        for t, f in sorted(freq.items()):
            counts, order = code_lengths(f)
            table[t] = codes(counts, order)
            out += seg(0xC4, bytes([(t[0] == "a") << 4 | int(t[1])]) + bytes(counts) + bytes(order))
        cs, ss, se, ah, al = scan
        out += seg(0xDA, bytes([len(cs)]) + b"".join(bytes([c + 1, (c > 0) * 17]) for c in cs) + bytes([ss, se, ah << 4 | al]))
        acc, n, body, rst = 0, 0, bytearray(), 0

        def bits(v, k):
            nonlocal acc, n
            acc, n = acc << k | v, n + k
            while n >= 8:
                n -= 8
                body.append(acc >> n & 255)
                if body[-1] == 255:
                    body.append(0)
            acc &= (1 << n) - 1

        for o in ops + ["E"]:
            if o in ("R", "E"):
                if n:
                    bits((1 << 8 - n) - 1 if pad else 0, 8 - n)
                if o == "R":
                    body += bytes([255, 0xD0 + rst])
                    rst = (rst + 1) % 8
            elif o[0]:
                bits(*table[o[0]][o[1]])
            else:
                bits(o[1], o[2])
        out += bytes(body)
    return out + (b"\xff\xd9" if eoi else b"")


C420, C444, C422 = [(2, 2), (1, 1), (1, 1)], [(1, 1)] * 3, [(2, 1), (1, 1), (1, 1)]
FULL = [([0, 1, 2], 0, 0, 0, 1), ([0], 1, 5, 0, 2), ([2], 1, 63, 0, 1), ([1], 1, 63, 0, 1), ([0], 6, 63, 0, 2),
        ([0], 1, 63, 2, 1), ([0, 1, 2], 0, 0, 1, 0), ([2], 1, 63, 1, 0), ([1], 1, 63, 1, 0), ([0], 1, 63, 1, 0)]
SPLIT = [([0], 0, 0, 0, 0), ([1], 0, 0, 0, 0), ([2], 0, 0, 0, 0), ([0], 1, 63, 0, 0), ([1], 1, 63, 0, 0), ([2], 1, 63, 0, 0)]
base = jpeg(150, 101, C420)
prog = jpeg(150, 101, C420, FULL)
put("j-420.jpg", base)
put("j-prog.jpg", prog)
put("j-444.jpg", jpeg(97, 60, C444))
put("j-422-restart.jpg", jpeg(90, 75, C422, ri=3))
put("j-prog-restart.jpg", jpeg(90, 75, C422, FULL, ri=5))
put("j-prog-split.jpg", jpeg(70, 50, [(1, 2), (1, 1), (1, 1)], SPLIT, maxrun=7))
put("j-prog-shortruns.jpg", jpeg(130, 90, C420, FULL, quality=40, maxrun=3))
put("j-gray.jpg", jpeg(101, 77, [(1, 1)]))
put("j-gray-2x2.jpg", jpeg(101, 77, [(2, 2)]))
put("j-cmyk.jpg", jpeg(66, 49, [(1, 1)] * 4))
put("j-odd-sampling.jpg", jpeg(80, 70, [(3, 1), (1, 2), (2, 1)]))
put("j-pad0.jpg", jpeg(64, 64, C420, ri=1, pad=0))
put("j-tiny.jpg", jpeg(1, 1, C420))
put("j-tail.jpg", base + rng.randbytes(3000))
put("j-noeoi.jpg", jpeg(64, 64, C420, eoi=False))
small = jpeg(48, 40, C420)
put("j-thumb.jpg", jpeg(150, 101, C444, extra=b"\xff\xe1" + struct.pack(">H", len(small) + 10) + b"Exif\0\0II" + small))
for name, d in (("base", base), ("prog", prog)):
    put("k-%s-cut.jpg" % name, d[:len(d) * 2 // 3])
    put("k-%s-twice.jpg" % name, d + d)
    put("k-%s-hole.jpg" % name, d[:len(d) * 3 // 4] + bytes(200) + d[len(d) * 3 // 4 + 200:])
    for i in range(4):
        b = bytearray(d)
        for _ in range(3 ** i):
            b[rng.randrange(2, len(b))] ^= 1 << rng.randrange(8)
        put("k-%s-flip%d.jpg" % (name, i), bytes(b))

# ---------------- deflate ----------------

words = [bytes(rng.choice(b"etaoinshrdlucmfw") for _ in range(rng.randint(2, 9))) for _ in range(400)]
text = b" ".join(rng.choice(words) for _ in range(300 if SMALL else 6000))
xml = b"<w:document>" + b"".join(b"<w:p><w:r><w:t>%s</w:t></w:r></w:p>" % rng.choice(words) for _ in range(30 if SMALL else 900))


def deflate(data, level=6, wbits=-15, mem=8, strategy=0, flush=0):
    c = zlib.compressobj(level, zlib.DEFLATED, wbits, mem, strategy)
    if flush:
        return b"".join(c.compress(data[i:i + flush]) + c.flush(zlib.Z_SYNC_FLUSH) for i in range(0, len(data), flush)) + c.flush()
    return c.compress(data) + c.flush()


def gz(body, data, flags=0, extra=b""):
    return b"\x1f\x8b\x08" + bytes([flags]) + b"\0\0\0\0\0\x03" + extra + body + struct.pack("<II", zlib.crc32(data), len(data))


for lv in (1, 3, 4, 9):
    put("z-level%d.gz" % lv, gz(deflate(text, lv), text))
# no three bytes come twice at first, so there every level does the same; then it matters
late, seen, dice = bytearray(b"ab"), set(), random.Random(5)
while len(late) < 9000:
    t = bytes(late[-2:]) + bytes([dice.randrange(200)])
    if t not in seen:
        seen.add(t); late.append(t[2])
late = bytes(late) + bytes(dice.choice(b"abcd") for _ in range(2000 if SMALL else 40000))
for lv in (6, 9):
    put("z-late%d.gz" % lv, gz(deflate(late, lv), late))
put("z-name.gz", gz(deflate(text), text, 0x1C, struct.pack("<H", 5) + b"extra" + b"name.txt\0" + b"comment\0"))
put("z-mem9.gz", gz(deflate(text, 6, -15, 9), text))
put("z-window.zz", deflate(text, 6, 10))
put("z-flush.zz", deflate(text, 6, 15, flush=len(text) // 7))
c = zlib.compressobj()      # flushed before there is anything: an empty stored block comes first
early = c.flush(zlib.Z_SYNC_FLUSH)
put("z-early.zz", early + c.compress(text) + c.flush())
# the same in front of what encoders wrote that search for the cheapest way
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "office.b64"), "rb") as f:
    office = zipfile.ZipFile(io.BytesIO(base64.b64decode(f.read())))
for name in ("zopfli", "7z9"):
    whole = office.read(name + ".zip")
    with zipfile.ZipFile(io.BytesIO(whole)) as z:
        i = max(z.infolist(), key=lambda i: i.compress_size)
        at = i.header_offset + 30 + sum(struct.unpack("<HH", whole[i.header_offset + 26:i.header_offset + 30]))
        body, end = whole[at:at + i.compress_size], struct.pack(">I", zlib.adler32(z.read(i)))
    put("z-empty-stored-%s.zz" % name, b"\x78\xda" + b"\0\0\0\xff\xff" + body + end)
    put("z-empty-fixed-%s.zz" % name, b"\x78\xda" + b"\2\0\0\0\xff\xff" + body + end)
put("z-huffman.zz", deflate(text, 6, 15, 8, zlib.Z_HUFFMAN_ONLY))
put("z-fixed.zz", deflate(text, 6, 15, 8, zlib.Z_FIXED))
put("z-rle.zz", deflate(bytes(5000) + text, 6, 15, 8, zlib.Z_RLE))
put("z-stored.zz", deflate(text, 0, 15))
put("z-badsum.zz", deflate(text, 6, 15)[:-1] + b"?")


def archive(parts, method=zipfile.ZIP_DEFLATED):
    f = io.BytesIO()
    with zipfile.ZipFile(f, "w", method) as z:
        for name, data in parts:
            z.writestr(zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0)), data, method)
    return f.getvalue()


def png(w, h, bpp, pixels, step=8192):
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    rows = b""
    for y in range(h):                                               # each value less the one to its left
        row = pixels[y * w * bpp:(y + 1) * w * bpp]
        rows += b"\1" + bytes((v - a) & 255 for v, a in zip(row, bytes(bpp) + row))
    z = zlib.compress(rows, 9)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, {1: 0, 3: 2, 4: 6}[bpp], 0, 0, 0))
            + b"".join(chunk(b"IDAT", z[i:i + step]) for i in range(0, len(z), step)) + chunk(b"IEND", b""))


PW, PH = (24, 12) if SMALL else (120, 90)
pic = png(PW, PH, 3, bytes((x * x * (c + 1) + y * 7) // 9 % 37 for y in range(PH) for x in range(PW) for c in range(3)),
          60 if SMALL else 1000)
put("z-picture.png", pic)
docx = archive([("[Content_Types].xml", b"<Types>" + xml[:len(xml) // 40]), ("word/document.xml", xml), ("word/media/image1.jpeg", base),
                ("word/media/image2.png", pic), ("empty", b""), ("word/styles.xml", xml[len(xml) // 7:len(xml) // 5])])
put("z-document.docx", docx)
put("z-stored.zip", archive([("a.jpg", prog), ("b.docx", docx)], zipfile.ZIP_STORED))
put("z-nested.zip", archive([("inner.docx", docx), ("again.zip", archive([("inner.docx", docx)]))]))
put("z-nested.gz", gzip.compress(docx, 6, mtime=0))
bad = bytearray(docx)
for _ in range(12):
    bad[rng.randrange(len(bad))] ^= 1 << rng.randrange(8)
put("y-flipped.docx", bytes(bad))
put("y-cut.docx", docx[:len(docx) // 2])
b = bytearray(pic)
b[len(b) // 2] ^= 4
put("y-badcrc.png", bytes(b))

# ---------------- PNG of every kind ----------------

SIG = b"\x89PNG\r\n\x1a\n"
KINDS = [(0, 1), (0, 2), (0, 4), (0, 8), (0, 16), (2, 8), (2, 16), (3, 1), (3, 2), (3, 4), (3, 8), (4, 8), (4, 16), (6, 8), (6, 16)]
prng = random.Random(33)


def chunk(t, d):
    return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))


def painted(w, h, kind, bits, seed):
    """Rows of a picture with slopes, flat areas and a little noise."""
    ch, top, r = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[kind], (1 << bits) - 1, random.Random(seed)
    rows = []
    for y in range(h):
        v = 0
        for x in range(w):
            flat = (x // 9 + y // 7) % 3 == 0
            for c in range(ch):
                if c == ch - 1 and kind in (4, 6):
                    s = top if (x - w / 2) ** 2 + (y - h / 2) ** 2 < (w + h) ** 2 / 20 else 0
                elif kind == 3:
                    s = (x // 5 * 3 + y // 4) % (top + 1) if flat else (x + y + r.randrange(2)) % (top + 1)
                else:
                    s = top * (3 + c) // 9 if flat else (x * (c + 2) + y * 3 + r.randrange(3)) * top // (w * 5 + h * 3 + 3)
                v = v << bits | min(top, s)
        used = w * ch * bits
        rows.append((v << -used % 8).to_bytes((used + 7) // 8, "big"))
    return rows


def filtered(rows, unit, how):
    """how: 0 to 4 for one filter, "least" for the rule of libpng, "any" for no rule."""
    out, up = b"", bytes(len(rows[0]))
    for row in rows:
        left, corner, tries = bytes(unit) + row, bytes(unit) + up, []
        for f in range(5):
            line = bytearray()
            for i, v in enumerate(row):
                a, b, c = left[i], up[i], corner[i]
                near = min((abs(b - c), 0, a), (abs(a - c), 1, b), (abs(a + b - 2 * c), 2, c))[2]
                line.append((v - (0, a, b, (a + b) // 2, near)[f]) & 255)
            tries.append(line)
        f = (prng.randrange(5) if how == "any" else how if how != "least"
             else min(range(5), key=lambda f: sum(min(v, 256 - v) for v in tries[f])))
        out += bytes([f]) + tries[f]
        up = row
    return out


def picture(w, h, kind, bits, how="least", level=6, step=8192, extra=b"", rows=None, interlace=0, seed=1):
    unit = max(1, {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[kind] * bits // 8)
    z = zlib.compress(filtered(rows or painted(w, h, kind, bits, seed), unit, how), level)
    if kind == 3:
        n = 1 << bits
        extra += chunk(b"PLTE", bytes(v for i in range(n) for v in (i * 77 % 256, i * 31 % 256, 255 - i * 255 // n)))
        extra += chunk(b"tRNS", bytes([0, 128][:n])) if seed % 2 else b""
    return (SIG + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, bits, kind, 0, 0, interlace)) + extra
            + b"".join(chunk(b"IDAT", z[i:i + step]) for i in range(0, len(z), step)) + chunk(b"IEND", b""))


big = 1 if SMALL else 4
for i, (kind, bits) in enumerate(KINDS):
    put("p-%d-%d.png" % (kind, bits), picture(19 * big, 13 * big, kind, bits, seed=i))
    put("p-narrow-%d-%d.png" % (kind, bits), picture(1 + i % 3, 9, kind, bits, "any", seed=i))
for how in (0, 1, 2, 3, 4, "any"):
    put("p-filter-%s.png" % how, picture(17 * big, 11 * big, 2, 8, how, level=9))
about = (chunk(b"gAMA", struct.pack(">I", 45455)) + chunk(b"pHYs", struct.pack(">IIB", 2835, 2835, 1))
         + chunk(b"tEXt", b"Software\0www.inkscape.org"))
photo = picture(23 * big, 15 * big, 6, 8, extra=about, step=50 * big, seed=5)
put("p-chunks.png", photo)
lrng = random.Random(8)
layers = b""                                                         # as Fireworks keeps them: mostly empty
for i in range(2 if SMALL else 12):
    tile = bytearray(b"\0\xff\xff\xff" * (1 << (10 if SMALL else 14)))
    for _ in range(i % 4 * 6):
        at = lrng.randrange(len(tile) // 4 - 9) * 4
        tile[at:at + 32] = bytes(lrng.randrange(256) for _ in range(4)) * 8
    layers += chunk(b"mkBT", bytes(76) + zlib.compress(bytes(tile), 6))
put("p-layers.png", picture(23 * big, 15 * big, 6, 8, extra=layers, seed=6))
put("p-odd-chunks.png", picture(23 * big, 15 * big, 2, 8, step=1))
put("p-level0.png", picture(23 * big, 15 * big, 2, 8, level=0))
put("p-interlaced.png", picture(16, 8, 0, 8, interlace=1))           # not really, but says so
spare = painted(13, 9, 0, 1, 2)
spare[4] = bytes(spare[4][:-1]) + bytes([spare[4][-1] | 1])
put("p-spare-bits.png", picture(13, 9, 0, 1, 0, rows=spare))         # bits after the last pixel, not zero
put("p-spare-bits-filtered.png", picture(13, 9, 0, 1, 1, rows=spare))
put("p-many.zip", archive([("%d.png" % i, picture(12 + i, 12, *KINDS[i % len(KINDS)], seed=i // 2)) for i in range(6 * big)]))
put("p-twice.bin", b"before" + photo + photo + b"after")
at = photo.index(b"IDAT") - 4
size = struct.unpack(">I", photo[at:at + 4])[0] + 12
put("y-png-cut.png", photo[:len(photo) * 2 // 3])
put("y-png-no-end.png", photo[:-12])
put("y-png-apart.png", photo[:at + size] + chunk(b"tIME", bytes(7)) + photo[at + size:])   # data in two runs
put("y-png-empty.png", photo[:at] + chunk(b"IDAT", b"") + photo[at:])
put("y-png-size.png", photo[:16] + struct.pack(">I", 24) + photo[20:29] + struct.pack(">I", zlib.crc32(photo[12:16] + struct.pack(">I", 24) + photo[20:29])) + photo[33:])
wrong = bytearray(filtered(painted(21, 9, 2, 8, 3), 3, "least"))
wrong[64 * 4] = 5                                                    # no such filter
z = zlib.compress(bytes(wrong), 6)
put("y-png-filter.png", SIG + chunk(b"IHDR", struct.pack(">IIBBBBB", 21, 9, 8, 2, 0, 0, 0)) + chunk(b"IDAT", z) + chunk(b"IEND", b""))
z = z[:-1] + bytes([z[-1] ^ 1])
put("y-png-adler.png", SIG + chunk(b"IHDR", struct.pack(">IIBBBBB", 21, 9, 8, 2, 0, 0, 0)) + chunk(b"IDAT", z) + chunk(b"IEND", b""))

nrng = random.Random(6)


def noisy(w, h, kind, bits, how=0):
    """What a camera sees: smooth, and with noise. Of the filters only 0 to 2."""
    ch, wide = {0: 1, 2: 3, 4: 2, 6: 4}[kind], bits // 8
    out, up = b"", bytes(w * ch * wide)
    for y in range(h):
        row = bytearray()
        for x in range(w):
            light = 90 + 60 * (x * h + y * w) // (w * h) + nrng.randrange(9)
            for c in range(ch):
                v = 255 if ch % 2 == 0 and c == ch - 1 else light + 9 * c + nrng.randrange(4)
                row += bytes([v, nrng.randrange(256)][:wide])
        near = [bytes(len(row)), bytes(ch * wide) + row, up][how]
        out += bytes([how]) + bytes((a - b) & 255 for a, b in zip(row, near))
        up = row
    return (SIG + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, bits, kind, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(out, 6)) + chunk(b"IEND", b""))


# from 128 x 128 on there is a model for them; smaller ones, and drawings, are for the other
NOISY = [noisy(128, 128, 0, 8, 1), noisy(131, 127, 2, 8, 2), noisy(2, 8200, 2, 8, 1), noisy(150, 110, 6, 8, 1)]
if not SMALL:
    NOISY += [noisy(8200, 2, 2, 8), noisy(140, 119, 0, 16, 1), noisy(140, 119, 2, 16, 2), noisy(140, 119, 4, 8), noisy(140, 119, 6, 16)]
for i, p in enumerate(NOISY):
    put("n-%d.png" % i, p)
put("n-small.png", noisy(127, 129, 2, 8, 1))
put("n-mixed.zip", archive([("%d.png" % i, p) for i, p in enumerate([NOISY[1], photo, NOISY[1], NOISY[0], photo, NOISY[3]])]))
for i in range(8):                                                   # the fuzzers take these for photographs
    put("n-tiny-%d.png" % i, noisy(12, 9, (0, 2, 4, 6)[i // 2], 8 << i % 2, i % 3))

# ---------------- GIF, by encoders of different habits ----------------

grng = random.Random(44)


def lzw(px, bits, room=4096, clear=True, short=0, end=True, wipe=False, block=255, extra=b""):
    """The data of an image. room: codes in the table when it is thrown away, if `clear`;
    short: one code in so many stands for less than it could; wipe: also thrown away at the end."""
    out, acc, nacc = bytearray(), 0, 0
    stop, width = (1 << bits) + 1, bits + 1

    def put_code(c):
        nonlocal acc, nacc
        acc |= c << nacc
        nacc += width
        while nacc >= 8:
            out.append(acc & 255)
            acc >>= 8
            nacc -= 8

    table, told, made = {bytes([i]): i for i in range(1 << bits)}, stop, stop + 1
    put_code(stop - 1)
    at = 0
    while at < len(px):
        n = 1
        while at + n < len(px) and px[at:at + n + 1] in table:
            n += 1
        if short and n > 1 and grng.randrange(short) == 0:
            n -= 1
        put_code(table[px[at:at + n]])
        told += told < 4096                           # codes that a decoder knows by now
        if told == 1 << width and width < 12:
            width += 1
        if at + n < len(px) and made < 4096:
            table.setdefault(px[at:at + n + 1], made)
            made += 1
        at += n
        if clear and made >= room and at < len(px):
            put_code(stop - 1)
            table, told, made, width = {bytes([i]): i for i in range(1 << bits)}, stop, stop + 1, bits + 1
    if wipe:
        put_code(stop - 1)
        width = bits + 1
    if end:
        put_code(stop)
    if nacc:
        out.append(acc & 255)
    out += extra
    return bytes([bits]) + b"".join(bytes([len(out[i:i + block])]) + out[i:i + block] for i in range(0, len(out), block)) + b"\0"


def colours(n, seed):
    r = random.Random(seed)
    return b"".join(bytes([i * 255 // n, (i * 3 + r.randrange(9)) % 256, 255 - i * 200 // n]) for i in range(n))


def drawn(w, h, n, seed):
    """Flat areas, a slope and some noise, in n colours."""
    r = random.Random(seed)
    return bytes(((x // 11 + y // 9) * 5 if (x // 23 + y // 17) % 2 else (x + y) // 3 + r.randrange(3)) % n for y in range(h) for x in range(w))


def interlaced(px, w, h):
    return b"".join(px[y * w:y * w + w] for a, b in ((0, 8), (4, 8), (2, 4), (1, 2)) for y in range(a, h, b))


def gif(w, h, frames, bits=8, shared=True, tail=b"\x3b", sign=b"GIF89a"):
    """frames: (pixels, options of lzw, own colours, interlaced, the colour that is none)."""
    out = sign + struct.pack("<HHBBB", w, h, (0x80 | bits - 1) if shared else 0, 0, 0) + (colours(1 << bits, 1) if shared else b"")
    for i, (px, how, own, laced, none) in enumerate(frames):
        if none is not None or len(frames) > 1:
            out += b"\x21\xf9\x04" + bytes([1 if none is not None else 0, 7, 0, none or 0]) + b"\0"
        out += b"\x2c" + struct.pack("<HHHHB", 0, 0, w, h, (0x80 | bits - 1 if own else 0) | (0x40 if laced else 0))
        out += colours(1 << bits, 50 + i) if own else b""
        out += lzw(interlaced(px, w, h) if laced else px, max(2, bits), **how)
    return out + tail


GW, GH = (31, 13) if SMALL else (190, 141)
one = lambda px, how=None, **k: gif(GW, GH, [(px, how or {}, False, False, None)], **k)
gpx = drawn(GW, GH, 256, 1)
plain_gif = one(gpx)
put("g-plain.gif", plain_gif)
put("g-87.gif", one(gpx, sign=b"GIF87a"))
put("g-laced.gif", gif(GW, GH, [(gpx, {}, False, True, None)]))
put("g-own.gif", gif(GW, GH, [(gpx, {}, True, False, 3)], shared=False))
for b in (1, 2, 3, 4, 7):
    put("g-bits%d.gif" % b, one(drawn(GW, GH, 1 << b, b), bits=b))
put("g-kept-table.gif", one(gpx, {"clear": False}))
put("g-early.gif", one(gpx, {"room": 4095}))
put("g-often.gif", one(gpx, {"room": 700}))
put("g-short.gif", one(gpx, {"short": 90}))
put("g-no-end.gif", one(gpx, {"end": False}))
put("g-wipe.gif", one(gpx, {"wipe": True}))
put("g-block254.gif", one(gpx, {"block": 254}))
put("g-extra.gif", one(gpx, {"extra": b"\0"}))
put("g-odd-extra.gif", one(gpx, {"extra": b"\1\2"}))
put("g-no-lzw.gif", one(gpx, {"short": 1}))
moving = [bytearray(gpx) for _ in range(4)]
for i, f in enumerate(moving):
    for y in range(3, 9):
        f[y * GW + i * 5:y * GW + i * 5 + 9] = bytes([200 + i]) * 9
put("g-moving.gif", gif(GW, GH, [(bytes(f), {}, i == 2, i == 1, 9 if i else None) for i, f in enumerate(moving)],
                        tail=b"\x21\xfe\x0ccomment here\0\x21\xff\x0bNETSCAPE2.0\x03\1\0\0\0\x3b"))
put("g-mixed.gif", gif(GW, GH, [(gpx, {}, False, False, None), (gpx, {"extra": b"\5"}, True, False, None), (gpx, {}, False, False, None)]))
put("g-dot.gif", gif(1, 1, [(b"\0", {}, False, False, 0)], bits=1))
put("g-short-of-pixels.gif", one(gpx[:-5]))
put("g-tail.gif", plain_gif + grng.randbytes(500))
put("g-no-trailer.gif", plain_gif[:-1])
put("g-cut.gif", plain_gif[:len(plain_gif) * 2 // 3])
put("g-in.docx", archive([("word/document.xml", xml), ("word/media/image1.gif", plain_gif)], zipfile.ZIP_STORED))
put("g-twice.bin", plain_gif + plain_gif)
for i in range(4):
    b = bytearray(gif(GW, GH, [(bytes(f), {}, True, False, 1) for f in moving[:2]]))
    for _ in range(1 + i):
        b[grng.randrange(6, len(b))] ^= 1 << grng.randrange(8)
    put("g-flip%d.gif" % i, bytes(b))

# ---------------- a workbook ----------------


def sheet(rows, seed):
    """Columns that count, that repeat, that point to strings in order, and numbers."""
    r, names, out, price = random.Random(seed), 0, [], 100.0
    for y in range(1, rows + 1):
        price += r.randrange(-50, 51) / 100
        out.append('<row r="%d" spans="1:6"><c r="A%d"><v>%d</v></c><c r="B%d" s="4" t="s"><v>%d</v></c><c r="C%d" s="2"><v>%s</v></c>'
                   '<c r="D%d" t="s"><v>%d</v></c><c r="E%d" s="3"><f>C%d*2</f><v>%s</v></c>%s</row>'
                   % (y, y, 41000 + y, y, 9 + names, y, round(price, 2), y, r.randrange(4), y, y, round(price * 2, 2),
                      '<c r="F%d" s="5"/>' % y if y % 3 else ""))
        names += 1
    return ("<?xml version=\"1.0\"?><worksheet><sheetData>%s</sheetData></worksheet>" % "".join(out)).encode()


strings = "<sst>%s</sst>" % "".join("<si><t>%s</t></si>" % rng.choice(words).decode() for _ in range(9))
xlsx = archive([("xl/workbook.xml", b"<workbook><sheets><sheet name=\"One\"/></sheets></workbook>"), ("xl/sharedStrings.xml", strings.encode()),
                ("xl/worksheets/sheet1.xml", sheet(12 if SMALL else 900, 3)), ("xl/worksheets/sheet2.xml", sheet(5 if SMALL else 300, 4))])
put("x-sheet.xlsx", xlsx)
put("x-cut.xlsx", xlsx[:len(xlsx) * 3 // 4])

# records of 24 bytes, next to a workbook and next to something else
r, at, records = random.Random(5), 100000, b""
for i in range(40 if SMALL else 4000):
    at += r.randrange(-50, 60)
    records += struct.pack("<IiiiiI", i, at, at + r.randrange(20), at * 3, 100 + r.randrange(5), 0x11223344)
for name, main in (("x-records.xlsx", "xl/workbook.xml"), ("x-records.zip", "my/workbook.xml")):
    put(name, archive([(main, b"<workbook/>"), ("media/data.bin", records)]))

# ---------------- colour profiles ----------------

prng = random.Random(61)


def tag_lut(side, ins, outs, wide, seed):
    """A table of `ins` dimensions, smooth but for a little rounding, and its curves."""
    top, n = (65535 if wide else 255), side - 1
    r = random.Random(seed)
    def put_all(v):
        return struct.pack(">%d%s" % (len(v), "H" if wide else "B"), *v)
    curve = lambda m, g: [round(top * (x / (m - 1)) ** g) for x in range(m)]
    grid = []
    for p in range(side ** ins):
        at = [p // side ** (ins - 1 - d) % side / n for d in range(ins)]
        light = 1.0
        for d, x in enumerate(at):
            light *= 1 - x * (.45 + .1 * d) + .07 * x * x
        for c in range(outs):
            v = light * (1 - .2 * at[c % ins]) + .1 * c * at[(c + 1) % ins]
            grid.append(max(0, min(top, round(top * (v * 1.1 - .05)) + r.randrange(2))))
    head = struct.pack(">4s4xBBBx9i", b"mft2" if wide else b"mft1", ins, outs, side, *[65536 * (i % 4 == 0) for i in range(9)])
    long = 12 if wide and SMALL else 256                 # the fuzzers take no more than 6000 bytes
    sizes = struct.pack(">HH", long, long) if wide else b""
    return head + sizes + put_all(curve(long, 1.1) * ins) + put_all(grid) + put_all(curve(long, .9) * outs)


def tag_curve(n, gamma):
    return struct.pack(">4s4xI", b"curv", n) + struct.pack(">%dH" % n, *[round(65535 * (x / (n - 1)) ** gamma) for x in range(n)])


def profile(tags, space=b"RGB ", sign=b"acsp"):
    """tags: (name, data), or (name, the name of the tag whose data it shares)."""
    at, body, where = 132 + 12 * len(tags), b"", {}
    for name, d in tags:
        if d in where:
            where[name] = where[d]
            continue
        where[name] = (at + len(body), len(d))
        body += d + bytes(-len(d) % 4)
    table = b"".join(struct.pack(">4sII", name, *where[name]) for name, _ in tags)
    head = struct.pack(">I4sI4s4s4s12x4s", at + len(body), b"none", 0x02100000, b"prtr", space, b"Lab ", sign)
    return head + bytes(128 - len(head)) + struct.pack(">I", len(tags)) + table + body


def app2(p, sizes=(65519,), order=None):
    """The segments of a JPEG that hold a profile, of these sizes, the last for all that follow."""
    parts, at = [], 0
    while at < len(p):
        l = sizes[min(len(parts), len(sizes) - 1)]
        parts.append(p[at:at + l])
        at += l
    return b"".join(b"\xff\xe2" + struct.pack(">H", len(parts[i]) + 16) + b"ICC_PROFILE\0" + bytes([i + 1, len(parts)]) + parts[i]
                    for i in (order or range(len(parts))))


said = (b"desc", b"desc\0\0\0\0\0\0\0\x0ca profile\0\0")
if SMALL:
    print_profile = profile([said, (b"A2B0", tag_lut(3, 4, 3, True, 1)), (b"A2B2", b"A2B0"), (b"B2A0", tag_lut(5, 3, 4, False, 2))], b"CMYK")
    screen_profile = profile([said, (b"rTRC", tag_curve(64, 2.2)), (b"gTRC", b"rTRC")])
else:
    print_profile = profile([said, (b"A2B0", tag_lut(9, 4, 3, True, 1)), (b"A2B2", b"A2B0"), (b"A2B1", tag_lut(9, 4, 3, True, 2)),
                             (b"B2A0", tag_lut(17, 3, 4, False, 3)), (b"B2A1", tag_lut(17, 3, 4, False, 4)), (b"gamt", tag_lut(17, 3, 1, False, 5))], b"CMYK")
    screen_profile = profile([said, (b"rTRC", tag_curve(1024, 2.2)), (b"gTRC", b"rTRC"), (b"bTRC", b"rTRC")])
cut = 400 if SMALL else 65519
with_profile = lambda segments: base[:2] + segments + base[2:]
put("i-none.jpg", with_profile(b""))
put("i-print.icc", print_profile)
put("i-screen.icc", screen_profile)
put("i-print.jpg", with_profile(app2(print_profile, (cut,))))
put("i-screen.jpg", with_profile(app2(screen_profile)))
put("i-uneven.jpg", with_profile(app2(print_profile, (cut, 300, cut - 5))))
put("i-odd-cut.jpg", with_profile(app2(print_profile, (cut - 1,))))           # in the middle of a number
put("i-twice.bin", b"first" + print_profile + b"and then" + print_profile)
put("i-in.docx", archive([("word/document.xml", xml), ("word/media/a.jpg", with_profile(app2(print_profile, (cut,)))),
                          ("word/media/b.jpg", with_profile(app2(print_profile, (cut,))))]))
put("i-in.png", SIG + chunk(b"IHDR", struct.pack(">IIBBBBB", 9, 5, 8, 2, 0, 0, 0)) + chunk(b"iCCP", b"icc\0\0" + zlib.compress(screen_profile))
    + chunk(b"IDAT", zlib.compress(bytes(28 * 5))) + chunk(b"IEND", b""))
# what programs write into nearly every file: XMP, EXIF and the resources of Photoshop
app = lambda mark, d: bytes([255, mark]) + struct.pack(">H", len(d) + 2) + d
put("m-notes.jpg", with_profile(
    app(0xE1, b"Exif\0\0MM\0*\0\0\0\x08\0\2\1\x12\0\3\0\0\0\1\0\1\0\0\1(\0\3\0\0\0\1\0\2\0\0\0\0\0\0")
    + app(0xED, b"Photoshop 3.0\0" + b"".join(b"8BIM" + struct.pack(">HHI", i, 0, len(d)) + d for i, d in (
        (0x3ED, b"\0H\0\0\0\1\0\2\0H\0\0\0\1\0\2"), (0x40D, b"\0\0\0\x1e"), (0x419, b"\0\0\0\x1e"), (0x40A, b"\0\0"), (0x414, b"\0\0\0\1"))))
    + app(0xE1, b"http://ns.adobe.com/xap/1.0/\0<?xpacket begin=\"\xef\xbb\xbf\" id=\"W5M0MpCehiHzreSzNTczkc9d\"?> <x:xmpmeta xmlns:x=\"adobe:ns:meta/\">"
          b" <rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\"> <rdf:Description rdf:about=\"\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
          b" <dc:title> <rdf:Alt> <rdf:li xml:lang=\"x-default\">A garden</rdf:li> </rdf:Alt> </dc:title> </rdf:Description> </rdf:RDF> </x:xmpmeta>"
          + (b" " * 100 + b"\n") * 20 + b"<?xpacket end=\"w\"?>")))
# what is no profile, or not all of one, or lies about itself
pieces = -(-len(print_profile) // cut)
put("i-missing.jpg", with_profile(app2(print_profile, (cut,), range(pieces - 1))))
put("i-mixed-up.jpg", with_profile(app2(print_profile, (cut,), range(pieces - 1, -1, -1))))
put("i-unsigned.icc", profile([said, (b"A2B0", tag_lut(5, 3, 3, False, 1))], sign=b"none"))
put("i-cut.icc", print_profile[:len(print_profile) * 2 // 3])
put("i-cut-head.icc", print_profile[:140])
put("i-head-only.icc", print_profile[:40] + bytes(100))
for name, where, what in (("count", 128, b"\xff\xff\xff\xff"), ("offset", 148, b"\xff\xff\xff\xf0"), ("length", 152, b"\xff\xff\xff\xf0"),
                          ("size", 0, b"\0\0\0\x90"), ("overlap", 160, print_profile[148:151] + bytes([print_profile[151] + 8]))):
    put("i-%s.icc" % name, print_profile[:where] + what + print_profile[where + len(what):])
first = struct.unpack(">I", print_profile[148:152])[0]
for i, (where, v) in enumerate(((8, 0), (8, 15), (9, 0), (9, 255), (10, 0), (10, 1), (10, 255), (48, 255), (50, 255), (51, 7))):
    b = bytearray(print_profile)
    b[first + where] = v
    put("i-lie%d.icc" % i, bytes(b))
for i in range(4):
    b = bytearray(print_profile if i % 2 else screen_profile)
    for _ in range(3 ** i):
        b[prng.randrange(len(b))] ^= 1 << prng.randrange(8)
    put("i-flip%d.icc" % i, bytes(b))
