#!/usr/bin/env python3
"""Validate the phrasebook tables and report missing translations."""

from __future__ import annotations

import argparse
import sys

import update_phrasebook_fonts as phrasebook


def collect_missing_translations(
    languages: list[tuple[int, dict[str, str]]],
    phrases: list[tuple[int, dict[str, str]]],
    translations: list[tuple[int, dict[str, str]]],
) -> list[tuple[dict[str, str], dict[str, list[dict[str, str]]]]]:
    translated_pairs = {
        (row["language_code"], row["phrase_id"]) for _, row in translations
    }
    report: list[tuple[dict[str, str], dict[str, list[dict[str, str]]]]] = []

    for _, language in sorted(
        languages, key=lambda item: item[1]["language_name"].casefold()
    ):
        missing_by_category: dict[str, list[dict[str, str]]] = {}

        for _, phrase in phrases:
            pair = (language["language_code"], phrase["phrase_id"])
            if pair not in translated_pairs:
                missing_by_category.setdefault(phrase["category_name"], []).append(
                    phrase
                )

        if missing_by_category:
            report.append((language, missing_by_category))

    return report


def print_report(
    languages: list[tuple[int, dict[str, str]]],
    phrases: list[tuple[int, dict[str, str]]],
    report: list[tuple[dict[str, str], dict[str, list[dict[str, str]]]]],
) -> int:
    total_expected = len(languages) * len(phrases)
    total_missing = sum(
        len(category_phrases)
        for _, categories in report
        for category_phrases in categories.values()
    )

    if total_missing == 0:
        print(
            f"All translations are present: {len(languages)} languages x "
            f"{len(phrases)} phrases = {total_expected} entries."
        )
        return 0

    for language, categories in report:
        language_missing = sum(len(items) for items in categories.values())
        print(
            f"{language['language_name']} ({language['language_code']}): "
            f"{language_missing} missing"
        )

        for category_name in sorted(categories, key=str.casefold):
            print(f"  {category_name}:")
            for phrase in categories[category_name]:
                print(f"    - {phrase['phrase_id']}: {phrase['english']}")
        print()

    complete_languages = len(languages) - len(report)
    print(
        f"Missing {total_missing} of {total_expected} translations across "
        f"{len(report)} languages; {complete_languages} languages are complete."
    )
    return total_missing


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--strict",
        action="store_true",
        help="exit with status 1 when translations are missing",
    )
    args = parser.parse_args()

    try:
        phrasebook.validate_phrase_data()
        languages = phrasebook.read_table(
            phrasebook.LANGUAGES_PATH, ["language_code", "language_name"]
        )
        categories = phrasebook.read_table(
            phrasebook.CATEGORIES_PATH, ["category_id", "category_name", "sort_group"]
        )
        category_names = {
            row["category_id"]: row["category_name"] for _, row in categories
        }
        phrases = phrasebook.read_table(
            phrasebook.PHRASES_PATH,
            ["phrase_id", "category_id", "english"],
        )
        for _, phrase in phrases:
            phrase["category_name"] = category_names[phrase["category_id"]]
        translations = phrasebook.read_table(
            phrasebook.TRANSLATIONS_PATH,
            ["language_code", "phrase_id", "translation", "pronunciation"],
        )
    except (OSError, ValueError) as error:
        print(f"Data error: {error}", file=sys.stderr)
        return 2

    report = collect_missing_translations(languages, phrases, translations)
    total_missing = print_report(languages, phrases, report)
    return 1 if args.strict and total_missing else 0


if __name__ == "__main__":
    raise SystemExit(main())
