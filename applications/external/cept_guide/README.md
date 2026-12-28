# CEPT Guide for Flipper Zero

CEPT Guide is an offline reference for amateur radio operators. Browse country and ITU-region entries by licence class, see frequency ranges and operating conditions, and look up guest-operation notes and call sign prefixes. The app reads a local microSD database and uses the Flipper's buttons.

## Set up the database

Download the *Countries with CEPT Licence* PDF by Hans Schwarz, DK5JI, from the [DARC country-list page](https://www.darc.de/der-club/referate/ausland/funken-im-ausland/cept-laenderliste/). The PDF is published under [CC BY-NC-ND 4.0](https://creativecommons.org/licenses/by-nc-nd/4.0/). The database is generated locally from your copy of the PDF.

On Windows, run [Start-CEPT-Importer.cmd](Start-CEPT-Importer.cmd), select the PDF and select the microSD root or a staging folder. It uses Python 3.10 or later with Tcl/Tk.

For the command line, install the importer dependency and pass a PDF and output folder.

```sh
python -m pip install -r tools/requirements.txt
python tools/import_cept.py "Countries-with-CEPT-Licence.pdf" --sd-root "./sd"
```

Check the generated `cept.review.txt` for import warnings. Copy `sd/apps_data/cept_guide/cept.dat` to `SD:/apps_data/cept_guide/cept.dat`, for example with qFlipper. You can also use an existing `CEPTDB1` file from the Kode Dot CEPT Guide. In **Settings**, choose **Reload SD data** after replacing the database.

## On the Flipper

- Choose a country and licence class. Use the recent country, favorites or a search by English country name.
- In the band list, press **OK** to open a band and **Right** for guest-operation information.
- In a frequency range, use **Left/Right** for adjacent sections and **Up/Down** to change bands. Hold **Up/Down** to read longer text.
- Press **OK** to read notes marked with a star. Hold **OK** to select a prefix. The app remembers the selection per country and licence class. Set your home call sign in Settings to show the combined call sign.
- Look under **Country info → Guest operation** for the source edition, PDF pages and source credit.

## Build and try the demo

```sh
python -m pip install --upgrade ufbt
ufbt update --channel=release
ufbt
python tools/create_demo_data.py "demo-sd"
```

The official firmware build produces `dist/cept_guide.fap`. For a demo, copy the generated `demo-sd/apps_data/cept_guide/cept.dat` to a test card and open **Demo Territory**. The demo uses fictional values and is for checking the interface.

## License and credits

The app and importer are offered under [GNU GPL version 3 or later](LICENSE). The launcher icon is original. The display font is the public-domain Misc Fixed 5×8 font from U8g2. The DARC publication has its own license, linked in the database setup above.
