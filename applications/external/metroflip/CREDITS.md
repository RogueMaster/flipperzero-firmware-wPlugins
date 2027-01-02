# Where everything comes from

Metroflip is free software under the [GPLv3](LICENSE). It stands on the work of many people who found out
how these cards store their data. The authors of the parsers are in the [README](README.md#credits); this
page lists the projects, the lists of stations and their licences.

## Formats of the cards

Most of them come from [Metrodroid](https://github.com/metrodroid/metrodroid) (GPLv3 or later), which is
based on [FareBot](https://github.com/codebutler/farebot) (GPLv3 or later).

| **Cards** | **Source** |
|---|---|
| Adelaide metroCARD, Hafilat | Metrodroid: © 2015 Michael Farrell, 2018 Google |
| Atlanta, paper ticket | haw8411 in issue #100 |
| Bilhete Único | Metrodroid: © 2013 Marcelo Liberato, 2014 Eric Butler, 2015 Michael Farrell, 2018 Google |
| Bip! | Official Flipper Zero firmware: © 2023 Leptoptilos. Metrodroid: © 2019 Google |
| Cádiz | Metrodroid: © 2018-2019 Google |
| CharlieCard | Official Flipper Zero firmware: © 2024 Zachary Weiss |
| China | Metrodroid: © 2018 Google. [T-Union Master](https://github.com/SocialSisterYi/T-Union_Master) (GPLv3) by SocialSisterYi. [NFCard](https://github.com/sinpolib/nfcard) (GPLv3 or later) by sinpolib. [NFSee](https://github.com/nfcim/nfsee) (MIT). [TU-Reader](https://github.com/HaoTian22/TU-Reader) (MIT). [CardBal](https://github.com/iebb/TransitICReader) (BSD 3-Clause) |
| Clipper | Metrodroid: © 2011 an anonymous contributor, 2011-2014 Eric Butler, 2018 Google, 2018 Michael Farrell. Paper tickets: FareBot, © 2018 Google, 2025 Eric Butler |
| Compass, Ventra (paper tickets) | Metrodroid: © 2018 Google. [Compass tickets](http://www.lenrek.net/experiments/compass-tickets/) by Toomas Losin |
| EZ-Link, NETS FlashPay | Metrodroid: © 2011 Sean Cross, 2011-2014 Eric Butler, 2012 Victor Heng, 2012 Toby Bonang, 2018 Michael Farrell. [CEPAS Reader](https://github.com/smolbun/flipper-cepas) (GPLv3) by smolbun |
| French regional cards | Metrodroid: © 2018 Google. [Cardpeek](https://github.com/L1L1/cardpeek) (GPLv3 or later). Names of some networks: [Proxmark3](https://github.com/RfidResearchGroup/proxmark3) (GPLv3 or later) |
| go card | Metrodroid: © 2015-2019 Michael Farrell |
| HSL, Waltti | HSL's published description of its card. Metrodroid: © 2013 Lauri Andler, 2018 Michael Farrell, 2019 Google |
| ITSO | The public specification [ITSO TS 1000](https://www.itso.org.uk/itso-specification/itso-technical-specification), version 2.1.5 |
| Kartu Multi Trip, MRT Jakarta | Metrodroid: © 2018, 2019 Bondan Sumbodo |
| Lisboa Viva, MOBIB, Venezia Unica | Metrodroid: © 2018 Google |
| METRO Q, RicaricaMi, Warsaw | Metrodroid: © 2018 Google |
| Metromoney | Metrodroid: © 2018 Google |
| Movilidad Integrada | Three cards in [issue 707 of Metrodroid](https://github.com/metrodroid/metrodroid/issues/707) |
| Navigo (zones, some stations), Rav-Kav | Cardpeek: © 2009-2013 Alain Pannetrat (L1L1), stations by Pascal Terjan and Aurélien Baro, Rav-Kav by Anthony Berkow. Metrodroid: © 2018 Google |
| Number only (Istanbulkart, AT HOP, PRESTO, Hop Fastpass, HOLO, Nortic, Compass) | Metrodroid: © 2015-2016 Michael Farrell, 2018-2022 Google |
| ORCA | Metrodroid: © 2011-2013 Eric Butler, 2018-2019 Michael Farrell |
| OV-chipkaart, Gautrain | Metrodroid: © 2012 Wilbert Duijvenvoorde, 2012 Eric Butler, 2018 Michael Farrell, 2018 Google; 2019 Google (Gautrain) |
| Oyster | Metrodroid: © 2019 Michael Farrell |
| Pisa | Metrodroid: © 2018-2019 Google |
| Purse of Calypso cards | [Keyple](https://github.com/eclipse-keyple/keyple-card-calypso-java-lib), the library of the Calypso Networks Association |
| Russia: Kazan, Moscow Social Card, suburban trains, Umarsh, Zolotaya Korona | Official Flipper Zero firmware and [Momentum](https://github.com/Next-Flip/Momentum-Firmware) (GPLv3): © 2023 Leptoptilos, with Assasinfil, krolchonok, DNZ1393 and WillyJL. Metrodroid: © 2018, 2019 Google |
| Russia: Podorozhnik, Troika | Official Flipper Zero firmware. Metrodroid: © 2015-2016 Michael Farrell, 2018 Google |
| SmartRider | Metrodroid: © 2016-2022 Michael Farrell |
| South Korea, Snapper, U-Money | Justus Perlwitz. Metrodroid: © 2018 Google, 2018-2019 Michael Farrell. CardBal (BSD 3-Clause). Cashbee: Proxmark3 (GPLv3 or later), by zinongli. Checked with [K-Transit](https://github.com/thanhdo1110/K-Transit) (MIT) |
| Touch 'n Go | Metrodroid: © 2019 Google |

## Stations and other lists

The folder `files` has them, unpacked to the SD card.

| **Files** | **Source and licence** |
|---|---|
| `adelaide`, `cadiz`, `kmt`, `pisa`, `podorozhnik`, `ricaricami`, `touch_n_go`, `venezia`, `waltti` | Metrodroid (GPLv3 or later). Milan: open data of AMAT. Some places are from © OpenStreetMap contributors (ODbL 1.0) |
| `cepas` | Metrodroid and CEPAS Reader. Contains information from "Train Station Codes and Chinese Names" accessed on 12 August 2018 from mytransport.sg, which is made available under the terms of the Singapore Open Data Licence version 1.0 |
| `china/cities.txt`, `china/metro` | T-Union Master (GPLv3) by SocialSisterYi, city codes of GB/T 13497. Written in pinyin with [pypinyin](https://github.com/mozillazg/python-pinyin) (MIT) |
| `china/beijing.txt`, `china/city_union.txt` | NFSee (MIT) and NFCard (GPLv3 or later), checked with [chinese-postcode](https://github.com/xtu/chinese-postcode) (ISC) |
| `china/lingnan.txt` | CardBal (BSD 3-Clause) |
| `china/terminals` | [Trip Reader data](https://github.com/domosekai/tripreader-data) by Domosekai Limited and the contributors, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Written in pinyin, with the gates of a station taken together |
| `compass` | © 2018 Toomas Losin, Apache License 2.0 |
| `gocard` | GTFS feed of Translink, State of Queensland (Department of Transport and Main Roads), CC BY 4.0. Matched to the card by Metrodroid |
| `intercode` | Metrodroid. Gironde and OùRA: Cardpeek (GPLv3 or later), © 2009-2013 L1L1, 2013-2014 kalon33, by Pascal Terjan and Nicolas Derive |
| `itso` | Contains public sector information licensed under the [Open Government Licence v3.0](https://www.nationalarchives.gov.uk/doc/open-government-licence/version/3/): [table 1410](https://dataportal.orr.gov.uk/station-usage) of the Office of Rail and Road. Groups of stations: [Wikipedia](https://en.wikipedia.org/wiki/Station_group_(railway)), CC BY-SA 4.0 |
| `korea` | [card-stations](https://github.com/iebb/card-stations) by iebb, made of public data of KORAIL, the Ministry of Land, Infrastructure and Transport, the Seoul Metropolitan Government (KOGL Type 1), Busan BIMS, KRIC and the Daegu Transportation Corporation; some names are from Wikidata (CC0) and © OpenStreetMap contributors (ODbL 1.0). Order of the stations in Seoul and Busan: Wikipedia, CC BY-SA 4.0 |
| `mobib` | Public transit data of STIB/MIVB, and data of the MOBIB Extractor project, © 2009, free use for any purpose |
| `orca` | Metrodroid (GPLv3 or later), contributed by Sean CyberKitsune McClenaghan, Tim Bond, Kramer Campbell, Chris Hundt, Tom Powell, Eric Butler, Karl Koscher and Trevor Nielsen |
| `ovc` | Metrodroid, made with [ovc-tools](https://github.com/wvengen/ovc-tools) by wvengen and Wilbert Duijvenvoorde |
| `ravkav` | Cardpeek (GPLv3 or later), © 2013 Anthony Berkow and Alain Pannetrat |
| `russia` | Metrodroid and Momentum (GPLv3 or later) |
| `smartrider` | GTFS feed of Transperth, provided by the [Public Transport Authority of Western Australia](https://www.transperth.wa.gov.au/About/Spatial-Data-Access). Matched to the card by jakcron |
| `viva` | Metrodroid. Contains Lisbon public transit data from Opendatasoft, [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/) |

## Licences whose text has to be kept

### MIT License

NFSee: Copyright (c) 2022 nfc.im  
TU-Reader: Copyright (c) 2026 HaoTian22  
pypinyin: Copyright (c) 2016 mozillazg, 闲耘 <hotoo.cn@gmail.com>

```
Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

### BSD 3-Clause License

CardBal

```
Copyright (c) 2026, Kitta Ltd

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holder nor the names of its
   contributors may be used to endorse or promote products derived from
   this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT Kitta LtdS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT Kitta Ltd OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

### Apache License 2.0

Stations of the Compass tickets

```
Copyright (C) 2018 Toomas Losin

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
```
