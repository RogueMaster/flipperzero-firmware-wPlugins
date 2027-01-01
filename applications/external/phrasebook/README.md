# Phrasebook 1.0 for Flipper Zero

Phrasebook is an offline travel phrasebook. Choose a language, category, and English phrase to see its translation and an English-friendly pronunciation guide. The app includes in Czech, French, German, Italian, Polish, Portuguese (Brazil), and Spanish (Latin America).

## Install and use

Copy the release file `phrasebook.fap` to `apps/Tools/` on the Flipper's microSD card. Open **Apps → Tools → Phrasebook**.

| Button | Action |
| --- | --- |
| Up / Down | Move through a menu or scroll a long translation |
| OK | Select a language, category, or phrase |
| Left / Right | Read the previous or next available phrase in the same category |
| Back | Return one menu level, or exit from the language list |

Basics and Emergency automatically appear at the top of the category list. Other categories follow in alphabetical order, with geek culture last. The phrase menu shows the category and language code, such as `Basics - ES`. Pronunciations are intended as approximations for English speakers.

## Build from source

Install [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) and select the SDK corresponding to your device firmware. From the folder containing `application.fam`, run:

```sh
python tools/check_translations.py --strict
ufbt
```

The packaged app is written to `dist/phrasebook.fap`. With the Flipper connected over USB, `ufbt launch` installs and opens the app.

## Edit the phrasebook

Use literal tabs between fields and save text as NFC-normalized UTF-8. Keep IDs stable when editing display text.

| File | Contents |
| --- | --- |
| [languages.tsv](assets/languages.tsv) | Language codes and menu names |
| [categories.tsv](assets/categories.tsv) | Category IDs, names, and menu sort groups |
| [phrases.tsv](assets/phrases.tsv) | English phrases and their categories, in within-category display order |
| [translations.tsv](assets/translations.tsv) | One translation and pronunciation per language and phrase ID |

The app keeps the English index in memory and loads translations for one language at a time. To leave a phrase out of a language, omit its translation row. The release check above flags these gaps. See the [data tools guide](tools/README.md) for the detailed report and validation commands.

## License

Phrasebook's original code and phrasebook data are licensed under the GNU General Public License, version 3 only (`GPL-3.0-only`). See [LICENSE](LICENSE) for the full terms. The embedded bitmap font carries its own [third-party notice](THIRD_PARTY_NOTICES.md).
