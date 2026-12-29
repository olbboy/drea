#!/usr/bin/env python3
"""test-weissman.py — what bench/weissman.py promises of its score."""
import math
import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "..", "bench", "weissman.py")
sys.path.insert(0, os.path.dirname(TOOL))
import weissman as w  # noqa: E402

GB = 1e9


class Score(unittest.TestCase):
    def test_a_plain_copy_scores_one(self):
        self.assertAlmostEqual(w.score(GB, GB, 0, 0), 1, places=12)

    def test_free_compression_scores_its_ratio(self):
        self.assertAlmostEqual(w.score(GB, GB / 4, 0, 0), 4, places=9)

    def test_time_only_costs(self):
        self.assertLess(w.score(GB, GB / 4, 5, 0), 4)
        self.assertLess(w.score(GB, GB / 4, 5, 5), w.score(GB, GB / 4, 5, 0))
        self.assertLess(w.score(GB, GB, 1, 1), 1)

    def test_smaller_is_better(self):
        self.assertGreater(w.score(GB, GB / 4, 5, 5), w.score(GB, GB / 3, 5, 5))

    def test_size_of_the_file_does_not_matter_at_equal_speed(self):
        self.assertAlmostEqual(w.score(GB, GB / 3, 6, 2), w.score(GB / 100, GB / 300, .06, .02), places=9)

    def test_more_readers_share_the_compression(self):
        one, many = w.score(GB, GB / 3, 60, 1), w.score(GB, GB / 3, 60, 1, readers=1000)
        self.assertGreater(many, one)
        self.assertLess(many, w.score(GB, GB / 3, 0, 1))

    def test_the_sum_is_the_integral(self):
        """against the closed form's stand-in: a hundred times as many steps"""
        fine = w.score(GB, GB / 3, 20, 5, steps=100 * w.STEPS)
        self.assertAlmostEqual(w.score(GB, GB / 3, 20, 5), fine, places=6)

    def test_nonsense_is_refused(self):
        for bad in ((0, 1, 1, 1), (1, 0, 1, 1), (1, 1, -1, 1), (1, 1, 1, math.nan)):
            self.assertRaises(ValueError, w.score, *bad)


class Classic(unittest.TestCase):
    def test_depends_on_the_unit_of_time(self):
        """the flaw the score above is there to mend"""
        seconds = w.classic(3, 2, 10, 20)
        self.assertNotAlmostEqual(seconds, w.classic(3, 2, 10000, 20000), places=2)

    def test_has_no_answer_at_one(self):
        self.assertIsNone(w.classic(3, 2, 1, 20))


class Command(unittest.TestCase):
    def test_a_codec_that_loses_bytes_gets_no_score(self):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "f")
            with open(path, "wb") as f:
                f.write(b"abc" * 1000)
            good = ("copy", ["cp", "{in}", "{out}"], ["cp", "{in}", "{out}"])
            lossy = ("lossy", ["cp", "{in}", "{out}"], ["sh", "-c", 'head -c 5 "$1" > "$2"', "-", "{in}", "{out}"])
            self.assertEqual(w.measure(good, path, d, 1)["packed"], 3000)
            self.assertRaises(w.NotLossless, w.measure, lossy, path, d, 1)

    def test_from_numbers(self):
        out = subprocess.run([sys.executable, TOOL, "score", "1000000000", "250000000", "0", "0"],
                             capture_output=True, text=True, check=True).stdout
        self.assertEqual(out.split()[0], "4.000")


if __name__ == "__main__":
    unittest.main()
