# LENIX NFC Data Writer 1.0.0
LENIX Network Solutions e.U. · Interne Finalfassung · Flipper Zero mit offizieller Firmware 1.5.1

## Vor dem ersten Scan

Unterstützt wird ein einzelner NXP ICODE SLIX-L mit acht Vierbyteblöcken. Eine beschreibbare microSD ist zum Sichern und Schreiben erforderlich. Die eingebetteten Grafiken benötigen keine separaten Dateien. Die SD-Sicherung enthält die Nutzdaten im Klartext. Nur privat aufbewahren. Vor Tagwechsel neu scannen.

**Abbruch und Fehler.** Back bricht die Suche ab. Bei gesperrtem Block, unbekannter Schutzlage, abweichender Ziel-UID oder unlesbarer SD stoppen. Vor einer Bestätigung mit Cancel zurückkehren. Bei laufendem Schreiben den Tag ruhig halten und das Ergebnis abwarten.

## Installation und Start

Die Firmwareversion unter Settings prüfen. Bei Inkompatibilität abbrechen. Die Prüfsumme der entpackten FAP in PowerShell mit dem ersten Wert aus der gleichnamigen .sha256-Datei vergleichen.

```powershell
Get-FileHash .\lenix_nfc_writer_1.0.0.fap -Algorithm SHA256
```

Per qFlipper nur die FAP nach /ext/apps/NFC/ kopieren. Apps → NFC öffnen und die App starten. Das Startbild verschwindet nach 1,5 Sekunden oder sofort nach Tastendruck. About zeigt 1.0.0. Back führt ins Menü zurück.

## Lesen, sichern und vergleichen

1. Einen eigenen NXP ICODE SLIX-L (8 × 4 Byte) einzeln auflegen. Scan Tag liest UID und 32 Nutzbytes. Next blättert. L bedeutet gesperrt, - ein freies Sperrbit und ? einen unbekannten Zustand. Bei Lesefehler den Tag ruhig neu positionieren und erneut scannen.
2. Save Backup speichert die Nutzbytes und liest sie zur Kontrolle zurück. Bei SD-Fehler die Datei verwerfen. Load Backup akzeptiert genau 32 Byte (.bin) ohne UID oder Schutzangaben. Neue Sicherungen landen in /ext/apps_data/lenix_nfc_writer/. Load Backup startet dort, andernfalls im vorhandenen alten Ordner /ext/nfc/lenix/ oder im Stamm der SD-Karte. Mit Zurück bis /ext und dann über nfc zum alten Ordner wechseln. Vorhandene Dateien bleiben am ursprünglichen Ort. Load NFC File öffnet weiterhin /ext/nfc/.
3. Load NFC File öffnet eigene .nfc-Dateien unter /ext/nfc/ (Flipper NFC v4, SLIX, acht Vierbyteblöcke, max. 8192 Byte). Compare Data vergleicht den letzten Scan mit der geladenen Datei. Verify Data liest neu. Bei Auswahl File oder SD für die Datei und Last tag für den vorherigen Scan wählen.
4. Same 8 / Diff 0 bedeutet gleiche Nutzdaten. UID und Sperrstatus getrennt prüfen. Next zeigt die Details. Nach Abbruch oder Lesefehler erneut scannen.

## Write Data

1. Nur einen eigenen oder ausdrücklich autorisierten ICODE SLIX-L mit bekannter Schutzlage verwenden. Alle acht Blöcke müssen frei sein. Für Tests synthetische Daten verwenden. Bei unbekanntem Schutz abbrechen.
2. Load NFC File lädt die gewünschten 32 Nutzbytes. Eine .bin-Sicherung dient nur zum Vergleich. Scan Tag liest das Ziel. Mit Compare Data vorab die abweichenden Blöcke prüfen. Die UID der Datei darf von der Ziel-UID abweichen.
3. Write Data liest das Ziel erneut und prüft bei Änderungen automatisch eine neue SD-Sicherung. Bei „No write needed“ sind alle Daten gleich. Im Dialog Sicherungsname, Ziel-UID und Blocknummern prüfen. Striche markieren übersprungene Blöcke. Bei Zweifel Cancel wählen.
4. Nur für diesen Vorgang mit Write bestätigen und den Tag ruhig halten. Die App schreibt ausschließlich abweichende Nutzdatenblöcke und prüft nach jedem Block alle 32 Bytes, UID, Sperrstatus und Konfigurationsfelder. UID, Passwörter, Sperren und Konfiguration bleiben unangetastet.
5. Nach „Write verified“ mit Verify Data gegen File frisch lesen. Same 8 / Diff 0 erwarten und Ziel-UID sowie Konfiguration kontrollieren. Bei unklarem Ausgang sofort stoppen. Bereits geänderte Blöcke können erhalten bleiben. Nur Verify Data verwenden, niemals automatisch wiederholen.

Die App kopiert die vorhandenen Nutzbytes. Für eine URL muss die Eingabedatei bereits eine passende NDEF-Nachricht enthalten. Die App bewertet weder die URL noch die Akzeptanz durch Drittsysteme.

## Lizenz und Marke

Copyright © 2026 LENIX Network Solutions e.U., soweit die entsprechenden Rechte bestehen. Die App steht einschließlich der eingebetteten Grafiken unter GPL-3.0-only. Der Hersteller liefert sie kostenlos, werbefrei und ohne kostenpflichtige Freischaltungen. Auch die kommerzielle Nutzung und Weitergabe ist gemäß GPLv3 erlaubt. Markenrechte bleiben gesondert geregelt. LICENSE · THIRD_PARTY_NOTICES.md
