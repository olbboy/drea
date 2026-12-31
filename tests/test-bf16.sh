#!/bin/sh
# test-bf16.sh — bfloat16 weights in safetensors files: every kind of value and
# of header, blocks cut anywhere, and damage. Run from the repo root (make test).
set -e

DREA=${DREA:-./drea}
TD="$(mktemp -d)"
trap 'rm -rf "$TD"' EXIT
PASS=0
ok()   { PASS=$((PASS+1)); echo "ok: $1"; }
fail() { echo "FAIL: $1"; exit 1; }
JOBS=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)
size() { wc -c < "$1" | tr -d ' '; }

mkdir "$TD/in" "$TD/small"
python3 tests/gen_bf16.py "$TD/in"
python3 tests/gen_bf16.py "$TD/small" small

# version of an archive, and the methods of its blocks, e.g. "3: 0 15"
cat > "$TD/methods.py" <<'EOF'
import struct, sys
a = open(sys.argv[1], "rb").read()
blocks, = struct.unpack("<I", a[24:28])
meta, = struct.unpack("<I", a[32:36])
at, found = 36 + meta + 4 * blocks, set()
for k in range(blocks):
    n, = struct.unpack("<I", a[36 + meta + 4 * k:40 + meta + 4 * k])
    found.add(a[at] if a[4] == 3 else -1)
    at += n
print("%d: %s" % (a[4], " ".join(str(m) for m in sorted(found))))
EOF
methods() { python3 "$TD/methods.py" "$1"; }
# 15 is the tables, which are fast; 13 the model, which is smaller; 0 a block left as it
# was. 14, one table for a whole block, is no longer written
as_weights() { case "$(methods "$1")" in "3: 13"|"3: 0 13"|"3: 15"|"3: 0 15"|"3: 13 15"|"3: 0 13 15") return 0 ;; esac; return 1; }
by_table()   { case "$(methods "$1")" in "3: 15"|"3: 0 15") return 0 ;; esac; return 1; }
by_model()   { case "$(methods "$1")" in "3: 13"|"3: 0 13") return 0 ;; esac; return 1; }

cat > "$TD/rt.sh" <<'EOF'
f=$2; b=$3/rt-$(basename "$f" .safetensors)
$1 c -q -t 1 --no-verify "$f" "$b.drea" && $1 d -q -t 1 "$b.drea" "$b.out" && cmp -s "$f" "$b.out" || { echo "$f"; exit 1; }
[ "$(wc -c < "$b.drea")" -le $(($(wc -c < "$f") + 64)) ] || { echo "$f grew"; exit 1; }
rm -f "$b.out"
EOF
find "$TD/in" -type f | sort | xargs -P "$JOBS" -I{} sh "$TD/rt.sh" "$DREA" {} "$TD" || fail "round trip"
ok "$(ls "$TD/in" | wc -l | tr -d ' ') files come back byte for byte, none larger than it was"

for f in normal one-row several-blocks row-scales column-scales specials wide long-row narrow-100 narrow-101 thin long-vector \
         four-dimensions mixed odd-start untidy-header order-of-data half-zeros zeros sparse; do
    as_weights "$TD/rt-$f.drea" || fail "$f not taken for weights: $(methods "$TD/rt-$f.drea")"
done
for f in mostly-float32 no-matrix nothing wrong-not-an-object wrong-seven-bytes wrong-length-too-long wrong-from-past-the-end; do
    [ "$(methods "$TD/rt-$f.drea")" = "2: -1" ] || fail "$f taken for weights: $(methods "$TD/rt-$f.drea")"
done
ok "weights are recognised by the header, and only where it can be believed"

for f in normal several-blocks odd-start untidy-header order-of-data four-dimensions \
         row-scales column-scales both-scales few-rows above-two least-and-most; do
    [ $(($(size "$TD/rt-$f.drea") * 100)) -le $(($(size "$TD/in/$f.safetensors") * 68)) ] ||
        fail "$f: $(size "$TD/in/$f.safetensors") -> $(size "$TD/rt-$f.drea") bytes"
done
ok "weights drawn from a bell curve take two thirds of their size, whatever the scales of their rows and columns"

for f in normal several-blocks row-scales column-scales odd-start long-row four-dimensions half-zeros specials-few many-rare \
         both-scales few-rows above-two least-and-most zero-rows; do
    by_table "$TD/rt-$f.drea" || fail "$f did not go the fast way: $(methods "$TD/rt-$f.drea")"
done
for f in specials sparse zeros specials-one-more; do
    by_model "$TD/rt-$f.drea" || fail "$f, with weights that are zero or no number, went the fast way: $(methods "$TD/rt-$f.drea")"
done
ok "trained weights go the fast way, those with more than one zero in 1024 the other"

cat > "$TD/rtx.sh" <<'EOF'
f=$2; b=$3/x-$(basename "$f" .safetensors)
$1 c -q -x -t 1 --no-verify "$f" "$b.drea" && $1 d -q -t 1 "$b.drea" "$b.out" && cmp -s "$f" "$b.out" || { echo "-x $f"; exit 1; }
[ "$(wc -c < "$b.drea")" -le "$(wc -c < "$3/rt-$(basename "$f" .safetensors).drea")" ] || { echo "-x made $f larger"; exit 1; }
rm -f "$b.out"
EOF
find "$TD/in" -type f | sort | xargs -P "$JOBS" -I{} sh "$TD/rtx.sh" "$DREA" {} "$TD" || fail "round trip with -x"
for f in normal several-blocks odd-start row-scales column-scales both-scales long-row; do
    as_weights "$TD/x-$f.drea" || fail "-x $f not taken for weights: $(methods "$TD/x-$f.drea")"
done
# what the tables know of rows and columns is what the model knows
for f in row-scales column-scales both-scales few-rows; do
    [ $(($(size "$TD/rt-$f.drea") * 100)) -le $(($(size "$TD/x-$f.drea") * 102)) ] ||
        fail "$f: $(size "$TD/rt-$f.drea") bytes, $(size "$TD/x-$f.drea") with -x"
done
ok "-x takes the smaller of the two ways, comes back byte for byte, and saves no more than 2% where rows or columns have scales"

# weights that come again look like noise to both ways of coding them
$DREA c -q --no-verify -k lz "$TD/in/same-rows.safetensors" "$TD/lz.drea" || fail "-k lz same-rows"
[ "$(size "$TD/x-same-rows.drea")" -le "$(size "$TD/lz.drea")" ] ||
    fail "-x same-rows: $(size "$TD/x-same-rows.drea") bytes, $(size "$TD/lz.drea") as bytes"
[ $(($(size "$TD/x-twins.drea") * 100)) -le $(($(size "$TD/rt-twins.drea") * 60)) ] ||
    fail "-x twins: $(size "$TD/x-twins.drea") bytes, $(size "$TD/rt-twins.drea") without"
ok "-x sees rows and tensors that come again"

# archives written the day the table came in
base64 -d < tests/bf16-v1.b64 > "$TD/v1.tar" && (cd "$TD" && gzip -dc v1.tar | tar xf -)
[ "$(methods "$TD/v1/table.drea")" = "3: 14" ] && [ "$(methods "$TD/v1/model.drea")" = "3: 13" ] || fail "the old archives are not what they were"
for f in table model; do
    $DREA d -q "$TD/v1/$f.drea" "$TD/o" && cmp -s "$TD/v1/$f.safetensors" "$TD/o" || fail "old archive $f"
done
ok "archives of both kinds from 29/12/2026 are still read"
# and one from the day the scales came in: two blocks, cut inside a weight of a row, with
# scales of columns and without, and plain bytes between. Both directions share the code
# for the scales, so only an old archive tells when what it says is no longer the same
base64 -d < tests/bf16-v2.b64 > "$TD/v2.tar" && (cd "$TD" && gzip -dc v2.tar | tar xf -)
[ "$(methods "$TD/v2/scales.drea")" = "3: 15" ] || fail "the archive with scales is not what it was"
$DREA d -q "$TD/v2/scales.drea" "$TD/o" && cmp -s "$TD/v2/scales.safetensors" "$TD/o" || fail "old archive with scales"
ok "an archive with scales from 31/12/2026 is still read"

for f in zeros minus-zeros sparse specials inf-nan mixed half-zeros every-value ones mask coarse few-values ones-and-weights; do
    $DREA c -q --no-verify -k lz "$TD/in/$f.safetensors" "$TD/lz.drea" || fail "-k lz $f"
    [ "$(size "$TD/rt-$f.drea")" -le $(($(size "$TD/lz.drea") * 21 / 20 + 128)) ] ||
        fail "$f: $(size "$TD/rt-$f.drea") bytes as weights, $(size "$TD/lz.drea") as bytes"
done
ok "zeros, constants, masks, values that are no numbers and other tensors cost no more than they did as bytes"

$DREA c -q "$TD/in/mixed.safetensors" "$TD/m.drea" || fail "reading back what was written"
cmp -s "$TD/m.drea" "$TD/rt-mixed.drea" || fail "the check changed the archive"
$DREA t -q "$TD/m.drea" || fail "t"
$DREA v -q "$TD/m.drea" "$TD/in/mixed.safetensors" || fail "v"
if $DREA v -q "$TD/m.drea" "$TD/in/normal.safetensors" 2>/dev/null; then fail "v took another file for the original"; fi
ok "an archive is checked when written, and by t and v"

cat "$TD/in/several-blocks.safetensors" > "$TD/long.safetensors"
$DREA c -q -b 1 -t 1 "$TD/long.safetensors" "$TD/a.drea" & p1=$!
$DREA c -q -b 1 -t 4 "$TD/long.safetensors" "$TD/b.drea" & p2=$!
$DREA c -q -b 1 -t 3 "$TD/in/odd-start.safetensors" "$TD/c.drea" & p3=$!
$DREA c -q -b 1 -t 2 "$TD/in/long-row.safetensors" "$TD/d.drea" & p4=$!
wait $p1; wait $p2; wait $p3; wait $p4
cmp -s "$TD/a.drea" "$TD/b.drea" || fail "archive depends on the number of threads"
[ "$(methods "$TD/a.drea")" = "3: 15" ] || fail "a block of several-blocks was not weights: $(methods "$TD/a.drea")"
$DREA c -q -x -b 1 -t 1 "$TD/long.safetensors" "$TD/e.drea" & p1=$!
$DREA c -q -x -b 1 -t 4 "$TD/long.safetensors" "$TD/f.drea" & p2=$!
wait $p1; wait $p2
cmp -s "$TD/e.drea" "$TD/f.drea" || fail "archive with -x depends on the number of threads"
$DREA d -q -t 4 "$TD/e.drea" "$TD/o" && cmp -s "$TD/long.safetensors" "$TD/o" || fail "-x, blocks that begin inside a row"
$DREA d -q -t 4 "$TD/a.drea" "$TD/o" && cmp -s "$TD/long.safetensors" "$TD/o" || fail "blocks that begin inside a row"
$DREA d -q -t 1 "$TD/c.drea" "$TD/o" && cmp -s "$TD/in/odd-start.safetensors" "$TD/o" || fail "blocks that begin inside a weight"
$DREA d -q -t 4 "$TD/d.drea" "$TD/o" && cmp -s "$TD/in/long-row.safetensors" "$TD/o" || fail "a row longer than a block"
[ $(($(size "$TD/a.drea") * 100)) -le $(($(size "$TD/long.safetensors") * 68)) ] || fail "small blocks: $(size "$TD/a.drea") bytes"
ok "blocks cut anywhere, on any number of threads"

for f in mixed specials sparse mostly-float32; do
    $DREA c -q -x "$TD/in/$f.safetensors" "$TD/x.drea" && $DREA d -q "$TD/x.drea" "$TD/o" && cmp -s "$TD/in/$f.safetensors" "$TD/o" || fail "-x $f"
    plain=$(size "$TD/rt-$f.drea")
    [ "$f" = mostly-float32 ] || [ "$(size "$TD/x.drea")" -le $((plain + 64)) ] || fail "-x made $f larger: $(size "$TD/x.drea") > $plain"
done
ok "-x keeps the weights as they are and works on what lies around them"

$DREA c -q -k bf16 "$TD/in/mostly-float32.safetensors" "$TD/k.drea" && $DREA d -q "$TD/k.drea" "$TD/o" &&
    cmp -s "$TD/in/mostly-float32.safetensors" "$TD/o" || fail "-k bf16"
as_weights "$TD/k.drea" || fail "-k bf16 not obeyed: $(methods "$TD/k.drea")"
$DREA c -q -k lz "$TD/in/normal.safetensors" "$TD/l.drea" && [ "$(methods "$TD/l.drea")" = "2: -1" ] || fail "-k lz not obeyed"
printf 'not a model at all, only some text\n' > "$TD/text"
for f in "$TD/text" "$TD/in/nothing.safetensors" "$TD/in/wrong-cut.safetensors"; do
    rc=0; $DREA c -q -k bf16 "$f" "$TD/n.drea" 2>/dev/null || rc=$?
    [ "$rc" = 1 ] && [ ! -e "$TD/n.drea" ] || fail "-k bf16 on $(basename "$f"): exit $rc"
done
ok "-k bf16 asks for it, and is refused where there are no such weights"

# --- a damaged archive never comes back as a wrong file ---
python3 - "$DREA" "$TD" <<'EOF' || fail "damage accepted"
import os, random, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
drea, td = sys.argv[1:]
r = random.Random(3)
jobs, seen = [], set()


def damage(name, good, orig):
    for i in range(120):
        d = bytearray(good)
        if i % 4 == 3:
            d = d[:r.randrange(36, len(d))]
        elif i % 4 == 2:
            at = r.randrange(40, len(d))
            d[at:at + 8] = r.randbytes(len(d[at:at + 8]))
        else:
            d[r.randrange(36, 72) if i % 4 == 0 else r.randrange(len(d))] ^= 1 << r.randrange(8)
        jobs.append((len(jobs), name, bytes(d), orig))


for name, flags in [(n, f) for n in ("normal", "mixed", "specials", "odd-start", "rows-and-columns") for f in ([], ["-x"])]:
    arc, orig = td + "/x.drea", open("%s/small/%s.safetensors" % (td, name), "rb").read()
    subprocess.run([drea, "c", "-q"] + flags + ["%s/small/%s.safetensors" % (td, name), arc], check=True)
    good = open(arc, "rb").read()
    assert good[4] == 3, name
    seen.add(good[40])
    damage(name, good, orig)
damage("old table", *(open(td + "/v1/table." + x, "rb").read() for x in ("drea", "safetensors")))      # 14: read, no longer written


assert {13, 15} <= seen, "both ways of coding weights are to be damaged: %s" % sorted(seen)


def attempt(job):
    n, name, d, orig = job
    src, dst = "%s/y%d.drea" % (td, n), "%s/y%d.out" % (td, n)
    open(src, "wb").write(d)
    rc = subprocess.run([drea, "d", "-q", "-t", "1", src, dst], capture_output=True).returncode
    if rc not in (0, 1):
        return "%s: exit %d" % (name, rc)
    if rc == 0 and open(dst, "rb").read() != orig:
        return "%s: wrong output" % name
    if rc == 1 and os.path.exists(dst):
        return "%s: refused, but left a file" % name
    return rc


with ThreadPoolExecutor(os.cpu_count()) as pool:
    results = list(pool.map(attempt, jobs))
for x in results:
    if isinstance(x, str):
        sys.exit(x)
print("   %d of %d damaged archives refused, the rest restored exactly" % (sum(results), len(jobs)))
EOF
ok "damage never yields wrong output"

echo "ALL $PASS BF16 TESTS PASSED"
