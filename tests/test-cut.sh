#!/bin/sh
# test-cut.sh — some rows of an archived table, without reading the rest of it.
# Run from the repo root (make test).
set -e

DREA=${DREA:-./drea}
TD="$(mktemp -d)"
trap 'rm -rf "$TD"' EXIT
python3 - "$DREA" "$TD" <<'PY'
import os, random, struct, subprocess, sys, zlib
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
    x = struct.pack("<IIQIII", 0x58495244, 1, len(lie), zlib.crc32(lie[:36 + 4 * nb]), 1, nb)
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
print("ALL CUT TESTS PASSED")
PY
