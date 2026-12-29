"""Prepare a local copy of the CEPT country-list PDF for Flipper Zero."""

from __future__ import annotations

import argparse
from collections import defaultdict
from dataclasses import dataclass, field
from datetime import date
from pathlib import Path
import re
from statistics import median
import struct
import sys
from tempfile import NamedTemporaryFile
from typing import Callable
import unicodedata
from zlib import crc32

MAGIC = b"CEPTDB1\0"
HEADER = struct.Struct("<8sIII12s")
INDEX = struct.Struct("<8I")
MAX_SIZE = 4 * 1024 * 1024
MAX_TEXT = 48_000
MAX_COUNTRIES = 250
SD_DATA_FOLDER = Path("apps_data", "cept_guide")
DATABASE_NAME = "cept.dat"
PACKAGE_ROOT = Path(__file__).resolve().parents[1] / "dist"
CLASSES = ("Full", "Novice", "Entry")
BAND_SEPARATOR = "\x1e"
GAP = 2.0  # PDF points. Small superscripts share a row with the main text.
REFERENCE = re.compile(r"\[(\d+)\]")
FREQUENCY = re.compile(r"(?:[<>≤≥~]\s*)?\d|^(?:optical|laser)\b", re.I)
FIELD = re.compile(
    r"^(?:CEPT\b|Equivalent\b|Short[-–]term\b|Long[-–]term\b|Call sign\b|Extensions\b)",
    re.I,
)
PREFIX_FIELD = re.compile(r"^(?:(?:Short|Long)[-–]term )?call sign prefix\b", re.I)
PREFIX_TOKEN = re.compile(
    r"(?:[1-9]|/?(?:[A-Z]{1,3}|(?=[A-Z0-9Ø*]*[A-ZØ])(?=[A-Z0-9Ø*]*[0-9Ø*])[A-Z0-9Ø*]{1,9})"
    r"(?:[-–][A-Z0-9Ø*]+)?/?)"
    r"(?:\[\d+\])*[,]?"
)
DISPLAY_PUNCTUATION = str.maketrans(
    {"–": "-", "—": "-", "−": "-", "’": "'", "‘": "'", "“": '"', "”": '"'}
)


@dataclass(frozen=True)
class Word:
    x: float
    y: float
    text: str
    glyphs: list[tuple[str, float]]

    def marked(self) -> str:
        """Keep small reference digits apart from frequencies, watts and callsigns."""
        text = ""
        marker = ""
        threshold = max((7.5, *(size for _, size in self.glyphs))) * 0.80
        for char, size in self.glyphs:
            if size < threshold and char.isascii() and char.isdigit():
                marker += char
            else:
                if marker:
                    text += f"[{marker}]"
                    marker = ""
                text += char
        return text + (f"[{marker}]" if marker else "")


def rows(words: list[Word]) -> list[list[Word]]:
    grouped: list[list[Word]] = []
    for word in sorted(words, key=lambda word: (word.y, word.x)):
        if not grouped or word.y - grouped[-1][0].y > GAP:
            grouped.append([])
        row = grouped[-1]
        if not any(
            other.text == word.text and abs(other.x - word.x) < 0.8 for other in row
        ):
            row.append(word)
    return [sorted(row, key=lambda word: word.x) for row in grouped]


def text(words: list[Word], marked: bool = True) -> str:
    value = " ".join(word.marked() if marked else word.text for word in words)
    return unicodedata.normalize("NFC", " ".join(value.split())).replace("\u200b", "")


def page_words(
    path: Path, progress: Callable[[int, int], None] | None = None
) -> list[list[Word]]:
    try:
        import pdfplumber
    except ImportError as error:
        raise ValueError(
            "Install pdfplumber from tools/requirements.txt first."
        ) from error

    pages = []
    with pdfplumber.open(path) as document:
        total = len(document.pages)
        for number, page in enumerate(document.pages, 1):
            if abs(page.width - 595.3) > 2 or abs(page.height - 841.9) > 2:
                raise ValueError(
                    f"Unexpected page size on PDF page {page.page_number}."
                )
            words = page.dedupe_chars().extract_words(
                x_tolerance=1.6, y_tolerance=2.2, return_chars=True
            )
            pages.append(
                [
                    Word(
                        item["x0"],
                        item["top"],
                        item["text"],
                        [(char["text"], char["size"]) for char in item["chars"]],
                    )
                    for item in words
                ]
            )
            page.close()
            if progress is not None:
                progress(number, total)
    return pages


def search_key(name: str) -> str:
    name = name.translate(
        str.maketrans({"ø": "o", "Ø": "O", "–": "-", "—": "-", "’": "'"})
    )
    return (
        unicodedata.normalize("NFKD", name.casefold())
        .encode("ascii", "ignore")
        .decode("ascii")
    )


def contents(pages: list[list[list[Word]]]) -> list[tuple[str, int, int]]:
    entries: list[tuple[str, int]] = []
    appendix: tuple[str, int] | None = None
    in_country_list = False
    for row in [*pages[1], *pages[2]]:
        match = re.fullmatch(r"(.+?)\s*\.{5,}\s*(\d+)", text(row, marked=False))
        if not match:
            continue
        name, printed_page = match[1].strip(), int(match[2])
        if name == "General information":
            in_country_list = True
            continue
        if not in_country_list:
            continue
        if name.startswith("IARU Region") and name.endswith("Band Plan"):
            appendix = name, printed_page
            break
        if entries and entries[-1][1] == printed_page:
            name = f"{entries.pop()[0]} {name}"
        entries.append((name, printed_page))
    if not entries or appendix is None:
        raise ValueError(
            "Country sections could not be established from the PDF table of contents."
        )

    # A revised section can grow without its table of contents being updated.
    # Match the exact country headings and use their physical pages as boundaries.
    headings: dict[str, list[int]] = defaultdict(list)
    for number, page in enumerate(pages[3:], 4):
        heading = " ".join(
            text([word for word in row if word.x < 382], marked=False)
            for row in page
            if row[0].y < 81 and row[0].x < 90
        )
        if heading:
            headings[search_key(heading)].append(number)

    starts = []
    for name, printed_page in [*entries, appendix]:
        candidates = headings.get(search_key(name), [])
        if printed_page in candidates:
            starts.append(printed_page)
        elif len(candidates) == 1:
            starts.append(candidates[0])
        else:
            raise ValueError(
                f"PDF page {printed_page}: could not find a unique page heading for {name!r}."
            )
    if any(a >= b for a, b in zip(starts, starts[1:])):
        raise ValueError(
            "The PDF section headings do not follow the table of contents order."
        )
    return [
        (name, first, end - 1)
        for (name, _), first, end in zip(entries, starts, starts[1:])
    ]


def split_columns(row: list[Word], shift: float = 0) -> tuple[list[Word], ...]:
    columns = ([], [], [], [], [])
    for word in row:
        index = sum(word.x >= start + shift for start in (126, 241, 340, 440))
        columns[index].append(word)
    return columns


def table_shift(pages: list[list[list[Word]]]) -> float:
    # The class headings move with the columns. Their positions also apply on
    # continuation pages that have no heading.
    reference = (245.64, 344.88, 444.12)
    for page in pages:
        for row in page:
            if row[0].x >= 75 or not text(row[:2], marked=False).startswith(
                "Licence class"
            ):
                continue
            headings = [word.x for word in row if word.text.split()[0] in CLASSES]
            if len(headings) != len(reference):
                continue
            offsets = [
                actual - expected for actual, expected in zip(headings, reference)
            ]
            if max(offsets) - min(offsets) <= 3 and max(map(abs, offsets)) <= 32:
                shift = median(offsets)
                return shift if abs(shift) >= 1 else 0
    return 0


def append(left: str, right: str) -> str:
    return " ".join(part for part in (left, right) if part)


def append_prefix(left: str, right: str) -> str:
    if not left or not right:
        return left or right
    last_line = left.rsplit("\n", 1)[-1]
    first_word = right.split(maxsplit=1)[0]
    # A new prefix starts a line. Wrapped regional descriptions stay with
    # their prefix, including when the row continues on the next PDF page.
    if (
        PREFIX_TOKEN.fullmatch(first_word)
        or PREFIX_TOKEN.fullmatch(last_line)
        or last_line.endswith(":")
    ):
        return f"{left}\n{right}"
    return append(left, right)


@dataclass
class BandRow:
    band: str
    frequency: str
    privileges: list[str]
    page: int
    sole_class: int | None = None


@dataclass
class ProfileField:
    label: str
    common: str
    values: list[str]


@dataclass
class Country:
    name: str
    first: int
    last: int
    status: str
    intro: list[str] = field(default_factory=list)
    fields: list[ProfileField] = field(default_factory=list)
    bands: list[BandRow] = field(default_factory=list)
    notes: dict[int, list[str]] = field(default_factory=dict)
    other_notes: list[str] = field(default_factory=list)
    sources: list[str] = field(default_factory=list)
    table_refs: list[set[int]] = field(default_factory=lambda: [set(), set(), set()])
    class_columns: list[bool] = field(default_factory=lambda: [False, False, False])
    warnings: list[str] = field(default_factory=list)

    def warn(self, page: int, message: str) -> None:
        self.warnings.append(f"{self.name}, PDF p. {page}: {message}")


def refs(*values: str) -> set[int]:
    return {int(number) for value in values for number in REFERENCE.findall(value)}


def is_header(columns: list[str]) -> bool:
    band, frequency, *classes = columns
    return (
        band.startswith("Band")
        and frequency.startswith("Frequency range")
        and classes[0].startswith("Power")
    )


def parse_country(
    name: str, first: int, last: int, pages: list[list[list[Word]]]
) -> Country:
    status = (
        "CEPT membership suspended"
        if name.startswith("**")
        else "Non-CEPT country" if name.startswith("*") else ""
    )
    country = Country(name.lstrip("* "), first, last, status)
    section = "intro"
    current_field: ProfileField | None = None
    band = ""
    current_row: BandRow | None = None
    note_number: int | None = None
    operating_refs: set[int] = set()
    shift = table_shift(pages[first - 1 : last])

    for page in range(first, last + 1):
        source = pages[page - 1]
        if not any(
            len(row) == 1 and row[0].y > 775 and row[0].text == str(page)
            for row in source
        ):
            raise ValueError(f"Printed page number differs from PDF page {page}.")
        for row in source:
            if row[0].y > 775:
                continue
            columns = [text(words) for words in split_columns(row, shift)]
            left, shared, *values = columns
            if row[0].x < 75 and left in ("Note", "Notes", "References"):
                section = "references" if left == "References" else "notes"
                continue
            if is_header(columns):
                section = "bands"
                band = ""
                current_row = None
                for index, value in enumerate(values):
                    country.class_columns[index] = bool(value)
                    if value:
                        country.table_refs[index].update(
                            operating_refs | refs(left, shared, value)
                        )
                continue
            if section == "references":
                country.sources.append(text(row, marked=False))
                continue
            if section == "notes":
                if row[0].x < 68 and row[0].text.isdigit():
                    note_number = int(row[0].text)
                    note = text(
                        [word for word in row[1:] if word.x >= 68], marked=False
                    )
                    notes = country.notes.setdefault(note_number, [])
                    if notes:
                        country.warn(
                            page,
                            f"The source uses footnote [{note_number}] more than once.",
                        )
                    notes.append(note)
                elif note_number is not None:
                    notes = country.notes[note_number]
                    notes[-1] = append(notes[-1], text(row, marked=False))
                else:
                    country.other_notes.append(text(row, marked=False))
                continue
            if left.startswith("Licence class") and all(
                value.startswith(title) for value, title in zip(values, CLASSES)
            ):
                section = "profile"
                current_field = ProfileField("Licence class", "", values)
                country.fields.append(current_field)
                continue
            if section == "intro":
                if page == first and row[0].y < 80:
                    continue
                words = [
                    word
                    for word in row
                    if page != first or not (word.y < 147 and word.x >= 380)
                ]
                if words:
                    country.intro.append(text(words, marked=False))
                continue
            if section == "profile":
                if left.startswith("Operating"):
                    section = "before bands"
                    operating_refs.update(refs(left))
                elif FIELD.match(left):
                    current_field = ProfileField(left, shared, values)
                    country.fields.append(current_field)
                elif current_field is not None:
                    current_field.label = append(current_field.label, left)
                    join = (
                        append_prefix
                        if PREFIX_FIELD.match(current_field.label)
                        else append
                    )
                    current_field.common = join(current_field.common, shared)
                    current_field.values = [
                        join(old, new) for old, new in zip(current_field.values, values)
                    ]
                continue
            if section == "before bands":
                operating_refs.update(refs(left))
                if not left.startswith("privileges"):
                    country.warn(
                        page, f"Unclassified line above band table: {text(row)}"
                    )
                continue

            if left:
                band = left
                current_row = None
            for index, value in enumerate(values):
                if value and not country.class_columns[index]:
                    country.warn(
                        page,
                        f"Unexpected text in {CLASSES[index]} band column: {value}",
                    )
                    values[index] = ""
            if shared and FREQUENCY.match(shared):
                if band:
                    sole = (
                        country.class_columns.index(True)
                        if sum(country.class_columns) == 1
                        else None
                    )
                    current_row = BandRow(band, shared, values, page, sole)
                    country.bands.append(current_row)
                else:
                    country.warn(page, f"Frequency without band: {shared}")
            elif any(values) or shared:
                if current_row is not None:
                    current_row.frequency = append(current_row.frequency, shared)
                    current_row.privileges = [
                        append(old, new)
                        for old, new in zip(current_row.privileges, values)
                    ]
                elif band and not shared:
                    # Several editions put a condition directly on a band with no printed frequency.
                    current_row = BandRow(band, "", values, page)
                    country.bands.append(current_row)
                else:
                    country.warn(page, f"Unassigned band-table line: {text(row)}")

    if not country.fields:
        raise ValueError(f"No licence-class table in {name}, PDF pp. {first}-{last}.")
    if not country.bands and section == "before bands":
        country.warn(
            last, "Operating privileges heading is present but no band table was found."
        )
    for row in country.bands:
        for number in sorted(
            refs(row.band, row.frequency, *row.privileges) - country.notes.keys()
        ):
            country.warn(
                row.page,
                f"Footnote [{number}] could not be resolved for {row.band} {row.frequency}.",
            )
    for number in sorted(set().union(*country.table_refs) - country.notes.keys()):
        country.warn(first, f"Band-table footnote [{number}] could not be resolved.")
    return country


def note_lines(country: Country, numbers: set[int]) -> list[str]:
    lines = []
    for number in sorted(numbers):
        notes = country.notes.get(number)
        if not notes:
            lines.append(f"[{number}] Footnote missing from the source. See Details.")
        elif len(notes) > 1:
            lines.append(
                f"[{number}] The source assigns this number to multiple notes. See Details."
            )
        else:
            lines.append(f"[{number}] {notes[0]}")
    return lines


def format_bands(country: Country, licence: int) -> str:
    grouped: dict[str, list[str]] = defaultdict(list)
    for row in country.bands:
        value = row.privileges[licence]
        numbers = refs(row.band, row.frequency, value)
        if not value and not (row.sole_class == licence and numbers):
            continue
        lines = [*filter(None, [row.frequency, value])]
        lines.extend(note_lines(country, numbers))
        grouped[row.band].append("\n".join(lines))

    groups = [f"{band}\n" + "\n\n".join(values) for band, values in grouped.items()]
    table_notes = note_lines(country, country.table_refs[licence])
    if groups and table_notes:
        groups.insert(0, "Notes for all bands\n" + "\n".join(table_notes))
    return BAND_SEPARATOR.join(groups)


def format_details(country: Country, licence: int, source_credit: str) -> str:
    page = (
        f"PDF p. {country.first}"
        if country.first == country.last
        else f"PDF pp. {country.first}-{country.last}"
    )
    sections = [page, source_credit] + ([country.status] if country.status else [])
    for item in country.fields:
        separator = "\n" if PREFIX_FIELD.match(item.label) else " "
        value = separator.join(
            part for part in (item.common, item.values[licence]) if part
        )
        if value:
            sections.append(f"{item.label}\n{value}")
    if country.notes or country.other_notes:
        note_ids = refs(*(item.values[licence] for item in country.fields))
        all_band_ids = set().union(*country.table_refs) | refs(
            *(
                value
                for row in country.bands
                for value in (row.band, row.frequency, *row.privileges)
            )
        )
        visible_ids = note_ids | (country.notes.keys() - all_band_ids)
        notes = [
            f"[{index}] {note}"
            for index, entries in country.notes.items()
            if index in visible_ids or len(entries) > 1
            for note in entries
        ]
        if notes or country.other_notes:
            sections.append("Notes\n" + "\n\n".join([*notes, *country.other_notes]))
    if country.intro:
        sections.append("\n".join(country.intro))
    if country.sources:
        sections.append("References\n" + "\n".join(country.sources))
    return "\n\n".join(sections)


def read_document(words: list[list[Word]]) -> tuple[str, str, list[Country]]:
    if len(words) < 5:
        raise ValueError("The document does not contain a CEPT country list.")
    pages = [rows(page) for page in words]
    cover = "\n".join(text(row, marked=False) for row in pages[0])
    edition = re.search(r"current as of\s+(\d{4}-\d{2}-\d{2})", cover, re.I)
    if not edition:
        raise ValueError("The edition date could not be read from the PDF cover.")
    date.fromisoformat(edition[1])
    credit = re.search(
        r"^Countries with CEPT Licence ©.+\n.+licensed under.+$", cover, re.M
    )
    country_list = [
        parse_country(name, first, last, pages) for name, first, last in contents(pages)
    ]
    return (
        edition[1],
        credit[0] if credit else "Countries with CEPT Licence, DARC",
        country_list,
    )


def package(edition: str, credit: str, countries: list[Country]) -> bytes:
    countries = sorted(countries, key=lambda country: search_key(country.name))
    if not 0 < len(countries) <= MAX_COUNTRIES:
        raise ValueError("Unsupported country count.")
    offset = HEADER.size + INDEX.size * len(countries)
    table = bytearray()
    body = bytearray()
    for country in countries:
        fields = [country.name, search_key(country.name)]
        fields.extend(format_bands(country, i) for i in range(len(CLASSES)))
        fields.extend(format_details(country, i, credit) for i in range(len(CLASSES)))
        offsets = []
        for field in fields:
            encoded = field.translate(DISPLAY_PUNCTUATION).encode("utf-8")
            if b"\0" in encoded or len(encoded) >= MAX_TEXT:
                raise ValueError(f"Field too large or invalid: {country.name}.")
            offsets.append(offset + len(body))
            body.extend(encoded + b"\0")
        table.extend(INDEX.pack(*offsets))
    payload = struct.pack("<12s", edition.encode("ascii")) + table + body
    size = 20 + len(payload)
    if size > MAX_SIZE:
        raise ValueError("The database exceeds the device's size limit.")
    return struct.pack("<8sIII", MAGIC, size, len(countries), crc32(payload)) + payload


def atomic_write(path: Path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with NamedTemporaryFile(dir=path.parent, delete=False) as output:
        temporary = Path(output.name)
        try:
            output.write(data)
            output.close()
            temporary.replace(path)
        finally:
            output.close()
            temporary.unlink(missing_ok=True)


def is_sd_data_folder(folder: Path) -> bool:
    return tuple(part.casefold() for part in folder.parts[-2:]) == tuple(
        SD_DATA_FOLDER.parts
    )


def destination_folder(folder: Path) -> Path:
    folder = folder.expanduser().resolve()
    return folder if is_sd_data_folder(folder) else folder / SD_DATA_FOLDER


@dataclass(frozen=True)
class ImportResult:
    edition: str
    entries: int
    size: int
    warnings: tuple[str, ...]
    database: Path
    report: Path
    written: bool


def import_pdf(
    pdf: Path,
    output: Path,
    strict: bool = False,
    progress: Callable[[int, int], None] | None = None,
) -> ImportResult:
    if pdf.resolve() == output.resolve() or output.suffix.lower() != ".dat":
        raise ValueError("The output must be a separate .dat file.")
    report_path = output.with_suffix(".review.txt")
    if pdf.resolve() == report_path.resolve():
        raise ValueError("The input must be separate from the review report.")

    edition, credit, countries = read_document(page_words(pdf, progress))
    data = package(edition, credit, countries)
    warnings = tuple(
        dict.fromkeys(warning for country in countries for warning in country.warnings)
    )
    report = [
        f"Edition: {edition}",
        f"Country and region entries: {len(countries)}",
        f"Database: {len(data)} bytes",
        f"Lines to review: {len(warnings)}",
        "",
        *warnings,
    ]
    atomic_write(report_path, ("\n".join(report) + "\n").encode("utf-8"))
    written = not (strict and warnings)
    if written:
        atomic_write(output, data)
    return ImportResult(
        edition, len(countries), len(data), warnings, output, report_path, written
    )


def main(argv: list[str] | None = None) -> None:
    argv = sys.argv[1:] if argv is None else argv
    if not argv:
        from import_cept_gui import run

        run(import_pdf)
        return

    parser = argparse.ArgumentParser(
        description=__doc__,
        epilog="Run without arguments to open the graphical importer.",
    )
    parser.add_argument("pdf", type=Path, help="DARC Countries with CEPT Licence PDF")
    targets = parser.add_mutually_exclusive_group()
    targets.add_argument(
        "output", nargs="?", type=Path, help="explicit output .dat file"
    )
    targets.add_argument("--sd-root", type=Path, help="microSD drive or package root")
    parser.add_argument(
        "--strict",
        action="store_true",
        help="keep the last database if warnings require review",
    )
    args = parser.parse_args(argv)
    output = (
        args.output or destination_folder(args.sd_root or PACKAGE_ROOT) / DATABASE_NAME
    )
    if args.pdf.resolve() == output.resolve() or output.suffix.lower() != ".dat":
        parser.error("The output must be a separate .dat file.")
    try:
        result = import_pdf(args.pdf, output, args.strict)
        if not result.written:
            parser.exit(
                2,
                f"Review {len(result.warnings)} import warnings in {result.report}. Database has not been replaced.\n",
            )
        print(
            f"{result.edition}: {result.entries} entries, {result.size} bytes -> {result.database}"
        )
        print(f"{len(result.warnings)} lines to review -> {result.report}")
    except (OSError, ValueError) as error:
        parser.exit(1, f"Import failed: {error}\n")


if __name__ == "__main__":
    main()
