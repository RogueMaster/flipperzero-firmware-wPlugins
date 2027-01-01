# Phrasebook data and font tools

Run the table validator after editing any of the UTF-8 TSV files:

```text
python tools/update_phrasebook_fonts.py --validate-only
```

To validate the tables and list every missing translation by language and
category, run:

```text
python tools/check_translations.py
```

Missing translations are reported but do not cause an error. For a release or
automated completeness check, add `--strict` to return a failing status when
anything is missing. Invalid table data always returns an error.

## Missing translations

A language does not need a translation row for every English phrase. To hide a
phrase for one language, omit that `(language_code, phrase_id)` row from
`assets/translations.tsv`. Do not use `null` or an empty translation. The phrase
will be absent from that language's phrase list, left/right paging will skip it,
and a category with no available phrases will also be hidden. The validator
reports the number of omitted translations but treats them as valid.

## Runtime memory

The app loads language names, categories, and English phrase definitions at
startup. Native translations and pronunciations are loaded from
`translations.tsv` only after a language is selected. Selecting another
language releases the previous language first, so translation memory depends
on the number of phrases in one language rather than the total language count.
