"""Generate tiny, non-musical fixtures without external codecs."""

import csv
import math
import random
import statistics
import struct
import subprocess
import unittest


def run(data, *args, status=0):
    p = subprocess.run(
        ["./stream-rms", *map(str, args)], input=data, capture_output=True, check=False
    )
    assert p.returncode == status, (p.returncode, p.stderr)
    return list(csv.DictReader(p.stdout.decode().splitlines()))


def chunk(name, data):
    return name + struct.pack("<I", len(data)) + data + b"\0" * (len(data) % 2)


def wave(samples, bits=16, channels=1, fmt=1, rate=1000, alignment=None):
    stride = channels * bits // 8
    block = struct.pack(
        "<HHIIHH", fmt, channels, rate, rate * stride, alignment or stride, bits
    )
    if fmt == 65534:
        block += struct.pack("<HHI", 22, bits, 0) + bytes.fromhex(
            "0100000000001000800000aa00389b71"
        )
    data = b"".join(
        (x + 128 if bits == 8 else x).to_bytes(bits // 8, "little", signed=bits != 8)
        for x in samples
    )
    chunks = (
        chunk(b"JUNK", b"odd")
        + chunk(b"fmt ", block)
        + chunk(b"data", data)
        + chunk(b"LIST", b"skip")
    )
    return b"RIFF" + struct.pack("<I", len(chunks) + 4) + b"WAVE" + chunks


class MeterTests(unittest.TestCase):
    def test_reference(self):
        rng = random.Random(18)
        for bits in (8, 16, 24, 32):
            scale = 2 ** (bits - 1)
            values = [-scale, scale - 1, 0] + [
                rng.randrange(-scale, scale) for _ in range(30)
            ]
            for fmt in (1, 65534):
                rows = run(wave(values, bits, fmt=fmt), "--wav", "--csv", 10)
                self.assertEqual(len(rows), 4)
                for i, row in enumerate(rows):
                    seq = [v / scale for v in values[i * 10 : i * 10 + 10]]
                    self.assertEqual(int(row["offset"]), i * 10)
                    self.assertEqual(int(row["frames"]), len(seq))
                    self.assertAlmostEqual(float(row["dc"]), statistics.mean(seq))
                    self.assertAlmostEqual(float(row["ac_rms"]), statistics.pstdev(seq))
                    self.assertAlmostEqual(
                        float(row["rms"]),
                        math.sqrt(statistics.mean(v * v for v in seq)),
                    )
                    self.assertAlmostEqual(float(row["peak"]), max(map(abs, seq)))
                    self.assertEqual(
                        int(row["rail_samples"]),
                        sum(v in (-1, 1 - 1 / scale) for v in seq),
                    )
                    self.assertEqual(row["correlation"], "")

    def test_polarity_and_offset(self):
        data = wave([-100, 200, 0, 100, 100, 0], channels=2)
        left, right = run(data, "--wav", "--summary")
        self.assertEqual(float(right["correlation"]), -1)
        self.assertAlmostEqual(float(right["dc"]), 100 / 32768)
        self.assertEqual(left["ac_rms"], right["ac_rms"])
        self.assertEqual(right["channel"], "2")

    def test_zero_and_constant(self):
        zero, const = run(wave([0, 256] * 4, channels=2), "--wav", "--summary")
        self.assertEqual(zero["rms_dbfs"], "-inf")
        self.assertEqual(const["ac_rms"], "0")
        self.assertEqual(const["correlation"], "")

    def test_raw(self):
        rows = run(
            b"\0\x80\xff" * 5, "--bits", 8, "--channels", 3, "--csv", "--rate", 20, 3
        )
        self.assertEqual(len(rows), 6)
        self.assertEqual(float(rows[3]["start_s"]), 0.15)
        self.assertEqual(rows[1]["rms"], "0")

    def test_cancellation_cannot_hide_active_channel(self):
        data = wave([0, 0] * 3 + [10000, -10000] * 2 + [0, 0] * 5, channels=2)
        result = run(data, "--wav", "--quiet", -40, "--hold", 4, 1)
        self.assertEqual(len(result), 1)
        self.assertEqual(result[0]["start_frame"], "5")
        self.assertEqual(result[0]["end_frame"], "10")

    def test_hysteresis_and_final_partial_window(self):
        # At -20 dBFS 0.12 alone cannot open a gap. It may prolong one.
        data = wave([4000] * 2 + [0] * 2 + [4000] * 2 + [5000] * 2 + [0])
        result = run(data, "--wav", "--quiet", -20, "--hold", 0, 2)
        self.assertEqual(
            [(r["start_frame"], r["end_frame"]) for r in result],
            [("2", "6"), ("8", "9")],
        )

    def test_invalid_input(self):
        valid = wave([42, 0])
        for data in [
            valid[:8],
            valid[:-14],
            wave([1], fmt=3),
            wave([], alignment=1),
            wave([1], channels=2),
            valid.replace(b"fmt ", b"junk"),
            valid.replace(b"RIFF", b"RIFX"),
        ]:
            run(data, "--wav", "--csv", 1, status=1)
        run(b"\x00\x01\x02", "--csv", "--bits", 24, "--channels", 2, 4, status=1)
        for args in [
            ("--bits", 17, 1),
            ("--hold", 2, 1),
            ("--wav", "--channels", 2, 4),
            ("--summary", "--csv", 3),
            ("--quiet", -1, 3),
            ("--rate", 0, 2),
        ]:
            run(b"", *args, status=2)


if __name__ == "__main__":
    unittest.main()
