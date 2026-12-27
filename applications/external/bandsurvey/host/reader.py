"""Bounded streaming readers for legacy RF Survey CSV and the SGS1 format."""

from collections import Counter
from dataclasses import dataclass, field
from datetime import datetime, timedelta
import hashlib
import os
import re
import stat
import struct
import zlib

BANDS = (
    (300_000_000, 348_000_000),
    (387_000_000, 464_000_000),
    (779_000_000, 928_000_000),
)
ORIGIN = 300_000_000
STEP = 650_000
EXTRA = 348_000_000
LEGACY_GRID = tuple(
    f
    for f in range(ORIGIN, BANDS[-1][1] + 1, STEP)
    if any(lo <= f <= hi for lo, hi in BANDS)
)
SGS_GRID = tuple(sorted((*LEGACY_GRID, EXTRA)))
MAX_BINS = 1024
MAX_LINE = 8192
MAX_BYTES = 512 * 1024 * 1024
MAX_TICK = 2**32 - 1
INVALID = -128
HEADER = struct.Struct("<4s6IBBbB")
ROW = struct.Struct("<4s3I4B424b")
END = struct.Struct("<4s3I")
STOP_REASONS = {
    1: "user",
    2: "battery",
    3: "space",
    4: "radio fault",
    5: "worker stalled",
}
PRESETS = {"AM650", "AM270", "FM238", "FM476"}
CSV_META = re.compile(
    rb"# start=(\d{1,10}) end=(\d{1,10}) step=(\d{1,10}) nbins=(\d{1,4}) settle=(\d{1,3}) preset=([A-Z0-9]+) gain=(\d{1,3}) trigger=(-?\d{1,3})"
)
CSV_COL = re.compile(
    rb"# t_ms,bin0\.\.bin(\d{1,4}) \(dBm; -128=invalid\)  binfreq=start\+idx\*step"
)
INTEGER = re.compile(rb"-?\d{1,10}")


class BadInput(ValueError):
    pass


@dataclass
class Header:
    format: str
    frequencies: tuple
    wall_time: str
    preset: str
    gain: int
    settle_ms: int
    threshold_dbm: int
    bandwidth_hz: int | None
    origin_hz: int
    step_hz: int
    tick_basis: str


@dataclass
class Row:
    start_ms: int
    end_ms: int
    readings: tuple
    usb: int | None = None
    battery: int | None = None
    transition: bool = False
    failure_mask: int = 0


@dataclass
class ReadState:
    integrity: str = "unknown"
    digest: str | None = None
    byte_count: int = 0
    discarded_bytes: int = 0
    stop_reason: str | None = None
    issues: Counter = field(default_factory=Counter)

    def issue(self, message, integrity="corrupt", discarded=0):
        self.issues[message] += 1
        self.discarded_bytes += discarded
        if self.integrity != "corrupt":
            self.integrity = integrity


class Reader:
    def __init__(self, stream, bandwidth_hz=None):
        self.stream = stream
        info = stat.S_ISREG(os.fstat(stream.fileno()).st_mode)
        if not info:
            raise BadInput("Input must be a regular file.")
        self.file_size = os.fstat(stream.fileno()).st_size
        if self.file_size > MAX_BYTES:
            raise BadInput("Input exceeds the 512 MiB size limit.")
        self.state = ReadState()
        self.hash = hashlib.sha256()
        self.crc = 0
        self.last_tick = None
        self.elapsed = 0
        self.last_end = None
        self.physical_rows = 0
        magic = stream.read(4)
        stream.seek(0)
        self.binary = magic == b"SGS1"
        self.header = (
            self._sgs_header() if self.binary else self._csv_header(bandwidth_hz)
        )

    def _read(self, size, line=False):
        chunk = self.stream.readline(size) if line else self.stream.read(size)
        self.state.byte_count += len(chunk)
        if self.state.byte_count > MAX_BYTES:
            raise BadInput("Input grew beyond the 512 MiB size limit.")
        self.hash.update(chunk)
        return chunk

    def _header_line(self):
        data = self._read(MAX_LINE + 1, line=True)
        if len(data) > MAX_LINE or not data.endswith(b"\n"):
            raise BadInput("Missing, oversized or truncated CSV header line.")
        return data.rstrip(b"\r\n")

    def _csv_header(self, bandwidth_hz):
        if self._header_line() != b"# RF Survey":
            raise BadInput("Unsupported header. Expected RF Survey sweep CSV or SGS1.")
        match = CSV_META.fullmatch(self._header_line())
        if not match:
            raise BadInput("Malformed or incomplete CSV settings header.")
        start, end, step, bins, settle = map(int, match.groups()[:5])
        preset = match[6].decode("ascii")
        gain, threshold = map(int, match.groups()[6:])
        if not (
            0 < start <= end <= MAX_TICK
            and 0 < step <= MAX_TICK
            and 1 <= bins <= MAX_BINS
            and end == start + (bins - 1) * step
            and 0 <= settle <= 255
            and preset in PRESETS
            and 0 <= gain <= 2
            and -127 <= threshold <= 127
        ):
            raise BadInput("CSV settings or frequency grid are out of bounds.")
        rtc = self._header_line()
        try:
            if not re.fullmatch(rb"# rtc=\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}", rtc):
                raise ValueError
            wall = datetime.strptime(
                rtc[6:].decode("ascii"), "%Y-%m-%d %H:%M:%S"
            ).isoformat()
        except ValueError:
            raise BadInput("Invalid or missing CSV clock.") from None
        columns = CSV_COL.fullmatch(self._header_line())
        if not columns or int(columns[1]) != bins - 1:
            raise BadInput("CSV column header does not match the frequency grid.")
        return Header(
            "legacy_csv",
            tuple(start + i * step for i in range(bins)),
            wall,
            preset,
            gain,
            settle,
            threshold,
            bandwidth_hz,
            start,
            step,
            "Legacy sweep-end ticks. First row is time zero.",
        )

    def _sgs_header(self):
        data = self._read(HEADER.size)
        if len(data) != HEADER.size:
            raise BadInput("Truncated SGS1 header.")
        (
            magic,
            seconds,
            rate,
            origin,
            step,
            extra,
            bandwidth,
            settle,
            gain,
            threshold,
            grid,
        ) = HEADER.unpack(data)
        if (
            magic,
            rate,
            origin,
            step,
            extra,
            bandwidth,
            settle,
            gain,
            threshold,
            grid,
        ) != (b"SGS1", 1000, ORIGIN, STEP, EXTRA, 650_000, 3, 0, -85, 1):
            raise BadInput("Unsupported SGS1 header settings or grid.")
        wall = (datetime(1970, 1, 1) + timedelta(seconds=seconds)).isoformat()
        self.crc = zlib.crc32(data)
        return Header(
            "sgs1",
            SGS_GRID,
            wall,
            "AM650",
            gain,
            settle,
            threshold,
            bandwidth,
            origin,
            step,
            "Monotonic sweep-start and sweep-end ticks. First start is time zero.",
        )

    def _times(self, start, end):
        if self.last_tick is None:
            start_ms = 0
        else:
            delta = (start - self.last_tick) & MAX_TICK
            if delta == 0:
                raise BadInput("Duplicate sweep timestamp.")
            if delta >= 2**31:
                raise BadInput("Sweep timestamp moved backward or reset.")
            if start < self.last_tick:
                self.state.issues["Monotonic tick counter wrapped."] += 1
            start_ms = self.elapsed + delta
        duration = (end - start) & MAX_TICK
        if duration >= 2**31:
            raise BadInput("Invalid sweep end tick.")
        end_ms = start_ms + duration
        if self.last_end is not None and start_ms < self.last_end:
            raise BadInput("Sweep timing overlaps a previous sweep.")
        self.last_tick, self.elapsed, self.last_end = start, start_ms, end_ms
        return start_ms, end_ms

    def _csv_rows(self):
        while data := self._read(MAX_LINE + 1, line=True):
            self.physical_rows += 1
            if len(data) > MAX_LINE:
                discarded = len(data)
                while not data.endswith(b"\n") and (
                    data := self._read(MAX_LINE + 1, line=True)
                ):
                    discarded += len(data)
                self.state.issue("Oversized CSV row.", discarded=discarded)
                continue
            if not data.endswith(b"\n"):
                self.state.issue("Partial final CSV line.", "incomplete", len(data))
                break
            try:
                fields = data.rstrip(b"\r\n").split(b",")
                if len(fields) != len(self.header.frequencies) + 1:
                    raise BadInput("CSV row width does not match the header.")
                if not all(INTEGER.fullmatch(value) for value in fields):
                    raise BadInput("CSV row has a missing or invalid integer.")
                tick, *readings = map(int, fields)
                if not 0 <= tick <= MAX_TICK or not all(
                    -128 <= r <= 127 for r in readings
                ):
                    raise BadInput(
                        "CSV tick or signal value is outside its encoded range."
                    )
                start, end = self._times(tick, tick)
            except BadInput as error:
                self.state.issue(str(error), discarded=len(data))
                continue
            yield Row(start, end, tuple(readings))

    def _drain(self):
        count = 0
        while data := self._read(65536):
            count += len(data)
        return count

    def _sgs_rows(self):
        while True:
            magic = self._read(4)
            if magic == b"END1":
                data = magic + self._read(END.size - 4)
                if len(data) != END.size:
                    self.state.issue(
                        "Partial SGS1 final marker.", "incomplete", len(data)
                    )
                    return
                _, count, reason, checksum = END.unpack(data)
                if count != self.physical_rows:
                    self.state.issue("SGS1 marker row count does not match.")
                if reason not in STOP_REASONS:
                    self.state.issue("Unknown SGS1 stop reason.")
                if checksum != zlib.crc32(data[:12], self.crc):
                    self.state.issue("SGS1 checksum mismatch.")
                if trailing := self._drain():
                    self.state.issue(
                        "Bytes follow the SGS1 final marker.", discarded=trailing
                    )
                if self.state.integrity != "corrupt":
                    self.state.integrity = "verified"
                    self.state.stop_reason = STOP_REASONS[reason]
                return
            if magic != b"ROW1":
                if not magic or b"ROW1".startswith(magic) or b"END1".startswith(magic):
                    self.state.issue(
                        "SGS1 final marker is missing.", "incomplete", len(magic)
                    )
                else:
                    self.state.issue(
                        "Invalid SGS1 record identifier.",
                        discarded=len(magic) + self._drain(),
                    )
                return
            data = magic + self._read(ROW.size - 4)
            if len(data) != ROW.size:
                self.state.issue("Partial final SGS1 row.", "incomplete", len(data))
                return
            self.crc = zlib.crc32(data, self.crc)
            expected = self.physical_rows
            self.physical_rows += 1
            _, index, start, end, usb, battery, transition, mask, *readings = (
                ROW.unpack(data)
            )
            try:
                if index != expected:
                    raise BadInput("SGS1 row index is out of sequence.")
                if (
                    usb not in (0, 1)
                    or battery > 100
                    or transition not in (0, 1)
                    or mask > 7
                ):
                    raise BadInput("Invalid SGS1 row metadata.")
                if bool(mask) != (INVALID in readings):
                    raise BadInput("SGS1 row validity mask disagrees with readings.")
                start_ms, end_ms = self._times(start, end)
            except BadInput as error:
                self.state.issue(str(error), discarded=len(data))
                continue
            yield Row(
                start_ms, end_ms, tuple(readings), usb, battery, bool(transition), mask
            )

    def rows(self):
        yield from self._sgs_rows() if self.binary else self._csv_rows()
        self.state.digest = self.hash.hexdigest()
        if self.state.byte_count != self.file_size:
            self.state.issue("Input size changed while reading.")
