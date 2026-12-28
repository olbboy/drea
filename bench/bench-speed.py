#!/usr/bin/env python3
"""bench-speed.py — how fast is each mode of drea on this machine, next to others?

  bench-speed.py make DIR                      the inputs; made once and taken to every
                                               machine, so that all of them do the same work
  bench-speed.py run DIR OUT.csv NAME=DREA...  times every drea given, in turns
  bench-speed.py table RUN.csv...              MB/s side by side, and against the first

The inputs are real files, taken by SHA-256 from the corpora of bench-max.py and
bench-sensor.py, but for one of generated telemetry. Each command is run --rounds
times (default 5), the builds taking turns, so that a slow minute of a shared machine
does not fall on one of them; the best round counts, and `spread` is how far the
median lies above it. Times are of the whole command, on one thread unless the name of
the case says otherwise, without the check that follows compression. Every archive is
restored and compared, and its hash is in the table: it has to be the same everywhere.

`xz` is the same work for each machine with code that has nothing of ours in it.
"""
import argparse
import csv
import hashlib
import importlib.util
import lzma
import os
import platform
import statistics
import struct
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
FIELDS = ["build", "case", "bytes", "out_bytes", "out_sha256", "compress_s", "compress_spread",
          "restore_s", "restore_spread"]
# name of the case, input, options, threads (0: all there are)
CASES = [
    ("lz", "general.bin", ["-k", "lz"], 1),
    ("lz, all threads", "general.bin", ["-k", "lz"], 0),
    ("ts column", "telemetry.f64", ["-k", "ts"], 1),
    ("ts table", "table.f64", ["-k", "ts"], 1),
    ("ts table, all threads", "table.f64", ["-k", "ts"], 0),
    ("vid", "clip.yuv", ["-k", "vid", "-g", "1280x720"], 1),
    ("-x general", "tsc.js", ["-k", "lz", "-x"], 1),
    ("-x ts table", "table-2m.f64", ["-k", "ts", "-x"], 1),
    ("-x ts table, all threads", "table-2m.f64", ["-k", "ts", "-x"], 0),
    ("-x csv", "table-2m.csv", ["-k", "lz", "-x"], 1),
    ("-x vid", "clip-2f.yuv", ["-k", "vid", "-g", "1280x720", "-x"], 1),
    ("mp3", "game-start-01-start-of-1812-overture.mp3", ["-k", "mp3"], 1),
    ("jpg", "building-fireproof.jpg", ["-k", "jpg"], 1),
    ("zip", "template.docx", ["-k", "zip"], 1),
]


def sha256(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def other(name):
    spec = importlib.util.spec_from_file_location(name.replace("-", "_"), os.path.join(HERE, name + ".py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def make(args):
    """Fetches what is not there yet."""
    os.makedirs(args.dir, exist_ok=True)
    big, sensor = other("bench-max"), other("bench-sensor")
    os.makedirs(big.CORPUS, exist_ok=True)
    os.makedirs(sensor.DATA, exist_ok=True)

    def entry(name):
        e = next(e for e in big.manifest(None) if e["name"] == name)
        path = os.path.join(big.CORPUS, name)
        if not (os.path.exists(path) and sha256(path) == e["sha256"]):
            big.obtain(e, path, tempfile.mkdtemp())
        assert sha256(path) == e["sha256"], name
        return open(path, "rb").read()

    def put(name, data):
        with open(os.path.join(args.dir, name), "wb") as f:
            f.write(data)

    general = [entry(e["name"]) for e in big.manifest("general")]
    put("general.bin", b"".join(g[:1 << 20] for g in general))
    put("tsc.js", entry("tsc.js")[:1 << 19])
    put("clip.yuv", entry("bedroom-720p.yuv"))
    put("clip-2f.yuv", entry("bedroom-720p.yuv")[:2 * 1280 * 720 * 3 // 2])
    for name in ("game-start-01-start-of-1812-overture.mp3", "building-fireproof.jpg", "template.docx"):
        put(name, entry(name))
    put("telemetry.f64", b"".join(open(os.path.join(HERE, "corpus", n), "rb").read()
                                  for n in ("battery-soc.f64", "grid-freq.f64", "historian-timestamped.f64")))

    e = next(e for e in sensor.corpus() if e["name"] == "pv9068-environment")
    path = os.path.join(sensor.DATA, e["file"])
    if not (os.path.exists(path) and sha256(path) == e["sha256"]):
        subprocess.run(["curl", "-sSfL", "--retry", "3", "-o", path, e["url"]], check=True)
    assert sha256(path) == e["sha256"], e["file"]
    text = open(path, "rb").read()
    put("table-2m.csv", text[:text.rindex(b"\n", 0, 2 << 20) + 1])
    rows = csv.reader(text.decode().splitlines())
    next(rows)
    out = bytearray()
    for r in rows:                              # the numbers of each row; the first column is the time
        out += struct.pack("<%dd" % (len(r) - 1), *(float(x) if x else float("nan") for x in r[1:]))
    width = 8 * (len(r) - 1)
    put("table.f64", out)
    put("table-2m.f64", out[:(2 << 20) // width * width])
    for name in sorted(os.listdir(args.dir)):
        print("%10d  %s  %s" % (os.path.getsize(os.path.join(args.dir, name)), sha256(os.path.join(args.dir, name))[:16], name))


def clock(cmd):
    t = time.perf_counter()
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
    return time.perf_counter() - t


def run(args):
    builds = [b.split("=", 1) for b in args.builds]
    cpus = os.cpu_count()
    print(platform.platform(), platform.machine(), cpus, "processors", flush=True)
    rows = []

    def row(build, case, size, out_size, digest, c, d):
        best = [min(c), min(d)]
        far = [statistics.median(x) / b - 1 for x, b in zip((c, d), best)]
        rows.append(dict(zip(FIELDS, [build, case, size, out_size, digest, "%.4f" % best[0], "%.3f" % far[0],
                                      "%.4f" % best[1], "%.3f" % far[1]])))
        print("%-14s %-26s %9.2f %9.2f MB/s   spread %3.0f%% %3.0f%%  %s" % (
            build, case, size / 1e6 / best[0], size / 1e6 / best[1], 100 * far[0], 100 * far[1], digest[:12]), flush=True)

    with tempfile.TemporaryDirectory(dir="/dev/shm" if os.path.isdir("/dev/shm") else None) as tmp:
        for case, name, opts, threads in CASES:
            if args.case and args.case not in case:
                continue
            src = os.path.join(args.dir, name)
            t = ["-q", "-t", str(threads or cpus)]
            times = {b: ([], []) for b, _ in builds}
            for r in range(args.rounds):
                for b, drea in builds if r % 2 == 0 else builds[::-1]:
                    arc, back = os.path.join(tmp, b + ".drea"), os.path.join(tmp, b + ".back")
                    times[b][0].append(clock([drea, "c", "--no-verify"] + t + opts + [src, arc]))
                    times[b][1].append(clock([drea, "d"] + t + [arc, back]))
            for b, _ in builds:
                arc, back = os.path.join(tmp, b + ".drea"), os.path.join(tmp, b + ".back")
                assert sha256(back) == sha256(src), (b, case)
                row(b, case, os.path.getsize(src), os.path.getsize(arc), sha256(arc), *times[b])
        if not args.case:
            raw = open(os.path.join(args.dir, "general.bin"), "rb").read()
            c, d = [], []
            for _ in range(args.rounds):
                t = time.perf_counter()
                z = lzma.compress(raw, preset=6)
                c.append(time.perf_counter() - t)
                t = time.perf_counter()
                assert lzma.decompress(z) == raw
                d.append(time.perf_counter() - t)
            row("xz", "xz general", len(raw), len(z), "", c, d)
    with open(args.out, "w", newline="") as f:
        w = csv.DictWriter(f, FIELDS)
        w.writeheader()
        w.writerows(rows)


def table(args):
    runs = {}
    for path in args.runs:
        for r in csv.DictReader(open(path)):
            where = os.path.splitext(os.path.basename(path))[0]
            runs.setdefault(where if r["build"] == "xz" else where + " " + r["build"], {})[r["case"]] = r
    for part in ("compress_s", "restore_s"):
        names = [n for n in runs if len(runs[n]) > 1]
        print("\n%s, MB/s\n| case | %s |\n|---|%s" % (part[:-2], " | ".join(names), "---:|" * len(names)))
        for case in [c[0] for c in CASES]:
            print("| %s | %s |" % (case, " | ".join(
                "%.2f" % (int(runs[n][case]["bytes"]) / 1e6 / float(runs[n][case][part])) for n in names)))
    for n in runs:
        r = runs[n].get("xz general")
        if r:
            print("xz on %s: %.2f and %.1f MB/s" % (n, int(r["bytes"]) / 1e6 / float(r["compress_s"]),
                                                    int(r["bytes"]) / 1e6 / float(r["restore_s"])))
    hashes = {}
    for n in runs:
        for case, r in runs[n].items():
            if r["out_sha256"]:
                hashes.setdefault(case, set()).add(r["out_sha256"])
    odd = [c for c, h in hashes.items() if len(h) > 1]
    print("archives that are not the same everywhere:", odd or "none of %d" % len(hashes))
    return bool(odd)


p = argparse.ArgumentParser()
sub = p.add_subparsers(required=True)
q = sub.add_parser("make"); q.add_argument("dir"); q.set_defaults(go=make)
q = sub.add_parser("run"); q.add_argument("dir"); q.add_argument("out"); q.add_argument("builds", nargs="+")
q.add_argument("--rounds", type=int, default=5); q.add_argument("--case"); q.set_defaults(go=run)
q = sub.add_parser("table"); q.add_argument("runs", nargs="+"); q.set_defaults(go=table)
a = p.parse_args()
sys.exit(a.go(a))
