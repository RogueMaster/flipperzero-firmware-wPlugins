# Flipper Survey recording format, version 1

The SGS1 layout is fixed. The reader and recorder agreed on the counts in a complete device recording and recovered one row from a controlled interruption. All integers use little-endian byte order. Fields follow each other without padding. The file extension is `.sgs`.

The 32-byte header starts with the four ASCII bytes SGS1. Six unsigned 32-bit fields give local wall time in seconds from 1970 without a zone, tick rate (1000 Hz), origin (300000000 Hz), step (650000 Hz), extra center (348000000 Hz) and nominal bandwidth (650000 Hz). Four bytes give settling time in ms (3), automatic gain (0), signed threshold in dBm (-85) and grid ID (1). Version 1 uses AM650.

Grid 1 takes frequency centers from the global arithmetic sequence `300000000 + 650000 × n` Hz, where `n` is a nonnegative integer, within the three closed windows of 300–348 MHz, 387–464 MHz, and 779–928 MHz. Insert the extra 348 MHz center and store the centers in ascending order. The resulting sequence has 424 centers.

| Window | Sequence indices `n` | Centers in MHz | Count |
| --- | --- | --- | --- |
| 300–348 MHz | 0–73 | 300.00–347.45, plus 348.00 | 75 |
| 387–464 MHz | 134–252 | 387.10–463.80 | 119 |
| 779–928 MHz | 737–966 | 779.05–927.90 | 230 |

Each 444-byte row starts with ROW1. Three unsigned 32-bit fields give the zero-based row index and start and end ticks in ms. Four bytes give USB connected at start (0 or 1), battery percent, USB transition observed (0 or 1) and a mask of failure reasons for the row (1 for tune, 2 for receive, 4 for invalid reading). Then come 424 signed bytes in dBm. Use -128 for a failed visit. The mask is zero exactly when all visits succeed.

USB means at least 4 V on the USB power line. The app samples it at most once per 100 ms during acquisition. Short transitions can go undetected. This measurement cannot establish a data connection.

The 16-byte final marker starts with END1. Three unsigned 32-bit fields give the row count, stop reason and CRC-32 as in zlib over the header, rows and first 12 marker bytes. No bytes follow it. Keep complete rows for inspection if the marker is missing or damaged. A valid marker establishes file integrity only. It cannot prove that the last sync or close succeeded.

| Code | Stop reason |
| --- | --- |
| 1 | The user held OK. |
| 2 | The battery reached 10% or less. |
| 3 | The next row exceeds the space reserve or the 512 MiB file limit. |
| 4 | The recorder detected a radio fault. |
| 5 | The worker stalled. The cause is unknown. |

A complete file with N sweeps contains 32 + 444 × N + 16 bytes. The reader also checks the row indices, timestamps, final count, stop reason and checksum. A file with only the header and one complete row contains 476 bytes. Without the marker it remains incomplete, even if every reading is valid.
