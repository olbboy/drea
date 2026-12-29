#!/bin/sh
# test-cut.sh — some rows of an archived table, without reading the rest of it.
# Run from the repo root (make test).
set -e

DREA=${DREA:-./drea}
TD="$(mktemp -d)"
trap 'rm -rf "$TD"' EXIT
python3 - "$DREA" "$TD" <<'PY'
import datetime, math, os, random, struct, subprocess, sys, zlib
from concurrent.futures import ThreadPoolExecutor
drea, td = sys.argv[1:]
r = random.Random(7)


def p(name):
    return os.path.join(td, name)


def read(name):
    with open(p(name), "rb") as f:
        return f.read()


def write(name, data):
    with open(p(name), "wb") as f:
        f.write(data)


def run(*args):
    """-> what it says; anything but 0 and 1 or 2 is a crash"""
    x = subprocess.run([drea, *args], capture_output=True, text=True, timeout=120)
    assert x.returncode in (0, 1, 2), (args, x.returncode, x.stderr)
    return x.returncode, x.stderr


def done(*args):
    rc, said = run(*args)
    assert rc == 0, (args, said)
    return said


def refused(*args, says="", out="out"):
    rc, said = run(*args)
    assert rc != 0 and says in said, (args, rc, said)
    assert not os.path.exists(p(out)), "%s left an output behind" % (args,)


def cut(name, a, b, *more, out="out"):
    done("cut", "-q", "--rows", "%s:%s" % (a, b), *more, p(name), p(out))
    got = read(out)
    os.remove(p(out))
    return got


def ok(what):
    print("ok: " + what)


# three columns that do not look like one, in three blocks of 65,536 rows
N, C = 150000, 3
rows, at = [], [2000, 900000, -40]
for i in range(N):
    at = [at[0] + r.randrange(-3, 4), at[1] + r.randrange(-90, 91), at[2] + r.randrange(-1, 2)]
    rows += [at[0] / 10, at[1] / 100, at[2] / 2]
raw = struct.pack("<%dd" % len(rows), *rows)
ROW = C * 8
write("t.f64", raw)
done("c", "-q", p("t.f64"), p("t.drea"))
before = read("t.drea")
blocks = struct.unpack_from("<I", before, 24)[0]
assert blocks == 3, blocks

refused("cut", "-c", "3", "--rows", "0:1", p("t.drea"), p("out"), says="drea index")
said = done("index", p("t.drea"))           # how it was coded is a hint, not the shape of the table
assert "coded in columns of 3" in said and "-c" in said, said
refused("cut", "--rows", "0:1", p("t.drea"), p("out"), says="-c")
assert cut("t.drea", 5, 9, "-c", "3") == raw[5 * ROW:9 * ROW]
said = done("index", "-c", "3", p("t.drea"))
assert "columns=3" in said and "rows=150000" in said, said
assert read("t.drea") == before and os.path.getsize(p("t.drea.idx")) < 100
ok("an index beside the archive, which stays as it was")

edge = 65536
ranges = [(0, 1), (0, N), (N - 1, N), (edge - 1, edge), (edge, edge + 1), (edge - 1, edge + 1), (edge, 2 * edge), (100, 140000)]
for a, b in ranges + [sorted(r.sample(range(N + 1), 2)) for _ in range(20)]:
    for t in "1", "4":
        assert cut("t.drea", a, b, "-t", t) == raw[a * ROW:b * ROW], (a, b)
assert cut("t.drea", "", 10) == raw[:10 * ROW] and cut("t.drea", N - 10, "") == raw[-10 * ROW:]
ok("rows from anywhere, within a block and across them")

for bad in ("5:5", "6:5", "0:150001", "150000:", "-1:5", "1:-5", "5", "a:b", "1:2:3", "1:2x", " 1:2", ":99999999999999999999", "", "+1:2"):
    refused("cut", "--rows", bad, p("t.drea"), p("out"))
refused("cut", p("t.drea"), p("out"))
for bad in ("0", "-1", "x", "99999999999"):
    refused("cut", "-c", bad, "--rows", "0:1", p("t.drea"), p("out"))
refused("d", "--rows", "0:1", p("t.drea"), p("out"))
refused("d", "-c", "3", p("t.drea"), p("out"))
ok("a range that is not there is refused, and so are options out of place")

for target in ("t.drea", "t.drea.idx"):
    was = read(target)
    rc, said = run("cut", "--rows", "0:1", p("t.drea"), p(target))
    assert rc != 0 and read(target) == was, target
ok("neither the archive nor its index is written over")

# -x, whose blocks are other ones; one column; a last row cut short; a stray tail
short = raw[:30000 * ROW]
write("x.f64", short)
done("c", "-q", "-x", "-b", "1", "-k", "ts", p("x.f64"), p("x.drea"))
assert "coded in columns of 3" in done("index", p("x.drea"))
done("index", "-q", "-c", "3", p("x.drea"))
for a, b in ((0, 5), (12345, 12400), (29999, 30000)):
    assert cut("x.drea", a, b) == short[a * ROW:b * ROW]
one = struct.pack("<200000d", *(1000 + i % 777 / 8 for i in range(200000)))
write("one.f64", one)
done("c", "-q", p("one.f64"), p("one.drea"))
done("index", "-q", p("one.drea"))
refused("cut", "--rows", "0:1", p("one.drea"), p("out"), says="-c")
assert cut("one.drea", 70000, 140000, "-c", "1") == one[70000 * 8:140000 * 8]
assert cut("one.drea", 7000, 14001, "-c", "2") == one[7000 * 16:14001 * 16]
assert "columns=4" in done("index", "-c", "4", p("one.drea"))
assert cut("one.drea", 1, 3) == one[32:96]
for name, data in (("stray", raw + b"abc"), ("half", raw[:-8])):
    write(name + ".f64", data)
    done("c", "-q", p(name + ".f64"), p(name + ".drea"))
    done("index", "-q", "-c", "3", p(name + ".drea"))
    last = len(data) // ROW
    assert cut(name + ".drea", last - 1, last) == data[(last - 1) * ROW:last * ROW]
    refused("cut", "--rows", "0:%d" % (last + 1), p(name + ".drea"), p("out"))
ok("-x archives, a single column, and files that end inside a row")

four = struct.pack("<200000d", *(v + i // 4 for i in range(200000) for v in ((1, 5000, 2, 9000)[i % 4],)))
write("four.f64", four)                     # a single column that repeats every four
done("c", "-q", p("four.f64"), p("four.drea"))
done("index", "-q", p("four.drea"))
refused("cut", "--rows", "10:11", p("four.drea"), p("out"), says="-c")
assert cut("four.drea", 10, 11, "-c", "1") == four[80:88]
ok("a guess at the columns never decides what a row is")

write("empty.f64", b"")
done("c", "-q", p("empty.f64"), p("empty.drea"))
done("index", "-q", "-c", "1", p("empty.drea"))
refused("cut", "--rows", "0:1", p("empty.drea"), p("out"))
write("text", b"not numbers at all " * 500)
done("c", "-q", "-k", "lz", p("text"), p("text.drea"))
refused("index", p("text.drea"), out="text.drea.idx")
refused("index", p("t.f64"), out="t.f64.idx")
ok("only tables and columns of numbers have rows")

# damage: only what is read counts, and what is read is always checked
sizes = struct.unpack_from("<3I", before, 36)
starts = [48, 48 + sizes[0], 48 + sizes[0] + sizes[1]]
idx = read("t.drea.idx")


def with_index(name, data, index=idx):
    write(name, data)
    write(name + ".idx", index)


hurt = bytearray(before)
hurt[starts[1] + sizes[1] // 2] ^= 4
with_index("hurt.drea", bytes(hurt))
assert cut("hurt.drea", 0, edge) == raw[:edge * ROW]
assert cut("hurt.drea", 2 * edge, N) == raw[2 * edge * ROW:]
refused("cut", "--rows", "0:%d" % (edge + 1), p("hurt.drea"), p("out"))
was = read("hurt.drea.idx")
rc, said = run("index", "-c", "3", p("hurt.drea"))
assert rc != 0 and read("hurt.drea.idx") == was, said
ok("the other blocks are not read: damage there does not matter, here it does")

# another archive of the very same size and number of blocks: only the head tells
other = bytearray(before)
other[16] ^= 1
with_index("other.drea", bytes(other))
refused("cut", "--rows", "0:1", p("other.drea"), p("out"), says="drea index")
for data in (before[:-1], before + b"\0"):
    with_index("long.drea", data)
    refused("cut", "--rows", "0:1", p("long.drea"), p("out"), says="drea index")
for i in range(len(idx)):
    bad = bytearray(idx)
    bad[i] ^= 1 << r.randrange(8)
    with_index("i.drea", before, bytes(bad))
    refused("cut", "--rows", "0:1", p("i.drea"), p("out"))
    write("i.drea.idx", idx[:i])
    refused("cut", "--rows", "0:1", p("i.drea"), p("out"))
write("i.drea.idx", idx + b"\0")
refused("cut", "--rows", "0:1", p("i.drea"), p("out"))
ok("an index of another archive, or a damaged one, is refused")

# a head that claims more numbers than the blocks hold, with CRCs that agree
for n in (0, 99, edge):
    plain = one[:n * 8]
    write("lie.f64", plain)
    done("c", "-q", "-k", "ts", p("lie.f64"), p("lie.drea"))
    lie = bytearray(read("lie.drea"))
    struct.pack_into("<Q", lie, 8, n * 8 + 8)
    struct.pack_into("<I", lie, 16, zlib.crc32(plain + bytes(8)))
    struct.pack_into("<I", lie, 28, 8)
    lie += bytes(8)
    nb = struct.unpack_from("<I", lie, 24)[0]
    x = struct.pack("<IIQIIIII", 0x58495244, 2, len(lie), zlib.crc32(lie[:36 + 4 * nb]), 1, nb, 0, 0)
    x += b"".join(struct.pack("<I", zlib.crc32(plain)) for _ in range(nb))
    with_index("lie.drea", bytes(lie), x + struct.pack("<I", zlib.crc32(x)))
    refused("cut", "--rows", "%d:%d" % (n, n + 1), p("lie.drea"), p("out"))
    assert run("index", "-c", "1", p("lie.drea"))[0] != 0
ok("a head that promises more rows than there are is refused")

write("self.drea", before)
os.link(p("self.drea"), p("self.drea.idx"))     # MSYS2 makes a copy of what a symbolic link is to
assert os.path.samefile(p("self.drea"), p("self.drea.idx"))
assert run("index", "-c", "3", p("self.drea"))[0] != 0 and read("self.drea") == before
ok("an index that is the archive by another name does not destroy it")


def attempt(n):
    name, source, whole = ("t", before, raw) if n % 2 else ("x", read("x.drea"), short)
    q = random.Random(n)
    d = bytearray(source)
    for _ in range(q.choice((1, 1, 8))):
        d[q.randrange(len(d)) if n % 3 else q.randrange(60)] ^= 1 << q.randrange(8)
    a, b = sorted(q.sample(range(len(whole) // ROW + 1), 2))
    arc, out = "d%d.drea" % n, "d%d.out" % n
    with_index(arc, bytes(d), read(name + ".drea.idx"))
    rc, _ = run("cut", "-q", "-t", "14"[n % 2], "--rows", "%d:%d" % (a, b), p(arc), p(out))
    if rc == 0:
        assert read(out) == whole[a * ROW:b * ROW], "wrong rows from damage %d" % n
    else:
        assert not os.path.exists(p(out)), "refused, and still an output"
    for f in (arc, arc + ".idx", out):
        if os.path.exists(p(f)):
            os.remove(p(f))
    return rc != 0


with ThreadPoolExecutor(os.cpu_count()) as pool:
    n = list(pool.map(attempt, range(240)))
print("   %d of %d damaged archives refused, the rest gave the right rows" % (sum(n), len(n)))
ok("damage never yields wrong rows")

# --- by time ---
DAY, T0 = 86400, 1767225600                    # 2026-01-01T00:00Z
assert T0 == int(datetime.datetime(2026, 1, 1, tzinfo=datetime.timezone.utc).timestamp())


def table(name, times, *more, cols=3, coded=()):
    """a table with its time in column 1 -> its rows, as bytes"""
    q = random.Random(name)
    v, out = [100.0] * cols, []
    for t in times:
        v = [x + q.randrange(-9, 10) / 10 for x in v]
        v[1] = t
        out.append(struct.pack("<%dd" % cols, *v))
    write(name + ".f64", b"".join(out))
    done("c", "-q", "-k", "ts", *coded, p(name + ".f64"), p(name + ".drea"))
    done("index", "-q", "-c", str(cols), *more, p(name + ".drea"))
    return out


def between(name, lo, hi, *more):
    args = (["--from", lo] if lo is not None else []) + (["--to", hi] if hi is not None else [])
    done("cut", "-q", *args, *more, p(name + ".drea"), p("out"))
    got = read("out")
    os.remove(p("out"))
    return got


def none(name, lo, hi, *more, says=""):
    refused("cut", "--from", lo, "--to", hi, *more, p(name + ".drea"), p("out"), says=says)


def right(rows, times, lo, hi):
    return b"".join(x for x, t in zip(rows, times) if lo <= t < hi)


times = [T0 + 60 * i for i in range(150000)]   # a minute apart, 104 days
rows = table("time", times, "--time", "1:s")
for a, b, lo, hi in (("2026-01-01", "2026-01-02", 0, DAY), ("2026-02-10", "2026-02-20", 40 * DAY, 50 * DAY),
                     ("2026-02-15T06:30", "2026-02-15T06:31", 45 * DAY + 23400, 45 * DAY + 23460),
                     ("2026-02-15 06:29:30", "2026-02-15T06:32:00.5Z", 45 * DAY + 23370, 45 * DAY + 23520.5),
                     ("2026-02-15T00:00+07:00", "2026-02-16+07:00", 45 * DAY - 25200, 46 * DAY - 25200),
                     ("2025-01-01", "2026-01-01T00:01", 0, 60), (None, "2026-01-03", 0, 2 * DAY),
                     ("2026-04-14", None, 103 * DAY, 200 * DAY), ("1970-01-01", "2199-12-31", 0, 1e12)):
    for t in "1", "4":
        assert between("time", a, b, "-t", t) == right(rows, times, T0 + lo, T0 + hi), (a, b)
said = done("index", "-c", "3", "--time", "1:s", p("time.drea"))
assert "2026-01-01T00:00:00Z" in said and "2026-04-15T03:59:00Z" in said, said
assert "rows=1440" in done("cut", "--from", "2026-01-05", "--to", "2026-01-06", p("time.drea"), p("out"))
os.remove(p("out"))
assert cut("time.drea", 7, 9) == rows[7] + rows[8]
ok("rows from one time up to another, with and without a zone")

none("time", "2025-01-01", "2025-02-01", says="2026-01-01T00:00:00Z")      # says what there is
none("time", "2026-01-02", "2026-01-02")
none("time", "2026-01-03", "2026-01-02")
for bad in ("2026-02-30", "2026-13-01", "2026-1-1", "2026", "1767225600", "2026-01-01T24:00", "2026-01-01T10", "2026-01-01T10:60",
            "2026-01-01T10:00:60", "2026-01-01x", "2026-01-01T10:00+7", "2026-01-01T10:00+25:00", "2026-01-01T10:00.5", "", "x",
            "2026-01-01T10:00:00.", "2026-01-01T", "0000-01-01", "9999-01-01", "2025-02-29", "2026-01-01T10:00:00.1234567890"):
    none("time", bad, "2030-01-01")
    refused("cut", "--from", "2024-02-29", "--to", bad, p("time.drea"), p("out"))
none("time", "2026-01-01", "2026-01-02", "--rows", "0:1")
none("time", "2026-01-01", "2026-01-02", "-c", "6")
none("t", "2026-01-01", "2026-01-02", says="--time")
for bad in ("3:s", "1:h", "1:", "x:s", "-1:s", "1:s:s", ":s", "", "1:sx", "99999999999:s"):
    rc, _ = run("index", "-c", "3", "--time", bad, p("time.drea"))
    assert rc != 0, bad
assert run("index", "--time", "1:s", p("time.drea"))[0] != 0       # which column 1, without -c?
refused("d", "--from", "2026-01-01", p("time.drea"), p("out"))
refused("cut", "--time", "1:s", "--rows", "0:1", p("time.drea"), p("out"))
ok("dates that are none, and options that do not go together, are refused")

for unit, per in (("ms", 1e3), ("us", 1e6), ("ns", 1e9)):
    ts = [float((T0 * 10 + i) * int(per) // 10) for i in range(70000)]     # ten a second
    x = table("unit", ts, "--time", "1:" + unit)
    assert between("unit", "2026-01-01T01:00:00.3", "2026-01-01T01:00:01.100000000") == b"".join(x[36003:36011]), unit
ts = [(T0 * 10 + i) / 10 for i in range(70000)]
x = table("unit", ts, "--time", "1:s")
assert between("unit", "2026-01-01T01:00:00.3", "2026-01-01T01:00:01.1") == b"".join(x[36003:36011])
old = [float(-86400 * 365 + 3600 * i) for i in range(3000)]                # before 1970
x = table("old", old, "--time", "1:s")
assert between("old", "1969-02-01", "1969-02-02T00:00:00.5") == right(x, old, -86400 * 334, -86400 * 333 + .5)
count = [i / 4 for i in range(70000)]
x = table("count", count, "--time", "1")
assert between("count", "-5", "2.5") == b"".join(x[:10]) and between("count", "17000", "1.7001e4") == b"".join(x[68000:68004])
for bad in ("2026-01-01", "0x10", "nan", "inf", "1 ", "1,5"):
    none("count", bad, "1e9")
ok("seconds to nanoseconds, times before 1970, and plain counts")

# clocks that are set back, stop, or say nothing; rows that lie across blocks
odd = [T0 + 60.0 * i for i in range(150000)]
odd[70000:] = [t - 7200 * 60 for t in odd[70000:]]
odd[100] = odd[90000] = float("nan")
odd[101], odd[102] = float("inf"), float("-inf")
odd[140000] = float(T0 + 30)                   # one row far from its time
x = table("odd", odd, "--time", "1:s")
for a, b, lo, hi in (("2026-02-15", "2026-02-18", 45 * DAY, 48 * DAY), ("2026-01-01", "2026-01-02", 0, DAY), (None, "2026-01-02", -1e10, DAY), ("2026-04-01", None, 90 * DAY, 1e10)):
    want = b"".join(r for r, t in zip(x, odd) if math.isfinite(t) and T0 + lo <= t < T0 + hi)
    assert between("odd", a, b) == want, (a, b)
wide = [T0 + 60.0 * i for i in range(40000)]
for coded in ((), ("-x", "-b", "1")):
    x = table("wide", wide, "--time", "1:s", cols=5, coded=coded)
    flat = b"".join(x)
    for c, name in ((5, "wide"),):
        for _ in range(12):
            a, b = sorted(r.sample(range(40000), 2))
            f = [datetime.datetime.fromtimestamp(T0 + 60 * k, datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M") for k in (a, b)]
            assert between(name, *f) == flat[a * 40:b * 40]
# columns drea did not see: blocks of 65,536 numbers, which rows of 3 do not fill
q = random.Random(5)
flat = [q.random() * 2e9 for _ in range(600000)]
write("noise.f64", struct.pack("<600000d", *flat))
done("c", "-q", p("noise.f64"), p("noise.drea"))
assert struct.unpack_from("<I", read("noise.drea"), 20)[0] % 24, "blocks of whole rows: this tests nothing"
done("index", "-q", "-c", "3", "--time", "2", p("noise.drea"))
noise = read("noise.f64")
for lo, hi in ((0, 1e6), (1e9, 1.001e9), (0, 3e9)):
    assert between("noise", str(lo), str(hi)) == b"".join(noise[i * 24:i * 24 + 24] for i in range(200000) if lo <= flat[i * 3 + 2] < hi)
for a, b in ((21844, 21847), (65535, 131073), (0, 200000)):
    assert cut("noise.drea", a, b) == noise[a * 24:b * 24]
done("index", "-q", "-c", "150000", "--time", "149999", p("noise.drea"))   # a row longer than two blocks
assert between("noise", str(flat[299999]), str(flat[299999] + 1e-3)) == noise[1200000:2400000]
# the time last, or first, in rows that lie across an edge; drea sees no columns in these
for cols, col in ((13, 12), (1000, 0), (1000, 999)):
    n = 600000 // cols
    v = flat[:n * cols]
    v[col::cols] = [float(i) for i in range(n)]
    write("edge.f64", struct.pack("<%dd" % len(v), *v))
    done("c", "-q", "-k", "ts", p("edge.f64"), p("edge.drea"))
    size = struct.unpack_from("<I", read("edge.drea"), 20)[0]
    assert size % (cols * 8), "blocks of whole rows: this tests nothing"
    done("index", "-q", "-c", str(cols), "--time", str(col), p("edge.drea"))
    whole = read("edge.f64")
    for k in range(1, len(whole) // size + 1):
        for i in range(k * size // (cols * 8) - 1, k * size // (cols * 8) + 2):
            if i < n:
                assert between("edge", str(i), str(i + 1)) == whole[i * cols * 8:(i + 1) * cols * 8], (cols, col, i)
# Row 65 lies across the first edge and is wanted; row 270 is within block 4, which row
# 262 ends in, with its time in block 3, not read: that of row 65 may not stand in for it.
# (Column 100, so that the start of row 131, where block 1 ends, does not cover it up.)
v = flat[:]
v[100::1000] = [float(i in (65, 270)) for i in range(600)]
write("edge.f64", struct.pack("<600000d", *v))
done("c", "-q", "-k", "ts", p("edge.f64"), p("edge.drea"))
assert struct.unpack_from("<I", read("edge.drea"), 20)[0] == 524288
done("index", "-q", "-c", "1000", "--time", "100", p("edge.drea"))
whole = read("edge.f64")
assert between("edge", "1", "2") == whole[65 * 8000:66 * 8000] + whole[270 * 8000:271 * 8000]
ok("clocks set back, holes, and rows across blocks: every row in the span, no other")

write("keep", b"what was here")
rc, said = run("cut", "--from", "2020-01-01", "--to", "2020-01-02", p("time.drea"), p("keep"))
assert rc != 0 and read("keep") == b"what was here", said
ok("a span without rows leaves alone what is there")

good, idx = read("time.drea"), read("time.drea.idx")
sizes = struct.unpack_from("<3I", good, 36)
bad = bytearray(good)
bad[48 + sizes[0] + 50] ^= 1                   # the second block: 15 February to 2 April
with_index("t2.drea", bytes(bad), idx)
assert between("t2", "2026-01-01", "2026-02-01") == right(rows, times, T0, T0 + 31 * DAY)
none("t2", "2026-02-20", "2026-02-21")
for i in list(range(60)) + r.sample(range(60, len(idx)), min(40, len(idx) - 60)):
    b = bytearray(idx)
    b[i] ^= 1 << r.randrange(8)
    with_index("t3.drea", good, bytes(b))
    none("t3", "2026-01-01", "2026-01-02")
    write("t3.drea.idx", idx[:i])
    none("t3", "2026-01-01", "2026-01-02")
ok("only the blocks of that time are read, and a damaged index is refused")
print("ALL CUT TESTS PASSED")
PY
