# LENIX NFC Data Writer

Lies, vergleiche und sichere die Nutzdaten eigener oder ausdrücklich autorisierter NXP ICODE SLIX-L-Tags. Prüfe jede Abweichung, bevor du geänderte Blöcke schreibst. Die acht Blöcke enthalten zusammen 32 Byte.

**Version 1.0.0** · Flipper Zero · NFC · Firmware 1.5.1 · f7 · API 88.2

[Anleitung Deutsch](docs/ANLEITUNG-DE.md) · [English guide](docs/GUIDE-EN.md) · [Changelog](docs/changelog.md)

## Bedienung

1. Einen unterstützten Tag einzeln auflegen. **Scan Tag** liest die acht Blöcke. **Save Backup** schreibt eine geprüfte 32-Byte-Sicherung auf die microSD-Karte. **Load Backup** lädt diese Daten für den Vergleich.
2. **Load NFC File** öffnet eine kompatible Flipper-NFC-Datei. **Compare Data** zeigt die Unterschiede gegenüber dem gespeicherten Scan.
3. **Write Data** erfordert einen kompatiblen Tag mit bekannter Schutzlage und acht frei beschreibbaren Blöcken. Die App prüft die SD-Sicherung. Kontrolliere die Ziel-UID und die Blockliste. Bestätige jeden Vorgang ausdrücklich mit **Write**. Die App schreibt nur Änderungen und liest nach jedem Block alle acht Blöcke zurück.
4. **Verify Data** liest neu. Bei einem Abbruch können bereits geänderte Blöcke erhalten bleiben. Bei einem unklaren Ergebnis den Vorgang stoppen und die Daten frisch prüfen. UID, Passwörter, Sperren und Konfiguration bleiben unverändert.

Neue Sicherungen landen in /ext/apps_data/lenix_nfc_writer/. Load Backup startet dort, andernfalls im vorhandenen alten Ordner /ext/nfc/lenix/ oder im Stamm der SD-Karte. Mit Zurück bis /ext und dann über nfc zum alten Ordner wechseln. Vorhandene Dateien bleiben am ursprünglichen Ort. Load NFC File öffnet weiterhin /ext/nfc/.

## Build und Installation

Im App-Stamm liegen application.fam, src und assets. Das Projekt verwendet das offizielle [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) mit dem Flipper-SDK. Für die geprüfte Fassung SDK 1.5.1 und Ziel f7 verwenden. Aus dem Projektstamm mit vorbereitetem SDK bauen.

```sh
ufbt
```

Der Windows-Build mit der vorhandenen uFBT-Umgebung ist auch über scripts/build.ps1 möglich. Die FAP aus dist/ mit qFlipper nach /ext/apps/NFC/ kopieren und Apps → NFC öffnen. Bilder sind in der FAP enthalten. Zum Schreiben und Sichern ist eine beschreibbare microSD erforderlich. Vor der Weitergabe einer FAP den vollständigen zugehörigen Quellstand einschließlich der Bilddateien und benötigten Buildskripte bereitstellen.

Für wiederholte Builds unter Windows in einer eigenen PowerShell-Sitzung vor dem Build die Umgebungsvariable PYTHONHASHSEED auf 0 setzen. Einen konstanten absoluten Pfad und ein frisches Arbeitsverzeichnis verwenden. Abweichende Pfade oder Werkzeuge können den Dateihash ändern.

## Bilder

[Hauptmenü](screenshots/ss0.png) · [Datenvergleich](screenshots/ss1.png) · [Prüfung und Info](screenshots/ss2.png) · [Startbild](screenshots/ss3.png)

## Lizenz

Copyright © 2026 LENIX Network Solutions e.U., soweit die entsprechenden Rechte bestehen.

SPDX-License-Identifier: GPL-3.0-only

Die App steht unter der GNU General Public License, ausschließlich Version 3. Sie ist kostenlos, werbefrei und ohne kostenpflichtige Funktionen. Der Hersteller erhebt keine Lizenzgebühren. Kommerzielle Nutzung, Bearbeitung und Weitergabe einschließlich entgeltlicher Weitergabe sind nach der GPLv3 erlaubt. Die App wird im gesetzlich zulässigen Umfang ohne Gewährleistung bereitgestellt.

Die Freigabe umfasst die eingebetteten Grafiken einschließlich des Startbildes. Markenrechte an LENIX bleiben gesondert geschützt. Die Programmlizenz verleiht keine Berechtigung, eine offizielle Herkunft oder Unterstützung vorzutäuschen. Die GPL-Rechte am Programm und den enthaltenen Grafikdateien bleiben uneingeschränkt.

[GNU GPLv3](LICENSE) · [Drittanbieter und Herkunft](THIRD_PARTY_NOTICES.md)
