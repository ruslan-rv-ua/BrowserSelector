# BrowserSelector — довідник для агентів

Портативний Windows-застосунок мовою C (C11, Win32 API, MinGW-w64). Реєструється
як браузер за замовчуванням; коли користувач відкриває посилання, показує список
налаштованих команд і запускає обрану. Один .exe, конфігурація поряд з ним,
без інсталятора.

Цей файл описує лише те, що **не видно з коду за кілька хвилин**: домовленості,
інваріанти та рішення, які легко порушити. Усе інше — у самому коді,
`README.md` (для користувачів) і `CHANGELOG.md`. Актуальні відомі проблеми —
в `AUDIT.md`.

---

## Структура

```
src/main.c              точка входу; читає URL з wide-командного рядка
src/config/             config.json: читання, запис, значення за замовчуванням
src/ui/                 mainwindow.c, settings.c, commandeditor.c
src/executor/           підстановка {url} і запуск через cmd.exe
src/registry/           реєстрація як браузера (тільки HKCU)
src/i18n/               доступ до STRINGTABLE
src/util/utf8.h         Utf8ToWide / WideToUtf8 (header-only)
include/cJSON.c,.h      cJSON вендориться як вихідний код
resources/              app.rc, strings.rc, manifest.xml, icon.ico
.github/workflows/      build.yml (кожен push/PR), release.yml (теги)
```

**cJSON компілюється разом з проєктом** (`include/cJSON.c` через `vpath`).
Каталогу `lib/` не існує; не додавайте `-lcjson` і не збирайте `libcjson.a`.

---

## Збірка

```
make            # bin/BrowserSelector.exe
make release    # -Os -s, перевикликає $(MAKE) після clean
make debug      # -g, підсистема console (видно stdout)
make run
make install
make clean
```

- `-DUNICODE -D_UNICODE` **обов'язкові** — без них W-функції й `L""` не збігаються.
- Об'єктні файли лежать пласко в `obj/`, шляхи розв'язує `vpath`.
- `-MMD -MP` відстежують заголовки; `release`/`debug` перевикликають `$(MAKE)`,
  тому `-j` безпечний.
- Ресурси: `windres --codepage=65001 -Isrc` — `-Isrc` потрібен, бо
  `strings.rc` підключає `src/i18n/i18n.h`.
- Рецепти Makefile — POSIX sh (CI використовує MSYS2), не cmd.exe.

---

## Рядки: UTF-8 всередині, UTF-16 на межі

Найважливіша домовленість у проєкті.

- Кожен внутрішній `char*` — **UTF-8**: значення з config.json, URL, шляхи.
- UTF-16 з'являється **лише** в момент виклику Win32 API, через
  `Utf8ToWide` / `WideToUtf8` з `src/util/utf8.h`.
- Викликайте тільки **W-варіанти** Win32 API (`MessageBoxW`, `CreateWindowExW`,
  `CreateProcessW`, `ShellExecuteW`, …). A-варіанти проходять через поточну
  кодову сторінку і псують усе, що поза нею — кириличні URL, локалізовані назви
  команд, шлях користувача з нелатинськими літерами.
- Файли відкривайте через `_wfopen` (див. `OpenUtf8Path` у `config.c`), не `fopen`.
- Буфери шляхів — `UTF8_PATH_SIZE` (260 × 3), не `MAX_PATH`: один символ у UTF-8
  займає до трьох байтів.

Виняток, який лишився: два читання реєстру в `IsDefaultBrowser` — це
`RegQueryValueExA` (див. `AUDIT.md`).

---

## Запуск команд

URL приходить із посилання, яке відкрив користувач, тобто це **недовірений
ввід** — застосунок зареєстрований як системний обробник протоколу.

Схема перевіряється ще на вході: `IsWebUrl` у `main.c` пропускає лише
`http://` і `https://` (без урахування регістру), а `file://`, `javascript:` та
власну схему `browserselector:` відхиляє повідомленням і завершує програму. Це
захист у глибину — екранування нижче лишається обов'язковим.

Порядок у `executor.c` обов'язковий:

1. `PlaceholderIsQuoted(command)` — чи стоїть `{url}` всередині лапок у шаблоні.
2. `EscapeUrlForCmd(url, insideQuotes)` — екранування:
   - символи, недопустимі в URL (пробіл, `"`, `<`, `>`, `^`, зворотна лапка,
     `{`, `}`, керуючі) → percent-encoding;
   - роздільники cmd, допустимі в URL (`&`, `|`, `(`, `)`) → `^` **лише поза
     лапками**; всередині лапок вони й так інертні, а `^` там — звичайний символ
     і потрапив би у програму;
   - `%` не з послідовності `%XX` → `%25`, щоб cmd не розкрив `%USERNAME%`.
3. `ReplaceUrlPlaceholder` — підстановка вже екранованого URL.
4. Командний рядок виділяється в купі під точний розмір, конвертується
   `Utf8ToWide` і запускається `CreateProcessW` з `CREATE_NO_WINDOW`.

Ніколи не підставляйте URL у командний рядок до екранування і не збирайте
його у буфері фіксованого розміру.

Розв'язання шляхів до програм окремої логіки не має — цим займається `cmd.exe /c`.

---

## Конфігурація

`config.json` лежить **поряд з .exe** (портативність, без `%APPDATA%`).

```json
{
  "settings": { "defaultCommandIndex": 3, "waitTime": 10 },
  "commands": [ { "name": "Copy to Clipboard", "command": "echo {url}| clip" } ]
}
```

- `waitTime` — 1–10 секунд; `defaultCommandIndex` валідується під час читання
  (від'ємні та завеликі значення відкидаються).
- У типовій команді буфера обміну **немає пробілу** перед `|`: `echo` скопіював
  би його разом з URL.
- Запис **атомарний**: у `<шлях>.tmp`, потім
  `MoveFileExW(MOVEFILE_REPLACE_EXISTING)` (`WriteJsonToFile`). Не додавайте
  прямий `fopen(path, "w")`.
- **`LoadConfig` повертає `CONFIG_OK == 0` при успіху.** `if (!LoadConfig(...))`
  означає *успіх*, а не помилку.
- Розміри: `MAX_NAME_LENGTH` 100, `MAX_COMMAND_LENGTH` 512, `MAX_COMMANDS` 50.

---

## Локалізація

**Підтримуються 9 мов:** English (основна), українська, німецька, французька,
іспанська, італійська, польська, нідерландська, португальська.

**НЕ підтримуються: російська, китайська, японська.** Це свідоме рішення — не
додавайте їх.

Щоб додати рядок:

1. Новий `IDS_*` у `src/i18n/i18n.h` **у межах свого діапазону**;
2. рядок у **всіх дев'яти** блоках `resources/strings.rc`.

Діапазони: 100–199 головне вікно, 200–299 налаштування, 300–399 редактор команд,
400–499 помилки, 500–599 реєстрація браузера, 600–699 загальні повідомлення.

Блок English — `LANGUAGE LANG_ENGLISH, SUBLANG_NEUTRAL` (саме NEUTRAL робить його
запасним варіантом), решта — `SUBLANG_DEFAULT`. Мова визначається один раз в
`I18n_Init` через `GetUserDefaultUILanguage()`.

Отримання рядка — лише `I18n_GetStringW(IDS_*)`; результат живе до наступного
виклику.

---

## Інтерфейс і доступність

Три вікна (головне, налаштування, редактор команд), кожне зі своїм зареєстрованим
W-класом.

**Доступність з клавіатури — вимога, а не зручність** (застосунок має працювати з
NVDA і Narrator). Клавіші обробляються не в `MainWindowProc`, а в процедурах
підкласів `ListBoxSubclassProc` і `ButtonSubclassProc`, встановлених через
comctl32 v6 `SetWindowSubclass`; ланцюжок продовжує `DefSubclassProc`, кожна
процедура знімає свій підклас на `WM_NCDESTROY`. Покажчик на `MainWindow`
передається як `dwRefData`, тому файлових глобальних змінних тут немає.

Що має працювати: Enter і Space запускають виділену команду, цифри 1–9
(в `WM_CHAR`) — швидкий вибір, Escape закриває, Tab циклічно проходить
Список → Register → Settings і назад, Shift+Tab у зворотному напрямку.
Будь-яке натискання скасовує таймер автовідкриття.

---

## Реєстрація браузера

Усе пишеться **тільки в `HKEY_CURRENT_USER`** — навмисно, щоб не вимагати
підвищення прав. Ключі:

- `Software\Classes\BrowserSelector` та `Software\Classes\{http,https}\shell\...`
- `Software\RegisteredApplications`
- `Software\Clients\StartMenuInternet\BrowserSelector\Capabilities\URLAssociations`

Без двох останніх застосунок не з'явиться у списку програм за замовчуванням
Windows.

Зробити себе браузером за замовчуванням застосунок **не може** — це вирішує лише
користувач. `SetAsDefaultBrowser` відкриває `ms-settings:defaultapps` і нічого не
повертає; стан треба перечитати через `IsDefaultBrowser()`.

---

## Перевірка

Автоматичних тестів у репозиторії немає (`AUDIT.md`). Ручні випадки, які
покривають екранування і UTF-8:

```
bin\BrowserSelector.exe
bin\BrowserSelector.exe "https://google.com"
bin\BrowserSelector.exe "https://example.com/search?q=test&lang=uk"
bin\BrowserSelector.exe "https://example.com/search?q=test query"
bin\BrowserSelector.exe "https://example.com/пошук?запит=тест"
bin\BrowserSelector.exe "https://example.com/a?b=%USERNAME%"
```

Команду з `{url}` у лапках (`... "{url}"`) перевіряйте окремо — це інша гілка
екранування.

---

## Домовленості репозиторію

- Кожне виправлення — окрема гілка, влита в `develop` з `--no-ff`.
- Помітні для користувача зміни — до `CHANGELOG.md`, розділ `[Unreleased]`.
- Відомі невиправлені проблеми — в `AUDIT.md`; виправлене переноситься до
  таблиці «Already fixed» разом з хешем коміту.
- Код, коментарі й документація — англійською. Українською лише цей файл.
