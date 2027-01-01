#!/usr/bin/env python3
"""bench-formulas.py — how many columns of a table can be worked out from the others?

  bench-formulas.py check                 tables made up with known formulas: all must be found
  bench-formulas.py control <out.csv>     real tables, each column turned round by itself: none may be
  bench-formulas.py find <out.csv>        the real tables
  bench-formulas.py size <found.csv> <out.csv> [-x]
                                          compressed, before and after such columns are taken out

Options: -g NAME  only this table (repeatable)

Three families, on up to 32 columns, of the same row or the one before:
  sum      weights times columns, plus a constant (its own last value may be one)
  product  a constant times two or three columns, each multiplied or divided
  root     of a sum of weights times squares
Weights are learnt on the first half and judged on all of the table.

A guess is rounded to the numbers the column is made of: decimals of d digits,
float32, or bare doubles. What is left is a whole number of such units.
  exact  99% of the rows, and 95% of those where the column has just changed, agree in all 64 bits
  near   the same shares are at most 2 units off, and the column spans 1000 units

Needs numpy and pyarrow, the corpus of bench-sensor.py, and `drea` built by make.
"""
import argparse
import csv
import importlib.util
import json
import multiprocessing as mp
import multiprocessing.pool
import os
import subprocess
import sys
import tempfile
import time
import zlib

for k in ("OPENBLAS_NUM_THREADS", "VECLIB_MAXIMUM_THREADS", "OMP_NUM_THREADS"):
    os.environ.setdefault(k, "1")
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
DREA = os.environ.get("DREA", os.path.join(HERE, "..", "drea"))
SAMPLE, KMAX = 1500, 32
EXACT, CHANGED, NEAR, SPAN, DISTINCT = 0.99, 0.95, 2, 1000, 50
ULPS = 64                                       # how badly a decimal may have been read or printed
BIG = 2.0 ** 53
WORKERS = max(1, (os.cpu_count() or 2) * 2 // 3)
np.seterr(all="ignore")


def sensor():
    s = importlib.util.spec_from_file_location("bench_sensor", os.path.join(HERE, "bench-sensor.py"))
    m = importlib.util.module_from_spec(s)
    s.loader.exec_module(m)
    return m


# --- the numbers a column is made of -----------------------------------------------------

def same(a, b):
    return a.view("i8") == b.view("i8")


def order(v):
    u = v.view("i8")
    return np.where(u < 0, np.int64(-2 ** 63) - u, u)


def unorder(n):
    return np.where(n < 0, np.int64(-2 ** 63) - n, n).view("f8")


class Unit:
    """`of` gives whole numbers, `back` the doubles they stand for."""
    def __init__(self, y):
        v = y[np.isfinite(y)]
        s = v if v.size < 20000 else v[np.linspace(0, v.size - 1, 20000).astype(int)]
        self.kind = "f64"
        for d in range(13):
            n = np.rint(s * 10.0 ** d)
            if np.abs(n).max(initial=0) >= BIG:
                break
            if 1000 * ULPS * np.spacing(np.abs(s).max(initial=0)) > 10.0 ** -d:
                break                           # too fine to tell from a bare double
            if (np.abs(n / 10.0 ** d - s) <= ULPS * np.spacing(np.abs(s))).mean() >= 0.999:
                self.kind, self.scale = d, 10.0 ** d
                return
        if same(s.astype("f4").astype("f8"), s).mean() >= 0.999:
            self.kind = "f32"

    def of(self, v):
        if self.kind == "f64":
            return order(v).astype("f8") if v.size == 0 else order(v)
        if self.kind == "f32":
            u = v.astype("f4").view("i4").astype("i8")
            return np.where(u < 0, -2 ** 31 - u, u)
        return np.nan_to_num(np.rint(v * self.scale), nan=0, posinf=0, neginf=0).astype("i8")

    def back(self, n):
        if self.kind == "f64":
            return unorder(n)
        if self.kind == "f32":
            return np.where(n < 0, -2 ** 31 - n, n).astype("i4").view("f4").astype("f8")
        return n / self.scale

    def size(self, v):
        """how large a unit is near each v"""
        if self.kind == "f64":
            return np.spacing(np.abs(v))
        if self.kind == "f32":
            return np.spacing(np.abs(v).astype("f4")).astype("f8")
        return np.full(v.shape, 1 / self.scale)


# --- formulas ----------------------------------------------------------------------------

def lagged(a):
    return np.concatenate(([np.nan], a[:-1]))


def work_out(f, T):
    """f = dict(kind, terms=[(column, lag, weight or power)], const, over) -> a guess per row"""
    def src(c, lag):
        return lagged(T[c]) if lag else T[c]
    rows = T[f["terms"][0][0]].size
    if f["kind"] == "product":
        r = np.full(rows, 1.0)
        for c, lag, e in f["terms"]:
            x = src(c, lag)
            r = r * x if e > 0 else np.where(x == 0, 0.0, r / x)
        return r * f["const"] if f["over"] == 1 else r / f["over"]
    r = np.zeros(rows)
    for c, lag, w in f["terms"]:
        x = src(c, lag)
        r = r + w * (x * x if f["kind"] == "root" else x)
    if f["kind"] == "root":
        return np.sqrt(r)
    return r / f["over"] + f["const"]


def judge(f, T, t, unit):
    """-> share of rows exact, exact where it changed, near, near where it changed"""
    y = T[t]
    ok = np.isfinite(y)
    p = work_out(f, T)
    has = np.isfinite(p)
    u, g = unit.of(y), unit.of(np.where(has, p, 0.0))
    off = np.abs((u - g).astype("f8"))
    ex = has & same(unit.back(g) + 0.0, y + 0.0)
    ne = has & (off <= NEAR)
    ch = ok & np.concatenate(([False], y[1:] != y[:-1]))
    n, m = max(1, ok.sum()), max(1, ch.sum())
    return (ex & ok).sum() / n, (ex & ch).sum() / m, (ne & ok).sum() / n, (ne & ch).sum() / m


def score(j):
    return (min(j[0] / EXACT, j[1] / CHANGED, 1), min(j[2] / EXACT, j[3] / CHANGED, 1), sum(j))


def grade(j, span):
    if j[0] >= EXACT and j[1] >= CHANGED:
        return "exact"
    if j[2] >= EXACT and j[3] >= CHANGED and span >= SPAN:
        return "near"
    return ""


NICE = sorted({p / q for q in (1, 3, 6, 7, 9, 12, 24, 30, 36, 48, 60, 90, 360, 3600) for p in range(1, 13)}
              | {np.sqrt(3), np.sqrt(3) * .5, 1 / np.sqrt(3), np.sqrt(2), np.pi, np.pi / 180, 180 / np.pi})


def nice(a, err):
    """the simplest number within err of a, or a"""
    if a == 0 or not np.isfinite(a):
        return a
    if abs(a) <= err:
        return 0.0
    m = abs(a)
    for d in range(1, 9):
        c = float("%.*e" % (d - 1, m))
        if abs(c - m) <= err:
            return float(np.copysign(c, a))
        if d == 3:
            for n in NICE:
                k = round(float(np.log10(m / n)))
                c = n * 10.0 ** k
                if abs(c - m) <= err:
                    return float(np.copysign(c, a))
    return a


def least(A, b):
    s = np.sqrt((A * A).mean(0))
    s[s == 0] = 1
    return np.linalg.lstsq(A / s, b, rcond=1e-13)[0] / s


def robust(A, b, keep):
    """least squares, leaving out the rows that do not follow -> weights, rows kept, rms"""
    for _ in range(5):
        w = least(A[keep], b[keep])
        r = np.abs(A @ w - b)
        new = r <= max(6 * np.median(r[keep]), 1e-300)
        if new.sum() < 0.6 * b.size or (new == keep).all():
            break
        keep = new
    w = least(A[keep], b[keep])
    return w, keep, np.sqrt(np.mean((A[keep] @ w - b[keep]) ** 2))


def sums(T, t, unit, rows, pool, kind, kmax):
    """weights for T[t] from pool = [(column, lag)], few of them; [] if there are none"""
    y = T[t][rows]
    X = np.stack([T[c][rows - lag] for c, lag in pool], 1)
    good = np.isfinite(X)
    use = np.flatnonzero(good.mean(0) >= 0.9)
    while use.size and good[:, use].all(1).sum() < 200:
        use = np.delete(use, good[:, use].mean(0).argmin())
    if not use.size:
        return []
    r = good[:, use].all(1) & (y > 0 if kind == "root" else True)
    if r.sum() < 100:
        return []
    X, y = X[r][:, use], y[r]
    move = X.std(0) > 0
    X, use = X[:, move], use[move]
    if not use.size:
        return []
    u = unit.size(y)
    u = np.maximum(u, np.median(u))             # doubles near 0 are not to outweigh the rest
    if kind == "root":
        weigh = 1 / (2 * np.abs(y) * u)
        X, b = X * X, y * y
    else:
        weigh, b = 1 / u, y
    if use.size + 1 > 0.7 * y.size:
        return []
    one = np.ones((y.size, 1 if kind == "sum" else 0))
    mid = X.mean(0) if kind == "sum" else np.zeros(X.shape[1])
    b0 = b.mean() if kind == "sum" else 0.0
    A = np.hstack([X - mid, one]) * weigh[:, None]
    b = (b - b0) * weigh
    scale = np.sqrt(np.mean(b * b))
    w, keep, floor = robust(A, b, np.ones(y.size, bool))
    limit = max(2.0, 1e-9 * scale)
    if floor > limit:                           # not even with all of the columns
        return []
    goal = max(1.5 * floor, 1e-11 * scale)
    # one column after the other: the one that leaves least
    K = A[keep]
    size = np.sqrt((K * K).sum(0))
    size[size == 0] = 1
    Q, rest, picked = K / size, b[keep].copy(), []
    if kind == "sum":                           # the constant is free
        picked.append(K.shape[1] - 1)
        q = Q[:, -1].copy()
        rest -= q * (q @ rest)
        Q -= np.outer(q, q @ Q)
    done = None
    while len(picked) - one.shape[1] < min(kmax, use.size):
        n = np.sqrt((Q * Q).sum(0))
        gain = np.where(n > 1e-7, np.abs(rest @ Q) / np.where(n > 0, n, 1), -1)
        gain[picked] = -1
        i = int(gain.argmax())
        if gain[i] <= 0:
            break
        q = Q[:, i] / n[i]
        rest -= q * (q @ rest)
        Q -= np.outer(q, q @ Q)
        picked.append(i)
        if np.sqrt(np.mean(rest * rest)) <= max(goal, 0.0) * 1.05:
            done = robust(A[:, picked], b, keep)
            if done[2] <= goal * 1.1:
                break
            done = None
    if done is None:                            # two that only help together: start from all, drop the idle
        part = np.abs(w) * np.sqrt((A[keep] ** 2).mean(0))
        by = [int(i) for i in np.argsort(-part) if i < use.size]
        for k in (kmax, 2 * kmax, 4 * kmax):
            picked = by[:k] + ([use.size] if kind == "sum" else [])
            z = robust(A[:, picked], b, keep)
            if z[2] <= goal * 1.1:
                done = z
                break
    if done is None:
        return []
    w, keep, rms = done
    i = 0
    while i < len(picked):                      # which of them were not needed after all?
        less = picked[:i] + picked[i + 1:]
        if picked[i] < use.size and len(less) > one.shape[1]:
            z = robust(A[:, less], b, keep)
            if z[2] <= max(1.1 * rms, goal):
                picked, w, keep = less, z[0], z[1]
                continue
        i += 1
    ids = [i for i in picked if i < use.size]
    if not ids or len(ids) > kmax:
        return []
    w = np.array([w[picked.index(i)] for i in ids])
    K = A[keep][:, ids]
    size = np.sqrt((K * K).sum(0))
    dev = np.sqrt(np.diag(np.linalg.pinv((K / size).T @ (K / size)))) / size
    err = 8 * max(rms, 0.3) * dev + 1e-12 * np.abs(w)
    src = [pool[use[i]] for i in ids]
    out = []
    for snap in (True, False):
        v = np.array([nice(a, e) for a, e in zip(w, err)]) if snap else w
        if not v.any():
            continue
        part = [(s, a, i) for s, a, i in zip(src, v, ids) if a]
        r = y - X[:, [i for _, _, i in part]] @ np.array([a for _, a, _ in part]) if kind == "sum" else np.zeros(1)
        c = float(np.median(r[keep])) if kind == "sum" else 0.0
        terms = [(int(s[0]), int(s[1]), float(a)) for s, a, _ in part]
        if kind == "root":
            out.append(dict(kind=kind, terms=terms, const=0.0, over=1))
            continue
        ce = float(np.median(u)) * 0.6
        for const in {c, nice(c, ce), 0.0 if abs(c) <= 2 * ce else c}:
            out.append(dict(kind=kind, terms=terms, const=const, over=1))
            q = round(1 / abs(terms[0][2])) if abs(terms[0][2]) < 0.9 else 1
            if snap and q > 1:                  # a mean: add, then divide
                whole = [round(a * q, 9) for _, _, a in terms]
                if all(abs(a - round(a)) < 1e-9 for a in whole):
                    out.append(dict(kind=kind, terms=[(c_, l, float(round(a))) for (c_, l, _), a in zip(terms, whole)],
                                    const=const, over=q))
    return out


def products(T, t, unit, rows, rng):
    y = np.abs(T[t][rows])
    big = y >= np.median(y[y > 0]) if (y > 0).any() else y > 0
    rows, y = rows[big], y[big]
    cols = [c for c in range(len(T)) if c != t]
    if rows.size < 100 or not cols:
        return []
    X = np.stack([T[c][rows] for c in cols], 1)
    good = np.isfinite(X) & (X != 0)
    use = np.flatnonzero(good.mean(0) >= 0.9)
    while use.size and good[:, use].all(1).sum() < 100:
        use = np.delete(use, good[:, use].mean(0).argmin())
    if not use.size:
        return []
    r = good[:, use].all(1)
    X, y, sy = X[r][:, use], y[r], T[t][rows][r]
    L, ly = np.log(np.abs(X)), np.log(y)
    p, tries = use.size, set()
    for _ in range(4):
        s = rng.choice(y.size, min(60, y.size), replace=False)
        A, b = L[s] - L[s].mean(0), ly[s] - ly[s].mean()
        G, g, v = A.T @ A, A.T @ b, b @ b
        d = np.diag(G)
        for e1, e2 in ((1, 1), (1, -1), (-1, -1)):
            left = v - 2 * e1 * g[:, None] - 2 * e2 * g[None] + d[:, None] + d[None] + 2 * e1 * e2 * G
            if e1 == e2:
                left = np.where(np.tri(p, k=-1, dtype=bool), np.inf, left)
            else:
                np.fill_diagonal(left, np.inf)
            for i in np.argpartition(left, min(8, left.size - 1), None)[:8]:
                i, j = divmod(int(i), p)
                if not np.isfinite(left[i, j]):
                    continue
                tries.add(((i, e1), (j, e2)))
                rest = b - e1 * A[:, i] - e2 * A[:, j]
                for e3 in (1, -1):
                    far = ((rest[:, None] - e3 * A) ** 2).sum(0)
                    k = int(far.argmin())
                    if (k, -e3) not in ((i, e1), (j, e2)):
                        tries.add(tuple(sorted(((i, e1), (j, e2), (k, e3)))))
        for e in (1, -1):
            for i in np.argsort(v - 2 * e * g + d)[:3]:
                tries.add(((int(i), e),))
    ranked = []
    u = unit.size(y)
    for terms in tries:
        m = np.prod([X[:, i] if e > 0 else 1 / X[:, i] for i, e in terms], 0)
        q = sy / m
        c = float(np.median(q))
        ranked.append((float(np.median(np.abs(c * m - sy) / u)), len(terms), terms, c, m, q))
    ranked.sort(key=lambda a: (max(a[0], .5), a[1], a[0]))
    out = []
    for off, _, terms, c, m, q in ranked[:6]:
        if off > 4 * max(1, NEAR) and off > 1e-9 * np.median(y / u):
            continue
        # each row says between which two numbers the constant lies
        room = 0.5 * u / np.abs(m)
        lo, hi = np.quantile(q - room, 0.97), np.quantile(q + room, 0.03)
        best = (lo + hi) / 2 if lo < hi else c
        wide = max((hi - lo) / 2, 0) + 3e-16 * abs(best)
        f = [(int(cols[use[i]]), 0, int(e)) for i, e in terms]
        for a in {c, best, nice(best, wide), nice(c, 3 * float(np.median(np.abs(q - c))) + 3e-16 * abs(c))}:
            if a and np.isfinite(a):
                out.append(dict(kind="product", terms=f, const=float(a), over=1))
                if abs(a) < 1 and abs(1 / a - round(1 / a)) < 1e-9 * abs(1 / a):
                    out.append(dict(kind="product", terms=f, const=1.0, over=float(round(1 / a))))
    return out


TABLE = None                                    # shared with the workers by fork


def search(t):
    """-> (t, why not, or the best formula with what it reaches)"""
    T = TABLE
    y = T[t]
    ok = np.isfinite(y)
    v = np.unique(y[ok])
    if v.size < DISTINCT:
        return t, "empty" if not v.size else "constant" if v.size == 1 else "few values", None, None, 0
    unit = Unit(y)
    span = (y[ok].max() - y[ok].min()) / float(np.median(unit.size(y[ok])))
    rng = np.random.default_rng(zlib.crc32(b"%d" % t))
    half = y.size // 2
    rows = np.flatnonzero(ok[1:half] & (y[1:half] != y[:half - 1])) + 1
    if rows.size < 200:                         # the first half says too little
        rows = np.flatnonzero(ok[1:] & (y[1:] != y[:-1])) + 1
    if rows.size < 50:
        return t, "few values", None, None, 0
    if rows.size > SAMPLE:
        rows = np.sort(rng.choice(rows, SAMPLE, replace=False))
    others = [(c, 0) for c in range(len(T)) if c != t and np.isfinite(T[c]).any()]
    best, top = None, (0, 0, 0)

    def consider(fs):
        nonlocal best, top
        for f in fs:
            if all(c == t for c, _, _ in f["terms"]):
                continue
            j = judge(f, T, t, unit)
            s = score(j)
            if s > top:
                best, top = (f, j), s
        return best is not None and grade(best[1], span) == "exact"

    for go in (lambda: sums(T, t, unit, rows, others, "sum", KMAX),
               lambda: products(T, t, unit, rows, rng),
               lambda: sums(T, t, unit, rows, others + [(c, 1) for c, _ in others] + [(t, 1)], "sum", KMAX),
               lambda: sums(T, t, unit, rows, others, "root", 3)):
        if others and consider(go()):
            break
    if best is None:
        return t, "", None, None, span
    return t, grade(best[1], span), best[0], best[1], span


def ready(cols):
    """columns as doubles; time stamps count from their first, which a double can hold"""
    return [(a - a[0]).astype("f8") if a.dtype.kind == "i" else a.astype("f8") for _, a in cols]


def look(cols):
    global TABLE
    TABLE = ready(cols)
    with mp.get_context("fork").Pool(min(WORKERS, len(TABLE))) as p:
        return p.map(search, range(len(TABLE)), 1)


def tell(f, names, t):
    def n(c, lag):
        return ("itself" if c == t else names[c]) + (" before" if lag else "")
    if f["kind"] == "product":
        s = " ".join(("* " if e > 0 else "/ ") + n(c, lag) for c, lag, e in f["terms"])
        return s + (" * %.12g" % f["const"] if f["over"] == 1 else " / %.12g" % f["over"])
    s = " ".join("%+.12g*%s" % (w, n(c, lag) + ("^2" if f["kind"] == "root" else "")) for c, lag, w in f["terms"])
    if f["kind"] == "root":
        return "root(%s)" % s
    return ("(%s)/%g" % (s, f["over"]) if f["over"] != 1 else s) + (" %+.12g" % f["const"] if f["const"] else "")


FIELDS = ["table", "column", "name", "unit", "grade", "exact", "exact_changed", "near", "near_changed", "terms", "formula", "code"]


def find(o, turn=False):
    m = sensor()
    w = csv.DictWriter(open(o.out[0], "w", newline=""), FIELDS, lineterminator="\n")
    w.writeheader()
    for e in m.corpus():
        if o.g and e["name"] not in o.g:
            continue
        cols = m.load(e)
        if turn:
            rng = np.random.default_rng(7)
            cols = [(n, np.roll(a, int(rng.integers(a.size // 10, a.size * 9 // 10)))) for n, a in cols]
        s = time.time()
        got = look(cols)
        names = [n for n, _ in cols]
        for t, g, f, j, _ in got:
            r = dict(table=e["name"], column=t, name=names[t], unit=Unit(TABLE[t]).kind, grade=g)
            if f:
                r.update(zip(FIELDS[5:9], ("%.5f" % x for x in j)))
                r.update(terms=len(f["terms"]), formula=tell(f, names, t), code=json.dumps(f))
            w.writerow(r)
        c = {k: sum(g == k for _, g, *_ in got) for k in ("exact", "near", "empty", "constant", "few values", "")}
        print("%-20s %3d columns: %3d exact, %3d near, %3d not, %3d too simple  (%.0f s)"
              % (e["name"], len(cols), c["exact"], c["near"], c[""], c["empty"] + c["constant"] + c["few values"],
                 time.time() - s), flush=True)


# --- what it saves -----------------------------------------------------------------------

class Left:
    """What is stored for a column taken out: `rest`, a number a row, and `aside`, rows to be put back as they were."""
    def __init__(self, f, T, t):
        y = T[t]
        self.f, self.t, self.unit, self.aside = f, t, Unit(y), {}
        n = self.guess(work_out(f, T))
        r = self.unit.of(np.where(np.isfinite(y), y, 0.0)) - n
        r = np.where(np.isfinite(y) & (np.abs(r.astype("f8")) < BIG), r, 0).astype("f8")
        r[np.isnan(y)] = np.nan
        self.rest = r
        for i in np.flatnonzero(~same(self.value(n, r), y)):
            self.aside[int(i)] = y[i]
            r[i] = 0
        self.cost = 16 + 10 * len(f["terms"]) + 16 * len(self.aside)

    def guess(self, p):
        has = np.isfinite(p)
        return np.where(has, self.unit.of(np.where(has, p, 0.0)), 0)

    def value(self, n, r):
        return np.where(np.isnan(r), np.nan, self.unit.back(n + np.nan_to_num(r).astype("i8")))

    def restore(self, T):
        """T: the other columns; those it needs must be there, its own is not looked at"""
        T = list(T)
        T[self.t] = None
        if not any(c == self.t for c, _, _ in self.f["terms"]):
            y = self.value(self.guess(work_out(self.f, T)), self.rest)
            y[list(self.aside)] = list(self.aside.values())
            return y
        f, y, last = self.f, np.empty(self.rest.size), np.full(1, np.nan)    # row by row, each needs the last
        parts = [(None if c == self.t else lagged(T[c]) if lag else T[c], w) for c, lag, w in f["terms"]]
        for i in range(y.size):
            r = np.zeros(1)
            for x, w in parts:
                r = r + w * (last if x is None else x[i:i + 1])
            last = self.value(self.guess(r / f["over"] + f["const"]), self.rest[i:i + 1])
            if i in self.aside:
                last = np.array([self.aside[i]])
            y[i] = last[0]
        return y


def rebuild(new, out):
    """the whole table from the columns that stayed; fails if two that went need each other"""
    T = [None if i in out else a for i, a in enumerate(new)]
    todo = set(out)
    while todo:
        can = [t for t in todo if all(c == t or T[c] is not None for c, _, _ in out[t].f["terms"])]
        assert can, "a circle"
        for t in can:
            T[t] = out[t].restore(T)
            todo.remove(t)
    return T


def drea(cols, *flags):
    with tempfile.TemporaryDirectory() as d:
        np.stack(cols, 1).tofile(d + "/a.f64")
        r = subprocess.run([DREA, "c", "-q", "-k", "ts", *flags, d + "/a.f64", d + "/a.drea"], capture_output=True, text=True)
        if r.returncode:
            sys.exit("drea: " + r.stderr)
        return os.path.getsize(d + "/a.drea")


def parquet(cols):
    import pyarrow as pa
    import pyarrow.parquet as pq
    best = 0
    t = pa.table({"c%d" % i: a for i, a in enumerate(cols)})
    for kw in ({}, dict(use_dictionary=False, use_byte_stream_split=True)):
        sink = pa.BufferOutputStream()
        pq.write_table(t, sink, compression="zstd", compression_level=19, row_group_size=1 << 20, **kw)
        n = sink.getvalue().size
        best = min(best or n, n)
    return best


def one(job):
    return drea([job])


def choose(T, found, grades):
    """the columns to take out: those that save most first, never one that its own sources need"""
    want = [(int(r["column"]), json.loads(r["code"])) for r in found if r["grade"] in grades]
    rest = [Left(f, T, t) for t, f in want]
    with mp.pool.ThreadPool(WORKERS) as p:
        was, now = p.map(one, [T[t] for t, _ in want]), p.map(one, [r.rest for r in rest])
    out, needs = {}, {}
    for i in sorted(range(len(want)), key=lambda i: now[i] - was[i]):
        t, f = want[i]
        if now[i] + rest[i].cost >= was[i]:
            continue
        todo, seen = [c for c, _, _ in f["terms"] if c != t], set()
        while todo:
            c = todo.pop()
            if c not in seen:
                seen.add(c)
                todo += needs.get(c, [])
        if t not in seen:
            needs[t] = [c for c, _, _ in f["terms"] if c != t]
            out[t] = rest[i]
    new = [out[i].rest if i in out else a for i, a in enumerate(T)]
    assert all(same(a, b).all() for a, b in zip(rebuild(new, out), T))
    return out, new


def size(o):
    m = sensor()
    found = list(csv.DictReader(open(o.out[0])))
    fields = ["table", "tool", "grades", "taken_out", "raw", "before", "after"]
    w = csv.DictWriter(open(o.out[1], "w", newline=""), fields, lineterminator="\n")
    w.writeheader()
    for e in m.corpus():
        if o.g and e["name"] not in o.g:
            continue
        T = ready(m.load(e))
        mine = [r for r in found if r["table"] == e["name"]]
        tools = {"drea -x": lambda c: drea(c, "-x")} if o.x else {"drea": drea, "parquet zstd 19": parquet}
        before = {}
        for grades in (("exact",), ("exact", "near")):
            out, new = choose(T, mine, grades)
            for name, go in tools.items():
                if name not in before:
                    before[name] = go(T)
                b = before[name]
                a = go(new) + sum(x.cost for x in out.values()) if out else b
                w.writerow(dict(table=e["name"], tool=name, grades="+".join(grades), taken_out=len(out),
                                raw=T[0].size * 8 * len(T), before=b, after=a))
                print("%-20s %-16s %-10s %3d out  %10d -> %10d  %+6.2f%%"
                      % (e["name"], name, "+".join(grades), len(out), b, a, 100 * (a / b - 1)), flush=True)


# --- does it find what is there? ---------------------------------------------------------

def made_up(n=30000, seed=1):
    """-> columns, names of those that follow from others, names of those that only look so"""
    g = np.random.default_rng(seed)

    def walk(lo, hi, d):
        a = np.cumsum(g.normal(size=n))
        a = (a - a.min()) / (a.max() - a.min())
        return np.round(lo + (hi - lo) * a + g.normal(size=n) * (hi - lo) * 0.01, d) + 0.0
    c = {}
    c["volts"], c["amps"], c["pv"], c["load"], c["batt"] = (walk(48, 57, 2), walk(1, 90, 2), walk(1, 6, 3),
                                                            walk(.2, 4, 3), walk(-3, 3, 3))
    c["cosphi"], c["celsius"] = walk(.8, .99, 3), walk(10, 45, 1)
    c["u"], c["v"], c["w"] = walk(-9, 9, 2), walk(-7, 8, 2), walk(1, 4, 2)
    for i in range(24):
        c["inv%d" % i] = walk(0, 60, 2)
    c["sun1"], c["sun2"] = (np.maximum(walk(-500, 900, 2), 0) + 0.0 for _ in range(2))   # dark half the time
    real = {
        "sunmean": (c["sun1"] + c["sun2"]) / 2 * 1.1,
        "sunmean32": ((c["sun1"] + c["sun2"]) / 2).astype("f4").astype("f8"),
        "copy": c["volts"].copy(),
        "grid": np.round(c["pv"] - c["load"] - c["batt"], 3),
        "power": np.round(c["volts"] * c["amps"] / 1000, 3),
        "kwh": np.round(c["batt"] / 60, 6),
        "threephase": np.round(np.sqrt(3) * c["volts"] * c["amps"] * c["cosphi"], 1),
        "fahrenheit": np.round(1.8 * c["celsius"] + 32, 1),
        "efficiency": np.round(100 * c["load"] / c["pv"], 2),
        "resistance": np.round(c["volts"] / c["amps"], 4),
        "speed": np.sqrt(c["u"] ** 2 + c["v"] ** 2),
        "speed3": np.round(np.sqrt(c["u"] ** 2 + c["v"] ** 2 + c["w"] ** 2), 2),
        "plant": np.round(sum(c["inv%d" % i] for i in range(24)), 2),
        "mean3": (c["inv1"] + c["inv2"] + c["inv3"]) / 3,
        "power32": (c["volts"].astype("f4") * c["amps"].astype("f4")).astype("f8"),
    }
    e = np.empty(n)
    last = 5000.0
    for i in range(n):
        last = round(last + real["kwh"][i], 6)
        e[i] = last
    real["energy"] = e
    real["soc"] = np.round(e / 0.3072, 4)
    real["darkratio"] = np.where(c["sun1"] != 0, np.round(c["sun2"] / np.where(c["sun1"] != 0, c["sun1"], 1), 3), 0)
    real["plantmean"] = np.round(sum(c["inv%d" % i] for i in range(24)) / 24, 2)
    real["ulps"] = np.round(c["volts"] * c["amps"] / 100, 3)      # printed by something careless
    some = g.choice(n, n // 20, replace=False)
    real["ulps"][some] = np.nextafter(real["ulps"][some], np.inf)
    real = {k: a + 0.0 for k, a in real.items()}
    for k in ("grid", "power", "plant"):        # a meter has bad moments
        bad = g.choice(n, n // 250, replace=False)
        real[k] = real[k].copy()
        real[k][bad] = np.round(g.uniform(0, 50, bad.size), 2)
    real["fahrenheit"][500:900] = np.nan
    c["celsius"] = c["celsius"].copy()
    c["celsius"][500:900] = np.nan
    fake = {
        "sister": np.round(c["pv"] + g.normal(size=n) * 0.02, 3),
        "noisypower": np.round(c["volts"] * c["amps"] * (1 + g.normal(size=n) * 0.002), 1),
        "counter": np.cumsum(g.integers(1, 9, n)).astype("f8"),
        "noise": g.normal(size=n),
    }
    c.update(real)
    c.update(fake)
    return list(c.items()), set(real), set(fake)


def check():
    cols, real, fake = made_up()
    got = look(cols)
    names = [n for n, _ in cols]
    grades = {names[t]: g for t, g, *_ in got}
    bad = 0
    for t, g, f, j, _ in got:
        if names[t] in real or names[t] in fake:
            wrong = (names[t] in real) != bool(g)
            bad += wrong
            print("%-5s %-11s %-6s %s  %s" % ("WRONG" if wrong else "ok", names[t], g or "-",
                                             " ".join("%.4f" % x for x in j) if j else "", tell(f, names, t)[:150] if f else ""))
    rows = [dict(column=t, grade=g, code=json.dumps(f)) for t, g, f, *_ in got if g]
    T = ready(cols)
    out, new = choose(T, rows, ("exact", "near"))
    taken = {names[t] for t in out}
    was, now = drea(T), drea(new) + sum(x.cost for x in out.values())
    print("%d columns taken out (%s): %d -> %d bytes" % (len(out), " ".join(sorted(taken)), was, now))
    if now >= was or len(out) < len(real) - 2:
        bad += 1
    # the same columns, turned round: no relation is left
    g = np.random.default_rng(3)
    lost = look([(n, np.roll(a, int(g.integers(a.size // 10, a.size * 9 // 10)))) for n, a in cols])
    for t, gr, f, j, _ in lost:
        if gr:
            bad += 1
            print("WRONG, turned round:", names[t], gr, j, tell(f, names, t)[:150])
    print("all as it should be" if not bad else "%d wrong" % bad)
    return bad


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("what", choices=["check", "control", "find", "size"])
    a.add_argument("out", nargs="*")
    a.add_argument("-g", action="append")
    a.add_argument("-x", action="store_true")
    o = a.parse_args()
    if len(o.out) != {"check": 0, "size": 2}.get(o.what, 1):
        a.error("which files?")
    if o.what == "check":
        sys.exit(1 if check() else 0)
    if o.what == "size":
        return size(o)
    find(o, o.what == "control")


if __name__ == "__main__":
    main()
