# Solar Compass

Приложение для Flipper Zero, которое определяет стороны света по Солнцу.
Пользователь направляет стрелку на экране на Солнце, а приложение рассчитывает
азимут Солнца и рисует розу ветров. Магнитометр не используется: направление
севера получается географическим, а не магнитным.

A Flipper Zero application for finding cardinal directions using the Sun.
It uses a solar-position calculation instead of a magnetometer.

## Скриншоты

| Главное меню | Настройки |
|---|---|
| ![Main menu](docs/screenshots/01_main_menu.png) | ![Settings](docs/screenshots/02_settings.png) |

| Наведение на Солнце | Роза ветров |
|---|---|
| ![Aiming at the Sun](docs/screenshots/03_aiming.png) | ![Compass rose](docs/screenshots/04_compass_rose.png) |

| Info |
|---|
| ![Information and controls](docs/screenshots/05_info.png) |

## Возможности

- Три режима настройки координат:
  - **Максимальная** — широта, долгота и смещение UTC вручную.
  - **Средняя** — выбор региона и города из встроенного списка.
  - **Низкая** — выбор северного или южного полушария и приближённый расчёт.
- Русский и английский интерфейс.
- Роза ветров с направлением на север и курсом верхнего края Flipper.
- Предупреждение, если Солнце находится ниже горизонта.
- Регулировка яркости подсветки на экране наведения.
- Сохранение настроек на microSD.

## Где это полезно

- **В походах и путешествиях** — для быстрого определения сторон света и
  ориентирования на местности, когда видно Солнце и нужно сверить направление
  без магнитного компаса.
- **В высоких широтах,** близко к полюсам, где магнитные компасы могут работать
  ненадёжно из-за слабой горизонтальной составляющей магнитного поля и
  непредсказуемого магнитного склонения.
- **В полевой геологии и топографии** — для ориентировочной оценки географических
  азимутов направлений и элементов залегания горных пород, особенно в районах
  с неустойчивым магнитным склонением.
- **При недоступности или сбоях других средств навигации** — когда магнитный
  компас или спутниковая навигация недоступны либо дают сбой, но Flipper
  работает и Солнце видно.

Solar Compass не заменяет профессиональный геодезический инструмент. Точность
зависит от выбранного режима, правильности времени и координат, положения
устройства и качества визуального наведения на Солнце.

## Установка готового приложения

Для установки готового приложения нужны только Flipper Zero с совместимой
официальной прошивкой и microSD. Компьютерные инструменты разработчика, Python
и ufbt не требуются.

1. Скачайте [последнюю версию solar_compass.fap](https://github.com/iliakvit/solar_compass/releases/latest/download/solar_compass.fap).

2. Скопируйте готовый файл `solar_compass.fap` на microSD Flipper в папку:

   ```text
   /ext/apps/Tools/
   ```

3. На Flipper откройте **Apps → Tools → Solar Compass**.

Папку для настроек приложение создаст самостоятельно при первом сохранении.

## Сборка из исходного кода

Этот раздел нужен только для самостоятельной сборки проекта. Установите
[ufbt](https://github.com/flipperdevices/flipperzero-ufbt) и выполните в папке
проекта:

```bash
ufbt
```

Готовый файл появится в `dist/solar_compass.fap`. Его можно скопировать на
Flipper способом из предыдущего раздела.

Чтобы собрать приложение, скопировать его на подключенный Flipper и сразу
запустить, выполните:

```bash
ufbt launch
```

## Использование

1. Откройте **Настройки** и выберите режим точности.
2. Задайте координаты, город или полушарие. Кнопки **Left/Right** изменяют
   значение, **Up/Down** переключают строки.
3. Нажмите **Back**, чтобы сохранить настройки.
4. Откройте **Старт**. Положите Flipper на ровную поверхность спиной вниз,
   экраном вверх.
5. Кнопками **Left/Right** направьте стрелку на реальное Солнце. При удержании
   стрелка вращается быстрее.
6. Нажмите **OK**, чтобы увидеть розу ветров. Повторное нажатие **OK**
   возвращает на экран наведения.
7. На экране наведения **Up/Down** регулируют подсветку, **Back** возвращает
   в главное меню.

При первом запуске без сохранённой конфигурации **Старт** открывает настройки.

## Точность и ограничения

- Дата и локальное время берутся из RTC Flipper. Их нужно синхронизировать
  через qFlipper или мобильное приложение.
- В режиме точных координат часовой пояс задаётся вручную в диапазоне
  от UTC−12 до UTC+14.
- Координаты и часовые пояса городов хранятся в приложении. Переход на летнее
  время автоматически не учитывается.
- Режим полушария использует упрощённую модель: около 15° в час от солнечного
  полудня. Ошибка может составлять десятки градусов, поэтому на розе показывается
  предупреждение «Примерный режим».
- Точность результата также зависит от визуального наведения на Солнце и положения
  устройства. Не смотрите на Солнце напрямую.
- Приложение показывает географический север. Показания магнитного компаса могут
  отличаться из-за магнитного склонения и помех.

Настройки сохраняются в:

```text
/ext/apps_data/solar_compass/config.txt
```

## Проверки

```bash
python3 -m unittest discover -s tests -v
ufbt
```

Тесты сравнивают C-реализацию солнечного расчёта с контрольными точками NOAA,
проверяют преобразование времени, ориентацию розы и приближённую модель.

## Структура проекта

- `solar_compass.c` — состояние приложения и обработка кнопок.
- `sun.c`, `sun.h` — расчёт положения Солнца.
- `cities.c`, `cities.h` — встроенная таблица городов.
- `config.c`, `config.h` — загрузка и сохранение настроек.
- `ui.c`, `ui.h` — отрисовка экранов.
- `i18n.c`, `i18n.h` — строки русского и английского интерфейса.
- `cyrillic_font.c` — кириллический шрифт u8g2.
- `tests/`, `tools/solar_reference.py` — проверки и эталонный расчёт.

## English

### Features

- **Maximum accuracy:** manual latitude, longitude, and UTC offset.
- **Medium accuracy:** built-in region and city list.
- **Low accuracy:** northern/southern hemisphere and an approximate solar model.
- Russian and English UI, compass rose, backlight control, and persistent settings.
- No magnetometer is used; the result points to geographic north.

### Where it is useful

- **Hiking and travelling** for quickly finding cardinal directions and
  orienting yourself outdoors when the Sun is visible and you want to check a
  direction without a magnetic compass.
- **At high latitudes,** where magnetic compasses can be unreliable because of
  the weak horizontal component of the magnetic field and variable declination.
- **In field geology and topography** for approximate geographic azimuths,
  including the orientation of rock bedding, especially where magnetic
  declination is unstable.
- **When other navigation aids are unavailable or malfunctioning,** provided
  that the Flipper is working and the Sun is visible.

Solar Compass is not a substitute for professional surveying equipment. Its
accuracy depends on the selected mode, correct time and coordinates, device
positioning, and visual aiming at the Sun.

### Installing the ready-to-use app

You only need a Flipper Zero with a compatible official firmware and a microSD
card. Download the [latest solar_compass.fap](https://github.com/iliakvit/solar_compass/releases/latest/download/solar_compass.fap)
and copy it to `/ext/apps/Tools/` on the Flipper, then open
**Apps → Tools → Solar Compass**. No development tools, Python, or ufbt
installation is required.

### Building from source

This section is only for developers building the project themselves. Install
[ufbt](https://github.com/flipperdevices/flipperzero-ufbt), then run:

```bash
ufbt
```

The resulting file is `dist/solar_compass.fap`. To build, copy it to a connected
Flipper, and launch it in one step, run:

```bash
ufbt launch
```

### Controls

Use **Settings** to select an accuracy mode and enter its parameters. **Left/Right**
change values, **Up/Down** select rows, and **Back** saves the configuration.

In **Start**, place the Flipper flat with its screen facing up. Aim the arrow at
the Sun with **Left/Right** and press **OK** to display the compass. Press **OK**
again to adjust the aim. **Up/Down** control the backlight on the aiming screen.

### Limitations

Keep the Flipper RTC synchronized. City UTC offsets are fixed and do not include
automatic daylight-saving changes. Hemisphere mode is deliberately approximate
and may be off by tens of degrees. Aiming accuracy and device positioning also
affect the result. Do not look directly at the Sun.

Configuration is stored at `/ext/apps_data/solar_compass/config.txt`.
