#!/usr/bin/env python3
"""weissman.py — one number for a lossless compressor, that means something.

  weissman.py run [options] <file>...       measure the compressors on this machine
  weissman.py score <size> <packed> <seconds to compress> <seconds to restore>

The Weissman score of the television series is r/r' * log T'/log T. It was made
for the story: the answer changes with the unit of time, has none at one second,
and leaves restoring out. This one asks a question instead:

  How many times sooner does a file arrive if it is compressed, sent and
  restored, than if it is sent as it is?

That depends on the link, so the answer is the geometric mean over all links from
1 MB/s to 1 GB/s, each tenfold step weighing the same:

  T(B) = compress / readers + packed / B + restore
  W    = exp( mean over log B of  ln( (size / B) / T(B) ) )

  - sending the file as it is scores 1; below 1 compressing costs more than it saves
  - compression that took no time would score its ratio, and none scores more
  - no unit, no constant to choose, no rival needed: how A compares with B is
    W(A) / W(B), whatever else was measured
  - what does not come back byte for byte has no score

The two ends of the range are a convention, and part of the definition. With
--readers N, one compression serves N downloads.

Options of run: -n runs, the median counts (3)   -t threads (1)   --readers N
                -c NAME only this compressor (repeatable)
Several files: the score is the geometric mean of theirs.
"""
import argparse
import filecmp
import math
import os
import shutil
import statistics
import subprocess
import sys
import tempfile
import time

SLOWEST, FASTEST = 1e6, 1e9                     # bytes a second; part of the definition
STEPS = 2000

DREA = os.environ.get("DREA", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "drea"))


class NotLossless(Exception):
    pass


def score(size, packed, compress, restore, readers=1, steps=STEPS):
    if not (size > 0 and packed > 0 and compress >= 0 and restore >= 0 and readers >= 1):
        raise ValueError("sizes above zero, times of zero or more, one reader or more")
    fixed, span, total = compress / readers + restore, math.log(FASTEST / SLOWEST), 0.0
    for i in range(steps):                      # the middle of each step
        link = SLOWEST * math.exp(span * (i + 0.5) / steps)
        total += math.log(size / link / (fixed + packed / link))
    return math.exp(total / steps)


def classic(ratio, other_ratio, seconds, other_seconds):
    """The score of the series, or None where it has none."""
    if seconds <= 0 or other_seconds <= 0 or seconds == 1:
        return None
    return ratio / other_ratio * math.log(other_seconds) / math.log(seconds)


def compressors(threads):
    t = str(threads)
    drea = lambda *more: [DREA, "c", "-q", "--no-verify", "-t", t, *more, "{in}", "{out}"]  # noqa: E731
    back = [DREA, "d", "-q", "-t", t, "{in}", "{out}"]
    zstd = lambda level: ["zstd", "-qf", "-T" + t, level, "{in}", "-o", "{out}"]  # noqa: E731
    unzstd = ["zstd", "-dqf", "{in}", "-o", "{out}"]
    into = lambda *cmd: ["sh", "-c", 'in=$1; out=$2; shift 2; "$@" < "$in" > "$out"', "-", "{in}", "{out}", *cmd]  # noqa: E731
    return [
        ("drea", drea(), back),
        ("drea -x", drea("-x"), back),
        ("lz4", into("lz4", "-c"), into("lz4", "-dc")),
        ("zstd -3", zstd("-3"), unzstd),
        ("zstd -19", zstd("-19"), unzstd),
        ("gzip", into("gzip", "-c"), into("gzip", "-dc")),
        ("brotli -9", into("brotli", "-q", "9", "-c"), into("brotli", "-dc")),
        ("xz -6", into("xz", "-6", "-T" + t, "-c"), into("xz", "-dc", "-T" + t)),
    ]


def measure(compressor, path, tmp, runs):
    name, pack, unpack = compressor
    arc, back = os.path.join(tmp, "arc"), os.path.join(tmp, "back")

    def timed(cmd, src, dst):
        cmd = [{"{in}": src, "{out}": dst}.get(a, a) for a in cmd]
        start = time.perf_counter()
        subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
        return time.perf_counter() - start

    c, d = [], []
    for _ in range(runs):
        c.append(timed(pack, path, arc))
        d.append(timed(unpack, arc, back))
        if not filecmp.cmp(path, back, shallow=False):
            raise NotLossless("%s does not restore %s" % (name, path))
    r = {"size": os.path.getsize(path), "packed": os.path.getsize(arc),
         "compress": statistics.median(c), "restore": statistics.median(d)}
    os.remove(arc)
    os.remove(back)
    return r


def run(o):
    known = [c for c in compressors(o.threads) if not o.only or c[0] in o.only]
    for c in list(known):
        exe = c[1][0] if c[1][0] != "sh" else c[1][6]
        if not shutil.which(exe):
            print("not here, left out: %s" % c[0], file=sys.stderr)
            known.remove(c)
    scores = {c[0]: [] for c in known}
    with tempfile.TemporaryDirectory() as tmp:
        for path in o.files:
            with open(path, "rb") as f:         # into the page cache, for all alike
                while f.read(1 << 24):
                    pass
            print("\n%s, %d bytes" % (os.path.basename(path), os.path.getsize(path)))
            print("  %-10s %8s %10s %10s %8s" % ("", "saved", "compress", "restore", "W"))
            rows = []
            for c in known:
                try:
                    m = measure(c, path, tmp, o.runs)
                except NotLossless as e:
                    print("  %-10s no score: %s" % (c[0], e))
                    scores.pop(c[0], None)
                    continue
                m["w"] = score(m["size"], m["packed"], m["compress"], m["restore"], o.readers)
                rows.append((c[0], m))
                if c[0] in scores:
                    scores[c[0]].append(m["w"])
            for name, m in sorted(rows, key=lambda r: -r[1]["w"]):
                print("  %-10s %7.2f%% %8.0f MB/s %5.0f MB/s %8.3f" % (
                    name, 100 - 100 * m["packed"] / m["size"], m["size"] / 1e6 / m["compress"],
                    m["size"] / 1e6 / m["restore"], m["w"]))
    if len(o.files) > 1:
        print("\nall %d files" % len(o.files))
        for name, s in sorted(scores.items(), key=lambda r: -statistics.geometric_mean(r[1])):
            print("  %-10s %8.3f" % (name, statistics.geometric_mean(s)))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="what", required=True)
    a = sub.add_parser("run")
    a.add_argument("files", nargs="+")
    a.add_argument("-n", dest="runs", type=int, default=3)
    a.add_argument("-t", dest="threads", type=int, default=1)
    a.add_argument("-c", dest="only", action="append")
    a.add_argument("--readers", type=int, default=1)
    b = sub.add_parser("score")
    for x in ("size", "packed", "compress", "restore"):
        b.add_argument(x, type=float)
    b.add_argument("--readers", type=int, default=1)
    o = p.parse_args()
    if o.what == "run":
        run(o)
    else:
        print("%.3f  (a plain copy is 1, the ratio %.3f the most there is)" % (
            score(o.size, o.packed, o.compress, o.restore, o.readers), o.size / o.packed))


if __name__ == "__main__":
    main()
