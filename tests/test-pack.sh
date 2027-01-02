#!/bin/sh
# test-pack.sh — JPEG, zip, gzip, PNG, GIF and colour profiles taken apart and put
# back, whole and damaged, and video frames of awkward sizes. Run from the repo root (make test).
set -e

DREA=${DREA:-./drea}
TD="$(mktemp -d)"
trap 'rm -rf "$TD"' EXIT
PASS=0
ok()   { PASS=$((PASS+1)); echo "ok: $1"; }
fail() { echo "FAIL: $1"; exit 1; }
JOBS=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)

mkdir "$TD/in" "$TD/small"
python3 tests/gen_packed.py "$TD/in"
python3 tests/gen_packed.py "$TD/small" small

# --- every file comes back, whatever its state ---
cat > "$TD/rt.sh" <<'EOF'
f=$2; b=$3/rt-$(basename "$f"); opt=$4
$1 c -q -t 1 --no-verify $opt "$f" "$b.drea" && $5 $1 d -q -t 1 "$b.drea" "$b.out" && cmp -s "$f" "$b.out" || { echo "$f"; exit 1; }
[ "$(wc -c < "$b.drea")" -le $(($(wc -c < "$f") + 64)) ] || { echo "$f grew"; exit 1; }
rm -f "$b.drea" "$b.out"
EOF
all() { # all <dir> <options> <before the command that restores>
    find "$1" -type f | sort | xargs -P "$JOBS" -I{} sh "$TD/rt.sh" "$DREA" {} "$TD" "$2" "$3" || fail "round trip ($2)"
}
all "$TD/in" ""
ok "$(ls "$TD/in" | wc -l | tr -d ' ') files, codec chosen automatically"
all "$TD/small" "-k zip" "env DREA_PLAIN=1"          # what AVX2 wrote, read without it
all "$TD/small" "-k jpg"
all "$TD/small" "-x -k lz"
ok "small files with -k zip, -k jpg and -x"

# --- known by content, and worth it ---
size() { $DREA c -q "$@" "$TD/c.drea"; wc -c < "$TD/c.drea"; }
is() { # is <codec> <file> <at most this many percent of the original>
    $DREA c "$TD/in/$2" "$TD/c.drea" 2>&1 | grep -q "codec=$1 .*verified" || fail "$2 not recognised as $1"
    [ $(($(wc -c < "$TD/c.drea") * 100)) -le $(($(wc -c < "$TD/in/$2") * $3)) ] || fail "$2: only $(wc -c < "$TD/c.drea") bytes"
}
is jpg j-420.jpg 67; is jpg j-prog.jpg 70; is jpg j-cmyk.jpg 70; is jpg j-422-restart.jpg 71
is zip z-level1.gz 65; is zip z-level9.gz 68; is zip z-document.docx 75; is zip z-picture.png 80
is zip p-2-8.png 72; is zip p-6-16.png 68; is zip p-chunks.png 57; is zip p-odd-chunks.png 6; is zip p-many.zip 54
ok "recognised, and smaller"
late=$(($(size "$TD/in/z-late9.gz") - $(size "$TD/in/z-late6.gz")))
case $(python3 -c 'import zlib; print(zlib.ZLIB_RUNTIME_VERSION)') in
    *ng*) ok "the level that shows late is not one of zlib-ng" ;;
    *) [ $late -le 300 ] || fail "a level that shows late: $late"
       ok "the level of zlib, though the beginning does not tell" ;;
esac
# the archive says whether long repeats were gone over in one go (8), next to the sign of PNG (16)
how() { $DREA c -q -k zip "$TD/in/$1" "$TD/c.drea"; od -An -tu1 -j42 -N1 "$TD/c.drea" | tr -d ' '; }
[ "$(how p-layers.png)" = 24 ] && [ "$(how p-chunks.png)" = 16 ] || fail "layers that are mostly empty"
ok "a PNG with empty layers, gone over in one go"
# pixels are seen for what they are, whichever filter they went through
a=$(size "$TD/in/p-filter-4.png")
for i in 0 1 2 3 any; do [ $(($(size "$TD/in/p-filter-$i.png") - a)) -le 16 ] || fail "PNG with filter $i"; done
[ $(($(size -k zip "$TD/in/p-twice.bin") - $(size "$TD/in/p-chunks.png"))) -le 150 ] || fail "the same PNG twice"
ok "PNG of any filter, and seen before"
is zip n-1.png 78; is zip n-6.png 90
# before there was a model for photographs, all of them went through the other one
python3 -c 'import base64, sys; sys.stdout.buffer.write(base64.b64decode(open("tests/photo.b64").read()))' > "$TD/old.drea"
$DREA d -q "$TD/old.drea" "$TD/old.png" && [ "$(cksum < "$TD/old.png")" = "3614051010 9616" ] || fail "archive of a photograph from before its model"
$DREA c -q -k zip "$TD/old.png" "$TD/c.drea" && ! cmp -s "$TD/c.drea" "$TD/old.drea" || fail "a photograph is not taken for one"
ok "photographs, and those in older archives"
# GIF, whatever habits its encoder had; what is no LZW as anyone writes it stays as it is
is zip g-plain.gif 52; is zip g-moving.gif 21
a=$(size "$TD/in/g-plain.gif")
for i in 87 laced kept-table early often block254 no-end wipe no-trailer extra; do
    [ $(($(size "$TD/in/g-$i.gif") - a)) -le 400 ] || fail "GIF: $i was not opened"
done
[ "$(size -k zip "$TD/in/g-short.gif")" -lt $((a * 115 / 100)) ] || fail "GIF with codes that could stand for more"
[ $(($(size -k zip "$TD/in/g-twice.bin") - a)) -le 200 ] || fail "the same GIF twice"
[ "$(size "$TD/in/g-tail.gif")" -lt $((a + 700)) ] || fail "a GIF with something behind it"
[ "$(size "$TD/in/g-mixed.gif")" -lt $((a + 13500)) ] || fail "a GIF of which one frame cannot be opened"
ok "GIF, by encoders of ten habits"
# workbooks are read as such (32), and archives from before that still open
[ "$(how x-sheet.xlsx)" -ge 32 ] || fail "a workbook is not taken for one"
[ "$(size -k zip "$TD/in/x-sheet.xlsx")" -le 4900 ] || fail "columns that count: $(size -k zip "$TD/in/x-sheet.xlsx")"
[ "$(size -k zip "$TD/in/x-records.xlsx")" -le $(($(size -k zip "$TD/in/x-records.zip") * 101 / 100)) ] || fail "rows in an office file, outside its XML"
python3 - "$TD" <<'EOF'
import base64, io, sys, zipfile
zipfile.ZipFile(io.BytesIO(base64.b64decode(open("tests/office-text.b64").read()))).extractall(sys.argv[1] + "/before")
EOF
for f in "$TD/before"/*.drea; do $DREA d -q "$f" "$f.out" || fail "archive from before workbooks were read as such"; done
[ "$(cksum < "$TD/before/workbook.drea.out")" = "837069662 42125" ] || fail "older archive of a workbook"
[ "$(cksum < "$TD/before/document.drea.out")" = "2617921503 2221" ] || fail "older archive of a document"
ok "workbooks, and office files in older archives"
# the tables of a colour profile are numbers on a grid, wherever it is and however it was cut up
none=$(size "$TD/in/i-none.jpg")
print=$(size -k zip "$TD/in/i-print.icc"); screen=$(size -k zip "$TD/in/i-screen.icc")
[ "$print" -le 37000 ] || fail "a profile for print: $print"
[ "$screen" -le 340 ] || fail "a profile for screens: $screen"
for i in print uneven odd-cut; do
    [ $(($(size "$TD/in/i-$i.jpg") - none - print)) -le 150 ] || fail "JPEG with a profile for print: $i"
done
[ $(($(size "$TD/in/i-screen.jpg") - none - screen)) -le 60 ] || fail "JPEG with a profile for screens"
[ $(($(size -k zip "$TD/in/i-twice.bin") - print)) -le 200 ] || fail "the same profile twice"
[ $(($(size -k zip "$TD/in/i-overlap.icc") - print)) -le 100 ] || fail "a profile of which one table is not to be had"
ok "colour profiles, whole, in pieces and damaged"
# what nearly every program writes is known beforehand (64), and only where there is a JPEG or a profile
[ $(($(size "$TD/in/m-notes.jpg") - none)) -le 150 ] || fail "XMP, EXIF and the like: $(($(size "$TD/in/m-notes.jpg") - none))"
[ "$(how m-notes.jpg)" = 64 ] && [ "$(how i-screen.icc)" = 64 ] && [ "$(how p-chunks.png)" = 16 ] || fail "the dictionary for what comes with a picture"
# written by the first version that had these: what it says must not change its meaning
python3 -c 'import base64, sys; sys.stdout.buffer.write(base64.b64decode(open("tests/profile.b64").read()))' > "$TD/first.drea"
$DREA d -q "$TD/first.drea" "$TD/first" && [ "$(cksum < "$TD/first")" = "1666809506 8111" ] || fail "an older archive with profiles"
ok "what comes with a picture"
head -c 8388608 /dev/zero > "$TD/pad"; cat "$TD/in/j-420.jpg" "$TD/pad" > "$TD/huge.jpg"
$DREA c "$TD/huge.jpg" "$TD/c.drea" > "$TD/log" 2>&1; grep -q "codec=lz" "$TD/log" && grep -q "drea: -k jpg would" "$TD/log" || fail "large files are for the user to decide"
ok "a large JPEG takes the fast way, and says so"
# four images, written by the last version with the older model of coefficients, and by the first with the newer
for v in 1 2; do
    python3 -c 'import base64, sys; sys.stdout.buffer.write(base64.b64decode(open(sys.argv[1]).read()))' tests/jpeg-v$v.b64 > "$TD/jpeg-v$v.drea"
    $DREA d -q "$TD/jpeg-v$v.drea" "$TD/four" && [ "$(cksum < "$TD/four")" = "1561482958 10773" ] || fail "an older archive of JPEG: v$v"
done
[ $(($(size -k jpg "$TD/four") * 100)) -le $(($(wc -c < "$TD/jpeg-v1.drea") * 97)) ] || fail "the newer model of coefficients: $(size -k jpg "$TD/four")"
ok "JPEG in older archives"
# the same data inside a second archive is seen for what it is
[ "$(size "$TD/in/z-nested.zip")" -lt $(($(size "$TD/in/z-document.docx") * 110 / 100)) ] || fail "nested archives"
ok "archives inside archives"
cat "$TD/in/j-420.jpg" "$TD/in/j-prog.jpg" "$TD/in/j-444.jpg" > "$TD/three"
[ "$(size -b 1 -k jpg "$TD/three")" -lt $(($(wc -c < "$TD/three") * 72 / 100)) ] || fail "several images in one block"
ok "several images in one block"

# --- encoders that search for the cheapest way, office files, older archives ---
python3 - "$TD" <<'EOF'
import base64, io, sys, zipfile
z = zipfile.ZipFile(io.BytesIO(base64.b64decode(open("tests/office.b64").read())))
z.extractall(sys.argv[1] + "/office")
EOF
plain=$(size -k zip "$TD/office/zlib.zip")
for e in 7z5 7z9 libdeflate zopfli; do
    sh "$TD/rt.sh" "$DREA" "$TD/office/$e.zip" "$TD" "-k zip" || fail "$e"
    [ "$(size -k zip "$TD/office/$e.zip")" -lt $((plain * 122 / 100)) ] || fail "$e: its choices cost too much"
done
ok "zip files by 7-Zip, libdeflate and Zopfli, foreseen"
$DREA d -q "$TD/office/old.pp" "$TD/old.zip" && cmp -s "$TD/old.zip" "$TD/office/7z9.zip" || fail "archive of the older text model"
$DREA d -q "$TD/office/old2.pp" "$TD/old.zip" && cmp -s "$TD/old.zip" "$TD/office/zopfli.zip" || fail "archive without jumps"
ok "archives from before the office dictionaries, and from before the jumps"

# --- screenshots are mostly nothing, and unfold to hundreds of times their size ---
python3 - "$TD" <<'EOF'
import random, struct, sys, zipfile, zlib
r = random.Random(4)
def png(w, h, marks):
    rows = [bytearray(1 + 3 * w) for _ in range(h)]
    for _ in range(marks):
        x, y, c = r.randrange(w - 40), r.randrange(h - 12), r.randbytes(3)
        for k in range(12):
            rows[y + k][1 + 3 * x:1 + 3 * x + 120] = c * 40
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b""))
with zipfile.ZipFile(sys.argv[1] + "/shots.zip", "w", zipfile.ZIP_DEFLATED) as z:
    for i in range(2):
        z.writestr(zipfile.ZipInfo("shot%d.png" % i), png(1600, 900 + i, 60))
EOF
sh "$TD/rt.sh" "$DREA" "$TD/shots.zip" "$TD" "-k zip" || fail "screenshots"
[ $(($(size -k zip "$TD/shots.zip") * 4)) -lt "$(wc -c < "$TD/shots.zip")" ] || fail "screenshots were not opened"
ok "screenshots, unfolded all the way"

${CC:-cc} -O2 -std=c99 -Wall -Wextra ${SEGS_FLAGS} -o "$TD/segs" tests/segs.c src/codec_cm.c src/cm.c -lm
MALLOC_PERTURB_=77 "$TD/segs" || fail "parts of text with long repeats"
ok "parts of text with long repeats"

# --- a damaged archive never comes back as a wrong file ---
python3 - "$DREA" "$TD" <<'EOF' || fail "damage accepted"
import os, random, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
drea, td = sys.argv[1:]
r = random.Random(9)
jobs = []
for name in ("../office/7z9.zip", "../office/zopfli.zip", "j-420.jpg", "j-prog.jpg", "z-document.docx", "z-picture.png", "p-3-8.png", "p-4-16.png", "p-many.zip", "n-0.png", "n-mixed.zip", "z-level9.gz", "z-fixed.zz", "g-moving.gif", "g-short.gif", "x-sheet.xlsx", "i-print.icc", "i-print.jpg", "i-screen.icc", "m-notes.jpg", "../four"):
    arc, orig = td + "/x.drea", open(td + "/small/" + name, "rb").read()
    if name == "../four":                            # the older model only reads
        arc = td + "/jpeg-v1.drea"
    else:
        subprocess.run([drea, "c", "-q", "-k", "zip", td + "/small/" + name, arc], check=True)
    good = open(arc, "rb").read()
    for i in range(40):
        d = bytearray(good)
        d[r.randrange(36, 60) if i % 3 == 0 and len(d) > 60 else r.randrange(len(d))] ^= 1 << r.randrange(8)
        jobs.append((len(jobs), name, bytes(d), orig))


def attempt(job):
    n, name, d, orig = job
    src, dst = "%s/y%d.drea" % (td, n), "%s/y%d.out" % (td, n)
    open(src, "wb").write(d)
    rc = subprocess.run([drea, "d", "-q", "-t", "1", src, dst], capture_output=True).returncode
    if rc not in (0, 1):
        return "%s: exit %d" % (name, rc)
    if rc == 0 and open(dst, "rb").read() != orig:
        return "%s: wrong output" % name
    return rc


with ThreadPoolExecutor(os.cpu_count()) as pool:
    results = list(pool.map(attempt, jobs))
for x in results:
    if isinstance(x, str):
        sys.exit(x)
print("   %d of %d damaged archives refused, the rest restored exactly" % (sum(results), len(jobs)))
EOF
ok "damage never yields wrong output"

# --- video frames larger than the usual block limit, and larger than storable ---
# one frame of 72 MB, as 4K makes blocks of 99: past the 64 MB of other codecs
python3 - > "$TD/big" <<'EOF'
import random, sys
r = random.Random(2)
row = bytes((x * x // 97 & 31) + r.randrange(4) for x in range(9000))
sys.stdout.buffer.write(b"".join(row[y % 7:] + row[:y % 7] for y in range(8000)))
EOF
$DREA c -q --no-verify -g 9000x8000:mono "$TD/big" "$TD/c.drea" || fail "large frame: compress"
$DREA v -q "$TD/c.drea" "$TD/big" || fail "large frame: cannot be read back"
ok "video blocks over 64 MB"
python3 tests/gen_video.py 4k > "$TD/4k"
$DREA c -q --no-verify -g 3840x2160 "$TD/4k" "$TD/c.drea" || fail "4K: compress"
$DREA d -q "$TD/c.drea" "$TD/4k.out"                     || fail "4K: cannot be read back"
cmp -s "$TD/4k" "$TD/4k.out"                         || fail "4K: comes back different"
rm -f "$TD/4k" "$TD/4k.out"
ok "4K video, 9 frames"
head -c 70000 "$TD/big" > "$TD/line"
! $DREA c -q -g 70000x1:mono "$TD/line" "$TD/c.drea" 2>/dev/null || fail "a width that does not fit its field"
ok "frames too wide for the format are refused"

echo "ALL $PASS PACK TESTS PASSED"
