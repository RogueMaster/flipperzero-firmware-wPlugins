# Prompt — Session A: ESP32 RF core

> Скопировать целиком в новую сессию. Модель: см. рекомендации в чате.
> Рабочий каталог: `D:\Projects\pwna_flipper\flipper-pwnagotchi-esp32`

---

Ты — senior embedded-инженер: ESP32 (Arduino + прямые вызовы ESP-IDF),
802.11 monitor mode, EAPOL/PMKID, FreeRTOS, UART на 115200. Работай в
`D:\Projects\pwna_flipper\flipper-pwnagotchi-esp32`.

## 0. Границы

- Меняй только `firmware/**`.
- **Не меняй** `flipper_app/**`, `docs/DECISIONS.md`, `docs/ARCHITECTURE.md`,
  `docs/PROTOCOL.md`, `docs/HANDOFF.md`.
- Если протокол или архитектура противоречат коду — **остановись** и напиши
  отчёт, а не меняй документы молча.
- Не коммить и не инициализировать git без просьбы.

## 1. Прочитай перед кодом

1. `docs/DECISIONS.md` — зафиксированные решения.
2. `docs/ARCHITECTURE.md` — схема и границы модулей.
3. `docs/PROTOCOL.md` — **контракт**, его нельзя ломать.
4. `docs/HANDOFF.md`, раздел 4 — бриф и известные долги.
5. `firmware/include/config.h`, `firmware/platformio.ini`.
6. Текущие `firmware/src/*` — часть кода старая, её можно переписывать.

## 2. Железо и инварианты

- Плата: **ESP32-WROOM-32**, 2.4 ГГц, 4 МБ flash, **520 КБ SRAM, без PSRAM**.
- **Нет SD на ESP32**. `PcapStorage` — legacy, не использовать в `main`.
- PCAP формирует Flipper; ESP32 только фильтрует и стримит кадры.
- UART: **UART0, 115200 8N1**, ESP32 TX0=GPIO1, RX0=GPIO3, 3.3 В, общий GND.
  UART0 делит пины с USB-UART: при работе USB ESP32 отключить.
- Flipper: GPIO13 (TX) → ESP32 RX0; ESP32 TX0 → Flipper GPIO14 (RX).
- Питание от Flipper 3.3V (стабильно), но не добавляй лишних потребителей.
- Кадр для UART: **≤512 байт**. Строка: **≤768 байт**.
- В PCAP: EAPOL всегда + beacons/probe responses только для AP интереса.
- Захват существует только пока открыт FAP: при закрытом FAP кадры
  отбрасываются, счётчик `dropped` растёт.
- Strict по умолчанию. Deauth — только после `STRICT OFF` + `ARM`, TTL ≤300 с.
- Blacklist = **полностью игнорировать** BSSID: нет `AP`, нет `FRAME`,
  нет deauth, запись удаляется из registry.
- Auto Active — только AP с клиентами (>0 за 60 с), вне blacklist,
  не pure WPA3, не `captured`.
- В Wi-Fi callback **нельзя**: SD, UART, base64, `delay`, длинные блокировки,
  `printf`. Только короткая фильтрация, копия в очередь, EAPOL-парсинг.

## 3. Что реализовать

### 3.1 `base64.h/.cpp`

- `size_t base64Encode(const uint8_t* in, size_t len, char* out, size_t out_cap)`.
- Стандартный алфавит, padding `=`, без пробелов.
- Вернуть 0, если буфера мало; не писать за границу.
- Без `String`, без malloc на каждый кадр.

### 3.2 `blacklist.h/.cpp`

- Фиксированный массив до `PWNA_BLACKLIST_MAX` BSSID.
- `contains`, `add`, `remove`, `clear`, `count`, `at(index)`.
- Потокобезопасное чтение из Wi-Fi callback (короткий spinlock/mutex).
- Blacklist живёт в RAM; источник истины — Flipper, синхронизация командами
  `BL CLEAR` + `BL ADD`.

### 3.3 `frame_stream.h/.cpp`

- `QueueHandle_t` на `PWNA_TX_QUEUE_DEPTH` элементов, кадр ≤ `PWNA_FRAME_MAX`.
- `enqueue()` вызывается из Wi-Fi callback: копия в очередь, без heap на кадр.
- Отдельная задача (`PWNA_TX_TASK_STACK`): base64 + `UartLink::sendRaw`.
- Формат ровно:
  `FRAME ts=<ms uptime> ch=<n> rssi=<dbm> len=<n> data=<base64>`
- Счётчики: `dropped` (очередь/не активно), `oversize` (>512).
- `queued()` для `STATUS.txq`.
- Задача не должна крутиться в busy-loop: блокироваться на очереди.

### 3.4 `wifi_scanner.h/.cpp`

- Promiscuous 2.4 ГГц, каналы 1–13.
- Колбэки:
  - `ApCallback(const ApInfo&)` — beacon/probe response;
  - `ClientCallback(bssid, client)` — data-кадры;
  - `FrameCallback(frame, len, ch, rssi)` — только EAPOL + beacon/probe
    (окончательный фильтр «AP интереса» делает main);
  - `HandshakeCallback(const HandshakeInfo&)`.
- Разбор beacon/probe response:
  - BSSID = addr3;
  - SSID IE (id 0), hidden = пустая строка;
  - channel из DS IE (id 3), fallback — канал приёма;
  - security: RSN (48) / WPA vendor (221, OUI 00:50:f2, type 1) /
    privacy bit → `open/wep/wpa/wpa2/wpa3/wpa2/wpa3`;
  - SAE AKM `00:0f:ac:08`; PSK `00:0f:ac:02`.
- EAPOL:
  - LLC/SNAP `aa aa 03 00 00 00 88 8e`;
  - length/QoS/ToDS/FromDS корректно;
  - M1–M4 по ACK/MIC/Install/Secure;
  - PMKID KDE `dd ?? 00 0f ac 04` + 16 байт в M1;
  - BSSID/STA по ToDS/FromDS (не хардкодить addr2/addr3);
  - дедуп по (BSSID, STA) на 10 с (`PWNA_HS_COOLDOWN_MS`).
- Клиенты: data-кадры, ToDS/FromDS, игнорировать multicast/broadcast STA.
- Не парсить management-кадры как EAPOL. Не падать на коротких кадрах.
- FCS: если драйвер отдаёт 4-байтовый FCS, добавь флаг
  `PWNA_STRIP_FCS` (по умолчанию 0) и отработай; не угадывай без теста.
- Канал меняется через `esp_wifi_set_channel`; hop — в main, не в callback.

### 3.5 `ap_registry.h/.cpp`

- Таблица AP: `PWNA_AP_TABLE_SIZE`, клиенты: `PWNA_CLIENT_TABLE_SIZE`.
- Поля: BSSID, SSID (fixed char), len, ch, RSSI, security, clients,
  interesting, captured, last_seen, last_beacon.
- `upsert`, `noteClient`, `markInteresting`, `shouldForwardBeacon`,
  `markCaptured`, `snapshot`, `get`, `remove`, `clear`, `prune`,
  `clientCount`, `copyClients`, `totalClients`.
- `shouldForwardBeacon`: только для `interesting`, не чаще
  `PWNA_BEACON_RESEND_MS` (5 с).
- `interesting` ставится при HS или выборе цели.
- TTL AP 120 с, клиентов 60 с.
- Все публичные методы — под коротким mutex; не блокировать Wi-Fi callback
  дольше нескольких миллисекунд.

### 3.6 `deauth.h/.cpp`

- 26-байтовый deauth, FC `0xC0 0x00`, reason 7, addr1=station,
  addr2/addr3=BSSID, `esp_wifi_80211_tx(WIFI_IF_STA, ..., true)`.
- Burst: до 3 кадров (по клиентам), fallback — broadcast
  `ff:ff:ff:ff:ff:ff`, если клиентов нет.
- Rate limit: burst не чаще `PWNA_DEAUTH_MIN_INTERVAL_MS` (2 с),
  не больше `PWNA_DEAUTH_MAX_PER_MIN` (90) кадров/мин.
- `send()` проверяет `enabled`, blacklist и strict не знает — это делает main.
- Счётчик `sentCount()`.

### 3.7 `uart_protocol.h/.cpp`

- 115200, 8N1, пины из config (UART0: TX0=GPIO1, RX0=GPIO3).
- Построчное чтение, `\r` игнор, переполнение → discard до `\n`,
  буфер `PWNA_LINE_MAX` (768).
- `send(fmt, ...)` и `sendRaw(line)`; TX под mutex.
- Не отправлять из Wi-Fi callback.

### 3.8 `main.cpp`

- Убрать `PcapStorage`/SD из основного сценария. `pcap_storage.*` оставить
  как legacy-файлы, но не вызывать.
- Режимы: `Idle`, `AutoPassive`, `AutoActive`, `ManualAttack`.
- Старт: `Serial` 115200 для отладки, `Serial1` 115200 для Flipper,
  registry/blacklist/frame_stream, `scanner.begin()`, `deauth.begin()`,
  `RDY fw=... board=wroom32 proto=1`.
- Скан не стартует сам (`PWNA_AUTOSTART=0`) — ждёт FAP.
- Команды и ответы — строго по `docs/PROTOCOL.md`:

```text
PING / VERSION / STATUS
SCAN START|STOP
CHANNEL n / HOP ON|OFF
STRICT ON|OFF
ARM ttl / DISARM
ATTACK bssid=... [ttl=...]
STOP
AUTO OFF|PASSIVE|ACTIVE [ttl=...]
BL ADD|DEL bssid=... / BL CLEAR / BL LIST
MOOD
```

- `ARM`: clamp 10..300, `armed_until_ms`; strict → `ERR code=strict`.
- `ATTACK`: strict → `ERR code=strict`; нет ARM → `not_armed`;
  blacklist → `blacklisted`; нет AP → `not_found`.
- `AUTO ACTIVE`: strict/ARM обязательны; иначе ошибка.
- `STOP` останавливает manual/auto active, но не выключает скан.
- `AUTO OFF` → Idle (скан может остаться).
- `BL ADD` удаляет AP/клиентов из registry; если это цель — остановить атаку.
- `STATUS` раз в 1 с, поля:
  `ch scan mode strict armed arm_ttl target aps clients hs pmkid deauths dropped oversize txq rssi mood bl fw`.
- `AP` раз в 1 с для каждого AP вне blacklist:
  `AP bssid=... ssid=<base64> ch=... rssi=... sec=... clients=...`
- `FRAME` — только через FrameStream.
- `HS`/`PMKID` — из очереди handshake-событий, не из Wi-Fi callback.
- `ATTACK state=on|off bssid=... ttl=... sent=... reason=...`.
- Канал: hop 400 мс, но при ManualAttack/AutoActive зафиксировать канал цели
  перед burst; после STOP вернуть hop.
- Auto Active: round-robin по AP с clients>0, `!captured`, не WPA3,
  вне blacklist; при успехе `markCaptured` на HS.
- При истечении ARM: остановить атаку, `ATTACK state=off reason=arm_expired`,
  `armed=0`.

## 4. Конкурентность и память

- Wi-Fi callback: только registry/очередь/парсинг, без I/O.
- Base64 и UART — только в TX task.
- Registry — mutex; Blacklist — spinlock/mutex.
- Handshake events — очередь в main, отправка из loop.
- Бюджет: 520 КБ SRAM. Не выделять больше ~20 КБ под очереди/буферы.
- Не использовать `String`, `std::vector`, исключения, RTTI.
- Все буферы — фиксированные; проверять границы длины кадров/IE.

## 5. Сборка и проверка

- PlatformIO в системе может отсутствовать. Если нужно:
  - отдельный venv `.venv-pio`, `pip install platformio`;
  - Python 3.14 может не подойти — используй 3.12/3.13, если доступен.
- Собери: `pio run -d firmware -e esp32dev`.
- Исправь **все** ошибки и предупреждения, которые относятся к твоему коду.
- Прошивку не заливай без просьбы.
- Юнит-тестов на железе нет; проверь статически:
  - длины/смещения 802.11;
  - переполнение буферов;
  - отсутствие I/O в callback;
  - корректность base64 (padding, границы);
  - отсутствие double-free/утечек в очередях.

## 6. Definition of Done

- [ ] `pio run -e esp32dev` — успешно.
- [ ] `main.cpp` не использует `PcapStorage`/SD.
- [ ] `STATUS/AP/FRAME/HS/PMKID/ATTACK/BL/ERR` соответствуют PROTOCOL.md.
- [ ] `STRICT ON` блокирует `ATTACK` и `AUTO ACTIVE`.
- [ ] `ATTACK` без `ARM` → `not_armed`.
- [ ] Blacklist BSSID не даёт `AP`, `FRAME`, deauth.
- [ ] FrameStream: oversize/dropped/txq работают.
- [ ] Нет UART/base64/SD в Wi-Fi callback.
- [ ] В отчёте перечислены все изменённые файлы и что не проверено на железе.

## 7. Формат отчёта

1. Что сделано (кратко).
2. Изменённые/добавленные файлы.
3. Результат `pio run -e esp32dev` (успех/ошибки).
4. Отклонения от PROTOCOL.md (если были) — с обоснованием.
5. Что нужно проверить на реальной WROOM-32 (кадры, FCS, 115200, питание).
6. Известные ограничения/долги.
