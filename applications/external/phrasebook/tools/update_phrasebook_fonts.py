#!/usr/bin/env python3
"""Validate phrasebook tables and refresh the checked-in U8g2 font assets."""

from __future__ import annotations

import argparse
import pathlib
import re
import unicodedata
import urllib.request


ROOT = pathlib.Path(__file__).resolve().parents[1]
LANGUAGES_PATH = ROOT / "assets" / "languages.tsv"
CATEGORIES_PATH = ROOT / "assets" / "categories.tsv"
PHRASES_PATH = ROOT / "assets" / "phrases.tsv"
TRANSLATIONS_PATH = ROOT / "assets" / "translations.tsv"
FONT_OUTPUT_PATH = ROOT / "src" / "phrasebook_font.c"

# Pin the generated sources so font updates remain reproducible.
U8G2_REVISION = "9a93ba2e383afb02313c4805b321316aa9b0d2da"
U8G2_RAW_ROOT = (
    "https://raw.githubusercontent.com/olikraus/u8g2/"
    f"{U8G2_REVISION}/tools/font/build/single_font_files"
)

FONT_SOURCES = (
    ("u8g2_font_helvB08_te.c", "u8g2_font_helvB08_te", "phrasebook_font_latin"),
)


def supported_codepoint(codepoint: int) -> bool:
    """Return whether one of the checked-in font bundles covers a code point."""

    return (
        0x20 <= codepoint <= 0x02BD  # ASCII, Latin, IPA, Latin Extended A/B
        or codepoint in {0x1E9E, 0x20AC, 0x2103, 0x2109}
        or 0xFB00 <= codepoint <= 0xFB07
    )


def read_table(
    path: pathlib.Path, expected_header: list[str]
) -> list[tuple[int, dict[str, str]]]:
    text = path.read_text(encoding="utf-8-sig")
    source_lines = text.splitlines()
    data_lines = [
        (line_number, line)
        for line_number, line in enumerate(source_lines, start=1)
        if line and not line.startswith("#")
    ]

    if not data_lines:
        raise ValueError(f"{path} contains no data")

    # The device splits on literal tabs. Quotation marks are ordinary text.
    header = data_lines[0][1].split("\t")
    if header != expected_header:
        raise ValueError(f"{path.name} has an unexpected header")

    rows: list[tuple[int, dict[str, str]]] = []
    for line_number, line in data_lines[1:]:
        fields = line.split("\t")
        if len(fields) != len(header):
            raise ValueError(
                f"{path.name} line {line_number}: expected {len(header)} fields, "
                f"got {len(fields)}"
            )
        rows.append((line_number, dict(zip(header, fields))))

    if not rows:
        raise ValueError(f"{path} contains no rows")

    return rows


def validate_text(
    path: pathlib.Path, line_number: int, field_name: str, value: str
) -> None:
    if unicodedata.normalize("NFC", value) != value:
        raise ValueError(
            f"{path.name} line {line_number}, {field_name}: text must be NFC-normalized"
        )

    for character in value:
        codepoint = ord(character)
        if unicodedata.combining(character):
            raise ValueError(
                f"{path.name} line {line_number}, {field_name}: combining mark "
                f"U+{codepoint:04X} is not supported; use precomposed Latin characters"
            )
        if not supported_codepoint(codepoint):
            raise ValueError(
                f"{path.name} line {line_number}, {field_name}: no bundled glyph for "
                f"U+{codepoint:04X} ({character!r})"
            )


def validate_phrase_data() -> int:
    """Validate table joins and text; missing translations remain permissible."""

    languages = read_table(LANGUAGES_PATH, ["language_code", "language_name"])
    categories = read_table(
        CATEGORIES_PATH, ["category_id", "category_name", "sort_group"]
    )
    phrases = read_table(PHRASES_PATH, ["phrase_id", "category_id", "english"])
    translations = read_table(
        TRANSLATIONS_PATH,
        ["language_code", "phrase_id", "translation", "pronunciation"],
    )

    for path, rows in (
        (LANGUAGES_PATH, languages),
        (CATEGORIES_PATH, categories),
        (PHRASES_PATH, phrases),
        (TRANSLATIONS_PATH, translations),
    ):
        for line_number, row in rows:
            for field_name, value in row.items():
                validate_text(path, line_number, field_name, value)

    language_codes: set[str] = set()
    for line_number, row in languages:
        if not row["language_code"] or not row["language_name"]:
            raise ValueError(
                f"languages.tsv line {line_number}: fields may not be empty"
            )
        if row["language_code"] in language_codes:
            raise ValueError(
                f"languages.tsv line {line_number}: duplicate language_code "
                f"{row['language_code']!r}"
            )
        language_codes.add(row["language_code"])

    phrase_ids: set[str] = set()
    category_ids: set[str] = set()
    for line_number, row in categories:
        if not all(row.values()):
            raise ValueError(
                f"categories.tsv line {line_number}: fields may not be empty"
            )
        if row["category_id"] in category_ids:
            raise ValueError(
                f"categories.tsv line {line_number}: duplicate category_id {row['category_id']!r}"
            )
        if row["sort_group"] not in {"first", "second", "normal", "last"}:
            raise ValueError(
                f"categories.tsv line {line_number}: unknown sort_group {row['sort_group']!r}"
            )
        category_ids.add(row["category_id"])

    for line_number, row in phrases:
        if not all(row.values()):
            raise ValueError(f"phrases.tsv line {line_number}: fields may not be empty")
        if row["phrase_id"] in phrase_ids:
            raise ValueError(
                f"phrases.tsv line {line_number}: duplicate phrase_id {row['phrase_id']!r}"
            )
        phrase_ids.add(row["phrase_id"])

        if row["category_id"] not in category_ids:
            raise ValueError(
                f"phrases.tsv line {line_number}: unknown category_id {row['category_id']!r}"
            )

    translated_pairs: set[tuple[str, str]] = set()
    for line_number, row in translations:
        if not row["language_code"] or not row["phrase_id"] or not row["translation"]:
            raise ValueError(
                f"translations.tsv line {line_number}: language, phrase, and translation "
                "may not be empty"
            )
        if row["language_code"] not in language_codes:
            raise ValueError(
                f"translations.tsv line {line_number}: unknown language_code "
                f"{row['language_code']!r}"
            )
        if row["phrase_id"] not in phrase_ids:
            raise ValueError(
                f"translations.tsv line {line_number}: unknown phrase_id {row['phrase_id']!r}"
            )

        pair = (row["language_code"], row["phrase_id"])
        if pair in translated_pairs:
            raise ValueError(
                f"translations.tsv line {line_number}: duplicate translation for {pair!r}"
            )
        translated_pairs.add(pair)

    expected_pairs = {
        (language_code, phrase_id)
        for language_code in language_codes
        for phrase_id in phrase_ids
    }
    return len(expected_pairs - translated_pairs)


def download_font_source(filename: str) -> str:
    request = urllib.request.Request(
        f"{U8G2_RAW_ROOT}/{filename}",
        headers={"User-Agent": "phrasebook-font-updater"},
    )
    with urllib.request.urlopen(request) as response:
        return response.read().decode("utf-8").replace("\r\n", "\n").strip()


def update_fonts() -> None:
    generated_sources = ['#include "phrasebook_font.h"\n']

    for filename, upstream_name, local_name in FONT_SOURCES:
        source = download_font_source(filename).replace(upstream_name, local_name)
        source, substitutions = re.subn(
            r' U8G2_FONT_SECTION\("[^"]+"\)', "", source, count=1
        )
        if substitutions != 1:
            raise ValueError(f"unexpected U8g2 source format in {filename}")
        generated_sources.append(source)

    FONT_OUTPUT_PATH.write_text("\n\n".join(generated_sources) + "\n", encoding="utf-8")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--validate-only",
        action="store_true",
        help="validate all phrasebook tables without downloading or rewriting fonts",
    )
    args = parser.parse_args()

    missing_translation_count = validate_phrase_data()
    if not args.validate_only:
        update_fonts()

    action = (
        "Validated phrasebook tables"
        if args.validate_only
        else "Validated tables and refreshed fonts"
    )
    print(f"{action}; {missing_translation_count} translations are missing")


if __name__ == "__main__":
    main()
