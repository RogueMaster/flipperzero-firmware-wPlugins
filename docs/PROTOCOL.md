# UART-протокол (v1)

> Зафиксирован под WROOM-32 + Flipper. Транспорт: **115200 8N1**.
> Реализация должна следовать этому документу; изменения — через новую версию.

## 1. Транспорт

| Параметр | Значение |
|---|---|
| Линии | Flipper `GPIO13 (TX)` → ESP32 `GPIO3 (RX0)`; ESP32 `GPIO1 (TX0)` → Flipper `GPIO14 (RX)`; общий GND |
| Уровни | 3.3 В |
| Формат | 8N1, без flow control |
| Скорость | **115200** (базовая; 460800/921600 — после проверки линии) |
| Кодировка | ASCII; бинарные данные (SSID, кадры) — base64 |
| Максимальная строка | **768 байт** |

Flipper — хост: при открытии FAP синхронизирует blacklist и запускает скан.
ESP32 может слать асинхронные события (`AP`, `FRAME`, `HS`, `PMKID`, `STATUS`).

## 2. Кадрирование

- Одно сообщение = одна строка, оканчивающаяся `\n`.
- `\r` игнорируется; пустые строки игнорируются.
- Формат: `VERB [key=value ...]`
  - `VERB` — заглавные латинские буквы/цифры/`_`;
  - ключи — строчные, значения — без пробелов;
  - порядок ключей не важен.
- Строка длиннее 768 байт отбрасывается (см. `ERR code=oversize` на стороне
  отправителя; получатель просто ресинхронизируется по `\n`).
- Base64 — стандартный алфавит с padding `=`, без пробелов.

## 3. Команды Flipper → ESP32

| Команда | Ответ | Назначение |
|---|---|---|
| `PING` | `PONG` | проверка связи |
| `VERSION` | `RDY ...` | версия/плата/протокол |
| `STATUS` | `STATUS ...` | снимок состояния |
| `SCAN START` | `RSP SCAN state=on` | запустить promiscuous scan |
| `SCAN STOP` | `RSP SCAN state=off` | остановить скан и захват |
| `CHANNEL 6` | `RSP CHANNEL n=6` | фиксировать канал, hop off |
| `HOP ON` / `HOP OFF` | `RSP HOP state=on` | авто-hop 1..13 |
| `STRICT ON` / `STRICT OFF` | `RSP STRICT state=on` | запрет/разрешение deauth |
| `ARM 300` | `RSP ARM state=on ttl=300` | открыть окно deauth на N секунд |
| `DISARM` | `RSP ARM state=off` | закрыть окно, остановить атаку |
| `ATTACK bssid=... [ttl=300]` | `RSP ATTACK state=on ...` | атаковать выбранный BSSID |
| `STOP` | `RSP ATTACK state=off` | остановить атаку/active auto |
| `AUTO OFF` | `RSP AUTO state=off` | выключить авто-режим |
| `AUTO PASSIVE` | `RSP AUTO state=passive` | авто-скан без deauth |
| `AUTO ACTIVE [ttl=300]` | `RSP AUTO state=active` | авто-атака AP с клиентами вне blacklist |
| `BL ADD bssid=...` | `RSP BL state=on count=N` | добавить в blacklist |
| `BL DEL bssid=...` | `RSP BL state=off count=N` | удалить |
| `BL CLEAR` | `RSP BL count=0` | очистить |
| `BL LIST` | `BL item=...` × N, затем `RSP BL count=N` | список |
| `MOOD` | `MOOD name=happy` | текущее настроение |

Правила:

- `ATTACK` и `AUTO ACTIVE` требуют `strict=0` и активного `ARM`; иначе
  `ERR code=strict` / `ERR code=not_armed`.
- `ATTACK` по BSSID из blacklist → `ERR code=blacklisted`.
- `ARM` автоматически истекает; `STATUS.arm_ttl` показывает остаток.
- `STOP` останавливает и manual attack, и auto active, но не выключает скан.

## 4. События ESP32 → Flipper

| Событие | Когда |
|---|---|
| `RDY` | после загрузки |
| `STATUS` | раз в секунду и по запросу |
| `AP` | новый AP / изменение RSSI/SSID/клиентов / периодический refresh |
| `FRAME` | отфильтрованный кадр для PCAP |
| `HS` | увидели EAPOL-сообщение |
| `PMKID` | нашли PMKID в M1 |
| `ATTACK` | изменение состояния атаки (включая burst/stop) |
| `BL` | ответ на `BL LIST` |
| `LOG` | отладочное сообщение |
| `ERR` | ошибка |

### 4.1 `STATUS`

```text
STATUS ch=6 scan=1 mode=auto_passive strict=1 armed=0 arm_ttl=0 \
target=- aps=12 clients=5 hs=3 pmkid=1 deauths=0 dropped=0 oversize=0 txq=0 \
rssi=-60 mood=happy bl=2 fw=0.2.0-dev
```

| Ключ | Значение |
|---|---|
| `ch` | текущий канал 1..13 |
| `scan` | 0/1 |
| `mode` | `idle`, `auto_passive`, `auto_active`, `manual_attack` |
| `strict` | 0/1 |
| `armed` | 0/1 |
| `arm_ttl` | секунд до авто-отключения deauth |
| `target` | BSSID атаки или `-` |
| `aps` | число AP в таблице |
| `clients` | число известных клиентов |
| `hs` | всего handshake-событий |
| `pmkid` | всего PMKID |
| `deauths` | всего отправленных deauth-кадров |
| `dropped` | отброшено кадров (очередь/нет FAP) |
| `oversize` | кадров больше 512 байт |
| `txq` | текущая глубина очереди на отправку |
| `rssi` | последний RSSI |
| `mood` | `bored`, `lonely`, `happy`, `excited`, `angry`, `sleeping` |
| `bl` | размер blacklist |

### 4.2 `AP`

```text
AP bssid=aa:bb:cc:dd:ee:ff ssid=VGVzdE5ldA== ch=6 rssi=-55 sec=wpa2 clients=2
```

| Ключ | Значение |
|---|---|
| `bssid` | MAC AP |
| `ssid` | base64 SSID; пустая строка для hidden |
| `ch` | канал |
| `rssi` | dBm |
| `sec` | `open`, `wep`, `wpa`, `wpa2`, `wpa3`, `wpa2/wpa3` |
| `clients` | число клиентов, замеченных за последние 60 с |

`AP` не отправляется для BSSID из blacklist.

### 4.3 `FRAME`

```text
FRAME ts=123456 ch=6 rssi=-55 len=234 data=...
```

- `ts` — миллисекунды uptime ESP32.
- `len` — длина сырого 802.11 кадра (без radiotap), ≤ 512.
- `data` — base64 ровно `len` байт.
- Flipper сам добавляет radiotap (13 байт) и пишет PCAP-запись.
- Кадры > 512 байт не отправляются; растёт `STATUS.oversize`.
- В PCAP попадают:
  - все EAPOL-кадры;
  - beacons/probe responses только для AP интереса
    (был EAPOL или BSSID выбран целью).

### 4.4 `HS` / `PMKID`

```text
HS bssid=aa:bb:cc:dd:ee:ff sta=11:22:33:44:55:66 ch=6 msg=2 pmkid=0
PMKID bssid=aa:bb:cc:dd:ee:ff ch=6
```

`HS` — информационное событие для UI/лога. PCAP формируется из `FRAME`.

### 4.5 `ATTACK`

```text
ATTACK state=on bssid=aa:bb:cc:dd:ee:ff ttl=287 sent=3
ATTACK state=off reason=stopped
ATTACK state=off reason=ttl
```

### 4.6 `BL`

```text
BL item=aa:bb:cc:dd:ee:ff
BL item=11:22:33:44:55:66
RSP BL count=2
```

## 5. Ошибки

| Код | Значение |
|---|---|
| `strict` | deauth запрещён strict-режимом |
| `not_armed` | нет активного ARM |
| `blacklisted` | BSSID в blacklist |
| `not_found` | AP/BSSID не найден |
| `bad_arg` | неверный аргумент |
| `unknown_verb` | неизвестная команда |
| `busy` | занято (например, идёт смена режима) |
| `wifi` | ошибка Wi-Fi |
| `oversize` | строка/кадр слишком велик |

## 6. Сценарии

### 6.1 Открытие FAP

```text
F: PING
E: PONG
F: VERSION
E: RDY fw=0.2.0-dev board=wroom32 proto=1
F: BL CLEAR
E: RSP BL count=0
F: BL ADD bssid=aa:bb:cc:dd:ee:ff
E: RSP BL state=on count=1
F: SCAN START
E: RSP SCAN state=on
F: AUTO PASSIVE
E: RSP AUTO state=passive
E: AP bssid=... ssid=... ch=6 rssi=-55 sec=wpa2 clients=1
E: STATUS ch=6 scan=1 mode=auto_passive ...
```

### 6.2 Manual attack

```text
F: STRICT OFF
E: RSP STRICT state=off
F: ARM 300
E: RSP ARM state=on ttl=300
F: ATTACK bssid=aa:bb:cc:dd:ee:ff ttl=300
E: RSP ATTACK state=on bssid=aa:bb:cc:dd:ee:ff ttl=300
E: ATTACK state=on bssid=aa:bb:cc:dd:ee:ff ttl=287 sent=3
F: STOP
E: RSP ATTACK state=off
E: ATTACK state=off reason=stopped
```

### 6.3 Auto active

```text
F: STRICT OFF
E: RSP STRICT state=off
F: ARM 300
E: RSP ARM state=on ttl=300
F: AUTO ACTIVE ttl=300
E: RSP AUTO state=active
E: ATTACK state=on bssid=... ttl=298 sent=3
```

### 6.4 Захват

```text
E: FRAME ts=123456 ch=6 rssi=-55 len=234 data=...
E: HS bssid=aa:bb:cc:dd:ee:ff sta=11:22:33:44:55:66 ch=6 msg=2 pmkid=0
E: STATUS ch=6 scan=1 mode=auto_passive hs=1 ...
```

## 7. Версионирование

- `proto=1` в `RDY`.
- Новые ключи можно добавлять без смены версии; старые игнорируются.
- Неизвестные события Flipper логирует и игнорирует.
- При несовместимых изменениях — `proto=2`.
