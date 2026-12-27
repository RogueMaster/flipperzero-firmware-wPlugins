"""Streaming statistics and screening rules for a receive-only survey."""

from collections import Counter
from dataclasses import dataclass, field
import hashlib
import os
import stat

from .reader import (
    BANDS,
    EXTRA,
    INVALID,
    LEGACY_GRID,
    MAX_BYTES,
    SGS_GRID,
    BadInput,
    Reader,
)

MIN_SWEEPS = 20
MAX_INTERVAL_MS = 10_000
MIN_CHANGE_DB = 6
MAX_BUCKETS = 120


class Histogram:
    def __init__(self):
        self.counts = [0] * 255
        self.count = 0

    def add(self, value):
        self.counts[value + 127] += 1
        self.count += 1

    def summary(self, threshold):
        return {
            "valid_samples": self.count,
            "median_dbm": self.median(),
            "peak_dbm": next(
                (i - 127 for i in range(254, -1, -1) if self.counts[i]), None
            ),
            "fraction_above_threshold": (
                sum(self.counts[max(0, threshold + 128) :]) / self.count
                if self.count
                else None
            ),
        }

    def median(self):
        return median_counts(enumerate(self.counts, -127), self.count)


def median_counts(values, count):
    if not count:
        return None
    lower = (count - 1) // 2
    upper = count // 2
    previous = None
    total = 0
    for value, occurrences in values:
        total += occurrences
        if total > lower and previous is None:
            previous = value
        if total > upper:
            return (previous + value) / 2
    raise ValueError("Histogram count is inconsistent.")


def in_band(frequency):
    return any(lo <= frequency <= hi for lo, hi in BANDS)


def open_input(path):
    fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK)
    try:
        if not stat.S_ISREG(os.fstat(fd).st_mode):
            raise BadInput("Input must be a regular file.")
        return os.fdopen(fd, "rb")
    except BaseException:
        os.close(fd)
        raise


def digest_broken_input(stream):
    size = os.fstat(stream.fileno()).st_size
    if size > MAX_BYTES:
        return None, size
    stream.seek(0)
    digest = hashlib.sha256()
    count = 0
    while chunk := stream.read(65536):
        count += len(chunk)
        if count > MAX_BYTES:
            return None, count
        digest.update(chunk)
    return digest.hexdigest(), count


def failed_report(label, message, digest=None, size=None):
    return {
        "label": label,
        "integrity": "corrupt",
        "quality": "invalid",
        "digest_sha256": digest,
        "input_bytes": size,
        "warnings": [message],
        "findings": [
            {
                "text": "This recording cannot answer the survey question.",
                "evidence": {
                    "time_window_ms": None,
                    "frequency_range_hz": None,
                    "sample_count": 0,
                },
            }
        ],
    }


def settings(header, bandwidth_evidence):
    return {
        "format": header.format,
        "clock_local": header.wall_time,
        "clock_zone": "unknown",
        "time_basis": header.tick_basis,
        "tick_rate_hz": 1000,
        "origin_hz": header.origin_hz,
        "step_hz": header.step_hz,
        "grid_positions_hz": list(header.frequencies),
        "nominal_bandwidth_hz": header.bandwidth_hz,
        "bandwidth_source": (
            "SGS1 header (nominal)"
            if header.format == "sgs1"
            else (
                "Operator-supplied independent evidence for all legacy inputs"
                if bandwidth_evidence
                else "Unknown"
            )
        ),
        "settle_ms": header.settle_ms,
        "gain": header.gain,
        "preset": header.preset,
        "recorded_threshold_dbm": header.threshold_dbm,
    }


@dataclass
class FirstPass:
    header: object
    histograms: list = field(init=False)
    band_indices: list = field(init=False)
    band_visits: list = field(init=False)
    band_complete: list = field(init=False)
    intervals: Counter = field(default_factory=Counter)
    full_complete: int = 0
    rows: int = 0
    last_start: int | None = None
    elapsed: int = 0
    peak_readings: list = field(init=False)
    peak_times: list = field(init=False)
    gap_count: int = 0
    long_duration_count: int = 0
    worst_duration: int | None = None
    duplicate_sweeps: int = 0
    longest_repeat: int = 0
    repeat: int = 0
    previous_readings: tuple | None = None
    flat_band_counts: list = field(default_factory=lambda: [0, 0, 0])
    usb_states: Counter = field(default_factory=Counter)
    usb_transitions: int = 0
    failure_rows: Counter = field(default_factory=Counter)
    battery_min: int | None = None
    battery_max: int | None = None
    unexpected_gap_values: int = 0

    def __post_init__(self):
        self.histograms = [Histogram() for _ in self.header.frequencies]
        self.peak_readings = [INVALID] * len(self.histograms)
        self.peak_times = [None] * len(self.histograms)
        self.band_indices = [
            [i for i, f in enumerate(self.header.frequencies) if lo <= f <= hi]
            for lo, hi in BANDS
        ]
        self.band_visits = [0] * len(BANDS)
        self.band_complete = [0] * len(BANDS)
        expected = SGS_GRID if self.header.format == "sgs1" else LEGACY_GRID
        actual = tuple(f for f in self.header.frequencies if in_band(f))
        self.full_grid = actual == expected

    def add(self, row):
        if self.last_start is not None:
            interval = row.start_ms - self.last_start
            self.intervals[interval] += 1
            self.gap_count += interval > MAX_INTERVAL_MS
        if self.header.format == "sgs1":
            duration = row.end_ms - row.start_ms
            self.long_duration_count += duration > MAX_INTERVAL_MS
            self.worst_duration = (
                duration
                if self.worst_duration is None
                else max(self.worst_duration, duration)
            )
        self.last_start = row.start_ms
        self.elapsed = row.end_ms
        self.rows += 1
        if row.readings == self.previous_readings:
            self.duplicate_sweeps += 1
            self.repeat += 1
            self.longest_repeat = max(self.longest_repeat, self.repeat)
        else:
            self.repeat = 1
        self.previous_readings = row.readings
        full = self.full_grid
        for b, indices in enumerate(self.band_indices):
            values = [row.readings[i] for i in indices if row.readings[i] != INVALID]
            self.band_visits[b] += len(values)
            complete = bool(indices) and len(values) == len(indices)
            self.band_complete[b] += complete
            full = full and complete
            if complete and len(values) > 1 and min(values) == max(values):
                self.flat_band_counts[b] += 1
        self.full_complete += full
        for i, (h, value, frequency) in enumerate(
            zip(self.histograms, row.readings, self.header.frequencies)
        ):
            if value != INVALID:
                h.add(value)
                if value > self.peak_readings[i]:
                    self.peak_readings[i] = value
                    self.peak_times[i] = row.start_ms
                if not in_band(frequency):
                    self.unexpected_gap_values += 1
        if row.usb is not None:
            self.usb_states[row.usb] += 1
            self.usb_transitions += row.transition
            self.battery_min = (
                row.battery
                if self.battery_min is None
                else min(self.battery_min, row.battery)
            )
            self.battery_max = (
                row.battery
                if self.battery_max is None
                else max(self.battery_max, row.battery)
            )
        for bit, reason in ((1, "tune"), (2, "receive"), (4, "invalid reading")):
            self.failure_rows[reason] += bool(row.failure_mask & bit)

    def band_stats(self):
        expected = SGS_GRID if self.header.format == "sgs1" else LEGACY_GRID
        bands = []
        for b, ((lo, hi), indices) in enumerate(zip(BANDS, self.band_indices)):
            visits = self.rows * len(indices)
            bands.append(
                {
                    "frequency_range_hz": [lo, hi],
                    "expected_full_grid_centers": sum(lo <= f <= hi for f in expected),
                    "recorded_centers": len(indices),
                    "valid_visits": self.band_visits[b],
                    "scheduled_visits": visits,
                    "missing_visits": visits - self.band_visits[b],
                    "valid_visit_fraction": (
                        self.band_visits[b] / visits if visits else None
                    ),
                    "eligible_sweeps": self.band_complete[b],
                    "excluded_sweeps": self.rows - self.band_complete[b],
                    "flat_sweeps": self.flat_band_counts[b],
                }
            )
        return bands

    def quality(self):
        if sum(self.band_visits) == 0:
            return "invalid"
        fractions_ok = all(
            visits * 100 >= self.rows * len(indices) * 95
            for visits, indices in zip(self.band_visits, self.band_indices)
        )
        if (
            self.full_grid
            and self.full_complete >= MIN_SWEEPS
            and fractions_ok
            and not self.gap_count
            and not self.long_duration_count
        ):
            return "usable"
        return "limited"

    def warnings(self, integrity):
        warnings = []
        if self.header.format == "legacy_csv":
            warnings.append(
                "Legacy CSV has no final marker. Completion cannot be proven."
            )
            warnings.append(
                "Legacy CSV records one sweep-end timestamp and no USB or battery state."
            )
        if integrity in ("corrupt", "incomplete"):
            warnings.append(
                "Recovered rows are available for inspection only. This input is excluded from comparison."
            )
        if self.header.format == "sgs1":
            warnings.append(
                "USB state measures VBUS power presence. It does not establish a USB data link."
            )
        if self.header.bandwidth_hz is None:
            warnings.append(
                "Receiver bandwidth was not recorded. Supply independent evidence for comparison."
            )
        if not self.full_grid:
            warnings.append("This recording does not cover the full expected grid.")
        if not sum(self.band_visits):
            warnings.append(
                "No valid samples in the supported bands. The recording cannot answer the survey question."
            )
            if not any(self.band_indices):
                warnings.append(
                    "The recorded grid is outside all three supported windows."
                )
        if self.rows == 1:
            warnings.append("One sweep is a snapshot.")
        if self.full_complete < MIN_SWEEPS and self.full_grid:
            warnings.append("Fewer than 20 sweeps had every expected center valid.")
        if self.gap_count:
            warnings.append("One or more sweep intervals exceed 10 seconds.")
        if self.long_duration_count:
            warnings.append("One or more sweep durations exceed 10 seconds.")
        if self.longest_repeat >= 2:
            warnings.append("Repeated identical sweeps need inspection.")
        if any(self.flat_band_counts):
            warnings.append(
                "Flat bands with identical readings across centers need inspection."
            )
        if self.unexpected_gap_values:
            warnings.append(
                "Readings outside the supported windows are excluded from survey quality and findings."
            )
        if any(h.counts[0] for h in self.histograms):
            warnings.append("A reading at the receiver floor gives limited evidence.")
        if self.header.format == "sgs1" and any(
            not self.histograms[i].count
            for i, f in enumerate(self.header.frequencies)
            if f == EXTRA
        ):
            warnings.append("The 348.00 MHz edge center has no valid visits.")
        return warnings

    def center_stats(self, threshold):
        return [
            {
                "frequency_hz": frequency,
                "supported_window": in_band(frequency),
                "missing_visits": self.rows - histogram.count,
                "first_peak_sweep_ms": self.peak_times[i],
                **histogram.summary(threshold),
            }
            for i, (frequency, histogram) in enumerate(
                zip(self.header.frequencies, self.histograms)
            )
        ]


@dataclass(frozen=True)
class Range:
    name: str
    low: int
    high: int


@dataclass
class RangeStats:
    selection: Range
    indices: list
    elapsed: int
    window: tuple
    plot: bool
    primary: bool = False
    values: Histogram = field(default_factory=Histogram)
    halves: tuple = field(default_factory=lambda: (Histogram(), Histogram()))
    thirds: tuple = field(
        default_factory=lambda: (Histogram(), Histogram(), Histogram())
    )
    rows: int = 0
    first: int | None = None
    last: int | None = None
    buckets: dict = field(default_factory=dict)
    bucket_width: int = field(init=False)
    gap_buckets: Counter = field(default_factory=Counter)
    last_row: int | None = None

    def __post_init__(self):
        self.bucket_width = max(1, (self.elapsed + MAX_BUCKETS) // MAX_BUCKETS)

    def add(self, row):
        t = row.start_ms
        if not self.window[0] <= t <= self.window[1]:
            return
        self.rows += 1
        bucket = min(MAX_BUCKETS - 1, t // self.bucket_width)
        if (
            self.plot
            and self.last_row is not None
            and t - self.last_row > MAX_INTERVAL_MS
        ):
            self.gap_buckets[bucket] += 1
        self.last_row = t
        if not self.indices:
            return
        values = [row.readings[i] for i in self.indices]
        if INVALID in values:
            return
        highest = max(values)
        self.values.add(highest)
        self.first = t if self.first is None else self.first
        self.last = t
        half = int(t * 2 > self.window[0] + self.window[1])
        self.halves[half].add(highest)
        if self.primary and self.elapsed:
            third = min(2, t * 3 // self.elapsed)
            self.thirds[third].add(highest)
        if self.plot:
            if bucket not in self.buckets:
                self.buckets[bucket] = Histogram()
            self.buckets[bucket].add(highest)

    def summary(self, threshold, frequencies):
        return {
            "name": self.selection.name,
            "frequency_range_hz": [self.selection.low, self.selection.high],
            "positions_hz": [frequencies[i] for i in self.indices],
            "time_window_ms": list(self.window),
            "observed_time_window_ms": (
                [self.first, self.last] if self.first is not None else None
            ),
            "statistic": "Strongest valid reading per sweep. Every selected center must be valid.",
            "sweeps_in_window": self.rows,
            "excluded_sweeps": self.rows - self.values.count,
            **self.values.summary(threshold),
            "chronological_halves": [h.summary(threshold) for h in self.halves],
            "primary_time_series": self.primary,
            "temporal_thirds": (
                [
                    {
                        "name": name,
                        "time_window_ms": [
                            self.elapsed * i / 3,
                            self.elapsed * (i + 1) / 3,
                        ],
                        "frequency_range_hz": [self.selection.low, self.selection.high],
                        "positions_hz": [frequencies[j] for j in self.indices],
                        **hist.summary(threshold),
                    }
                    for i, (name, hist) in enumerate(
                        zip(("early", "middle", "late"), self.thirds)
                    )
                ]
                if self.primary and self.elapsed and self.rows > 1
                else []
            ),
            "time_buckets": (
                [
                    {
                        "start_ms": b * self.bucket_width,
                        "end_ms": min((b + 1) * self.bucket_width, self.elapsed),
                        "sample_count": (
                            self.buckets[b].count if b in self.buckets else 0
                        ),
                        "interval_gaps": self.gap_buckets[b],
                        "median_dbm": (
                            self.buckets[b].median() if b in self.buckets else None
                        ),
                    }
                    for b in range(
                        min(MAX_BUCKETS, self.elapsed // self.bucket_width + 1)
                    )
                ]
                if self.plot
                else []
            ),
        }


def second_pass(stream, first, digest, threshold, ranges, windows, bandwidth_hz):
    stream.seek(0)
    reader = Reader(stream, bandwidth_hz)
    frequencies = reader.header.frequencies
    full_window = (0, first.elapsed)
    strongest = max(
        (
            i
            for i, h in enumerate(first.histograms)
            if h.count and in_band(frequencies[i])
        ),
        key=lambda i: first.peak_readings[i],
        default=None,
    )
    stats = []
    selections = [
        Range(f"{lo / 1e6:g}–{hi / 1e6:g} MHz", lo, hi) for lo, hi in BANDS
    ] + ranges
    if strongest is not None:
        frequency = frequencies[strongest]
        selections.append(
            Range("Strongest center by peak reading", frequency, frequency)
        )
    primary_selection = (
        ranges[0] if ranges else selections[-1] if strongest is not None else None
    )
    for selection in selections:
        positions = [
            i
            for i, f in enumerate(frequencies)
            if selection.low <= f <= selection.high and in_band(f)
        ]
        stats.append(
            RangeStats(
                selection,
                positions,
                first.elapsed,
                full_window,
                True,
                selection is primary_selection,
            )
        )
        for window in windows:
            stats.append(RangeStats(selection, positions, first.elapsed, window, False))
    # SGS1 has an additional point at 348 MHz. Keep separately calculated comparison
    # values for the exact legacy grid; the ordinary report still includes that point.
    legacy_stats = []
    if first.header.format == "sgs1":
        for selection in selections[:-1] if strongest is not None else selections:
            positions = [
                i
                for i, f in enumerate(frequencies)
                if selection.low <= f <= selection.high and f in LEGACY_GRID
            ]
            legacy_stats.append(
                RangeStats(selection, positions, first.elapsed, full_window, False)
            )
    for row in reader.rows():
        for item in (*stats, *legacy_stats):
            item.add(row)
    if reader.state.digest != digest:
        raise BadInput("Input changed between analysis passes.")
    return (
        [item.summary(threshold, frequencies) for item in stats],
        [item.summary(threshold, frequencies) for item in legacy_stats],
    )


def time_text(milliseconds):
    seconds = milliseconds / 1000
    return f"{seconds / 60:.2f} min" if seconds > 120 else f"{seconds:.3g} s"


def range_text(bounds):
    low, high = bounds
    return (
        f"{low / 1e6:g} MHz" if low == high else f"{low / 1e6:g} to {high / 1e6:g} MHz"
    )


def make_findings(first, ranges, integrity):
    prefix = (
        "Recovered rows from an incomplete or corrupt recording. Inspection only. "
        if integrity in ("corrupt", "incomplete")
        else ""
    )
    if not sum(first.band_visits):
        return [
            {
                "text": prefix
                + "This recording has no valid samples in the supported bands and cannot answer the survey question.",
                "evidence": {
                    "time_window_ms": [0, first.elapsed],
                    "frequency_range_hz": None,
                    "sample_count": 0,
                },
            }
        ]
    strongest = next(
        r
        for r in ranges
        if r["name"] == "Strongest center by peak reading" and r["time_buckets"]
    )
    primary = next(r for r in ranges if r["primary_time_series"])
    freq_hz = strongest["frequency_range_hz"][0]
    peak_time = first.peak_times[first.header.frequencies.index(freq_hz)]
    peak = {
        "text": f'The strongest reading was {strongest["peak_dbm"]:g} dBm at {freq_hz / 1e6:g} MHz '
        f"in the sweep at {time_text(peak_time)}.",
        "evidence": {
            "time_window_ms": [peak_time, peak_time],
            "frequency_range_hz": [freq_hz, freq_hz],
            "positions_hz": [freq_hz],
            "sample_count": 1,
        },
    }
    if first.rows == 1:
        peak["text"] = prefix + "This single sweep is a snapshot. " + peak["text"]
        return [peak]
    thirds = primary["temporal_thirds"]
    if not thirds or not primary["valid_samples"]:
        text = f'No eligible sweep measured every selected center from {range_text(primary["frequency_range_hz"])}.'
    else:
        medians = [
            (
                f'{third["median_dbm"]:g} dBm'
                if third["median_dbm"] is not None
                else "no eligible samples"
            )
            for third in thirds
        ]
        text = (
            f'At {range_text(primary["frequency_range_hz"])}, the median of sweep maxima was '
            f"{medians[0]} early, {medians[1]} in the middle and {medians[2]} late."
        )
    finding = {
        "text": prefix + text,
        "evidence": {
            "time_window_ms": primary["time_window_ms"],
            "frequency_range_hz": primary["frequency_range_hz"],
            "positions_hz": primary["positions_hz"],
            "sample_count": primary["valid_samples"],
        },
        "temporal_thirds": thirds,
    }
    return [finding, peak]


def analyze(
    path,
    label,
    threshold,
    ranges,
    windows,
    bandwidth_hz=None,
    bandwidth_evidence=None,
    motion="unknown",
    declared_power="unknown",
):
    try:
        with open_input(path) as stream:
            try:
                reader = Reader(stream, bandwidth_hz)
            except (BadInput, ValueError) as error:
                digest, size = digest_broken_input(stream)
                message = (
                    str(error)
                    if isinstance(error, BadInput)
                    else "Malformed input header."
                )
                return failed_report(label, message, digest, size)
            first = FirstPass(reader.header)
            for row in reader.rows():
                first.add(row)
            state = reader.state
            range_stats, legacy_stats = second_pass(
                stream, first, state.digest, threshold, ranges, windows, bandwidth_hz
            )
    except OSError as error:
        return failed_report(
            label, f"Input could not be read (OS error {error.errno})."
        )
    except BadInput as error:
        return failed_report(label, str(error))
    bands = first.band_stats()
    power = declared_power
    if first.usb_states:
        power = (
            "mixed"
            if len(first.usb_states) > 1 or first.usb_transitions
            else "USB" if first.usb_states[1] else "battery"
        )
    warnings = first.warnings(state.integrity)
    warnings += [f"{issue} ({count})" for issue, count in state.issues.items()]
    if motion == "unknown":
        warnings.append("Motion during recording is unknown.")
    if power == "unknown":
        warnings.append("Power source during recording is unknown.")
    if state.stop_reason == "radio fault":
        warnings.append("Recorder stopped with a radio fault.")
    if state.stop_reason == "worker stalled":
        warnings.append(
            "Recorder stopped because the worker stalled. The cause of the stall is unknown."
        )
    if state.stop_reason in ("battery", "space"):
        warnings.append(f"Recorder stopped because of {state.stop_reason}.")
    return {
        "label": label,
        "digest_sha256": state.digest,
        "input_bytes": state.byte_count,
        "integrity": state.integrity,
        "quality": first.quality(),
        "settings": settings(reader.header, bandwidth_evidence),
        "stop_reason": state.stop_reason,
        "warnings": warnings,
        "discarded_bytes": state.discarded_bytes,
        "survey": {
            "rows": first.rows,
            "full_grid": first.full_grid,
            "full_grid_eligible_sweeps": first.full_complete,
            "full_grid_excluded_sweeps": first.rows - first.full_complete,
            "supported_valid_visits": sum(first.band_visits),
            "missing_supported_visits": sum(b["missing_visits"] for b in bands),
            "elapsed_ms": first.elapsed,
            "sweep_interval_median_ms": median_counts(
                sorted(first.intervals.items()), sum(first.intervals.values())
            ),
            "sweep_interval_worst_ms": max(first.intervals, default=None),
            "sweep_intervals_over_10s": first.gap_count,
            "sweep_duration_worst_ms": first.worst_duration,
            "sweep_durations_over_10s": first.long_duration_count,
            "recovered_rows": first.rows,
            "record_candidates": reader.physical_rows,
            "excluded_row_candidates": reader.physical_rows - first.rows,
            "repeat_sweeps": first.duplicate_sweeps,
            "longest_identical_run": first.longest_repeat,
            "unexpected_out_of_band_readings": first.unexpected_gap_values,
            "bands": bands,
            "motion": motion,
            "power": power,
            "usb_connected_sweeps": first.usb_states[1],
            "usb_disconnected_sweeps": first.usb_states[0],
            "usb_transition_sweeps": first.usb_transitions,
            "battery_min_percent": first.battery_min,
            "battery_max_percent": first.battery_max,
            "failure_reason_rows": (
                dict(first.failure_rows) if reader.header.format == "sgs1" else None
            ),
        },
        "centers": first.center_stats(threshold),
        "ranges": range_stats,
        "legacy_comparison_ranges": legacy_stats,
        "findings": make_findings(first, range_stats, state.integrity),
    }


def compare(left, right):
    result = {
        "labels": [left["label"], right["label"]],
        "status": "excluded",
        "warnings": [],
        "ranges": [],
    }
    warnings = result["warnings"]
    if left.get("digest_sha256") and left["digest_sha256"] == right.get(
        "digest_sha256"
    ):
        warnings.append("Duplicate inputs have identical SHA-256 digests.")
    for report in (left, right):
        if (
            report["integrity"] not in ("verified", "unknown")
            or report["quality"] != "usable"
        ):
            warnings.append(
                f'{report["label"]} is excluded because of its integrity or survey quality.'
            )
        if report.get("stop_reason") == "radio fault":
            warnings.append(f'{report["label"]} stopped with a radio fault.')
        if report.get("stop_reason") == "worker stalled":
            warnings.append(
                f'{report["label"]} stopped because the worker stalled. The cause is unknown.'
            )
    if warnings:
        return result
    a, b = left["settings"], right["settings"]
    cross = a["format"] != b["format"]

    def grid(s):
        return [
            f
            for f in s["grid_positions_hz"]
            if in_band(f) and not (cross and f == EXTRA)
        ]

    if grid(a) != grid(b):
        warnings.append("Sampled frequency grids do not match.")
    if a["nominal_bandwidth_hz"] is None or b["nominal_bandwidth_hz"] is None:
        warnings.append("Independent bandwidth evidence is missing.")
    for key, label in (
        ("nominal_bandwidth_hz", "receiver bandwidth"),
        ("gain", "gain"),
        ("settle_ms", "settling time"),
        ("preset", "preset"),
    ):
        if a[key] != b[key]:
            warnings.append(f"Recorded {label} differs.")
    if warnings:
        return result
    if a["format"] == "legacy_csv" or b["format"] == "legacy_csv":
        warnings.append(
            "Legacy completion is unknown. Comparisons use the operator-supplied bandwidth."
        )
    if cross:
        warnings.append(
            "The new recorder’s extra 348.00 MHz center is excluded from this legacy comparison."
        )
    for key in ("power", "motion", "elapsed_ms"):
        x, y = left["survey"][key], right["survey"][key]
        if x != y or x == "unknown" or y == "unknown":
            values = (
                f"{time_text(x)}, {time_text(y)}"
                if key == "elapsed_ms"
                else f"{x}, {y}"
            )
            warnings.append(
                f'{key.replace("_ms", "").capitalize()} differs or is unknown ({values}).'
            )
    result["status"] = "no_supported_change"

    def ranges(report):
        return (
            report["legacy_comparison_ranges"]
            if cross and report["settings"]["format"] == "sgs1"
            else [
                r
                for r in report["ranges"]
                if r["time_buckets"] and r["name"] != "Strongest center by peak reading"
            ]
        )

    for x, y in zip(ranges(left), ranges(right)):
        if x["positions_hz"] != y["positions_hz"] or not x["positions_hz"]:
            continue
        halves = [
            (a["median_dbm"], b["median_dbm"])
            for a, b in zip(x["chronological_halves"], y["chronological_halves"])
        ]
        deltas = [
            b - a if a is not None and b is not None else None
            for a, b in [(x["median_dbm"], y["median_dbm"]), *halves]
        ]
        enough = x["valid_samples"] >= MIN_SWEEPS and y["valid_samples"] >= MIN_SWEEPS
        supported = enough and (
            all(d is not None and d >= MIN_CHANGE_DB for d in deltas)
            or all(d is not None and d <= -MIN_CHANGE_DB for d in deltas)
        )
        if supported:
            result["status"] = "supported_change"
        result["ranges"].append(
            {
                "name": x["name"],
                "frequency_range_hz": x["frequency_range_hz"],
                "positions_hz": x["positions_hz"],
                "status": "supported_change" if supported else "no_supported_change",
                "median_difference_db": deltas[0],
                "half_differences_db": deltas[1:],
                "left": {
                    k: x[k]
                    for k in (
                        "time_window_ms",
                        "observed_time_window_ms",
                        "valid_samples",
                        "excluded_sweeps",
                        "median_dbm",
                        "chronological_halves",
                    )
                },
                "right": {
                    k: y[k]
                    for k in (
                        "time_window_ms",
                        "observed_time_window_ms",
                        "valid_samples",
                        "excluded_sweeps",
                        "median_dbm",
                        "chronological_halves",
                    )
                },
            }
        )
    return result
