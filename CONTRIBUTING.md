# Участие в проекте / Contributing

## Русский

Спасибо за интерес к Solar Compass. Сообщения об ошибках, предложения и Pull
Request приветствуются.

### Перед началом

- Для ошибки создайте Issue с описанием версии приложения, прошивки Flipper,
  шагов воспроизведения и ожидаемого результата.
- Крупное изменение сначала обсудите в Issue, чтобы согласовать подход.
- Создайте отдельную ветку для своей работы; не отправляйте изменения напрямую
  в `main`.

### Сборка и проверки

Установите [ufbt](https://github.com/flipperdevices/flipperzero-ufbt), затем в
корне проекта выполните:

```bash
python3 -m unittest discover -s tests -v
ufbt
```

Перед Pull Request обе команды должны завершаться без ошибок. Изменения
солнечных расчётов должны сопровождаться обновлением контрольных точек или
новыми проверками.

### Требования к изменениям

- Используйте публичный API официальной прошивки Flipper Zero.
- Соблюдайте существующий стиль C и не добавляйте зависимости без обсуждения.
- При изменении интерфейса обновите русские и английские строки, а также
  проверьте экраны на устройстве или добавьте скриншоты.
- При изменении поведения обновите README и, при необходимости, CHANGELOG.
- Не добавляйте в коммит `dist/`, `.vscode/`, кэши, пользовательские данные,
  пароли, ключи и другие секреты.

В Pull Request опишите назначение изменения и выполненные проверки. Для
изменений интерфейса приложите скриншоты до и после, если это помогает увидеть
разницу.

## English

Thank you for your interest in Solar Compass. Bug reports, feature proposals,
and Pull Requests are welcome.

### Getting started

- Open an Issue with the app and firmware versions, reproduction steps, and
  expected behavior when reporting a bug.
- Discuss major changes in an Issue before implementing them.
- Use a separate branch and do not push changes directly to `main`.

### Build and checks

Install [ufbt](https://github.com/flipperdevices/flipperzero-ufbt), then run:

```bash
python3 -m unittest discover -s tests -v
ufbt
```

Both commands must pass before submitting a Pull Request. Changes to solar
calculations must include updated control points or new checks.

### Contribution guidelines

- Use only the public API of the official Flipper Zero firmware.
- Follow the existing C style and discuss new dependencies first.
- Update both Russian and English strings for UI changes and test the screens
  on a device or provide screenshots.
- Update the README and, when appropriate, the CHANGELOG for behavior changes.
- Do not commit `dist/`, `.vscode/`, caches, user data, passwords, keys, or
  other secrets.

Describe the purpose of the change and the checks performed in your Pull
Request. Include before-and-after screenshots for UI changes when useful.
