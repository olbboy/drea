#!/bin/sh
# test-base.sh — a model as what it differs by from the one it was trained from:
# drea c --base. Every kind of value, tensors that moved, grew or are missing, and
# a base that is missing, another, or changed. Run from the repo root (make test).
set -e

DREA=${DREA:-./drea}
TD="$(mktemp -d)"
trap 'rm -rf "$TD"' EXIT
PASS=0
ok()   { PASS=$((PASS+1)); echo "ok: $1"; }
fail() { echo "FAIL: $1"; exit 1; }
size() { wc -c < "$1" | tr -d ' '; }
# refused: a command that has to fail by itself (not by a signal or a sanitizer), say $1, and leave no $TD/no
refused() {
    want=$1; shift; rm -f "$TD/no"; rc=0
    "$@" > "$TD/said" 2>&1 || rc=$?
    { [ $rc = 1 ] || [ $rc = 2 ]; } || fail "exit $rc from: $*"
    grep -q -- "$want" "$TD/said" || fail "no '$want' from: $* ($(cat "$TD/said"))"
    [ ! -e "$TD/no" ] || fail "a file was left by: $*"
}

python3 tests/gen_base.py "$TD/in"
I="$TD/in"
cat > "$TD/methods.py" <<'EOF'
import struct, sys
a = open(sys.argv[1], "rb").read()
blocks, = struct.unpack("<I", a[24:28])
meta, = struct.unpack("<I", a[32:36])
at, found = 36 + meta + 4 * blocks, set()
for k in range(blocks):
    n, = struct.unpack("<I", a[36 + meta + 4 * k:40 + meta + 4 * k])
    found.add(a[at])
    at += n
print("%d: %s" % (a[4], " ".join(str(m) for m in sorted(found))))
EOF
methods() { python3 "$TD/methods.py" "$1"; }

for t in "$I"/*.tuned; do
    n=$(basename "$t" .tuned)
    for x in "" -x "-b 1"; do
        $DREA c -q --no-verify $x --base "$I/$n.base" "$t" "$TD/a" || fail "$n $x"
        $DREA d -q --base "$I/$n.base" "$TD/a" "$TD/o" 2>"$TD/said" || {
            # an archive that has no use for the base does not take one
            [ "$(methods "$TD/a" | cut -c1)" = 3 ] && $DREA d -q "$TD/a" "$TD/o" || fail "$n $x does not come back: $(cat "$TD/said")"; }
        cmp -s "$t" "$TD/o" || fail "$n $x comes back as something else"
        $DREA c -q --no-verify $x -k bf16 "$t" "$TD/alone" || fail "$n $x alone"
        [ "$(size "$TD/a")" -le $(($(size "$TD/alone") * 1001 / 1000 + 64)) ] || fail "$n $x: $(size "$TD/a") with the base, $(size "$TD/alone") without"
    done
done
ok "$(ls "$I"/*.tuned | wc -l | tr -d ' ') pairs come back byte for byte, none larger than without the base"

# most: a pair, and how many percent of its size the archive may take
most() {
    $DREA c -q --base "$I/$1.base" "$I/$1.tuned" "$TD/a" || fail "$1"
    [ "$(methods "$TD/a" | cut -c1)" = 4 ] || fail "$1: $(methods "$TD/a")"
    [ $(($(size "$TD/a") * 100)) -le $(($(size "$I/$1.tuned") * $2)) ] || fail "$1: $(size "$I/$1.tuned") -> $(size "$TD/a") bytes"
}
most nudged 30; most same 2; most more-rows 38; most fewer-rows 30; most mixed 38; most several-blocks 30; most beside 20
ok "what is near its base takes a third, also with rows added or taken away, in another order, and between other tensors"

for n in unrelated other-names other-shape; do
    $DREA c -q --base "$I/$n.base" "$I/$n.tuned" "$TD/a" 2>/dev/null && $DREA c -q -k bf16 "$I/$n.tuned" "$TD/alone" && cmp -s "$TD/a" "$TD/alone" || fail "$n"
done
$DREA c "$TD/in/unrelated.tuned" --base x "$TD/a" 2>/dev/null && fail "an option after the names"
$DREA c --base "$I/unrelated.base" "$I/unrelated.tuned" "$TD/a" 2>&1 | grep -q "no use" || fail "not told that the base is of no use"
if ln -s "$TD/elsewhere" "$TD/sym" 2>/dev/null && [ -L "$TD/sym" ]; then
    $DREA c -q --base "$I/unrelated.base" "$I/unrelated.tuned" "$TD/sym" && [ -L "$TD/sym" ] && $DREA v -q "$TD/elsewhere" "$I/unrelated.tuned" || fail "through a link"
fi
ok "a base of no use is said to be, and the archive is the one without it"

$DREA c -q -b 1 -t 1 --base "$I/several-blocks.base" "$I/several-blocks.tuned" "$TD/a" && $DREA c -q -b 1 -t 18 --base "$I/several-blocks.base" "$I/several-blocks.tuned" "$TD/b" &&
    cmp -s "$TD/a" "$TD/b" && $DREA d -q -t 1 --base "$I/several-blocks.base" "$TD/a" "$TD/o" && cmp -s "$TD/o" "$I/several-blocks.tuned" || fail "threads"
$DREA t -q --base "$I/several-blocks.base" "$TD/a" && $DREA v -q --base "$I/several-blocks.base" "$TD/a" "$I/several-blocks.tuned" || fail "t and v"
refused "" $DREA v -q --base "$I/several-blocks.base" "$TD/a" "$I/several-blocks.base"
ok "the same archive on any number of threads, and t and v take the base as well"

# --- the base is missing, another, or changed ---
B="$TD/gốc.safetensors"; cp "$I/mixed.base" "$B"
$DREA c -q --base "$B" "$I/mixed.tuned" "$TD/a" || fail "mixed"
for c in "d -q $TD/a $TD/no" "t -q $TD/a" "v -q $TD/a $I/mixed.tuned"; do refused "gốc.safetensors, $(size "$B") bytes" $DREA $c; done
refused "cannot open" $DREA d -q --base "$TD/nothing" "$TD/a" "$TD/no"
refused "is not the base" $DREA d -q --base "$I/nudged.base" "$TD/a" "$TD/no"
refused "is not the base" $DREA d -q --base "$I/mixed.tuned" "$TD/a" "$TD/no"
head -c $(($(size "$B") - 2)) "$B" > "$TD/short"
refused "is not the base" $DREA d -q --base "$TD/short" "$TD/a" "$TD/no"
python3 - "$B" "$TD" <<'EOF'
import json, struct, sys
d = open(sys.argv[1], "rb").read()
n, = struct.unpack("<Q", d[:8])
h = json.loads(d[8:8 + n])
def flip(name, at):
    x = bytearray(d); x[at] ^= 1
    open(sys.argv[2] + "/" + name, "wb").write(x)
flip("bit-used", 8 + n + h["a"]["data_offsets"][0] + 5000)
flip("bit-last", len(d) - 1)
flip("bit-unused", 8 + n + h["gone"]["data_offsets"][0] + 5000)
flip("bit-head", d.index(b"gone"))
EOF
for b in bit-used bit-last; do refused "has changed" $DREA d -q --base "$TD/$b" "$TD/a" "$TD/no"; done
refused "is not the base" $DREA d -q --base "$TD/bit-head" "$TD/a" "$TD/no"
$DREA d -q --base "$TD/bit-unused" "$TD/a" "$TD/o" && cmp -s "$TD/o" "$I/mixed.tuned" || fail "a change where no weight is taken from"
ok "a base that is missing, another or changed is told apart, and nothing wrong is written"

for c in "c -q --base $B $I/mixed.tuned $B" "d -q --base $B $TD/a $B"; do refused "is the base" $DREA $c; done
ln "$B" "$TD/link"; refused "is the base" $DREA d -q --base "$B" "$TD/a" "$TD/link"
cmp -s "$B" "$I/mixed.base" || fail "the base was written over"
ok "the base is never written over, by whatever name"

$DREA c -q "$I/nudged.tuned" "$TD/plain"
refused "needs no base" $DREA d -q --base "$B" "$TD/plain" "$TD/no"
refused "weights" $DREA c -q --base "$B" tests/gen_base.py "$TD/no"
refused "weights" $DREA c -q --base tests/gen_base.py "$I/mixed.tuned" "$TD/no"
refused "" $DREA c -q --base "$TD/a" "$I/mixed.tuned" "$TD/no"
refused "" $DREA c -q -k lz --base "$B" "$I/mixed.tuned" "$TD/no"
refused "" $DREA c -q -g 16x16 --base "$B" "$I/mixed.tuned" "$TD/no"
refused "" $DREA index --base "$B" "$TD/a"
refused "" $DREA cut --rows 0:1 --base "$B" "$TD/a" "$TD/no"
ok "--base goes with weights only, and with archives that need one"

cp "$I/nudged.base" "$TD/bX31mmY.st"
$DREA c -q --base "$TD/bX31mmY.st" "$I/nudged.tuned" "$TD/e" && $DREA d -q --base "$I/nudged.base" "$TD/e" "$TD/o" && cmp -s "$TD/o" "$I/nudged.tuned" || fail "a base by another name"
# written into the archive: not every system has files of such names
python3 - "$TD/e" <<'EOF'
import sys
d = open(sys.argv[1], "rb").read()
assert d.count(b"bX31mmY.st") == 1
open(sys.argv[1], "wb").write(d.replace(b"bX31mmY.st", b"b\x1b[31m\n\x9bst"))
EOF
refused "b?\[31m??st" $DREA t "$TD/e"
refused "no rows" $DREA index "$TD/e"
$DREA c --base "$B" "$I/mixed.tuned" "$TD/e" 2>&1 | grep -q "keep" || fail "not told to keep the base"
ok "the name of the base is for the reader only, and shown without what a terminal would obey"

# an archive from the day --base came in: both directions share the code, so only an
# old archive tells when what it says is no longer the same
base64 -d < tests/base-v1.b64 > "$TD/v1.tar" && (cd "$TD" && gzip -dc v1.tar | tar xf -)
[ "$(methods "$TD/base-v1/drea")" = "4: 16" ] && $DREA d -q --base "$TD/base-v1/base" "$TD/base-v1/drea" "$TD/o" && cmp -s "$TD/base-v1/tuned" "$TD/o" || fail "old archive"
ok "an archive from 01/01/2027 is still read"

python3 - "$DREA" "$TD" <<'EOF' || fail "damage accepted"
import os, random, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
drea, td = sys.argv[1:]
r, jobs = random.Random(5), []
for name in ("mixed", "odd-values", "more-rows"):
    b, t, arc = "%s/in/%s.base" % (td, name), "%s/in/%s.tuned" % (td, name), td + "/x.drea"
    subprocess.run([drea, "c", "-q", "--base", b, t, arc], check=True)
    good, orig = open(arc, "rb").read(), open(t, "rb").read()
    for i in range(200):
        d = bytearray(good)
        if i % 4 == 3: d = d[:r.randrange(len(d))]
        elif i % 4 == 2:
            at = r.randrange(4, len(d)); k = len(d[at:at + 8]); d[at:at + 8] = r.randbytes(k)
        else: d[r.randrange(4, 1200) if i % 4 == 0 else r.randrange(len(d))] ^= 1 << r.randrange(8)
        jobs.append((len(jobs), name, b, bytes(d), orig))
def attempt(job):
    k, name, b, d, orig = job
    p, o = "%s/d%d" % (td, k), "%s/d%d.out" % (td, k)
    open(p, "wb").write(d)
    q = subprocess.run([drea, "d", "-q", "-t", "2", "--base", b, p, o], capture_output=True, timeout=300)
    assert q.returncode in (0, 1), (name, k, q.returncode, q.stderr[-600:])
    assert os.path.exists(o) == (q.returncode == 0), (name, k)
    same = q.returncode == 0 and open(o, "rb").read() == orig
    if q.returncode == 0: os.remove(o)
    os.remove(p)
    assert q.returncode or same, (name, k, "wrong output")
    return q.returncode
with ThreadPoolExecutor(os.cpu_count()) as pool: no = sum(pool.map(attempt, jobs))
print("   %d of %d damaged archives refused, the rest restored exactly" % (no, len(jobs)))
EOF
ok "damage never yields wrong output"

echo "ALL $PASS BASE TESTS PASSED"
