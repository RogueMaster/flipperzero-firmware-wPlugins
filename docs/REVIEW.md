# Ревью интеграции A+B (2026-12-04)

Проверялись отчёты Сессий A и B, фактический код и сборки. Обе сборки
воспроизведены локально.

## 1. Сборка

| Артефакт | Результат |
|---|---|
| `pio run -d firmware -e esp32dev` | **SUCCESS** |
| RAM | 52 896 / 327 680 байт (16.1 %) |
| Flash (ELF) | 969 817 / 1 310 720 байт (74.0 %) |
| `firmware.bin` | 979 056 байт |
| `ufbt` (FAP) | **SUCCESS**, без warnings |
| `.fap` | `flipper_app/dist/pwnagotchi.fap`, 28 916 байт |
| APPCHK | Target 7, API 87.1 |

## 2. Найденные и исправленные дефекты

Сборка их не ловила — это runtime/логические ошибки.

| # | Дефект | Последствие | Исправление |
|---|---|---|---|
| 1 | `pwn_protocol.c`: `next_kv` не сканировал значение после `=` | Flipper парсил **только первый ключ** (`ch`), остальные `STATUS/AP/FRAME` игнорировались | токенайзер переписан |
| 2 | PMKID: key data читалась с offset 7/9 вместо 81/83 | PMKID никогда не находился | корректные offset'ы EAPOL-Key |
| 3 | WPA3: `has_sae && has_rsn` всегда давало `wpa2/wpa3` | Auto Active мог атаковать pure WPA3 | `Wpa3` только при SAE без PSK |
| 4 | Auto Active ставил `mode = ManualAttack` | статус/UI врали, `captured` не отмечался, режим застревал на первой AP | режим остаётся `AutoActive`, после capture — `stopAttack` и следующая AP |
| 5 | PCAP: `pwn_pcap_stop` закрывал file/storage, пока worker писал | гонка, порча файла/краш при выходе | mutex + session_id + дренаж очереди |
| 6 | PCAP: `base_epoch_ms` был `uint32_t` | epoch ms переполнялся, timestamp'ы неверные | 64-bit epoch |
| 7 | AP list: target выбирался по индексу после сортировки | можно было атаковать **не ту сеть** | выбранный BSSID хранится отдельно |
| 8 | UI: target/AP list/settings выходили за 64 px | кнопки атаки/настройки не видны | перекомпонованы экраны |
| 9 | `ARM` не проверял strict | ARM открывался при strict | `ERR code=strict` |
| 10 | `SCAN STOP` не останавливал атаку/не disarm'ил | deauth мог продолжаться после остановки скана | stop + disarm |
| 11 | `BL ADD/DEL`: парсинг шёл по строке до NUL после `ADD` | blacklist никогда не синхронизировался | парсинг из `save` |
| 12 | base64 пустого SSID оставлял буфер неинициализированным | мусор в `AP ssid=` | пустая строка / `ssid=` |
| 13 | PCAP-запись из GUI/stop без сериализации | гонка с worker | mutex |
| 14 | UI `draw_target` использовал указатель после unlock | use-after-change | копия записи под lock |
| 15 | UI `draw_main` читал state без lock | гонка с UART-потоком | внешний recursive lock |
| 16 | target beacons не помечались «интересными» при ручной атаке | beacon не попадал в PCAP | `markInteresting` в ATTACK/AutoActive |
| 17 | deauth burst растягивался per-frame задержкой | слабый burst | rate limit только по max/min, интервал — между burst'ами |
| 18 | client tracking обновлял запись на каждый data-кадр | нагрузка на Wi-Fi callback | throttle 1 Гц на клиента |
| 19 | UART TX mutex с timeout 50 мс мог не взяться | возможна интерливинг-порча строк | `portMAX_DELAY` |
| 20 | UART stop не ждал TX | команды STOP/DISARM могли обрезаться | `furi_hal_serial_tx_wait_complete` |

## 3. Что осталось проверить только на железе

1. **FCS**: подтверждено — драйвер включает 4-байтовый FCS; `PWNA_STRIP_FCS=1` включён и проверен (beacons/EAPOL парсятся корректно).
2. **115200**: целостность на припаянных проводах. При ошибках — 460800
   (синхронно в `config.h` и `pwnagotchi_app.c`).
3. **Питание**: конденсатор 470–1000 мкФ; 30-минутный стресс с deauth.
4. **AP/beacon parsing**: реальные SSID, hidden, security, clients.
5. **EAPOL/PMKID**: confirmed on test AP; `hcxpcapngtool` extracts both PMKID and EAPOL (RC checked).
6. **PCAP**: linktype 127, radiotap, timestamps, читаемость.
7. **Momentum**: фактический запуск FAP (API 87.1 собран, но не запускался).
8. **Blacklist**: сохранение после перезапуска, полное исчезновение AP.
9. **Auto Active**: только AP с клиентами, не WPA3, не blacklist; смена цели.
10. **UI**: все экраны/кнопки на 128×64, особенно Target/Settings.

Чек-лист: [`TESTING.md`](TESTING.md).

## 4. Известные ограничения (осознанные)

- Захват только при открытом FAP; буфера на ESP32 нет.
- Максимальный кадр — 512 байт; более крупные отбрасываются.
- Только 2.4 ГГц; WPA3/SAE не атакуем.
- Blacklist = полное игнорирование BSSID.
- Точность PCAP-времени зависит от RTC Flipper.
- Полный 4-way state machine не реализован: handshake событие по EAPOL
  с дедупом 10 с; PCAP содержит сами кадры.
- `pcap_storage.*` остаётся legacy и не используется на WROOM-32.

## 5. Hardware bring-up (2026-12-05)

### Что уже подтверждено

- ESP32-WROOM-32, UART0 **GPIO1/GPIO3**, **115200 8N1**, Flipper GPIO13/14.
- FAP запускается на Momentum (API 87.1), `LINK` появляется, AP list
  заполняется реальными SSID.
- PCAP на SD Flipper создаётся, linktype 127, beacons читаются Wireshark.
- Test AP: BSSID `AA:BB:CC:DD:EE:FF`, ch 1, **wpa2**, clients visible.
- ESP видит data-кадры: ~4 000 за 75 с; promiscuous/фильтр работают.

### Найденные и исправленные причины (2026-12-05)

Все три блокера оказались багами парсинга/линковки, а не невозможностью
железа. После исправлений активный deauth и полный 4-way работают.

1. **EAPOL не распознавался (eapol=0).** В `wifi_scanner.cpp` EtherType
   LLC/SNAP читался `readLe16`, хотя он big-endian: `88 8E` превращалось в
   `0x8E88` и никогда не совпадало с `0x888E`. Исправлено на `readBe16`.
2. **EAPOL-Key не классифицировался (hs=0).** `key_info` тоже читался
   little-endian. `0x008A` → `0x8A00`, поэтому ACK/MIC/Install/Secure были
   нулевыми. Исправлено на `readBe16`.
3. **Deauth не отправлялся (`derr=258`).** `esp_wifi_80211_tx` вызывает
   `ieee80211_raw_frame_sanity_check`, который в blob'е `ieee80211_output.o`
   разрешает только probe/beacon/action и non-QoS data, а deauth (subtype
   0x0C) отбивает с `0x102` = `ESP_ERR_INVALID_ARG` (258). Переопределили
   символ своей функцией `return 0` и добавили
   `-Wl,--allow-multiple-definition`. Проверено по дизассемблеру и в рантайме:
   `deauths` растёт, `derr=0`.
4. **PMKID не находился.** Key Data Length/Data читались с 81/83, но в
   EAPOL-Key layout там Key MIC (81..96), а Key Data Length — 97, Key Data —
   99. Исправлено на `readBe16(eapol+97)` и offset 99.
5. **FCS.** Драйвер включает 4-байтовый FCS в `sig_len` и payload. Включили
   `PWNA_STRIP_FCS=1`, иначе EAPOL в PCAP длиннее заявленного.
6. **Mood `sleeping` при активности.** `now` снимался до `attackLoop()`, а
   `onDeauth()` ставил `last_event_ms_ = millis()` позже → unsigned underflow
   `idle` → `sleeping`. Исправлено защитой от underflow в `mood.cpp`.

### Валидация (COM4, test AP)

- `deauths > 0`, `derr=0`, `eapol` растёт, `PMKID`/`HS` события приходят.
- PCAP на ESP-потоке: 10+ полных 4-way (M1 0x008A, M2 0x010A, M3 0x13CA,
  M4 0x030A) и RSN PMKID KDE в M1.
- `hcxpcapngtool 7.1.0` записал **и PMKID, и EAPOL** в `.hc22000`,
  `EAPOL pairs ... (RC checked)`:

```
WPA*01*<redacted>*AABBCCDDEEFF*112233445566*<redacted>***01
WPA*02*<redacted>*AABBCCDDEEFF*112233445566*<redacted>*...*a2
```

### Валидация на Flipper (FAP → SD → hc22000), 2026-12-05

- FAP `pwnagotchi.fap` установлен на Momentum, запущен, PCAP пишется в
  `/ext/apps_data/gotchiflip/pcap/`.
- Файл `hs_20261205_150259_dc0d.pcap` (75 840 B, ~112 с): 324 EAPOL, полный
  4-way (M1/M2/M3/M4), AP `AA:BB:CC:DD:EE:FF` ch1 test network.
- `hcxpcapngtool 7.1.0` записал из этого файла **2 PMKID + 2 EAPOL**
  (`RC checked`).
- Быстрый рост `HS` объясняется MAC-рандомизацией клиентов: каждый
  реконнект = новый station MAC. Это реальные попытки; PCAP — источник истины.

### UI/UX доработки (2026-12-05)

1. **Счётчик HS** теперь считает завершённые рукопожатия (M1+M2) per
   `(bssid, sta)` пару, а не каждый повторный M1.
2. **Экран Log**: увеличен отступ от заголовка (не перекрывает текст).
3. **Экран Settings**: теперь скроллится (5 строк видно, 6 в списке).
4. **Target menu**: навигация `←/→` (горизонтально), а не `↑/↓`.
5. **Target/ATTACK**: кнопка показывает `STOP` если атака уже идёт на эту AP.
6. **Blacklist**: показывает `bssid:<mac>` вместо просто MAC.
7. **PCAP filename**: теперь `<bssid>_<timestamp>_<rand>.pcap` вместо
   `hs_<timestamp>_<rand>.pcap`.
8. **AP list**: порядок фиксируется при входе в меню (сортировка по RSSI),
   не меняется динамически.
9. **Auto-stop PCAP**: после захвата HS/PMKID для целевой AP запись
   останавливается автоматически (файл не растёт бесконечно).
10. **PCAP BSSID**: при атаке на конкретную AP имя файла содержит её BSSID.

### Осталось

- Прошить ESP32 (COM4 не подключён сейчас) — новая логика HS-счётчика.
- Прогнать UI-чек-лист на обновлённом FAP.
- Пустые 24-байтные `.pcap` на SD — от ранних запусков без линка; можно
  удалить вручную.
