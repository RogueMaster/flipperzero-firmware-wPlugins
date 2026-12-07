# Тестирование на железе (Session C)

Цель: проверить связку **Flipper Zero (Momentum) + ESP32-WROOM-32**,
UART 115200, захват EAPOL/PMKID, PCAP на SD Flipper, blacklist и deauth.

> Использовать только свои сети или сети с письменным разрешением.

## 0. Подготовка

- [ ] ESP32-WROOM-32 прошита: `pio run -d firmware -e esp32dev -t upload`
      (USB; UART к Flipper лучше отключить на время прошивки).
- [ ] На Flipper установлен Momentum; FAP: `flipper_app/dist/pwnagotchi.fap`.
- [ ] SD Flipper отформатирована, есть свободное место.
- [ ] Провода UART короткие, GND общий, 3.3V.
- [ ] На 3.3V ESP32 стоит конденсатор 470–1000 мкФ (рекомендуется).

## 1. Сборка и установка

```powershell
# ESP32
.\.venv\Scripts\pio.exe run -d firmware -e esp32dev -t upload

# FAP
cd flipper_app
..\.venv\Scripts\ufbt.exe
# скопировать dist\pwnagotchi.fap на SD: /ext/apps/GPIO/
```

## 2. Первый запуск

Ожидаемо:

- [ ] ESP32 стартует, не перезагружается.
- [ ] FAP открывается на Momentum.
- [ ] В логе: `uart ready 115200`, затем `link up`.
- [ ] Main: `LINK`, лицо, `AUTO-P`, канал, `HS:0 PK:0`.
- [ ] На SD появился `/ext/apps_data/gotchiflip/pcap/*.pcap`.

Если `----`:
1. Проверить TX/RX (Flipper TX→ESP RX, ESP TX→Flipper RX).
2. Проверить GND.
3. Проверить, что ESP прошит и стартует.
4. Если всё равно нет связи — проверить пайку, GND и TX/RX местами. 460800/921600 включать только после стабильной работы на 115200.

## 3. AP list

- [ ] `OK` на Main открывает список AP.
- [ ] Видны SSID (или `<hidden>`), RSSI, канал.
- [ ] Список прокручивается, обновляется.
- [ ] Сети из blacklist отсутствуют.

## 4. PCAP

- [ ] При активном трафике файл растёт.
- [ ] Скопировать `.pcap` на ПК, открыть Wireshark:
  - [ ] linktype 127 / radiotap;
  - [ ] кадры 802.11 читаются;
  - [ ] EAPOL присутствует;
  - [ ] timestamps выглядят разумно (RTC) или 1970+uptime (fallback).
- [ ] `hcxpcapngtool -o test.hc22000 test.pcap`:
  - [ ] создаётся hc22000;
  - [ ] hashcat видит handshake/PMKID.

> FCS: на WROOM-32 драйвер включает 4-байтовый FCS в `sig_len`/payload.
> `PWNA_STRIP_FCS=1` уже включён и проверен на PCAP; при смене core/драйвера
> перепроверить, иначе EAPOL в PCAP будет на 4 байта длиннее.

## 5. Handshake/PMKID

- [ ] На своей AP выполнить подключение клиента (для 4-way).
- [ ] В логе FAP появляется `HS ...`.
- [ ] В PCAP есть M1–M4; `hcxpcapngtool` находит handshake.
- [ ] Для PMKID: AP, поддерживающая PMKID, M1 с KDE; в логе `PMKID`.
- [ ] Счётчики `HS`/`PK` растут.

Если PMKID не находится:
- проверить, что это M1 (`msg=1`);
- проверить смещения: Key Data Length — 97, Key Data — 99 (не 81/83);
- проверить, не обрезан ли кадр >512.

## 6. Blacklist

- [ ] Target → `BLACK`: AP исчезает из списка.
- [ ] На SD появился `/ext/apps_data/gotchiflip/blacklist.txt` (bssid + имя).
- [ ] Перезапустить FAP: BSSID снова синхронизирован, AP не появляется.
- [ ] `BLACK` повторно (UNBL) возвращает AP после следующего beacon.
- [ ] Blacklist BSSID не попадает в PCAP.

## 7. Strict / ARM / attack

- [ ] По умолчанию `STRICT ON`.
- [ ] Попытка `ATTACK` при strict → `ERR code=strict` в логе.
- [ ] Target → Attack → confirm: уходит `STRICT OFF`, `ARM 300`, `ATTACK`.
- [ ] В `STATUS`: `armed=1`, `mode=manual_attack`, `target=<bssid>`.
- [ ] Deauth идёт burst'ами, `deauths` растёт, `ATTACK state=on`.
- [ ] `STOP` немедленно прекращает deauth; `mode` возвращается в `auto_passive`.
- [ ] Через 5 минут ARM истекает: `armed=0`, атака остановлена.
- [ ] При `STRICT ON` атака останавливается, ARM сбрасывается.

## 8. Auto Passive / Active

- [ ] Settings → Auto Passive: скан/hop/PCAP без deauth.
- [ ] Settings → Auto Active → confirm: strict off, ARM, auto active.
- [ ] Атакуются только AP с `clients>0`, вне blacklist, не pure WPA3.
- [ ] После capture Auto Active переходит к следующей AP.
- [ ] `STOP` останавливает auto active, но скан продолжается.
- [ ] При истечении ARM auto active останавливается.

## 9. Стресс 30 минут

- [ ] Нет перезагрузок ESP32 (питание).
- [ ] Нет падений FAP.
- [ ] `dropped`/`oversize` не растут бесконечно.
- [ ] SD не переполнена; ротация 64 МБ работает.
- [ ] Температура ESP32/Flipper в норме.
- [ ] После выхода FAP файл закрыт, `furi_hal_serial` освобождён.

## 10. Отчёт

Зафиксировать:

- версия FAP/ESP32, настройки (`strict`, hop, channel);
- `STATUS` до/после;
- путь к PCAP и результат `hcxpcapngtool`;
- `dropped/oversize`;
- проблемы питания/UART;
- что пришлось менять (FCS, baud).

## 11. Troubleshooting

### `ufbt: missing manifest (application.fam)`

Запускать из каталога приложения, не из корня:

```powershell
cd D:\Projects\pwna_flipper\flipper-pwnagotchi-esp32\flipper_app
..\.venv\Scripts\ufbt.exe launch
```

### `Application "Pwnagotchi Link" has to be closed manually`

Flipper не даёт перезапустить FAP поверх работающего. Нажать **Back**
на Flipper, затем снова открыть приложение или повторить `ufbt launch`.

### `pio` зависает на `tool-mklittlefs` / `tool-mkfatfs`

Установить недостающие инструменты вручную из каталога `firmware`:

```powershell
cd firmware
..\.venv\Scripts\pio.exe pkg install --tool platformio/tool-mklittlefs@1.203.210628
..\.venv\Scripts\pio.exe pkg install --tool platformio/tool-mkfatfs@2.0.1
```

После этого `pio run -t upload` работает. Резервный путь — прямой `esptool`:

```powershell
$esptool = "$env:USERPROFILE\.platformio\packages\tool-esptool\esptool.exe"
$fw = "firmware\.pio\build\esp32dev"
$bootapp = "$env:USERPROFILE\.platformio\packages\framework-arduinoespressif32\tools\partitions\boot_app0.bin"
& $esptool --chip esp32 --port COM4 --baud 460800 write-flash -z `
  --flash-mode dio --flash-freq 40m --flash-size 4MB `
  0x1000 "$fw\bootloader.bin" 0x8000 "$fw\partitions.bin" `
  0xe000 "$bootapp" 0x10000 "$fw\firmware.bin"
```

### Порты

- **COM3** — Flipper (VID:PID `0483:5740`).
- **COM4** — ESP32 (`CP210x`, VID:PID `10C4:EA60`).

Проверка:

```powershell
.\.venv\Scripts\pio.exe device list
```

