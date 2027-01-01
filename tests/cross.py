#!/usr/bin/env python3
"""cross.py — do all machines write the same archives, and read each other's?

  cross.py make DIR             inputs of every kind; made once, as sin() is not the
                                same everywhere, and taken to all machines
  cross.py run DIR OUT          every input, plain and with -x, to OUT/archives and
                                back; OUT/hashes names what came out
  cross.py read DIR OUT         restores with this drea what `run` left in OUT
  cross.py same OUT OUT...      are the hashes the same? Exits non-zero if not

The DREA environment variable names the drea to use.
"""
import hashlib
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
DREA = os.environ.get("DREA", "./drea").split()
VIDEO = {"clip-70x45.yuv": "70x45", "loud.yuv": "48x32", "pan.yuv": "64x48"}


def sha256(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def make(d):
    os.makedirs(d, exist_ok=True)
    for kind, args in (("fixtures", []), ("ts", ["small"]), ("csv", ["small"]), ("packed", ["small"]), ("bf16", ["small"]), ("base", ["small"])):
        sub = os.path.join(d, kind)
        os.makedirs(sub, exist_ok=True)
        subprocess.run([sys.executable, "%s/gen_%s.py" % (HERE, kind), sub] + args, check=True)
    os.makedirs(d + "/ts-long", exist_ok=True)
    subprocess.run([sys.executable, HERE + "/gen_ts.py", d + "/ts-long"], check=True)
    for name in os.listdir(d + "/ts-long"):     # tables that take more than a few rows to be seen through
        if name not in ("related.f64", "alike.f64", "echo.f64", "table-written.f64", "changes.f64",
                        "bytes-first.f64"):
            os.remove("%s/ts-long/%s" % (d, name))
    for clip in ("loud", "pan"):
        with open("%s/fixtures/%s.yuv" % (d, clip), "wb") as f:
            subprocess.run([sys.executable, HERE + "/gen_video.py", clip], stdout=f, check=True)
    sound = "sine=f=330:d=2[a];anoisesrc=d=2:a=0.08:seed=3[b];[a][b]amix=inputs=2"
    for name, args in (("a.mp3", ["-ac", "2", "-b:a", "96k"]), ("b.mp3", ["-ar", "22050", "-b:a", "32k"])):
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi", "-i", sound, "-c:a", "libmp3lame"] + args
                       + ["%s/fixtures/%s" % (d, name)], stdin=subprocess.DEVNULL, check=True)


def cases(d):
    for sub in sorted(os.listdir(d)):
        for name in sorted(os.listdir(os.path.join(d, sub))):
            path = os.path.join(d, sub, name)
            if name.endswith(".base"):
                continue
            geometry = ["-g", VIDEO[name]] if name in VIDEO else []
            for mode in ([], ["-x"]):
                yield path, geometry + mode + base_of(path), "%s-%s%s.drea" % (sub, name, "-x" if mode else "")


def base_of(path):
    """What a model that was trained on from another needs, both to write and to read."""
    return ["--base", path[:-6] + ".base"] if path.endswith(".tuned") else []


def each(work, items):
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        lines = list(pool.map(work, items))
    bad = [x for x in lines if x.startswith("BAD")]
    print("\n".join(bad[:20] + ["%d archives, %d bad" % (len(lines), len(bad))]))
    return lines, bool(bad)


def restores(arc, path):
    p = subprocess.run(DREA + ["v", "-q"] + base_of(path) + [arc, path], capture_output=True, timeout=1200)
    return p.returncode == 0


def run(d, out):
    os.makedirs(out + "/archives", exist_ok=True)

    def one(case):
        path, args, name = case
        arc = "%s/archives/%s" % (out, name)
        p = subprocess.run(DREA + ["c", "-q", "--no-verify"] + args + [path, arc], capture_output=True, timeout=1200)
        if p.returncode:
            return "BAD %s: exit %d, %s" % (name, p.returncode, p.stderr.decode()[-200:].strip())
        return "%s  %s" % (sha256(arc), name) if restores(arc, path) else "BAD %s: does not come back" % name

    lines, bad = each(one, list(cases(d)))
    with open(out + "/hashes", "w") as f:
        f.write("\n".join(lines) + "\n")
    return bad


def read(d, out):
    def one(case):
        path, _, name = case
        return "ok" if restores("%s/archives/%s" % (out, name), path) else "BAD %s is not read" % name

    return each(one, list(cases(d)))[1]


def same(outs):
    first, bad = open(outs[0] + "/hashes").read().split("\n"), False
    for o in outs[1:]:
        other = open(o + "/hashes").read().split("\n")
        differ = [b.split("  ")[-1] for a, b in zip(first, other) if a != b]
        bad |= bool(differ) or len(first) != len(other)
        print("%s and %s: %d of %d archives differ" % (outs[0], o, len(differ), len(first) - 1), *differ[:12])
    return bad


what, args = sys.argv[1], sys.argv[2:]
sys.exit(same(args) if what == "same" else {"make": make, "run": run, "read": read}[what](*args))
