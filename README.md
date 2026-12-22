# Text Editor для Flipper Zero

[English version below](#text-editor-for-flipper-zero)

Создание, просмотр и правка файлов прямо на Flipper Zero, без компьютера и телефона: как текст и как HEX.

<table>
<tr><th>Старт</th><th>Просмотр</th></tr>
<tr>
<td><img src="assets/screen_start.png" width="300" alt="Стартовый экран"></td>
<td><img src="assets/screen_view.png" width="300" alt="Просмотр"></td>
</tr>
<tr><th>Правка текста</th><th>HEX</th></tr>
<tr>
<td><img src="assets/screen_edit.png" width="300" alt="Правка текста"></td>
<td><img src="assets/screen_hex.png" width="300" alt="HEX"></td>
</tr>
</table>

## Возможности

- Открывает файлы любого типа с SD-карты, размером до 2 ГБ: файл читается частями, а не целиком.
- Создаёт новые файлы.
- Показывает текст (латиница и кириллица в UTF-8) или байты в HEX с адресом и символами.
- Правит и текст, и байты. Клавиатура своя, со всеми знаками препинания.
- Перед выходом предлагает сохранить изменения или отказаться от них.
- Если размер файла изменился, сначала записывает полную копию рядом и только потом заменяет исходный файл.

## Установка

Нужна прошивка [Unleashed](https://github.com/DarkFlippers/unleashed-firmware) с API 88.x (проверено сборкой для unlshd-098).

1. Скачайте [`text_editor.fap`](https://github.com/Rodov/FlipperZero-Text_Editor/releases/latest/download/text_editor.fap) последней версии. Все версии и список изменений - в [Releases](https://github.com/Rodov/FlipperZero-Text_Editor/releases).
2. Скопируйте его на SD-карту в папку `apps/Tools`.
3. На Flipper откройте **Apps → Tools → TXT editor**.

## Управление

| Режим | Стрелки | OK | Удержание OK | Назад |
|---|---|---|---|---|
| Стартовый экран | Влево - инструкция, Вправо - новый файл | Выбор файла | - | Выход |
| Список файлов | Вверх/Вниз - выбор, Влево - на уровень выше, Вправо - войти в папку | Открыть выбранный файл | - | Стартовый экран |
| Папка нового файла | То же | Создать файл в открытой папке | - | Стартовый экран |
| Имя нового файла | Выбор клавиши | Как при вводе текста, `OK` на клавиатуре - создать | Заглавная буква, `DEL` - удалять символы перед курсором | Выбор папки |
| Просмотр | Вверх/Вниз - строка, Влево/Вправо - страница | Правка | Текст / HEX | Выбор файла |
| Правка | Перемещение курсора | Ввод | Текст / HEX | Просмотр (спросит о сохранении) |
| Ввод текста | Выбор клавиши | Напечатать, `DEL` - удалить символ после курсора | Заглавная буква, `DEL` - удалять символы перед курсором | Правка |
| Ввод в HEX | Вверх/Вниз - изменить цифру, Влево/Вправо - другая цифра | Готово | - | Правка |

- Список файлов и выбор папки в первый раз открываются с корня SD-карты, потом - с той папки, где вы были в последний раз, даже после перезапуска. Если этой папки уже нет, список начнётся с корня.
- Клавиша справа вверху переключает буквы и цифры со знаками (`123` / `abc`), `RET` - новая строка.
- **Удержание «Назад»** в любом режиме закрывает программу. Если есть изменения, она спросит о сохранении.
- При удержании Влево/Вправо в просмотре шаг постепенно растёт, чтобы быстро пролистать большой файл.
- В HEX новый байт добавляется в конце файла, на месте `++`.

### Новый файл

1. На стартовом экране нажмите Вправо - откроется выбор папки.
2. Откройте нужную папку: Вверх/Вниз - выбор, Вправо - войти, Влево - на уровень выше. «Назад» возвращает на стартовый экран.
3. Нажмите OK - файл будет создан в открытой папке, её путь виден в заголовке.
4. Наберите имя. Расширение `.txt` уже стоит после курсора; чтобы задать другое, сотрите его коротким нажатием `DEL`.
5. Нажмите `OK` на экранной клавиатуре - файл откроется, можно сразу печатать.

Если на вопрос о сохранении ответить `Discard`, новый файл удаляется.

## Ограничения

- С клавиатуры вводятся только символы ASCII. Кириллица показывается и сохраняется без искажений, но набрать её нельзя.
- Символы, которых нет в шрифте, показаны рамкой. В файле они не меняются.
- Между сохранениями можно добавить до 8 КБ нового текста. При достижении предела программа попросит сохранить файл.
- Для сохранения с изменением размера нужно свободное место на карте не меньше размера файла.

## Сборка

```sh
pip install ufbt
ufbt update --index-url=https://up.unleashedflip.com/directory.json
ufbt
```

Собранный файл появится в `dist/text_editor.fap`, в репозитории он не хранится.

Выпуски собирает GitHub: метка `vX.Y` запускает `.github/workflows/release.yml`, описание берётся из `.github/release-notes/vX.Y.md`.

| Файл | Что внутри |
|---|---|
| `text_editor.c` | Экраны, кнопки, запуск и завершение |
| `document.c` | Чтение файла частями, список правок, сохранение |
| `layout.c` | Разбиение текста на строки экрана |
| `keyboard.h` | Раскладка экранной клавиатуры |
| `font_cyrillic.h` | Шрифт с кириллицей |

Схема переходов между экранами:

![Схема](assets/workflow_diagram.png)

---

# Text Editor for Flipper Zero

Create, view and edit files right on the Flipper Zero, as text or as HEX. Files are read in parts, so size is not limited by memory (up to 2 GB).

**Install:** download [`text_editor.fap`](https://github.com/Rodov/FlipperZero-Text_Editor/releases/latest/download/text_editor.fap) (all versions are in [Releases](https://github.com/Rodov/FlipperZero-Text_Editor/releases)) and copy it to `apps/Tools` on the SD card. Requires [Unleashed](https://github.com/DarkFlippers/unleashed-firmware) firmware with API 88.x (built against unlshd-098).

**Controls**

- **Start screen:** Left - help, OK - open a file, Right - new file.
- **New file:** open a folder (Up/Down - select, Right - enter, Left - one level up, Back - start screen), press OK, then type the name and press `OK` on the on-screen keyboard. The file is created in the folder shown in the header.
- **File list:** Up/Down - select, Right - enter a folder, Left - one level up, OK - open the file, Back - start screen. The list starts in the folder you used last (kept between launches), or in the SD card root.
- **View:** Up/Down - line, Left/Right - page (hold to speed up), OK - edit, Back - choose another file.
- **Edit:** arrows move the cursor, OK - type, Back - return to view; asks to save if there are changes.
- **Typing text:** arrows and OK press the on-screen keys, hold OK - capital letter. `DEL` deletes the character after the cursor, hold it to delete characters before the cursor. `123` / `abc` switches between letters and digits with symbols.
- **Typing HEX:** Up/Down change a digit, Left/Right select it. `++` at the end of the file adds a byte.
- **Hold OK** in View and Edit switches between text and HEX. **Hold Back** exits and asks to save changes.

**Limits:** the keyboard types ASCII only; Cyrillic is displayed and preserved but cannot be typed. Up to 8 KB of new text between saves.

## Лицензия / License

MIT. Шрифт в `font_cyrillic.h` - Misc-Fixed 5x8, public domain.
