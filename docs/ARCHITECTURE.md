# Архитектура (v1, под WROOM-32)

> Основано на ответах пользователя. Решения и обоснования —
> [`DECISIONS.md`](DECISIONS.md). Протокол — [`PROTOCOL.md`](PROTOCOL.md).

## 1. Цели

1. Захват WPA/WPA2 4-way handshake и PMKID на ESP32-WROOM-32.
2. Pwnagotchi-поведение: скан, hop каналов, «настроение», статистика.
3. Ручной выбор AP и атака (deauth) с остановкой и таймаутом.
4. Авто-режимы Passive и Active (Active — только AP с клиентами вне blacklist).
5. PCAP на SD Flipper, пригодный для `hcxtools` → hashcat.
6. Безопасные дефолты: strict, подтверждение, TTL, rate limit.

## 2. Не-цели

- 5 ГГц, WPA3/SAE, BLE, GPS, облако.
- Крекинг на устройстве.
- Автономный захват при закрытом FAP (нет хранилища на ESP32).
- Полный захват всех 802.11-кадров: только EAPOL + beacons AP интереса.

## 3. Топология

```text
┌──────────────────────────────────────────────┐
│                 Flipper Zero                 │
│  FAP "Pwnagotchi Link" (Momentum)            │
│                                              │
│  ┌──────────┐  ┌───────────┐  ┌───────────┐  │
│  │ UI       │  │ Protocol  │  │ PCAP      │  │
│  │ screens  │  │ parser    │  │ writer    │  │
│  └────┬─────┘  └─────┬─────┘  └─────┬─────┘  │
│       │              │              │        │
│  ┌────▼──────────────▼───────┐      │        │
│  │ Shared state + blacklist  │      │        │
│  └────────────┬──────────────┘      │        │
│               │                     ▼        │
│               │              ┌────────────┐  │
│               │              │ microSD    │  │
│               │              │ pcap/*.pcap│  │
│               │              └────────────┘  │
└───────────────┼──────────────────────────────┘
                │
        UART 3.3 V, 8N1, 115200
   Flipper TX(13) ──► ESP32 RX(18)
   Flipper RX(14) ◄── ESP32 TX(17)
              GND ◄──────► GND
                │
┌───────────────▼──────────────────────────────┐
│            ESP32-WROOM-32                    │
│  2.4 GHz, 4 MB flash, 520 KB SRAM            │
│                                              │
│  ┌──────────┐  ┌───────────┐  ┌───────────┐  │
│  │ UART tx  │  │ AP/client │  │ Attack    │  │
│  │ + base64 │  │ registry  │  │ manager   │  │
│  └────▲─────┘  └─────▲─────┘  └─────▲─────┘  │
│       │              │              │        │
│  ┌────┴──────────────┴──────────────┴─────┐  │
│  │              Pwnagotchi engine         │  │
│  │ scan │ EAPOL/PMKID │ filter │ blacklist│  │
│  └───────────────────┬────────────────────┘  │
│                      │                       │
│                 ┌────▼─────┐                 │
│                 │ Wi-Fi    │                 │
│                 │ radio    │                 │
│                 └──────────┘                 │
└──────────────────────────────────────────────┘
```

## 4. Компоненты

### ESP32 (`firmware/`)

| Модуль | Ответственность |
|---|---|
| `main` | setup/loop, команды, режимы, hop, статус, очередь кадров |
| `WifiScanner` | promiscuous, EAPOL/PMKID, beacon/probe parsing, client tracking |
| `ApRegistry` | таблица AP (BSSID, SSID, ch, RSSI, security, clients, last seen) |
| `FrameFilter` | EAPOL + beacons только для AP интереса, лимит 512 байт |
| `FrameStream` | очередь кадров, base64, `FRAME`-строки в UART |
| `DeauthModule` | burst deauth, rate limit, blacklist/strict guard |
| `Blacklist` | список BSSID, синхронизируется с Flipper |
| `MoodEngine` | настроение по событиям/таймаутам |
| `UartLink` | строки, 115200, приём команд |
| `PcapStorage` | **не используется** (оставлен на будущее, если появится SD) |

### Flipper (`flipper_app/`)

| Модуль | Ответственность |
|---|---|
| `pwnagotchi_app` | жизненный цикл, ввод, навигация, UART, таймеры |
| `pwn_ui` | Main / AP list / Target / Settings / Blacklist / Log / Confirm |
| `pwn_uart` | `furi_hal_serial`, поток чтения, строки до 768 байт |
| `pwn_protocol` | разбор `STATUS`/`AP`/`FRAME`/`HS`/`PMKID`/`ERR` |
| `pwn_pcap` | base64 decode, radiotap, PCAP header/record, ротация, SD |
| `pwn_blacklist` | загрузка/сохранение/редактор, синхронизация в ESP32 |
| `pwn_state` | общее состояние, AP list, логи, mutex |

## 5. Потоки данных

### 5.1 Обнаружение AP и клиентов

```text
beacon / probe response
   → WifiScanner (WiFi task)
   → ApRegistry.update()
   → раз в 1 с: AP events в UART → Flipper list

data frame
   → определить BSSID/STA
   → ApRegistry.noteClient()
   → clients++ / last_seen
```

AP event содержит SSID в base64, BSSID, канал, RSSI, security, clients.
Flipper не парсит 802.11 — только отображает.

### 5.2 Захват handshake/PMKID и PCAP

```text
802.11 frame
   → filter: EAPOL? beacon AP интереса?
   → копия в tx queue (heap, ≤512 B)
   → tx task: base64 → "FRAME ts=... ch=... rssi=... data=..."
   → UART 115200
   → Flipper parser → pwn_pcap_write_frame()
   → radiotap + record → SD
```

Правила:

- В Wi-Fi callback **нельзя** делать base64, UART и SD.
- Очередь кадров ограничена; при переполнении `dropped++`.
- EAPOL обрабатывается сканером и порождает `HS`/`PMKID` события.
- Beacon отправляется в PCAP только если BSSID уже «интересен»:
  был EAPOL или выбран как цель.
- При закрытом FAP кадры некому принимать: они отбрасываются, счётчик
  `dropped` растёт. Это принятое ограничение PR-2.

### 5.3 Blacklist

```text
Flipper SD blacklist.txt
   → при подключении: BL ADD <bssid> ...
   → ESP32 Blacklist
   → фильтр AP events, фильтр PCAP, запрет attack
```

Blacklist означает **полное игнорирование**: BSSID не появляется в списке,
не пишется в PCAP и не атакуется.

### 5.4 Атака

```text
Flipper: Target → Attack → confirm dialog → ARM (TTL 300 s)
   → "ATTACK bssid=... ttl=300"
ESP32:
   strict? → ERR code=strict
   blacklist? → ERR code=blacklisted
   иначе → AttackManager: burst 3 × deauth каждые 1.5 s, max 30/мин
   → "ATTACK state=on bssid=... ttl=..."
   → по STOP / TTL / смене режима → off
```

Auto Active работает по тому же механизму, но цель выбирает сам:
AP с `clients > 0`, вне blacklist, не WPA3 (по умолчанию), с ограничением
количества целей и rate limit.

## 6. Режимы и состояния

```text
BOOT
  └─(FAP: SCAN START)→ SCANNING_PASSIVE
        ├─(AUTO PASSIVE)→ SCANNING_PASSIVE
        ├─(AUTO ACTIVE + ARM)→ SCANNING_ACTIVE
        ├─(ATTACK bssid + ARM)→ ATTACKING
        ├─(SCAN STOP)→ IDLE
        └─(ошибка)→ ERROR
ATTACKING ─(STOP/TTL/blacklist)→ SCANNING_PASSIVE
```

| Режим | Deauth | PCAP | Условия |
|---|---|---|---|
| Idle | нет | нет | скан остановлен |
| Auto Passive | нет | да | FAP открыт |
| Auto Active | да, AP с клиентами | да | strict off + ARM + TTL |
| Manual Attack | да, выбранный BSSID | да | strict off + подтверждение + TTL |

Strict блокирует deauth в любом режиме.

## 7. UI FAP

```text
Main ──OK──► AP list ──OK──► Target ──Attack──► Confirm ──► Attack
 │             │                 │
 │             └──Back           ├──Blacklist
 ├──Up/Down──► Settings          └──Back
 ├──Left─────► Log
 └──Back─────► Exit
```

- Main: лицо, mood, mode, CH, HS/PMKID, link.
- AP list: прокрутка, сортировка по RSSI, clients count.
- Target: SSID/BSSID/ch/RSSI/security, действия.
- Settings: auto mode, strict, hop, channel, REC, clear blacklist.
- Blacklist: список + Add selected / Delete / Clear.
- Log: кольцевой буфер.
- Confirm: ARM с TTL и предупреждением.

UI на английском (UI-2); документация — на русском.

## 8. Память и конкурентность

ESP32-WROOM-32: 520 КБ SRAM, без PSRAM.

- Wi-Fi callback: только фильтр, копия кадра в очередь, EAPOL-парсинг.
- TX task: base64 + UART, приоритет ниже Wi-Fi.
- Main loop: команды, AP events, статус, hop, attack timing.
- Очередь кадров: 24 × 512 Б ≈ 12 КБ + служебное.
- AP table: 32 записи; client table: 64 записи.
- Base64-буфер: ~700 Б; строка UART ≤ 768 Б.
- Не держать большие буферы на стеке задач.

Flipper:

- UART-поток: строки до 768 Б, стек 4 КБ.
- PCAP writer вызывается из UART-потока; SD I/O может блокировать —
  при переполнении буфера ESP32 кадры теряются (счётчик `dropped`).
- UI читает state под mutex; запись PCAP — под отдельным mutex.

## 9. PCAP на Flipper

- Глобальный заголовок: magic `0xa1b2c3d4`, version 2.4, snaplen 65535.
- Linktype **127 (radiotap)**.
- Radiotap: 13 байт, channel + dBm signal; поля заполняет Flipper.
- Временная метка: ESP присылает `ts=<ms uptime>`; Flipper пересчитывает
  в epoch по своим тикам/RTC на момент приёма. Точность — достаточная для
  hashcat, но не для криминалистики.
- Имя: `<SSID>_DD_MM_YYYY_HH_MM.pcap` для ручной атаки, `auto_DD_MM_YYYY_HH_MM.pcap` для Auto Active.
- Ротация: 64 МБ; при переполнении — новый файл.
- Путь: `/ext/apps_data/gotchiflip/pcap/`.
- Конвертация: `hcxpcapngtool -o out.hc22000 file.pcap` на ПК.

## 10. UART и пропускная способность

- 115200 8N1 → ~11.5 КБ/с на линии.
- base64 → ~8.6 КБ/с payload.
- `FRAME` с кадром 512 Б → ~740 Б строки.
- EAPOL редки; beacons только AP интереса. В плотном эфире возможны потери —
  счётчик `dropped` в `STATUS`, при необходимости повышаем фильтрацию
  (только target/HS) или переходим на 460800/921600 после проверки линии.

## 11. Риски

| Риск | Мера |
|---|---|
| Просадка питания при Wi-Fi TX/deauth | конденсатор 470–1000 мкФ, стресс-тест, при необходимости LDO |
| Конфликт с USB-UART на GPIO1/3 | при работе USB ESP32 отключить; UART0 только для Flipper |
| Переполнение UART в плотном эфире | фильтр, очередь, `dropped`, лимит beacon |
| Пропуск EAPOL из-за hop | dwell 400 мс, «залипание» на канале при активности |
| Momentum API | сборка ufbt, проверка на устройстве, при необходимости SDK Momentum |
| Blacklist не покрывает чужие сети | strict + ARM + TTL; предупреждение в UI |
| Потеря PCAP при закрытом FAP | явно показывать «REC ONLY WHILE APP OPEN» |
| WPA3/SAE | не поддерживаем в MVP, помечать в списке |

## 12. Этапы

| Этап | Содержание | Критерий |
|---|---|---|
| **M0** | Каркас, docs, решения, ufbt | проект собирается, вопросы закрыты |
| **M1** | UART 115200, STATUS, AP list, PCAP writer на Flipper | список AP и пустой PCAP на SD |
| **M2** | EAPOL/PMKID + FRAME/base64 | handshake виден в Wireshark/hcxtools |
| **M3** | UI screens, blacklist, настройки | полный проход по экранам |
| **M4** | Manual attack + confirm + TTL | deauth только после ARM, STOP работает |
| **M5** | Auto Passive/Active | активный режим бьёт только AP с клиентами вне blacklist |
| **M6** | Полировка, документация, релиз | инструкция «прошивка → hashcat» |

## 13. Открытые пункты

1. Сборка под Momentum: проверить API и версию FAP.
2. Реальный throughput 115200 на припаянных проводах.
3. FCS в кадрах ESP32 — проверить и при необходимости вырезать.
4. Точность timestamps PCAP (RTC vs uptime).
5. Поведение deauth по клиентам: per-client vs broadcast fallback.
6. Автостарт REC при открытии FAP (предложение: да, с тумблером в Settings).
