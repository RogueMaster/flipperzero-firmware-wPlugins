# Prompt — Session B: Flipper FAP (Momentum)

> Скопировать целиком в новую сессию. Модель: см. рекомендации в чате.
> Рабочий каталог: `D:\Projects\pwna_flipper\flipper-pwnagotchi-esp32`

---

Ты — senior разработчик Flipper Zero FAP (C, Furi, Momentum, ufbt),
с опытом SD/PCAP, base64 и многоэкранного UI. Работай в
`D:\Projects\pwna_flipper\flipper-pwnagotchi-esp32`.

## 0. Границы

- Меняй только `flipper_app/**`.
- **Не меняй** `firmware/**`, `docs/DECISIONS.md`, `docs/ARCHITECTURE.md`,
  `docs/PROTOCOL.md`, `docs/HANDOFF.md`.
- Если протокол/API противоречат — **остановись** и напиши отчёт.
- Не коммить и не инициализировать git без просьбы.

## 1. Прочитай перед кодом

1. `docs/DECISIONS.md`.
2. `docs/ARCHITECTURE.md`.
3. `docs/PROTOCOL.md` — контракт с ESP32.
4. `docs/HANDOFF.md`, раздел 5 — бриф и долги.
5. `flipper_app/application.fam` и текущие `flipper_app/src/*`.

## 2. Окружение

- Flipper: **Momentum** уже установлен.
- `ufbt` установлен в `.venv` проекта: `.venv\Scripts\ufbt.exe`
  (ufbt 0.2.6, SDK 1.4.3). Сборка из `flipper_app`:
  `..\.venv\Scripts\ufbt.exe`.
- Если ufbt/SDK не совместим с Momentum — зафиксируй точную ошибку и
  предложи вариант (SDK Momentum / версия API), не меняя архитектуру.
- UI — **English**. Документация — русская. Без кириллицы в FAP.

## 3. Железо и инварианты

- Flipper USART: GPIO13 (TX) / GPIO14 (RX), 3.3 В, **115200 8N1**.
- ESP32: WROOM-32, PCAP на **SD Flipper**, своего хранилища у ESP32 нет.
- Захват только при открытом FAP; при выходе PCAP закрывается.
- Строка UART ≤ **768 байт**; кадр ≤ **512 байт**.
- PCAP: linktype **127 (radiotap)**, radiotap 13 байт, EAPOL + beacons
  AP интереса.
- Strict по умолчанию; deauth/attack — только после подтверждения,
  `STRICT OFF` + `ARM 300`, TTL 5 минут.
- Blacklist = полностью игнорировать BSSID (не показывать, не писать,
  не атаковать). Хранится на SD Flipper, синхронизируется в ESP32.
- Auto Active — только AP с клиентами вне blacklist; требует ARM.
- Не отправлять `ATTACK`/`AUTO ACTIVE` без явного действия пользователя.

## 4. Что реализовать

### 4.1 `pwn_uart.*`

- `furi_hal_serial_control_acquire(FuriHalSerialIdUsart)`, init 115200.
- RX через `furi_hal_serial_async_rx_start` + stream buffer.
- Отдельный поток: сборка строк до 768, discard при переполнении,
  callback/очередь в протокол.
- TX под mutex, `\n` в конце.
- Корректный stop/deinit/release при выходе.
- Если порт занят — показать ошибку, не падать.

### 4.2 `pwn_protocol.*`

Разобрать все события и обновить state:

```text
RDY fw=... board=wroom32 proto=1
STATUS ch= scan= mode= strict= armed= arm_ttl= target= aps= clients=
       hs= pmkid= deauths= dropped= oversize= txq= rssi= mood= bl= fw=
AP bssid=... ssid=<base64> ch=... rssi=... sec=... clients=...
FRAME ts=... ch=... rssi=... len=... data=<base64>
HS bssid=... sta=... ch=... msg=... pmkid=...
PMKID bssid=... ch=...
ATTACK state=on|off bssid=... ttl=... sent=... reason=...
BL item=...
RSP ... / ERR code=... / LOG msg=...
```

- Неизвестные ключи/события игнорировать, не падать.
- `FRAME`: base64 decode, проверить `len`, передать в PCAP-worker.
- `AP`: обновить таблицу; `ssid=""` → hidden.
- `STATUS`: обновить лицо/mood/mode/канал/счётчики/связь.
- Link timeout 5 с → `----`, но не выходить из приложения.
- Логи — кольцевой буфер, без блокировки GUI.

### 4.3 `pwn_pcap.*`

- Открыть файл в `/ext/apps_data/gotchiflip/pcap/` (создать каталог).
- Имя: `hs_YYYYMMDD_HHMMSS_<rand>.pcap` по RTC; если RTC невалиден —
  uptime + random.
- Global header: magic `0xa1b2c3d4`, version 2.4, snaplen 65535,
  linktype 127. Писать little-endian.
- Record: `ts_sec, ts_usec, incl_len, orig_len`, затем radiotap + frame.
- Radiotap 13 байт:
  - version 0, pad 0, len 13, present `0x28` (channel + dBm signal);
  - freq по каналу (2.4 ГГц), flags `0x0080`, signal int8.
- Время: ESP присылает `ts` в ms uptime; на приёме пересчитать в epoch
  по RTC Flipper; при невалидном RTC — монотонное время.
- Ротация по **64 МБ**: закрыть, открыть новый файл.
- Flush каждые 16 кадров или раз в секунду; на выходе — flush+close.
- Не писать SD из GUI-потока. Сделать отдельный PCAP-worker:
  `FuriThread` + очередь (например, 16 кадров), чтобы UART-поток не
  блокировался на медленной SD.
- Ошибки SD/открытия — в лог и на экран, без падения.

### 4.4 `pwn_blacklist.*`

- Файл `/ext/apps_data/gotchiflip/blacklist.txt`, по одному BSSID на строку.
- Load при старте; Save после изменений (add/del/clear).
- `contains`, `add`, `remove`, `clear`, `count`, `at(index)`.
- При старте FAP: `BL CLEAR`, затем `BL ADD bssid=...` для каждого.
  Только после этого `SCAN START` / `AUTO ...`.
- При добавлении из Target: сразу убрать AP из локального списка,
  отправить `BL ADD`, сохранить файл.
- Blacklist не должен позволять `ATTACK` по этому BSSID.

### 4.5 `pwn_state.*`

- Общее состояние под `FuriMutex` (recursive, если нужно).
- Кольцевой лог (≥32 строк).
- AP list: до 32 записей; поля SSID/BSSID/ch/RSSI/security/clients/captured.
- Aging: если по AP не было события >15 с — удалить.
- Сортировка по RSSI для отображения.
- Счётчики HS/PMKID/deauths/dropped/oversize/txq.
- Флаги: link, scanning, mode, strict, armed, rec.

### 4.6 UI (`pwn_ui.*`, `pwnagotchi_app.c`)

English UI, кнопки: Up/Down — навигация, Left/Right — вкладки/страницы,
OK — выбрать, Back — назад/выход.

Экраны:

1. **Main**
   - лицо по mood (`bored/lonely/happy/excited/angry/sleeping`), ASCII;
   - mode: `IDLE / AUTO-P / AUTO-A / ATTACK`;
   - CH, HS, PMKID, LINK/----, REC, dropped.
2. **AP list**
   - SSID или `<hidden>`, BSSID, CH, RSSI, sec, clients;
   - прокрутка; OK → Target; Back → Main.
3. **Target**
   - выбранный AP; `Attack` / `Stop` / `Blacklist` / `Back`;
   - показать `captured` и `blacklisted`.
4. **Settings**
   - Auto: `Off / Passive / Active`;
   - Strict: on/off;
   - Hop: on/off;
   - Channel: 1..13;
   - REC: on/off (старт нового PCAP / стоп);
   - Clear blacklist.
5. **Blacklist**
   - список; Delete selected; Clear; Back.
6. **Log**
   - последние события/ошибки.
7. **Confirm dialog**
   - текст: `Arm deauth for 5 min?` и предупреждение;
   - OK → отправить `STRICT OFF`, `ARM 300`, затем `ATTACK ...` или
     `AUTO ACTIVE`;
   - Cancel → Back.
   - Для `AUTO ACTIVE` — отдельное подтверждение.

Startup sequence (после UART init):

```text
PING
VERSION
BL CLEAR
BL ADD <каждый сохранённый>
SCAN START
AUTO PASSIVE
STATUS
```

- По умолчанию strict=on; auto passive; REC=on.
- Если ARM истёк (`arm_ttl=0`, `armed=0`) — сбросить локальный armed
  и показать `arm expired`.
- `STOP` отправлять при выходе из Target/остановке атаки.
- При выходе: `STOP`, `DISARM`, `SCAN STOP`, закрыть PCAP, освободить UART.

### 4.7 `application.fam`

- appid/entry_point сохранить (`pwnagotchi`, `pwnagotchi_app`).
- stack_size с запасом (6–8 КБ для app).
- `requires=["gui"]`, sources корректные.
- Версия/описание обновить, без изменения appid.

## 5. Конкурентность и память

- UART-поток: парсинг строк, обновление state, постановка кадров в очередь.
- PCAP-worker: base64 decode + SD write; не блокирует UART.
- GUI: только чтение state и `view_port_update`.
- Все общие данные — под mutex; не держать mutex во время SD I/O.
- Буферы фиксированные; строка 768, кадр 512, base64 ~684.
- Стеки: UART 4 КБ, PCAP 4 КБ; app 6–8 КБ. Проверить на устройстве.

## 6. Сборка и проверка

```bash
cd flipper_app
..\.venv\Scripts\ufbt.exe
```

- Исправить все ошибки сборки; предупреждения — по возможности.
- Проверить `.fap` в `dist/`.
- Если есть Flipper — `ufbt launch`; если нет, указать, что не проверено.
- Проверить сценарии:
  - старт без ESP32 (link ----, без падений);
  - AP list при живом ESP32;
  - запись PCAP и открытие в Wireshark;
  - blacklist: add → AP исчез, после перезапуска сохранился;
  - Attack: strict блокирует, confirm/ARM работает, Stop работает;
  - выход из FAP закрывает PCAP.

## 7. Definition of Done

- [ ] `ufbt` собирает `.fap` без ошибок.
- [ ] FAP запускается на Momentum (или зафиксирована точная ошибка API).
- [ ] UART 115200, строки 768, link timeout.
- [ ] AP list обновляется и прокручивается.
- [ ] PCAP на SD: header/records/radiotap корректны, файл читается Wireshark.
- [ ] Blacklist сохраняется и синхронизируется.
- [ ] Attack/Stop/ARM/TTL работают по протоколу.
- [ ] PCAP закрывается при выходе; нет утечек/падений.
- [ ] Отчёт: файлы, сборка, проверки, известные ограничения.

## 8. Формат отчёта

1. Что сделано.
2. Изменённые/добавленные файлы.
3. Результат сборки ufbt (успех/ошибки), путь к `.fap`.
4. Проверка на Momentum (если была) / что не проверено.
5. Отклонения от PROTOCOL.md — с обоснованием.
6. Известные ограничения и следующие шаги.
