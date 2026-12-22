# Text Editor для Flipper Zero

[English version below](#text-editor-for-flipper-zero)

Просмотр и правка файлов прямо на Flipper Zero, без компьютера и телефона: как текст и как HEX.

| Просмотр | Правка текста | HEX |
|:---:|:---:|:---:|
| ![Просмотр](assets/screen_view.png) | ![Правка текста](assets/screen_edit.png) | ![HEX](assets/screen_hex.png) |

## Возможности

- Открывает файлы любого типа с SD-карты, размером до 2 ГБ: файл читается частями, а не целиком.
- Показывает текст (латиница и кириллица в UTF-8) или байты в HEX с адресом и символами.
- Правит и текст, и байты. Клавиатура своя, со всеми знаками препинания.
- Перед выходом предлагает сохранить изменения или отказаться от них.
- Если размер файла изменился, сначала записывает полную копию рядом и только потом заменяет исходный файл.

## Установка

Нужна прошивка [Unleashed](https://github.com/DarkFlippers/unleashed-firmware) с API 88.x (проверено сборкой для unlshd-098).

1. Скачайте [`dist/text_editor.fap`](dist/text_editor.fap).
2. Скопируйте его на SD-карту в папку `apps/Tools`.
3. На Flipper откройте **Apps → Tools → TXT editor**.

## Управление

При запуске программа сразу предлагает выбрать файл. Если отказаться, откроется стартовый экран.

| Режим | Стрелки | OK | Удержание OK | Назад |
|---|---|---|---|---|
| Просмотр | Вверх/Вниз - строка, Влево/Вправо - страница | Правка | Текст / HEX | Выбор файла |
| Правка | Перемещение курсора | Ввод | Текст / HEX | Просмотр (спросит о сохранении) |
| Ввод текста | Выбор клавиши | Напечатать, `DEL` - удалить символ после курсора | Заглавная буква, `DEL` - удалять символы перед курсором | Правка |
| Ввод в HEX | Вверх/Вниз - изменить цифру, Влево/Вправо - другая цифра | Готово | - | Правка |

- Клавиша справа вверху переключает буквы и цифры со знаками (`123` / `abc`), `RET` - новая строка.
- **Удержание «Назад»** в любом режиме закрывает программу. Если есть изменения, она спросит о сохранении.
- При удержании Влево/Вправо в просмотре шаг постепенно растёт, чтобы быстро пролистать большой файл.
- В HEX новый байт добавляется в конце файла, на месте `++`.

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

Готовый файл появится в `dist/text_editor.fap`.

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

View and edit files right on the Flipper Zero, as text or as HEX. Files are read in parts, so size is not limited by memory (up to 2 GB).

**Install:** copy [`dist/text_editor.fap`](dist/text_editor.fap) to `apps/Tools` on the SD card. Requires [Unleashed](https://github.com/DarkFlippers/unleashed-firmware) firmware with API 88.x (built against unlshd-098).

**Controls**

- **View:** Up/Down - line, Left/Right - page (hold to speed up), OK - edit, Back - choose another file.
- **Edit:** arrows move the cursor, OK - type, Back - return to view; asks to save if there are changes.
- **Typing text:** arrows and OK press the on-screen keys, hold OK - capital letter. `DEL` deletes the character after the cursor, hold it to delete characters before the cursor. `123` / `abc` switches between letters and digits with symbols.
- **Typing HEX:** Up/Down change a digit, Left/Right select it. `++` at the end of the file adds a byte.
- **Hold OK** in View and Edit switches between text and HEX. **Hold Back** exits and asks to save changes.

**Limits:** the keyboard types ASCII only; Cyrillic is displayed and preserved but cannot be typed. Up to 8 KB of new text between saves.

## Лицензия / License

MIT. Шрифт в `font_cyrillic.h` - Misc-Fixed 5x8, public domain.
