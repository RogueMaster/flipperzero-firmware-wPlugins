# EverBlu Water Meter Reader für Flipper Zero

Liest den **eigenen** Itron EverBlu Cyble Enhanced (RADIAN, 433,82 MHz) mit dem internen CC1101:
Zählerstand, Batterie-Restlaufzeit, Funkzeit und 12-Monats-Verlauf. Kein Zusatz-Hardware nötig.

> Nur für den eigenen Zähler gedacht. Jede Abfrage kostet den Zähler etwas Batterie.

## Installation

`everblu_reader.fap` per qFlipper nach `SD/apps/Sub-GHz/` kopieren, oder selbst bauen (uFBT,
offizielle Firmware oder Momentum):

    pip install ufbt
    ufbt            # baut dist/everblu_reader.fap
    ufbt launch     # baut, lädt und startet auf dem angeschlossenen Flipper

## Sprache

Standardmäßig Englisch. Über den Menüpunkt `Language: English` / `Sprache: Deutsch` umschaltbar,
die Wahl wird auf der SD-Karte gespeichert.

## Zähler anlegen

Label `15-0202517-123`: Jahr `15`, Seriennummer `202517` (führende Null fällt weg), der Rest wird nicht gebraucht.

In der App über `Zaehler: anlegen` oder als Datei `SD/apps_data/everblu_reader/meters/Wasser.txt`
(der Dateiname ist der Name des Zählers, höchstens 16 Zeichen):

    Filetype: EverBlu Meter
    Version: 1
    Year: 15
    Serial: 202517
    Frequency: 433820000

Ablesungen landen als CSV in `SD/apps_data/everblu_reader/history/`.

## Beim Auslesen

- Viele Zähler antworten nur Mo-Fr, ca. 8-16 Uhr.
- 1 bis 5 m Abstand. Direkt am Zähler kann der Empfänger übersteuern.
- Keine Antwort trotz richtiger Daten: Frequenzscan starten (bis zu 11 Abfragen, ca. 40 s).
- Jede Abfrage kostet den Zähler etwas Batterie.

## Test ohne Hardware

Simulierter CC1101 mit echten Mitschnitten:

    gcc -Itest/stubs radian.c radio.c test/test_main.c -o t && ./t test/raw_frames.lst

## Herkunft

Protokoll, Registerwerte und Mitschnitte aus
https://github.com/genestealer/everblu-meters-esp8266-improved (MIT, siehe LICENSE).
Das Projekt weist darauf hin, dass die RADIAN-Implementierung nicht kommerziell genutzt werden soll.
