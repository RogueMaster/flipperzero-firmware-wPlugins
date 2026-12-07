# HANDOFF / разделение работ по сессиям

Дата: 2026-12-04. Документ для передачи контекста между сессиями/моделями.
Решения: [`DECISIONS.md`](DECISIONS.md). Архитектура: [`ARCHITECTURE.md`](ARCHITECTURE.md).
Протокол: [`PROTOCOL.md`](PROTOCOL.md).

## 1. Текущий статус

| Область | Состояние |
|---|---|
| Решения по железу/режимам | зафиксированы |
| Документация v1 | обновлена под WROOM-32 + Flipper SD |
| `ufbt` | установлен в `.venv` (ufbt 0.2.6, SDK 1.4.3) |
| `firmware/platformio.ini` | переведён на `esp32dev`, 4 МБ, без PSRAM/SD |
| `firmware/include/config.h` | переведён на 115200, лимиты кадров/очередей |
| `ApRegistry` | реализован (`include/ap_registry.h`, `src/ap_registry.cpp`) |
| `wifi_scanner` | реализован: AP/client callbacks, beacon parsing, EAPOL/PMKID |
| `main.cpp` | переписан: режимы, команды, FrameStream, без SD |
| `base64` / `frame_stream` / `blacklist` | реализованы |
| Flipper FAP | реализован: 7 экранов, PCAP-writer, blacklist, ARM |
| Сборка ESP32 | **SUCCESS** (`esp32dev`, RAM 16.1 %, flash 74 %) |
| Сборка FAP | **SUCCESS** (`pwnagotchi.fap`, 29 КБ, API 87.1) |
| Проверка на железе | **не выполнена** — см. `TESTING.md` |

> 2026-12-04: интеграционное ревью A+B выполнено, 20 дефектов исправлено.
> Подробности: [`REVIEW.md`](REVIEW.md). Актуальный чек-лист: [`TESTING.md`](TESTING.md).

> Главный принцип: не тащить старый SD-код в новый сценарий. ESP32 не пишет
> PCAP; он только фильтрует и стримит `FRAME` по UART.

## 2. Критические инварианты (не менять без ADR)

1. ESP32 — **WROOM-32**, 2.4 ГГц, 4 МБ flash, **без PSRAM и без SD**.
2. UART — **UART0, 115200 8N1**, Flipper GPIO13/14, ESP32 TX0=GPIO1/RX0=GPIO3. USB ESP32 при работе отключить.
3. PCAP пишет **Flipper**, ESP32 присылает raw-кадр + метаданные в base64.
4. В PCAP — EAPOL + beacons/probe responses **только AP интереса**.
5. Кадр для UART — **≤512 байт**; строка — **≤768 байт**.
6. Захват только при **открытом FAP**; буфера на ESP32 нет.
7. Strict по умолчанию; deauth только после `STRICT OFF` + `ARM`, TTL 5 мин.
8. Blacklist = **полностью игнорировать** BSSID (нет AP event, PCAP, атаки).
9. Auto Active — только AP с клиентами, вне blacklist, не WPA3.
10. В Wi-Fi callback нельзя: SD, UART, base64, `delay`, длинные блокировки.
11. UI FAP — English; документация — русская; FAP под Momentum.

## 3. Рекомендуемое разделение

### Сессия A — ESP32 RF core (тяжёлая reasoning/coding-модель)

**Почему:** самая рискованная часть. Ошибки в EAPOL/PMKID, address mapping,
promiscuous-фильтрах, очередях и таймингах дорого ловить на железе. Нужна
модель, которая уверенно держит 802.11, FreeRTOS и память 520 КБ.

**Scope:**

- `wifi_scanner.*`: beacon/probe parsing, AP/client callbacks, EAPOL + frame
  callback, channel/channel-width, FCS.
- `ap_registry.*`: довести до рабочего состояния (mutex, TTL, clients).
- `blacklist.*`: фиксированный список BSSID, потокобезопасное чтение.
- `base64.*`: encode.
- `frame_stream.*`: очередь 24×512, TX task, `FRAME`-строки, счётчики.
- `deauth.*`: burst 3, rate limit, broadcast fallback, per-client.
- `main.cpp`: команды `SCAN/AUTO/ARM/ATTACK/STOP/BL`, режимы, AP events,
  status, attack loop, без `PcapStorage`.
- `uart_protocol.*`: `sendRaw`, TX mutex, строка 768, 115200.

**Acceptance:**

- `pio run -e esp32dev` без ошибок.
- На serial-мониторе `STATUS`/`AP`; AP list содержит реальные SSID.
- `FRAME` при EAPOL; PCAP на Flipper открывается в Wireshark.
- `STRICT ON` блокирует `ATTACK`; `ATTACK` без `ARM` → `not_armed`.
- Blacklist BSSID не появляется в `AP` и не пишется в PCAP.
- Нет ресетов при 30-минутном скане (питание от Flipper).

**Файлы:** `firmware/**` (кроме `pcap_storage.*`, который оставить как legacy).

### Сессия B — Flipper FAP (тяжёлая coding-модель)

**Почему:** Momentum API, `furi_hal_serial` на 115200, SD/PCAP, base64,
многоэкранный UI и подтверждения. Ошибки в файловой системе и парсере
приводят к битым PCAP.

**Scope:**

- `pwn_uart.*`: 115200, строки 768, диагностика переполнения.
- `pwn_protocol.*`: `STATUS/AP/FRAME/HS/PMKID/ATTACK/BL/ERR`.
- `pwn_pcap.*`: base64 decode, radiotap 13 Б, PCAP global header, record,
  RTC-имя, ротация 64 МБ, `/ext/apps_data/gotchiflip/pcap/`.
- `pwn_blacklist.*`: SD-файл, редактор, синхронизация `BL ADD/DEL/CLEAR`.
- `pwn_ui.*`: Main / AP list / Target / Settings / Blacklist / Log / Confirm.
- `pwnagotchi_app.c`: навигация, ARM-диалог, TTL, старт/стоп REC.
- `application.fam`: версия, API Momentum, `requires`.

**Acceptance:**

- `ufbt` собирает `.fap`; запускается на Momentum.
- AP list прокручивается, target-экран отправляет `ATTACK`/`STOP`.
- PCAP пишется на SD, открывается в Wireshark, содержит EAPOL.
- Blacklist сохраняется после перезапуска FAP.
- При закрытии FAP поток `FRAME` прекращается; при повторном открытии
  новый PCAP-файл.
- Нет утечек/падений при 30 минутах работы.

**Файлы:** `flipper_app/**`.

### Сессия C — интеграция и железо (тяжёлая модель + пользователь)

**Почему:** нужны реальные логи, замеры, решение проблем питания/UART/API.

**Scope:**

- Прошить ESP32 по USB; проверить UART 115200 (fallback 460800).
- Снять PCAP, прогнать `hcxpcapngtool`, проверить hc22000.
- Проверить deauth на своей сети, TTL/STOP/blacklist.
- Замерить dropped/oversize, при необходимости already-existing фильтры.
- Проверить Momentum API, при несовпадении — SDK Momentum.
- Документировать результаты в `docs/TESTING.md`.

### Сессия D — документация/протокол (текущая модель)

**Scope:** поддерживать `DECISIONS/ARCHITECTURE/PROTOCOL/HANDOFF`, тексты,
схемы, чек-листы, релизные заметки. Не трогать RF/UI-код без ревью.

## 4. Бриф для Сессии A (копировать целиком)

```text
Проект: D:\Projects\pwna_flipper\flipper-pwnagotchi-esp32
Роль: senior embedded ESP32 (Arduino + ESP-IDF) / 802.11.
Прочитай: docs/DECISIONS.md, docs/ARCHITECTURE.md, docs/PROTOCOL.md,
firmware/include/config.h, firmware/platformio.ini.

Задача: реализовать ESP32-часть по протоколу v1:
- WROOM-32, 2.4 ГГц, без SD/PSRAM, UART0 115200 (TX0=GPIO1/RX0=GPIO3).
- Promiscuous scan, AP/client registry, EAPOL M1-M4, PMKID.
- Фильтр кадров: EAPOL всегда + beacons/probe responses только AP интереса.
- FrameStream: очередь 24×512, base64, FRAME-строки ≤768, счётчики.
- Команды: SCAN, AUTO PASSIVE/ACTIVE, ARM, ATTACK, STOP, STRICT, BL, STATUS.
- Strict/ARM/TTL/blacklist; Auto Active только AP с клиентами вне blacklist.
- В Wi-Fi callback запрещены SD/UART/base64/долгие блокировки.
- Удалить использование PcapStorage из main (SD на ESP32 нет).

Собери: pio run -e esp32dev. Исправь все ошибки. Не меняй docs/PROTOCOL.md
без согласования. В конце дай список изменённых файлов и результаты сборки.
```

## 5. Бриф для Сессии B (копировать целиком)

```text
Проект: D:\Projects\pwna_flipper\flipper-pwnagotchi-esp32
Роль: senior Flipper Zero FAP developer (C, Momentum, ufbt).
Прочитай: docs/DECISIONS.md, docs/ARCHITECTURE.md, docs/PROTOCOL.md.

Задача: реализовать FAP:
- UART 115200, строки ≤768, парсер STATUS/AP/FRAME/HS/PMKID/ATTACK/BL.
- PCAP writer на SD Flipper: base64 decode, radiotap 13 Б, linktype 127,
  RTC-имя + fallback, ротация 64 МБ, /ext/apps_data/gotchiflip/pcap/.
- Экраны: Main, AP list, Target, Settings, Blacklist, Log, Confirm.
- Blacklist: файл на SD, редактор, синхронизация BL ADD/DEL/CLEAR.
- ARM-диалог и TTL 5 минут; English UI; strict по умолчанию.
- application.fam под Momentum.

Сборка: ..\.venv\Scripts\ufbt.exe из flipper_app.
Проверь запуск на Momentum, дай отчёт и известные ограничения.
```

## 6. Команды

```powershell
# ESP32
pio run -d firmware -e esp32dev
pio run -d firmware -e esp32dev -t upload

# FAP
cd flipper_app
..\.venv\Scripts\ufbt.exe
..\.venv\Scripts\ufbt.exe launch
```

## 7. Известные проблемы текущего каркаса

Актуальный список — в [`REVIEW.md`](REVIEW.md). Исторические пункты ниже
закрыты в интеграционном ревью 2026-12-04:

1. ~~`main.cpp` использует `PcapStorage`/SD~~ — переписан.
2. ~~`wifi_scanner` не парсит beacons/AP~~ — реализовано.
3. ~~`deauth` со старым rate limit~~ — burst + 90/мин.
4. ~~Flipper 115200 / нет PCAP/AP list~~ — 115200 + PCAP + AP list.
5. `ufbt` собран против OFW SDK 1.4.3; **Momentum ещё не проверен на устройстве**.
6. Синтаксическая ошибка `ap_registry.cpp` исправлена; сборка успешна.
7. Питание от Flipper 3.3V: конденсатор 470–1000 мкФ и стресс-тест — за Сессией C.
8. FCS, 115200, реальные кадры — только на железе (см. `TESTING.md`).
