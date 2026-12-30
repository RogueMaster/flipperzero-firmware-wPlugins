# Rechte und Drittanbieter · LENIX NFC Data Writer

Copyright © 2026 LENIX Network Solutions e.U., soweit die entsprechenden Rechte bestehen.

SPDX-License-Identifier: GPL-3.0-only

Die eigenen Beiträge zu App, Quelltext, Manifest, Bedienungsanleitungen und Grafiken stehen unter der GNU General Public License in der Fassung 3.0. Es gilt ausschließlich diese Version. Der [vollständige GPLv3-Text](LICENSE) enthält die Bedingungen, Haftungs- und Gewährleistungshinweise. Die App ist kostenlos, werbefrei und enthält keine kostenpflichtigen Freischaltungen. LENIX erhebt keine Lizenzgebühren. Kommerzielle Verwendung und entgeltliche Weitergabe nach Maßgabe der GPLv3 sind zulässig.

## Komponenten und Umfang

Die App wird mit dem offiziellen Flipper-SDK 1.5.1 für f7 gebaut. Alle 91 Importe der internen Finalfassung passen zur API 88.2. Das Skript scripts/build.ps1 und die zugehörigen Pfadeinstellungen in scripts/common.ps1 sind eigene Buildhilfen unter GPL-3.0-only. Für die verwendeten externen Werkzeuge gelten die jeweiligen Herstellerlizenzen.

| Bestandteil | Herkunft und Lizenz | Befund für 1.0.0 |
|---|---|---|
| Quellcode, Manifest und Anleitungen | LENIX Network Solutions e.U. im Umfang der eigenen Rechte, GPL-3.0-only | 10 C-Dateien und 9 Header unter src sowie application.fam mit SPDX-Vermerken. Im Manifest sind keine zusätzlichen privaten Bibliotheken deklariert. Hinweise von Dritten sind zu erhalten. |
| Flipper Zero Firmware und SDK 1.5.1 | Flipper Devices und Beitragende, [GPLv3 im Firmwareprojekt](https://github.com/flipperdevices/flipperzero-firmware/blob/1.5.1/LICENSE) | SDK für f7, API 88.2. Die FAP nutzt die Firmware-Schnittstellen für NFC, Furi, GUI, Dialoge, Speicher, Werkzeugfunktionen und C-Aufrufe. Die [SDK-Dokumentation](https://github.com/flipperdevices/flipperzero-firmware/blob/1.5.1/documentation/AppsOnSDCard.md) beschreibt das Auflösen der Symbole. Die App steht unter GPL-3.0-only. Spezifische Hinweise in fremden Dateien bleiben maßgeblich. |
| Kompilierte Objekte | Eigene C-Dateien und vom SDK generierte Bilddaten | Die Linkerkarte des internen Builds weist elf beitragende Objektdateien aus. Unter den eingebundenen Objekten wurde kein Mitglied eines fremden Bibliotheksarchivs gefunden. Die Firmware wird vom Gerät bereitgestellt. |
| Toolchain | uFBT, SCons, GNU Arm GCC, Python und die Bildkonvertierung des SDK | Lokale Buildwerkzeuge. Die FAP enthält die konvertierten Bilddaten. Ein Lizenzwechsel der Werkzeuge durch die App findet nicht statt. Keine Werkzeugkopien oder SDK-Archive sind Teil der Anwendung. Die [GCC-Laufzeitausnahme](https://www.gnu.org/licenses/gcc-exception-3.1.html) betrifft nur entsprechend gekennzeichnete Bestandteile unter ihren Voraussetzungen. |
| Startbild | assets/lenix_nfc_splash_128x64.png, 128 × 64 Pixel | LENIX hat die notwendigen Rechte am gelieferten Startbild einschließlich Logo und Schriftbild sowie die Bearbeitung und Weitergabe unter GPL-3.0-only ausdrücklich bestätigt. Das Projekt verwendet das fertige Pixelbild. Eine separate Schriftdatei ist nicht enthalten. |
| App- und Menüicons | assets/app.png und acht PNGs unter assets/icons/ | Projektgrafiken unter GPL-3.0-only, 10 × 10 bzw. 14 × 14 Pixel. Die zehn Original-PNGs gehören zum zugehörigen Quelltext. Der Lizenzhinweis gilt für alle zehn Grafikdateien. |

## Bildschirmfotos im Produktentwurf

Die Produktvorbereitung enthält vier Originalaufnahmen aus qFlipper mit je 512 × 256 Pixeln. Sie zeigen das Menü und das bereitgestellte Startbild. Der Hersteller gibt die eigenen darin enthaltenen App-Texte und Grafiken unter GPL-3.0-only frei. Die native Menüanzeige stammt aus der Flipper-Firmware. Die Dateien werden als unveränderte PNGs aufbewahrt. Videomaterial ist ausgenommen.

## Indirekte Header im SDK

Die Abhängigkeitsprüfung mit GNU Arm GCC über elf Übersetzungseinheiten des lokalen Produktentwurfs ergab 110 unterschiedliche Header. Davon gehören neun zur App und einer zu den generierten Icons. 67 stammen aus dem SDK und 33 aus der Compiler- und C-Umgebung. Die folgenden Vermerke ordnen die auffälligen Fremdanteile zu. Die GPL-Kennzeichnung der App ersetzt die ursprünglichen Lizenztexte dieser Komponenten nicht.

| Herkunft | Lizenzbefund und Nachweis |
|---|---|
| Arm CMSIS-Core | Fünf Header von Arm Limited, einschließlich cmsis_gcc.h und core_cm4.h, mit Hinweisen auf Apache-2.0. Copyright (c) 2009–2021 Arm Limited. Der [Lizenztext](Apache-2.0.txt) gilt für die entsprechenden Drittanteile. GPLv3 und Apache-2.0 sind [laut FSF miteinander vereinbar](https://www.gnu.org/licenses/license-list.html#apache2). |
| STM32WB | Drei Geräteheader einschließlich stm32wb55xx.h und drei LL-Header für EXTI, GPIO und System. Copyright (c) 2019–2022 STMicroelectronics, je Datei abweichend. | Die drei Geräteheader stimmen mit [CMSIS-Device-WB](https://github.com/STMicroelectronics/cmsis-device-wb/blob/d1b860584dfe24d40d455ae624ed14600dfa93c9/LICENSE.md) unter Apache-2.0 überein. Für die drei LL-Header gilt der [BSD-3-Clause-Text des HAL-Treibers](https://github.com/STMicroelectronics/stm32wbxx-hal-driver/blob/cfd0dd258cb031c95b2b2d6d04c19f9f625fe3e8/LICENSE.md). Die sechs Git-Blob-IDs entsprechen den von der offiziellen Firmware referenzierten Revisionen. Copyright und Bedingungen von STMicroelectronics sind unten wiedergegeben. |
| M*LIB | Das verwendete Headerfragment m-core.h steht unter einem BSD-Zweiklauseltext. Der originale Vermerk folgt unten. Die Verwendung von Makros kann trotz fehlender Bibliotheksobjekte relevant sein. |
| GCC und C-Header | limits.h, stdnoreturn.h, stddef.h, stdbool.h und stdarg.h enthalten Hinweise zur GCC-Laufzeitausnahme. Die übrigen Werkzeuge und Newlib-Header mit ihren eigenen Rechtstexten stammen aus der installierten Toolchain. Für den geprüften Build sind C-Laufzeitaufrufe Firmware-Importe. Kein eigenes Laufzeitpaket im Produktentwurf. |

### M*LIB – m-core.h

```text
M*LIB - Extended Pre-processing macros module

Copyright (c) 2017-2021, Patrick Pelissier
All rights reserved.
Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:
+ Redistributions of source code must retain the above copyright
  notice, this list of conditions and the following disclaimer.
+ Redistributions in binary form must reproduce the above copyright
  notice, this list of conditions and the following disclaimer in the
  documentation and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND ANY
EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE REGENTS AND CONTRIBUTORS BE LIABLE FOR ANY
DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

### STM32WB HAL – Originalhinweise

Für die drei Header stm32wbxx_ll_exti.h, stm32wbxx_ll_gpio.h und stm32wbxx_ll_system.h gelten die folgenden Bedingungen aus dem Komponentenstamm. Der Hinweis auf die jeweilige Urheberschaft bleibt erhalten.

```text
Copyright 2019-2021 STMicroelectronics.
All rights reserved.

Redistribution and use in source and binary forms, with or without modification,
are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
this list of conditions and the following disclaimer in the documentation and/or
other materials provided with the distribution.

3. Neither the name of the copyright holder nor the names of its contributors
may be used to endorse or promote products derived from this software without
specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR
ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON
ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

## Quelltext und Marken

Zur FAP gehören der passende bearbeitbare Quellstand, das Manifest, die Originalgrafiken, die Bauanleitung und die zur Erzeugung und Installation benötigten projektspezifischen Skripte. Bei einem Download gemäß GPLv3 § 6 Buchstabe d ist der entsprechende Quellstand gleichwertig und ohne Zusatzentgelt am selben Ort zugänglich zu machen. Lizenztext, Vermerke und zutreffende Hinweise auf Änderungen erhalten.

Die GPL umfasst die urheberrechtlich freigegebenen Bilddateien. LENIX bleibt eine Marke des jeweiligen Rechteinhabers. Die GPL gewährt keine Markenlizenz und keine Befugnis, den Eindruck einer offiziellen Ausgabe oder einer geschäftlichen Verbindung zu erwecken. Die Markenregelung stellt keine zusätzliche Bedingung für die GPL-konforme Nutzung, Bearbeitung oder Weitergabe der App dar.

Flipper Zero und NXP ICODE SLIX-L dienen der Kompatibilitätsangabe. Rechte an Drittmarken verbleiben bei den jeweiligen Inhabern.

## Katalogaufnahmen und native Menüschriften

ss3.png zeigt das Startbild. ss0.png bis ss2.png enthalten das von Flipper Devices und Beitragenden entwickelte [Menü](https://github.com/flipperdevices/flipperzero-firmware/blob/1.5.1/applications/services/gui/modules/menu.c) der [Firmware unter GPLv3](https://github.com/flipperdevices/flipperzero-firmware/blob/1.5.1/LICENSE). Die [Canvas-Zuordnung](https://github.com/flipperdevices/flipperzero-firmware/blob/1.5.1/applications/services/gui/canvas.c) und die [Schriftdaten](https://github.com/flipperdevices/flipperzero-firmware/blob/1.5.1/lib/u8g2/u8g2_fonts.c) betreffen die Darstellung auf dem Gerät. Die App liefert keine Schriftsoftware mit. Die folgenden Herkunftshinweise gelten vorsorglich für die sichtbaren Zeichen der unveränderten Aufnahmen.

- FontSecondary · [HaxrCorp 4089](https://fontstruct.com/fontstructions/show/192981) © 2009 sahwar, [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/), [u8g2-Nachweis](https://github.com/olikraus/u8g2/wiki/fntgrpfontstruct). Bestehende Rechte an der Schrift bleiben erhalten. Soweit die Menüaufnahmen eine Bearbeitung dieser Schrift enthalten, gilt für diese Bearbeitung CC BY-SA 3.0. Die Aufnahmen dienen als separate Dokumentation.
- FontPrimary · Adobe Helvetica Bold. Copyright (c) 1984, 1987 Adobe Systems Incorporated. All Rights Reserved. Copyright (c) 1988, 1991 Digital Equipment Corporation. All Rights Reserved. [X11-Hinweis aus u8g2](https://github.com/olikraus/u8g2/blob/master/LICENSE).

Copyright 1984-1989, 1994 Adobe Systems Incorporated.
Copyright 1988, 1994 Digital Equipment Corporation.

Adobe is a trademark of Adobe Systems Incorporated which may be
registered in certain jurisdictions.
Permission to use these trademarks is hereby granted only in
association with the images described in this file.

Permission to use, copy, modify, distribute and sell this software
and its documentation for any purpose and without fee is hereby
granted, provided that the above copyright notices appear in all
copies and that both those copyright notices and this permission
notice appear in supporting documentation, and that the names of
Adobe Systems and Digital Equipment Corporation not be used in
advertising or publicity pertaining to distribution of the software
without specific, written prior permission.  Adobe Systems and
Digital Equipment Corporation make no representations about the
suitability of this software for any purpose.  It is provided "as
is" without express or implied warranty.
