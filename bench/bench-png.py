#!/usr/bin/env python3
"""bench-png.py — drea -k zip on real PNG files, next to WebP lossless and JPEG XL.

    python3 bench/bench-png.py [-s hold] [-j N] [-o out.csv] [name...]

Fetches the packages named in png-corpus.json once (420 MB for `hold`, 65 MB for
`other`, which does not come from Ubuntu, 510 MB for `photo`, which takes minutes
a picture), checks every file by SHA-256, compresses it with drea, restores and compares; cwebp
and cjxl, where installed, get the same picture. They keep the pixels and not the
file, so they are spared what drea also has to write down. One row a file."""
import argparse
import csv
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import time
import urllib.request
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
SPEC = json.load(open(os.path.join(HERE, "png-corpus.json")))
KEEP = os.path.join(HERE, "corpus", "png")
FIELDS = ("set", "name", "bytes", "tool", "out_bytes", "comp_s", "decomp_s")


def sha(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def fetch(files):
    os.makedirs(KEEP, exist_ok=True)
    want = {}
    for f in files:
        if not os.path.exists(os.path.join(KEEP, f["sha256"])):
            want.setdefault(f["package"], []).append(f)
    for name, fs in want.items():
        url = SPEC["packages"][name]
        with tempfile.TemporaryDirectory(dir=KEEP) as td:
            print("fetching", url, file=sys.stderr)
            with urllib.request.urlopen(url, timeout=300) as r, open(td + "/pkg", "wb") as out:
                shutil.copyfileobj(r, out)
            if url.endswith(".deb"):
                subprocess.run(["dpkg-deb", "-x", td + "/pkg", td + "/x"], check=True)
            for f in fs:
                src = os.path.join(td, "x", f["path"])
                if not url.endswith(".deb"):
                    src = td + "/one"
                    with tarfile.open(td + "/pkg") as t, open(src, "wb") as out:
                        shutil.copyfileobj(t.extractfile(f["path"]), out)
                if sha(src) != f["sha256"]:
                    sys.exit(f["path"] + ": not the file that was measured")
                os.replace(src, os.path.join(KEEP, f["sha256"]))


def timed(cmd):
    t = time.time()
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return round(time.time() - t, 2)


def measure(drea, f):
    src, rows = os.path.join(KEEP, f["sha256"]), []
    with tempfile.TemporaryDirectory() as td:
        arc, back, png = td + "/a", td + "/b", td + "/a.png"
        c = timed([drea, "c", "-q", "-t", "1", "--no-verify", "-k", "zip", src, arc])
        d = timed([drea, "d", "-q", "-t", "1", arc, back])
        if sha(back) != f["sha256"]:
            sys.exit(f["name"] + ": came back different")
        rows.append(("drea -k zip", os.path.getsize(arc), c, d))
        shutil.copyfile(src, png)
        for tool, cmd in (("cwebp -lossless -exact -m 6 -q 100", ["cwebp", "-quiet", "-lossless", "-exact", "-m", "6", "-q", "100", png, "-o", arc]),
                          ("cjxl -d 0 -e 9", ["cjxl", "-d", "0", "-e", "9", "--num_threads=0", png, arc])):
            if shutil.which(cmd[0]):
                c = timed(cmd)
                rows.append((tool, os.path.getsize(arc), c, ""))
    return [(f["set"], f["name"], f["bytes"]) + r for r in rows]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-s", "--set", default="hold", choices=("hold", "tune", "other", "photo", "all"))
    ap.add_argument("-j", "--jobs", type=int, default=1, help="files at a time; more makes the times less reliable")
    ap.add_argument("-o", "--out", default="-")
    ap.add_argument("--drea", default="./drea")
    ap.add_argument("name", nargs="*", help="only files whose name matches")
    a = ap.parse_args()
    files = [f for f in SPEC["files"] if a.set in ("all", f["set"])
             and (not a.name or any(re.search(n, f["name"]) for n in a.name))]
    fetch(files)
    out = csv.writer(sys.stdout if a.out == "-" else open(a.out, "w", newline=""), lineterminator="\n")
    out.writerow(FIELDS)
    total = {}
    with ThreadPoolExecutor(a.jobs) as pool:
        for rows in pool.map(lambda f: measure(a.drea, f), sorted(files, key=lambda f: f["name"])):
            for r in rows:
                out.writerow(r)
                n, m = total.get(r[3], (0, 0))
                total[r[3]] = (n + r[2], m + r[4])
    for tool, (n, m) in total.items():
        print("%-36s %11d -> %11d  %.2f%% smaller" % (tool, n, m, 100 * (1 - m / n)), file=sys.stderr)


if __name__ == "__main__":
    main()
