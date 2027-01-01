# Italy Codes

Italian codes on your Flipper Zero, completely offline: calculate a
codice fiscale and verify codice fiscale, partita IVA and IBAN
without sending personal data anywhere.

## Features

- **Calculate tax code** — surname, name, birth date, sex and the
  4-character Belfiore code of the birth comune (for example Roma
  `H501`, Milano `F205`; you can find it on any tax code card or ID).
  The standard algorithm is applied, including the 1st/3rd/4th
  consonant rule for names and +40 on the day for women.
- **Verify tax code** — format and check character of a 16-character
  codice fiscale.
- **Verify VAT (P.IVA)** — official checksum of the 11 digits.
- **Verify IBAN** — mod-97 check, up to 34 characters; Italian IBANs
  must be 27 characters.

Note: if two people would get the same code (omocodia), the tax
office changes some digits into letters, so the official code may
differ from the calculated one. This app computes the standard code
only.

## Controls

Text is entered with a character wheel:

- **Up/Down** — change the current character
- **OK / Right** — confirm the character and move on
- **Hold OK** — finish a variable-length field (surname, name, IBAN)
- **Left** — delete the last character
- **Back** — leave the field / go back

Fixed-length fields (date, comune code, tax code, VAT) finish
automatically when complete.

## Build

Install [uFBT](https://pypi.org/project/ufbt/) and run:

```sh
pip install ufbt
ufbt
```

The compiled `italy_codes.fap` appears in `dist/`. Copy it to
`apps/Tools/` on the Flipper SD card, or deploy directly with
`ufbt launch` while the Flipper is connected via USB.

## Apps Catalog

This repository is prepared for a future proposal to the official
Flipper Apps Catalog (`manifest.yml` included). Screenshots for the
catalog listing will be taken from the real device with qFlipper
before any submission.

## License

Copyright (C) 2026 Savedal

GPL-3.0 — see [LICENSE](LICENSE).
