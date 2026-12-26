# Flashcards: Karteikarten auf dem Flipper Zero

Eigenständige Lern-App für den Flipper, dazu ein Konverter für Anki-Stapel. Kein Anki-Produkt.

## 1. App auf den Flipper bringen (einmalig)

Flashcards im App-Katalog der Flipper-App installieren. Oder `flashcards.fap` selbst auf die SD-Karte kopieren, in den Ordner `apps/Tools`:

- **Am PC:** Flipper per USB anschließen, qFlipper öffnen, im Dateimanager hochladen.
- **Ohne qFlipper:** SD-Karte in den PC stecken und die Datei dorthin kopieren.

Auf dem Flipper: **Apps → Tools → Flashcards**. Beim ersten Start wählst du die Sprache. Ist noch kein Stapel da, legt Flashcards den kleinen Stapel „Erste Schritte“ an, der die Bedienung erklärt.

Gebaut für die offizielle Firmware 1.5.1 (API 88.2). Meldet der Flipper eine falsche API-Version, Firmware aktualisieren oder die App neu bauen (siehe unten).

## 2. Karten vom Handy importieren

1. **AnkiDroid:** lange auf den Stapel tippen → Exportieren. Lernplan-Informationen mit exportieren, Medien nicht nötig. Du bekommst eine `.apkg`-Datei.
2. **Konverter** öffnen: https://abehs.github.io/flashcards/ oder in Flashcards **+ Stapel aus Anki holen** wählen und den Code scannen. Dann `.apkg` auswählen und den Stapel speichern. Du bekommst eine `.txt`-Datei. Das läuft komplett im Browser, nach dem ersten Besuch auch offline.
3. **Flipper-App:** Dateimanager öffnen (unter „Options“) und die `.txt` nach `SD-Karte/apps_data/flashcards` hochladen.
4. Flashcards starten. Läuft es schon, **+ Stapel aus Anki holen** öffnen und schließen, dann wird die Liste neu eingelesen.

Liegt die Datei woanders auf der SD-Karte, wähle in Flashcards **+ Datei importieren**.

Auch ohne Konverter gehen Textdateien (`.txt`, `.tsv`, `.csv`): pro Zeile Frage, Tabulator, Antwort. Ebenso der Text-Export von Anki am PC.

## 3. Lernen

| Taste | Frage | Antwort |
|---|---|---|
| OK | Antwort zeigen | Bewertung bestätigen („Gut“ ist vorgewählt) |
| Links / Rechts | Links: letzte Antwort rückgängig | Falsch, Schwer, Gut, Leicht wählen |
| Links / Rechts lang | | direkt zu Falsch / Leicht |
| Hoch / Runter | scrollen | scrollen |
| Zurück | Übersicht | Übersicht |

- Neben der Bewertung steht, wann die Karte wiederkommt. Ein neuer Lerntag beginnt um 4 Uhr, die Uhrzeit des Flippers muss also stimmen.
- Der Lernstand wird nach jeder Antwort gespeichert.
- Einstellungen: neue Karten am Tag, Abfragerichtung, Schrift, Licht, Sprache.
- In der Stapel-Übersicht führt Rechts zu „Statistik“, „Fortschritt zurücksetzen“ und „Stapel löschen“.

## Grenzen

- **Kein Abgleich mit AnkiWeb.** Der Lernstand kommt aus Anki mit herüber, aber nicht zurück. Lerne einen Stapel also am besten nur auf einem der beiden Geräte.
- Importierst du einen Stapel erneut, bleibt der Lernstand auf dem Flipper. Hast du eine Karte seitdem in Anki wiederholt, gilt der neuere Stand.
- Der Wiederholungsplan ist ein eigener, einfacher Algorithmus mit wachsenden Abständen. Die Abstände weichen von denen in Anki ab.
- Bilder und Töne werden nicht angezeigt. Karten, deren Frage nur daraus besteht, lässt der Konverter weg.
- Der Konverter teilt Stapel mit mehr als 2000 Karten auf mehrere Dateien auf.
- Heißt ein Stapel nur „VL 1“ oder „Kapitel 2“, stellt der Konverter ein Kürzel des Oberstapels voran, zum Beispiel „TGI VL 1“.
- Schriften mit verbundenen oder kombinierten Zeichen (Arabisch, Hindi, Thai) werden nicht richtig dargestellt. Japanisch, Chinesisch, Koreanisch, Kyrillisch und Griechisch gehen über den Konverter.

## Neu bauen

    pip install ufbt segno pillow
    python3 bauen.py          # Webseite in docs/, QR-Code, Links
    cd flashcards
    ufbt                      # baut dist/flashcards.fap
    ufbt launch               # baut, installiert per USB und startet

Name, GitHub-Name und Spendenlink stehen in `projekt.json`, `bauen.py` trägt sie überall ein. Nach Änderungen an `konverter/` oder `projekt.json` also `bauen.py` ausführen.

`ufbt` lädt beim ersten Mal SDK und Compiler herunter. Entpackt brauchen sie etwa 1,3 GB.

Tests, aus dem Projektordner heraus:

    tests/run.sh                                    # Lernlogik und Texte, baut den Simulator
    python3 tests/test_robust.py                    # Neustart, Import, erster Start, kaputte Dateien
    python3 tests/make_apkg.py .tools/apkg          # Test-Pakete erzeugen
    node tests/test_konverter.js .tools/apkg .tools/ausgabe
    node tests/test_dateien.js .tools/apkg          # kaputte und falsch benannte Dateien

Dabei entsteht ein Ordner `.tools` mit Zwischenergebnissen, den du jederzeit löschen kannst.
