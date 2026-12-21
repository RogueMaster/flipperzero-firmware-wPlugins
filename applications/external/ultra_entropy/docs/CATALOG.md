# Публикация в Flipper Apps Catalog

Правила: https://github.com/flipperdevices/flipper-application-catalog/blob/main/documentation/Contributing.md

## Что уже готово

- `application.fam`: appid `ultra_entropy`, категория `Tools`, версия и короткое описание.
- Иконка 10x10, 1 бит: `ultra_entropy.png`.
- Описание для каталога: `docs/README.md`, changelog: `docs/changelog.md` (в формате каталога, `vX.Y:`).
- Открытая лицензия: MIT. Словарь EFF для diceware — CC BY 3.0 US, указан в описании.
- Сборка через uFBT на SDK release и rc без предупреждений (CI).
- Шаблон манифеста: `catalog/manifest.yml`.
- Радио только принимает, на передачу ничего не включается.

## Что нужно сделать

1. Проверить приложение на реальном Flipper.
2. Заменить снимки в `screenshots/`. Сейчас там картинки из эмулятора экранов (`make screens`, масштаб 4), а каталог требует снимки из qFlipper без изменения размера и формата. Снять в qFlipper те же экраны, положить под теми же именами (`main.png`, `usb_stream.png`, `key.png`, `password.png`, `diceware.png`, `dice.png`, `wifi_board.png`), закоммитить и запушить. Первый снимок показывается в превью.
3. Проверить, что appid `ultra_entropy` ещё не занят в каталоге (папки `applications/*/ultra_entropy`).
4. Сделать форк `flipperdevices/flipper-application-catalog`, ветку `<username>/ultra_entropy_<версия>`.
5. Скопировать `catalog/manifest.yml` в `applications/Tools/ultra_entropy/manifest.yml`, вписать полный SHA коммита в `main`, с которого собирать.
6. Проверить бандлером в корне форка:

       python3 -m venv venv && source venv/bin/activate
       pip install -r tools/requirements.txt
       export UFBT_HOME="$PWD/venv/ufbt" && ufbt update
       python3 tools/bundle.py --nolint applications/Tools/ultra_entropy/manifest.yml bundle.zip

7. Открыть PR по шаблону. Модерация обычно 1–2 рабочих дня.

Каждое обновление в каталоге требует новой, большей версии в `fap_version`.

## Что учтено

- Прошивка для Wi-Fi платы в каталог не попадает (каталог раздаёт только `.fap`); описание ссылается на репозиторий.
- Приложение работает на голом Flipper, платы необязательны.
