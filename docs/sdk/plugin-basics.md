# Плагины с нуля

Плагин exDesktop пишется так же, как плагин exteraGram: это один файл на Python с классом-наследником `BasePlugin`. Здесь собрано всё, что нужно, чтобы написать первый плагин, даже если раньше вы не писали плагины под exteraGram.

Основа взята из официальной документации exteraGram: [plugins.exteragram.app/docs](https://plugins.exteragram.app/docs). В начале каждого раздела указана страница exteraGram, на которой тема описана подробнее. Блоки «В exDesktop» объясняют, чем ПК отличается от Android. Полный список поддерживаемого API, хуков и правил защиты находится в [SDK плагинов exDesktop](desktop-sdk.md).

Что нужно знать заранее: основы Python 3.11 (функции, классы, словари, исключения). Java и Android знать не обязательно, большинство плагинов обходится без них.

## Содержание

1. [Подготовка](#подготовка)
2. [Первый плагин](#первый-плагин)
3. [Метаданные](#метаданные)
4. [Класс плагина](#класс-плагина)
5. [Хуки запросов, обновлений и отправки](#хуки-запросов-обновлений-и-отправки)
6. [Пункты меню](#пункты-меню)
7. [Несколько аккаунтов](#несколько-аккаунтов)
8. [Настройки](#настройки)
9. [Журнал и отладка](#журнал-и-отладка)
10. [Отправка сообщений и запросы](#отправка-сообщений-и-запросы)
11. [Уведомления и окна](#уведомления-и-окна)
12. [Файлы](#файлы)
13. [Форматирование текста](#форматирование-текста)
14. [Ссылки tg://](#ссылки-tg)
15. [Зависимости](#зависимости)
16. [Хуки Java-методов](#хуки-java-методов)
17. [Права и PluginGuard](#права-и-pluginguard)
18. [Публикация](#публикация)
19. [Частые ошибки](#частые-ошибки)

## Подготовка

База: [exteraGram, Setup](https://plugins.exteragram.app/docs/setup)

В exteraGram для разработки нужны телефон, USB-кабель, ADB и сервер разработки, через который файл плагина попадает на устройство.

**В exDesktop** телефон и ADB не нужны: плагин ставится прямо из файла на компьютере.

1. Откройте «Настройки», раздел exDesktop, затем «Плагины».
2. Включите «Движок плагинов».
3. Включите «Режим разработчика». С ним в карточке плагина виден полный текст ошибки Python, а не только последняя строка.
4. Для своих файлов включите «Неизвестные источники». Без этого ставятся только проверенные плагины.
5. Создайте файл `hello_world.plugin` (подходит и расширение `.py`) в любом редакторе. Для подсказок по API удобно открыть в редакторе папку `Telegram/SourceFiles/exd/python` из [репозитория exDesktop](https://github.com/metawka/exDesktop): там лежат модули SDK.

Установить плагин можно двумя способами:

- кнопкой «Установить из файла» в разделе плагинов;
- нажатием на файл `.plugin` в любом чате, например в «Избранном».

Перед установкой PluginGuard проверяет код, не запуская его, и показывает результат в окне установки. Чтобы обновить плагин после правки, установите файл ещё раз.

## Первый плагин

База: [exteraGram, First Plugin](https://plugins.exteragram.app/docs/first-plugin)

Плагин ниже ловит исходящее сообщение `.hello Имя` и заменяет его приветствием по шаблону из настроек.

```python
from typing import Any, List

from base_plugin import BasePlugin, HookResult, HookStrategy
from ui.settings import Header, Input, Text

__id__ = "hello_world"
__name__ = "Hello World"
__description__ = "Заменяет .hello <имя> приветствием"
__author__ = "@your_username"
__version__ = "1.0.0"
__icon__ = "exteraPlugins/1"
__app_version__ = ">=12.5.1"
__sdk_version__ = ">=1.4.4.3"

DEFAULT_TEMPLATE = "Привет, {name}!"


class HelloWorldPlugin(BasePlugin):
    def on_plugin_load(self):
        self.add_on_send_message_hook()
        self.logger.info("loaded")

    def create_settings(self) -> List[Any]:
        return [
            Header(text="Приветствие"),
            Input(key="template", text="Шаблон", default=DEFAULT_TEMPLATE, subtext="{name} заменяется именем"),
            Text(text="Пример: .hello Аня"),
        ]

    def on_send_message_hook(self, account: int, params: Any) -> HookResult:
        if not isinstance(params.message, str):
            return HookResult()
        text = params.message.strip()
        if text != ".hello" and not text.startswith(".hello "):
            return HookResult()
        name = text[len(".hello"):].strip()
        if not name:
            params.message = "Использование: .hello <имя>"
            return HookResult(strategy=HookStrategy.MODIFY, params=params)
        template = self.get_setting("template", DEFAULT_TEMPLATE)
        try:
            params.message = template.format(name=name)
        except (KeyError, IndexError, ValueError):
            params.message = "В шаблоне ошибка: используйте только {name}"
        return HookResult(strategy=HookStrategy.MODIFY, params=params)
```

Как это работает:

1. При включении плагина вызывается `on_plugin_load`. В нём плагин подписывается на исходящие сообщения через `add_on_send_message_hook()`. Одного метода `on_send_message_hook` мало: без подписки он не вызывается.
2. `create_settings` возвращает строки экрана настроек. Значение поля `Input` сохраняется под ключом `template`.
3. Перед каждой отправкой вызывается `on_send_message_hook`. У сообщения с одним вложением текста может не быть, поэтому сначала проверяется тип `params.message`.
4. Пустой `HookResult()` оставляет сообщение как есть, `HookStrategy.MODIFY` отправляет изменённое, `HookStrategy.CANCEL` отменяет отправку.

Проверка: установите файл, включите плагин и отправьте `.hello Аня` в любой чат.

## Метаданные

База: [exteraGram, First Plugin](https://plugins.exteragram.app/docs/first-plugin) и [Plugin Class](https://plugins.exteragram.app/docs/plugin-class)

Метаданные это константы в начале файла. Клиент читает их без запуска кода, поэтому значения должны быть простыми строками, числами или списками. Выражения, f-строки и вызовы функций не допускаются.

| Константа | Обязательна | Значение |
|---|---|---|
| `__id__` | да | уникальный id: латиница, цифры, `_`, не длиннее 32 символов. После публикации не меняется |
| `__name__` | да | название в списке плагинов |
| `__version__` | желательно | версия; по ней каталог находит обновления |
| `__description__` | желательно | описание, поддерживает простую разметку |
| `__author__` | желательно | автор, обычно `@username` |
| `__icon__` | нет | стикер-иконка в формате `набор/номер` |
| `__app_version__`, `__sdk_version__` | нет | минимальные версии клиента и SDK, например `">=1.4.5.0"` |
| `__requirements__` | нет | пакеты PyPI, см. [Зависимости](#зависимости) |
| `__category__` | нет | категория в каталоге |

**В exDesktop** есть ещё четыре необязательные константы:

| Константа | Значение |
|---|---|
| `__permissions__` | список прав, которые выдаются при установке, например `["network", "messages.send"]`. См. [Права и PluginGuard](#права-и-pluginguard) |
| `__desktop__` | `True` у плагина, написанного или проверенного для ПК |
| `__desktop_os__` | система, на которой плагин проверен: `windows`, `linux` или `macos` |
| `__ported_from__` | у перенесённого плагина: исходный id и версия |

Версию SDK `__sdk_version__` можно указывать как для exteraGram: exDesktop совместим с SDK 1.4.6.5.

## Класс плагина

База: [exteraGram, Plugin Class](https://plugins.exteragram.app/docs/plugin-class)

В файле ровно один класс, унаследованный от `BasePlugin`. Его методы вызывает клиент.

| Метод | Когда вызывается |
|---|---|
| `on_plugin_load(self)` | плагин включён или клиент запущен. Здесь регистрируются хуки и пункты меню |
| `on_plugin_unload(self)` | плагин выключен или клиент закрывается |
| `on_app_event(self, event_type)` | событие приложения: `AppEvent.START`, `STOP`, `PAUSE`, `RESUME` |
| `create_settings(self)` | открыт экран настроек плагина |

Хуки, пункты меню и перехваты методов снимаются при выгрузке сами. В `on_plugin_unload` остаётся закрыть то, что плагин открыл сам: потоки, файлы, соединения.

**В exDesktop** есть два удобных дополнения. `self.stop_event` (`threading.Event`) устанавливается при выгрузке, по нему фоновый поток понимает, что пора завершаться. `self.register_cleanup(fn)` вызывает `fn` при выгрузке. `PAUSE` и `RESUME` приходят, когда окно клиента теряет и получает фокус.

## Хуки запросов, обновлений и отправки

База: [exteraGram, Plugin Class](https://plugins.exteragram.app/docs/plugin-class)

Хук позволяет посмотреть и изменить то, что клиент отправляет на сервер Telegram или получает от него. Имена совпадают с [TL-схемой](https://core.telegram.org/schema) с приставкой `TL_`.

```python
def on_plugin_load(self):
    self.add_hook("TL_messages_readHistory")
    self.add_hook("TL_updateNewMessage")

def pre_request_hook(self, request_name, account, request):
    if request_name == "TL_messages_readHistory" and self.get_setting("ghost", False):
        return HookResult(strategy=HookStrategy.CANCEL)
    return HookResult()

def post_request_hook(self, request_name, account, response, error):
    return HookResult()

def on_update_hook(self, update_name, account, update):
    return HookResult()
```

| Регистрация | Метод плагина | Что получает |
|---|---|---|
| `add_hook("TL_<запрос>")` | `pre_request_hook(self, request_name, account, request)` | запрос до отправки |
| `add_hook("TL_<запрос>")` | `post_request_hook(self, request_name, account, response, error)` | ответ или ошибку |
| `add_hook("TL_update<...>")` | `on_update_hook(self, update_name, account, update)` | одно обновление |
| `add_hook("TL_updates<...>")` | `on_updates_hook(self, container_name, account, updates)` | контейнер обновлений |
| `add_on_send_message_hook()` | `on_send_message_hook(self, account, params)` | параметры исходящего сообщения |

Что вернуть из хука:

| Стратегия | Действие |
|---|---|
| `HookResult()` или `HookStrategy.DEFAULT` | ничего не менять |
| `HookStrategy.CANCEL` | отменить запрос, обновление или отправку |
| `HookStrategy.MODIFY` | заменить объект: он передаётся в поле `request`, `response`, `update`, `updates` или `params` |
| `HookStrategy.MODIFY_FINAL` | заменить объект и не передавать его хукам других плагинов |

**В exDesktop** `add_hook` принимает одно имя за вызов: для двух запросов нужно два вызова. Запросы и обновления те же, что на Android, потому что протокол Telegram общий.

## Пункты меню

База: [exteraGram, Plugin Class](https://plugins.exteragram.app/docs/plugin-class)

```python
from base_plugin import MenuItemData, MenuItemType
from android_utils import copy_to_clipboard

def on_plugin_load(self):
    self.add_menu_item(MenuItemData(
        menu_type=MenuItemType.MESSAGE_CONTEXT_MENU,
        text="Скопировать id",
        on_click=self.copy_id,
    ))

def copy_id(self, context):
    message = context.get("message")
    if message is not None:
        copy_to_clipboard(str(message.getId()))
```

`on_click` получает словарь с контекстом: для меню сообщения в нём есть `message` и `dialog_id`. У `MenuItemData` есть также `item_id`, `icon`, `subtext`, `priority` и `on_long_click`. `remove_menu_item(item_id)` убирает пункт.

**В exDesktop** типы меню показываются так:

| Тип | Где на ПК |
|---|---|
| `MESSAGE_CONTEXT_MENU` | меню по правой кнопке на сообщении |
| `CHAT_ACTION_MENU` | меню чата и значок плагинов в шапке чата: одно действие выполняется сразу, несколько открывают список |
| `DRAWER_MENU` | боковое меню |
| `PROFILE_ACTION_MENU` | меню профиля |

## Несколько аккаунтов

База: [exteraGram, Multi-account](https://plugins.exteragram.app/docs/multi-account)

Каждый хук получает `account`, для которого он сработал. Это не всегда аккаунт, открытый в окне. Отвечать нужно от имени того же аккаунта:

```python
def on_update_hook(self, update_name, account, update):
    client = self.client(account)
    client.send_text(peer_id, "Ответ от нужного аккаунта")
    return HookResult()
```

Функции `client_utils` без аргумента `account` работают с аккаунтом, выбранным в окне. Если именно он и нужен, вызовите `get_selected_account()` явно, чтобы это было видно в коде. Вне класса плагина то же самое делает `client_utils.get_client(account)`.

**В exDesktop** всё работает так же, включая `get_hook_account()` и `get_selected_account()`.

## Настройки

База: [exteraGram, Plugin Settings](https://plugins.exteragram.app/docs/plugin-settings)

`create_settings` возвращает список строк из `ui.settings`. Значения сохраняются сами, по ключу `key`.

| Строка | Основные параметры | Значение хранится как |
|---|---|---|
| `Header(text)` | заголовок раздела | |
| `Divider(text=None)` | разделитель с подписью | |
| `Switch(key, text, default)` | `subtext`, `icon`, `on_change` | `bool` |
| `Selector(key, text, default, items)` | `icon`, `on_change` | номер пункта, `int` |
| `Input(key, text, default="")` | `subtext`, `icon`, `on_change` | `str` |
| `EditText(key, hint, default="")` | `multiline`, `max_length` | `str` |
| `Text(text)` | `subtext`, `icon`, `accent`, `red`, `on_click`, `create_sub_fragment` | |

```python
def create_settings(self):
    return [
        Header(text="Основное"),
        Switch(key="enabled", text="Включено", default=True, on_change=self.on_enabled),
        Selector(key="mode", text="Режим", default=0, items=["Тихо", "Громко"]),
        Text(text="Дополнительно", create_sub_fragment=self.extra_page),
    ]

def extra_page(self):
    return [Input(key="prefix", text="Префикс", default=".")]

def on_enabled(self, value: bool):
    self.logger.info("enabled: %s", value)
```

Чтение и запись из кода: `self.get_setting(key, default)` и `self.set_setting(key, value, reload_settings=False)`. С `reload_settings=True` экран настроек перестраивается, это нужно, когда от значения зависит набор строк. `export_settings()` и `import_settings(data)` сохраняют и восстанавливают все настройки сразу.

**В exDesktop** строки `Custom` и собственные Android-вью показываются в упрощённом виде. Для сложного экрана лучше подходят вложенные страницы, `AlertDialogBuilder` или веб-окно `ui.webapp.WebApp` (см. [SDK плагинов](desktop-sdk.md)). У каждого плагина в настройках есть раздел «Разрешения и журнал», его добавляет клиент.

## Журнал и отладка

База: [exteraGram, Logging](https://plugins.exteragram.app/docs/logging)

```python
self.logger.debug("chat %s", dialog_id)
self.logger.info("loaded")
self.logger.warning("slow response")
try:
    risky()
except Exception:
    self.logger.exception("risky failed")
```

Аргументы передаются отдельно, а не через f-строку: текст собирается, только если уровень включён. В часто вызываемых хуках это заметно. `self.logger.dump(obj)` выводит поля объекта Java, TL или Python. `child("name")` создаёт вложенный журнал, `timed("label")` замеряет время блока `with`.

**В exDesktop** нет logcat. Записи плагинов попадают в `log.txt` клиента с пометкой `Plugins:`. Ошибка загрузки плагина видна в его карточке, а с «Режимом разработчика» там показывается полный трейс Python. Старые `self.log()` и `android_utils.log()` тоже работают, но лучше сразу писать через `self.logger`.

## Отправка сообщений и запросы

База: [exteraGram, Client Utilities](https://plugins.exteragram.app/docs/client-utils)

```python
from client_utils import send_text, send_document, send_request, run_on_queue
from org.telegram.tgnet import TLRPC

send_text(dialog_id, "<b>Готово</b>", parse_mode="HTML")
send_document(dialog_id, path, caption="Отчёт")

request = TLRPC.TL_users_getFullUser()
request.id = input_user

def on_result(response, error):
    if error is None:
        self.logger.info("about: %s", response.full_user.about)

send_request(request, on_result)
run_on_queue(lambda: self.heavy_task(), delay_ms=1000)
```

| Функция | Что делает |
|---|---|
| `send_text(peer_id, text, replyToMsg=None, parse_mode=None)` | отправляет текст |
| `send_photo`, `send_video`, `send_audio`, `send_document` | отправляют файл по пути, с подписью `caption` |
| `send_message(params)` | низкоуровневая отправка по словарю параметров |
| `edit_message(message_obj, text=None, file_path=None)` | правит своё сообщение |
| `send_request(request, callback, account=None)` | отправляет любой TL-запрос; `callback(response, error)` |
| `run_on_queue(fn, delay_ms=0)` | выполняет функцию в фоне, вне потока интерфейса |
| `get_messages_controller()`, `get_last_fragment()` и другие `get_*` | объекты клиента |

Долгую работу (сеть, большие файлы) выносите в `run_on_queue`, иначе интерфейс подвиснет. Обратно в интерфейс возвращайтесь через `android_utils.run_on_ui_thread(fn)`.

**В exDesktop** функции работают так же. Объекты клиента вроде `MessagesController` эмулируются: список рабочих методов приведён в [SDK плагинов](desktop-sdk.md), остальные методы ничего не делают. Отправка проверяется на защищённые данные, см. [Права и PluginGuard](#права-и-pluginguard).

## Уведомления и окна

База: [exteraGram, Bulletin Helper](https://plugins.exteragram.app/docs/bulletin-helper) и [Alert Dialog Builder](https://plugins.exteragram.app/docs/alert-dialog-builder)

Короткое уведомление внизу окна:

```python
from ui.bulletin import BulletinHelper

BulletinHelper.show_success("Сохранено")
BulletinHelper.show_error("Нет соединения")
BulletinHelper.show_undo("Удалено", on_undo=self.restore)
```

Окно с вопросом:

```python
from ui.alert import AlertDialogBuilder
from client_utils import get_last_fragment

def ask(self):
    activity = get_last_fragment().getParentActivity()
    builder = AlertDialogBuilder(activity)
    builder.set_title("Очистить историю?")
    builder.set_message("Действие нельзя отменить.")
    builder.set_positive_button("Очистить", lambda b, w: self.clear())
    builder.set_negative_button("Отмена")
    builder.make_button_red(AlertDialogBuilder.BUTTON_POSITIVE)
    builder.show()
```

`set_items(items, listener)` делает окно со списком, `AlertDialogBuilder.ALERT_TYPE_LOADING` с `set_progress(0..100)` окно загрузки, `ALERT_TYPE_SPINNER` окно ожидания.

**В exDesktop** окна и уведомления рисуются в стиле клиента для ПК. `set_view` с Android-вью внутри окна поддерживается в упрощённом виде.

## Файлы

База: [exteraGram, File Utilities](https://plugins.exteragram.app/docs/file-utils)

```python
import os
from file_utils import get_plugin_dir, read_file, write_file, pick_file

path = os.path.join(get_plugin_dir(), "notes.txt")
write_file(path, "текст")
text = read_file(path)

pick_file(lambda paths: self.import_from(paths[0]), title="Выберите файл", filters="*.json")
```

На Android плагины часто пишут в `get_files_dir()`, `get_cache_dir()` или `/sdcard`.

**В exDesktop** у каждого плагина своя папка: `get_plugin_dir()` для данных и `get_plugin_cache_dir()` для кэша. Пути Android перенаправляются в папку плагина, но писать их в новом коде не нужно. Другие папки компьютера открываются только с разрешения пользователя, а выбранный через `pick_file` файл доступен без запроса. Чтобы плагин работал на Windows, Linux и macOS:

- собирайте пути через `os.path.join`, без `\`, букв дисков и `%APPDATA%`;
- открывайте текстовые файлы с `encoding="utf-8"`;
- помните, что на Linux `Data.json` и `data.json` разные файлы.

## Форматирование текста

База: [exteraGram, Text Formatting](https://plugins.exteragram.app/docs/text-formatting)

`send_text`, `send_message` и `edit_message` принимают `parse_mode="HTML"` или `parse_mode="Markdown"`. Отдельно разобрать текст на сущности можно через `extera_utils.text_formatting.parse_text(text, parse_mode)`.

| Разметка | HTML | Markdown |
|---|---|---|
| жирный | `<b>текст</b>` | `*текст*` |
| курсив | `<i>текст</i>` | `_текст_` |
| подчёркнутый | `<u>текст</u>` | `__текст__` |
| зачёркнутый | `<s>текст</s>` | `~текст~` |
| спойлер | `<spoiler>текст</spoiler>` | `\|\|текст\|\|` |
| код | `<code>код</code>` | `` `код` `` |
| ссылка | `<a href="https://...">текст</a>` | `[текст](https://...)` |
| цитата | `<blockquote>текст</blockquote>` | `> текст` |

**В exDesktop** поддерживаются оба режима, а также `markdown_utils.parse_markdown` с разметкой exteraGram (`**жирный**`, `__курсив__`, `--подчёркнутый--`, `~~зачёркнутый~~`).

## Ссылки tg://

База: [exteraGram, Intents](https://plugins.exteragram.app/docs/intents)

Плагин может обрабатывать свои ссылки, например `tg://hello?name=Аня`:

```python
from intents import IntentsManager as IM

def on_plugin_load(self):
    self.link = IM.new_global_before_handler(self.on_link, scheme="tg", host="hello")

def on_link(self, name=None, **kwargs):
    BulletinHelper.show_info("Привет, %s" % (name or "незнакомец"))
    return True
```

`True` из обработчика `before` останавливает обычную обработку ссылки. Аргументы из адреса передаются по имени.

**В exDesktop** обрабатываются ссылки `tg://`, которые открываются в клиенте. Для обработки нужно право `intents`.

## Зависимости

База: [exteraGram, PIP & Dependencies](https://plugins.exteragram.app/docs/pip) и [Available Libraries](https://plugins.exteragram.app/docs/available-libraries)

Пакеты PyPI перечисляются в `__requirements__`:

```python
__requirements__ = ["python-dateutil>=2.8"]
```

Клиент ставит их сам в общую папку библиотек. Встроены и не требуют объявления `requests`, `beautifulsoup4`, `lxml`, `pillow`, `PyYAML` и `packaging`. Если двум плагинам нужны несовместимые версии одного пакета, второй установить не получится.

**В exDesktop** пакеты ставятся в фоне, пока плагин показывает «Установка зависимостей». На Android допускаются только чистые Python-пакеты. На ПК пакеты с нативным кодом ставятся из колёс для текущей системы, но для плагина, который должен работать и на Android, держитесь чистого Python.

## Хуки Java-методов

База: [exteraGram, Xposed Method Hooking](https://plugins.exteragram.app/docs/xposed-hooking), [Partial Hooks](https://plugins.exteragram.app/docs/partial-hooks), [Hook Utilities](https://plugins.exteragram.app/docs/hook-utils), [Class Proxy](https://plugins.exteragram.app/docs/class-proxy)

На Android плагин может перехватить почти любой метод клиента:

```python
from base_plugin import MethodHook
from hook_utils import find_class, get_private_field

class TitleHook(MethodHook):
    def __init__(self, plugin):
        self.plugin = plugin

    def before_hooked_method(self, param):
        param.args[0] = "[%s]" % param.args[0]

def on_plugin_load(self):
    cls = find_class("org.telegram.ui.Components.ChatAvatarContainer")
    self.hook_all_methods(cls, "setTitle", TitleHook(self))
```

У `param` есть `thisObject` (объект, у которого вызван метод), `args` (аргументы, их можно менять), `getResult()` и `setResult(value)`. `setResult` в `before_hooked_method` отменяет вызов оригинала. `MethodReplacement` с `replace_hooked_method` заменяет метод целиком. Хуки снимаются при выгрузке плагина сами.

**В exDesktop** клиент написан не на Java, поэтому так перехватить любой метод нельзя. Работает заранее подготовленный набор: отправка сообщения, новые сообщения, открытие чата и профиля, заголовок чата, текст сообщения, меню сообщения, реакции, плеер, уведомления, звонки, ссылки и другие. Полная таблица приведена в разделе «Хуки методов» [SDK плагинов](desktop-sdk.md). Перехват метода не из таблицы установится без ошибки, но не сработает, а плагин отметится как «Работает частично».

Отсюда правило для новичка: начинайте с хуков запросов, обновлений и отправки, пунктов меню и настроек. Они работают одинаково на Android и ПК. Java-хуки берите, только если нужного действия нет в обычном API, и сверяйтесь с таблицей. Из частичных хуков на ПК доступны `hook_call_site` и `hook_return_value`. `extera_utils.classes` наследует эмулированные классы.

## Права и PluginGuard

Этого раздела нет в документации exteraGram: на Android плагин получает полный доступ к клиенту.

**В exDesktop** у плагина 8 прав:

| Право | Что разрешает |
|---|---|
| `messages.read` | читать сообщения и контакты |
| `messages.send` | отправлять, изменять и удалять сообщения |
| `network` | выходить в интернет |
| `files` | работать с файлами вне своей папки |
| `intents` | обрабатывать ссылки |
| `settings` | менять настройки аккаунта и приложения |
| `hooks` | перехватывать функции клиента |
| `native` | нативные библиотеки |

Права из `__permissions__` выдаются при установке. Незаявленное право плагин запросит окном при первом обращении, пользователь выберет «Разрешить всегда», «Один раз» или «Запретить». Поэтому лучше сразу перечислить в `__permissions__` всё, что нужно плагину. Окна интерфейса доступны всегда.

Перед установкой PluginGuard проверяет код без запуска. Плагин не установится, если он:

- запускает программы (`subprocess`, `os.system`), вызывает `ctypes`, `exec` или `eval`;
- скрывает код через base64, zlib, XOR и подобные обёртки;
- скачивает и запускает код во время работы: DEX, нативные библиотеки, модули Python, другие плагины;
- отправляет ключи сессии, коды входа или номер телефона на сторонние адреса.

Подробно защита описана в разделах «Защита» и «Проверка PluginGuard» [SDK плагинов](desktop-sdk.md).

## Публикация

База: [exteraGram, Plugin Repositories](https://plugins.exteragram.app/docs/plugin-repositories)

Плагин распространяется файлом `.plugin` в публичном канале Telegram или через репозиторий Git с индексом `extera-plugins.json`. Посты с одинаковым `__id__` считаются версиями одного плагина, поэтому `__id__` не меняют, а `__version__` поднимают в каждом выпуске. Версии сравниваются как числа: `1.10.0` новее `1.9.2`.

**В exDesktop** плагины из каталога exteraGram ставятся без изменений. В клиент встроен каталог KPM, проверенные плагины exDesktop публикуются в канале [@exDesktopPlugins](https://t.me/exDesktopPlugins). Чтобы плагин работал на обеих платформах, проверьте его на ПК и укажите `__desktop__ = True` и `__desktop_os__`.

## Частые ошибки

| Симптом | Причина |
|---|---|
| Плагин не появляется после установки | метаданные вычисляются кодом (f-строка, переменная) или нет `__id__` и `__name__` |
| Хук не срабатывает | метод написан, но в `on_plugin_load` нет `add_hook` или `add_on_send_message_hook` |
| Ответ уходит не с того аккаунта | в функцию `client_utils` не передан `account` из хука |
| Клиент подвисает | сеть или тяжёлая работа выполняются прямо в хуке; нужен `run_on_queue` |
| `AttributeError` у объекта Java | метод не эмулирован на ПК; сверьтесь с [SDK плагинов](desktop-sdk.md) |
| Java-хук не срабатывает на ПК | метода нет в таблице поддерживаемых хуков |
| Файл не открывается на Linux | другой регистр в имени файла или путь с `\` |
| Окно «Запрос разрешения» при каждом запуске | право не указано в `__permissions__` |

Если плагин уже написан под Android и не работает на ПК, попробуйте «Перенести при помощи ИИ» в его карточке. Как это устроено, описано в [SDK плагинов](desktop-sdk.md), раздел «Перенос при помощи ИИ».
