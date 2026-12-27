"""Synthetic fixtures and deterministic host acceptance tests."""

import csv
import hashlib
from html.parser import HTMLParser
import io
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

from host.analysis import Range, analyze, compare, Histogram
from host.reader import BANDS, LEGACY_GRID, SGS_GRID
from host.report import html
from host.survey import main

START = 300_000_000
STEP = 650_000
FULL = tuple(range(START, 928_000_001, STEP))


def legacy(path, rows, frequencies=FULL, preset="AM650", gain=0, settle=3):
    step = frequencies[1] - frequencies[0] if len(frequencies) > 1 else STEP
    with path.open("w", encoding="ascii", newline="") as f:
        f.write(
            f"# RF Survey\n# start={frequencies[0]} end={frequencies[-1]} step={step} nbins={len(frequencies)} "
            f"settle={settle} preset={preset} gain={gain} trigger=-85\n"
            "# rtc=2026-12-26 12:00:00\n"
            f"# t_ms,bin0..bin{len(frequencies)-1} (dBm; -128=invalid)  binfreq=start+idx*step\n"
        )
        writer = csv.writer(f, lineterminator="\n")
        writer.writerows(rows)
    return path


def readings(freqs=FULL, level=-90, invalid=()):
    return [
        (-128 if f not in LEGACY_GRID or f in invalid else level + (i % 2))
        for i, f in enumerate(freqs)
    ]


def legacy_rows(count, level=-90, freqs=FULL, tick=1_000, period=2000):
    return [(tick + i * period, *readings(freqs, level)) for i in range(count)]


def sgs(
    path, count=24, level=-84, marker=True, reason=1, missing=None, start_tick=10_000
):
    content = bytearray(
        struct.pack(
            "<4sIIIIII4B",
            b"SGS1",
            1_800_000_000,
            1000,
            START,
            STEP,
            348_000_000,
            STEP,
            3,
            0,
            171,
            1,
        )
    )
    for i in range(count):
        start = (start_tick + i * 2000) & 0xFFFFFFFF
        end = (start + 1600) & 0xFFFFFFFF
        vals = [level + (f // 10_000 % 2) for f in SGS_GRID]
        mask = 0
        if missing is not None:
            position = missing(i)
            if position is not None:
                vals[position] = -128
                mask = 1
        content += struct.pack(
            "<4sIII4B424b",
            b"ROW1",
            i,
            start,
            end,
            0 if i < count // 2 else 1,
            75,
            int(i == count // 2),
            mask,
            *vals,
        )
    if marker:
        content += struct.pack("<4sII", b"END1", count, reason)
        content += struct.pack("<I", zlib.crc32(content))
    path.write_bytes(content)
    return path


def analyze_fixture(path, label="synthetic", **kwargs):
    return analyze(
        path, label, -85, kwargs.pop("ranges", []), kwargs.pop("windows", []), **kwargs
    )


def with_bandwidth(path, label="synthetic", **kwargs):
    return analyze_fixture(
        path,
        label,
        bandwidth_hz=650_000,
        bandwidth_evidence="Synthetic fixture bandwidth",
        **kwargs,
    )


class HTMLCheck(HTMLParser):
    def __init__(self):
        super().__init__()
        self.tags = []
        self.attrs = []

    def handle_starttag(self, tag, attrs):
        self.tags.append(tag)
        self.attrs.extend(attrs)


class SurveyTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(dir="/tmp")
        self.root = Path(self.temp.name)

    def tearDown(self):
        self.temp.cleanup()

    def test_grid_and_legacy_statistics(self):
        path = legacy(self.root / "full.csv", legacy_rows(20, -85))
        before = path.read_bytes()
        r = analyze_fixture(path)
        self.assertEqual(r["integrity"], "unknown")
        self.assertEqual(r["quality"], "usable")
        self.assertEqual(r["survey"]["full_grid_eligible_sweeps"], 20)
        self.assertEqual(r["survey"]["supported_valid_visits"], 20 * 423)
        self.assertEqual(
            [b["recorded_centers"] for b in r["survey"]["bands"]], [74, 119, 230]
        )
        self.assertEqual(r["survey"]["missing_supported_visits"], 0)
        self.assertEqual(r["survey"]["sweep_interval_median_ms"], 2000)
        self.assertEqual(r["digest_sha256"], hashlib.sha256(before).hexdigest())
        self.assertEqual(path.read_bytes(), before)
        raw = list(csv.reader(io.StringIO(before.decode("ascii"))))[4:]
        for i in (0, 1, 100, len(FULL) - 1):
            center = r["centers"][i]
            values = [int(line[i + 1]) for line in raw if int(line[i + 1]) != -128]
            self.assertEqual(center["valid_samples"], len(values))
            self.assertEqual(center["median_dbm"], values[0] if values else None)
            self.assertEqual(
                center["fraction_above_threshold"],
                (sum(v > -85 for v in values) / len(values)) if values else None,
            )
        self.assertIn("Completion cannot be proven.", " ".join(r["warnings"]))
        self.assertIsNone(r["settings"]["nominal_bandwidth_hz"])

    def test_even_median_strict_threshold_and_range_max(self):
        h = Histogram()
        for value in (-100, -86, -85, -84):
            h.add(value)
        self.assertEqual(h.median(), -85.5)
        self.assertEqual(h.summary(-85)["fraction_above_threshold"], 0.25)
        f = (300_000_000, 300_650_000)
        path = legacy(
            self.root / "narrow.csv", [(1, -90, -80), (2, -70, -90), (3, -50, -128)], f
        )
        r = analyze_fixture(path, ranges=[Range("test range", *f)])
        stats = next(item for item in r["ranges"] if item["name"] == "test range")
        self.assertEqual(stats["valid_samples"], 2)
        self.assertEqual(stats["excluded_sweeps"], 1)
        self.assertEqual(stats["median_dbm"], -75)
        self.assertEqual(stats["peak_dbm"], -70)

    def test_temporal_thirds_and_selected_plot(self):
        frequencies = (300_000_000, 300_650_000)
        rows = [
            (1000 + i * 1000, -100 + int(i / 3) * 10, -90 + int(i / 3) * 10)
            for i in range(10)
        ]
        path = legacy(self.root / "thirds.csv", rows, frequencies)
        r = analyze_fixture(path, ranges=[Range("chosen", *frequencies)])
        primary = next(x for x in r["ranges"] if x["primary_time_series"])
        self.assertEqual(primary["name"], "chosen")
        self.assertEqual(primary["positions_hz"], list(frequencies))
        self.assertEqual(
            [x["valid_samples"] for x in primary["temporal_thirds"]], [3, 3, 4]
        )
        self.assertEqual(
            [x["median_dbm"] for x in primary["temporal_thirds"]], [-90, -80, -70]
        )
        self.assertEqual(
            [x["time_window_ms"] for x in primary["temporal_thirds"]],
            [[0, 3000], [3000, 6000], [6000, 9000]],
        )
        self.assertIn("-90 dBm early", r["findings"][0]["text"])
        summary = {
            "recordings": [r],
            "threshold_dbm": -85,
            "comparison": None,
            "next_measurement": "Repeat",
        }
        rendered = html(summary)
        self.assertEqual(rendered.count(r["findings"][0]["text"]), 1)
        self.assertIn("Early</td>", rendered)
        self.assertIn("300 to 300.65 MHz", rendered)

    def test_snapshot_and_unsupported_zoom(self):
        path = legacy(self.root / "one.csv", legacy_rows(1))
        r = analyze_fixture(path)
        self.assertEqual(r["quality"], "limited")
        self.assertIn("snapshot", r["findings"][0]["text"])
        f = (350_000_000, 350_010_000)
        path = legacy(self.root / "zoom.csv", [(1, -128, -128)], f)
        r = analyze_fixture(path)
        self.assertEqual(r["quality"], "invalid")
        self.assertEqual(r["survey"]["supported_valid_visits"], 0)
        self.assertIn("outside all three supported windows", " ".join(r["warnings"]))
        self.assertIn("cannot answer", r["findings"][0]["text"])

    def test_quality_boundaries(self):
        path = legacy(self.root / "19.csv", legacy_rows(19))
        self.assertEqual(analyze_fixture(path)["quality"], "limited")
        for missing_count, expected in ((1, "usable"), (2, "limited")):
            rows = legacy_rows(20) + [
                (41_000 + i * 2000, *([-128] * len(FULL))) for i in range(missing_count)
            ]
            path = legacy(self.root / f"missing-{missing_count}.csv", rows)
            self.assertEqual(analyze_fixture(path)["quality"], expected)
        rows = legacy_rows(38) + [
            (77_000 + i * 2000, *([-128] * len(FULL))) for i in range(2)
        ]
        path = legacy(self.root / "exact95.csv", rows)
        self.assertEqual(analyze_fixture(path)["quality"], "usable")
        for period, expected in ((10_000, "usable"), (10_001, "limited")):
            path = legacy(
                self.root / f"gap-{period}.csv", legacy_rows(20, period=period)
            )
            r = analyze_fixture(path)
            self.assertEqual(r["quality"], expected)
            self.assertEqual(
                r["survey"]["sweep_intervals_over_10s"], 0 if period == 10_000 else 19
            )
        path = legacy(
            self.root / "pause.csv", [(1, *readings()), (20_000, *readings())]
        )
        r = analyze_fixture(path)
        buckets = r["ranges"][0]["time_buckets"]
        self.assertTrue(any(b["interval_gaps"] for b in buckets))
        self.assertTrue(any(b["sample_count"] == 0 for b in buckets))
        self.assertLessEqual(len(buckets), 120)

    def test_bad_csv_and_tick_wrap(self):
        path = legacy(
            self.root / "wrap.csv", [(2**32 - 1000, *readings()), (1000, *readings())]
        )
        r = analyze_fixture(path)
        self.assertEqual(r["integrity"], "unknown")
        self.assertEqual(r["survey"]["elapsed_ms"], 2000)
        self.assertIn("wrapped", " ".join(r["warnings"]))
        path = legacy(
            self.root / "bad.csv",
            [
                (100, *readings()),
                (100, *readings()),
                (50, *readings()),
                (200, 1000, *readings()[1:]),
                (300, *readings()[:-1]),
                (400, *readings()),
            ],
        )
        with path.open("ab") as f:
            f.write(b"450,")
        r = analyze_fixture(path)
        self.assertEqual(r["integrity"], "corrupt")
        self.assertEqual(r["survey"]["rows"], 2)
        for word in (
            "Duplicate sweep timestamp",
            "backward or reset",
            "outside its encoded range",
            "row width",
            "Partial final CSV line",
        ):
            self.assertIn(word, " ".join(r["warnings"]))
        path = legacy(self.root / "truncated.csv", legacy_rows(20))
        with path.open("ab") as f:
            f.write(b"41000,-91")
        r = analyze_fixture(path)
        self.assertEqual(r["integrity"], "incomplete")
        self.assertEqual(r["discarded_bytes"], len(b"41000,-91"))
        self.assertEqual(r["survey"]["rows"], 20)

    def test_sgs_marker_and_failure_modes(self):
        path = sgs(self.root / "good.sgs")
        r = analyze_fixture(path)
        self.assertEqual(r["integrity"], "verified")
        self.assertEqual(r["quality"], "usable")
        self.assertEqual(r["survey"]["rows"], 24)
        self.assertEqual(r["survey"]["supported_valid_visits"], 24 * 424)
        self.assertEqual(r["survey"]["elapsed_ms"], 23 * 2000 + 1600)
        self.assertEqual(r["survey"]["power"], "mixed")
        self.assertEqual(r["survey"]["usb_transition_sweeps"], 1)
        self.assertEqual(r["stop_reason"], "user")
        complete = path.read_bytes()
        for n, (data, integrity, rows) in enumerate(
            [
                (complete[:-16], "incomplete", 24),
                (complete[:-3], "incomplete", 24),
                (complete[:-20], "incomplete", 23),
                (complete[:-1] + bytes([complete[-1] ^ 1]), "corrupt", 24),
                (complete + b"TRAILING", "corrupt", 24),
            ]
        ):
            bad = self.root / f"bad{n}.sgs"
            bad.write_bytes(data)
            r = analyze_fixture(bad)
            self.assertEqual((r["integrity"], r["survey"]["rows"]), (integrity, rows))
            self.assertEqual(bad.read_bytes(), data)
            self.assertEqual(compare(analyze_fixture(path), r)["status"], "excluded")
            self.assertIn("Inspection only", r["findings"][0]["text"])
        path = sgs(self.root / "wrap.sgs", start_tick=2**32 - 1000)
        self.assertEqual(analyze_fixture(path)["integrity"], "verified")

    def test_report_inspection_status_unknown_stop_and_failures(self):
        extra = SGS_GRID.index(348_000_000)
        path = sgs(self.root / "incomplete.sgs", marker=False, missing=lambda i: extra)
        r = analyze_fixture(path)
        report = html(
            {
                "recordings": [r],
                "comparison": None,
                "threshold_dbm": -85,
                "next_measurement": "Repeat",
            }
        )
        self.assertIn("File integrity <strong>incomplete</strong>", report)
        self.assertIn("Survey quality <strong>limited</strong>", report)
        self.assertIn('<strong class="inspection">Inspection only</strong>', report)
        self.assertIn("Stop reason: unknown (no trusted final marker)", report)
        self.assertIn("348.00 MHz edge unavailable", report)
        self.assertIn("<td>Tune</td><td>24</td>", report)
        self.assertIn("<td>Receive</td><td>0</td>", report)
        self.assertIn("<td>Invalid reading</td><td>0</td>", report)
        good = sgs(self.root / "verified-complete.sgs")
        truncated = self.root / "missing-marker.sgs"
        truncated.write_bytes(good.read_bytes()[:-16])
        r = analyze_fixture(truncated)
        self.assertEqual(r["quality"], "usable")
        report = html(
            {
                "recordings": [r],
                "comparison": None,
                "threshold_dbm": -85,
                "next_measurement": "Repeat",
            }
        )
        self.assertIn(
            'Survey quality <strong>usable</strong> · <strong class="inspection">Inspection only</strong>',
            report,
        )

    def test_supported_comparison_header_includes_context_and_stop(self):
        left = with_bandwidth(
            legacy(self.root / "left.csv", legacy_rows(24, -100)),
            "first",
            motion="stationary",
            declared_power="battery",
        )
        right = analyze_fixture(sgs(self.root / "right.sgs", reason=2), "second")
        comparison = compare(left, right)
        self.assertEqual(comparison["status"], "supported_change")
        summary = {
            "recordings": [left, right],
            "comparison": comparison,
            "threshold_dbm": -85,
            "next_measurement": "Repeat",
        }
        lead = (
            html(summary)
            .split("<h1>Flipper Survey report</h1><p>", 1)[1]
            .split("</p>", 1)[0]
        )
        self.assertIn("dB higher than in first", lead)
        self.assertIn("Power differs or is unknown (battery, mixed)", lead)
        self.assertIn("Motion differs or is unknown (stationary, unknown)", lead)
        self.assertIn("second stopped early because of battery", lead)
        comparison_html = html(summary).split("<h2>Two-run comparison</h2>", 1)[1]
        for item in comparison["ranges"]:
            if item["status"] == "supported_change":
                low, high = item["frequency_range_hz"]
                sentence = (
                    f"In second, the median of sweep maxima at {low / 1e6:g} to {high / 1e6:g} MHz "
                    f'was {item["median_difference_db"]:g} dB higher than in first.'
                )
                self.assertIn(sentence, comparison_html)

    def test_stalled_worker_marker_excludes_comparison(self):
        path = sgs(self.root / "stalled.sgs", reason=5)
        good = sgs(self.root / "good.sgs", level=-100)
        r = analyze_fixture(path)
        self.assertEqual(r["integrity"], "verified")
        self.assertEqual(r["stop_reason"], "worker stalled")
        self.assertIn("cause of the stall is unknown", " ".join(r["warnings"]))
        self.assertEqual(compare(analyze_fixture(good), r)["status"], "excluded")
        self.assertIn(
            "cause is unknown", " ".join(compare(analyze_fixture(good), r)["warnings"])
        )
        report = html(
            {
                "recordings": [r],
                "comparison": None,
                "threshold_dbm": -85,
                "next_measurement": "Repeat",
            }
        )
        self.assertIn("worker stalled", report)
        self.assertIn("cause of the stall is unknown", report)

    def test_sgs_final_row_duration_boundary(self):
        path = sgs(self.root / "duration.sgs")
        original = path.read_bytes()
        last_row = 32 + 23 * 444
        start = struct.unpack_from("<I", original, last_row + 8)[0]
        for duration, expected in ((10_000, "usable"), (10_001, "limited")):
            data = bytearray(original)
            struct.pack_into("<I", data, last_row + 12, start + duration)
            struct.pack_into("<I", data, len(data) - 4, zlib.crc32(data[:-4]))
            path = self.root / f"duration-{duration}.sgs"
            path.write_bytes(data)
            r = analyze_fixture(path)
            self.assertEqual(r["integrity"], "verified")
            self.assertEqual(r["quality"], expected)
            self.assertEqual(r["survey"]["sweep_duration_worst_ms"], duration)

    def test_partial_sgs_edge_visible(self):
        extra = SGS_GRID.index(348_000_000)
        path = sgs(
            self.root / "partial-edge.sgs", missing=lambda i: extra if i == 0 else None
        )
        r = analyze_fixture(path)
        self.assertEqual(r["quality"], "usable")
        report = html(
            {
                "recordings": [r],
                "comparison": None,
                "threshold_dbm": -85,
                "next_measurement": "Repeat",
            }
        )
        self.assertIn("348.00 MHz edge partially available.", report)
        self.assertIn("23 of 24 valid readings.", report)
        self.assertNotIn("348.00 MHz edge unavailable.", report)

    def test_sgs_edge_and_reason_mask(self):
        extra_i = SGS_GRID.index(348_000_000)
        path = sgs(
            self.root / "edge.sgs",
            count=24,
            missing=lambda i: extra_i if i < 24 else None,
        )
        r = analyze_fixture(path)
        self.assertEqual(r["integrity"], "verified")
        self.assertEqual(r["quality"], "limited")
        self.assertEqual(r["survey"]["failure_reason_rows"]["tune"], 24)
        self.assertIn("edge center has no valid visits", " ".join(r["warnings"]))

    def test_comparison_requires_evidence_and_excludes_duplicates(self):
        a = legacy(self.root / "a.csv", legacy_rows(20, -95))
        b = legacy(self.root / "b.csv", legacy_rows(20, -89))
        self.assertEqual(
            compare(analyze_fixture(a), analyze_fixture(b))["status"], "excluded"
        )
        r = compare(with_bandwidth(a), with_bandwidth(b))
        self.assertEqual(r["status"], "supported_change")
        self.assertTrue(all(x["median_difference_db"] == 6 for x in r["ranges"]))
        self.assertTrue(all(x["half_differences_db"] == [6, 6] for x in r["ranges"]))
        self.assertEqual(
            compare(with_bandwidth(a), with_bandwidth(a))["status"], "excluded"
        )
        bad_settings = legacy(
            self.root / "bad-settings.csv", legacy_rows(20, -89), gain=1
        )
        self.assertEqual(
            compare(with_bandwidth(a), with_bandwidth(bad_settings))["status"],
            "excluded",
        )
        no_change = legacy(self.root / "no-change.csv", legacy_rows(20, -90))
        self.assertEqual(
            compare(with_bandwidth(a), with_bandwidth(no_change))["status"],
            "no_supported_change",
        )
        timed = legacy(
            self.root / "timed.csv",
            [
                (1000 + i * 2000, *readings(level=-89 if i < 10 else -95))
                for i in range(20)
            ],
        )
        result = compare(with_bandwidth(a), with_bandwidth(timed))
        self.assertEqual(result["status"], "no_supported_change")
        self.assertTrue(
            all(x["half_differences_db"] == [6, 0] for x in result["ranges"])
        )

    def test_cross_format_compare_extra_center_excluded(self):
        a = legacy(self.root / "a.csv", legacy_rows(24, -100))
        b = sgs(self.root / "b.sgs")
        r = compare(with_bandwidth(a), analyze_fixture(b))
        self.assertEqual(r["status"], "supported_change")
        self.assertNotIn(348_000_000, r["ranges"][0]["positions_hz"])
        self.assertIn("348.00 MHz", " ".join(r["warnings"]))

    def test_query_and_bad_header_with_other_good_input(self):
        a = legacy(self.root / "a.csv", legacy_rows(20))
        b = self.root / "bad.csv"
        b.write_bytes(b"# RF Survey\ninvalid header\n")
        label = 'desk <script>alert(1)</script> & "test"'
        out = self.root / "report"
        self.assertEqual(
            main(
                [
                    str(a),
                    str(b),
                    "--output",
                    str(out),
                    "--label",
                    label,
                    "--label",
                    "broken",
                    "--range",
                    "300:301",
                    "--window",
                    "2:6",
                ]
            ),
            0,
        )
        summary = json.loads((out / "summary.json").read_text())
        self.assertEqual(summary["recordings"][0]["quality"], "usable")
        self.assertEqual(summary["recordings"][1]["quality"], "invalid")
        self.assertEqual(summary["comparison"]["status"], "excluded")
        stats = [
            r
            for r in summary["recordings"][0]["ranges"]
            if r["frequency_range_hz"] == [300_000_000, 301_000_000]
            and r["time_window_ms"] == [2000, 6000]
        ]
        self.assertEqual(len(stats), 1)
        self.assertEqual(stats[0]["valid_samples"], 3)
        report = (out / "report.html").read_text()
        self.assertIn("&lt;script&gt;", report)
        parser = HTMLCheck()
        parser.feed(report)
        self.assertNotIn("script", parser.tags)
        self.assertIn("svg", parser.tags)
        self.assertNotIn(str(self.root), report)
        self.assertNotIn(str(self.root), (out / "summary.json").read_text())
        self.assertEqual(report, html(summary))
        with self.assertRaises(SystemExit):
            main([str(a), "--output", str(out)])
        self.assertEqual(report, (out / "report.html").read_text())

    def test_unsafe_size_and_bad_fields(self):
        p = self.root / "oversize.csv"
        with p.open("wb") as f:
            f.seek(512 * 1024 * 1024)
            f.write(b"x")
        r = analyze_fixture(p)
        self.assertEqual(r["quality"], "invalid")
        self.assertIn("size limit", " ".join(r["warnings"]))
        p = legacy(
            self.root / "bad-fields.csv",
            [(1, *readings()), (2, "", *readings()[1:]), (3, *readings())],
        )
        r = analyze_fixture(p)
        self.assertEqual(r["integrity"], "corrupt")
        self.assertEqual(r["survey"]["rows"], 2)

    def test_cli_help(self):
        result = subprocess.run(
            [sys.executable, "-B", "host/survey.py", "--help"],
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0)
        self.assertIn("--legacy-bandwidth-hz", result.stdout)
        result = subprocess.run(
            [
                sys.executable,
                "-B",
                "host/survey.py",
                "unused",
                "--output",
                "unused",
                "--range",
                "1e1000000000:2e1000000000",
            ],
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("Expected an ordered LOW:HIGH pair", result.stderr)
        self.assertNotIn("Traceback", result.stderr)


if __name__ == "__main__":
    unittest.main()
