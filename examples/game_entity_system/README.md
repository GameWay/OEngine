# Game Entity System — руководство и демонстрационный проект

Система объединяет несколько описаний сущностей в одном тематическом GDScript-файле. Предметы и NPC отличаются вложенными классами, а не отдельными файлами. Пример рассчитан на OEngine / Godot 4.8 rc.

## Добавить новый предмет

Добавьте вложенный класс в `content/items_swords.gd`, рядом с RustySword, SteelSword и FireSword:

```gdscript
class IceSword extends ItemDesc:
    func _init() -> void:
        id = &"item.ice_sword"
        display_name = "Ледяной меч"
        category = &"weapons.swords"
        damage = 55
        price = 900
        weight = 2.0
```

Внешний класс файла — `ItemsSwords`. Описание создается через `ItemsSwords.IceSword.new()`. Отдельный `.gd` на этот предмет не нужен. Обычные предметы и уникальные предметы используют одинаковый формат; фабрики не требуются.

ID — непустой стабильный `StringName`, глобально уникальный среди всех типов. Префиксы `item.` и `npc.` помогают организации, но сами по себе не определяют тип. Перемещение файла не меняет ID. Изменение ID существующего контента требует отдельной миграции сохранений; автоматического переименования нет.

NPC аналогично группируются в `content/npcs_city.gd` и наследуют NpcDesc. Другие группы можно создать отдельными тематическими файлами.

## Зарегистрировать в каталоге

Добавьте запись в массив `GameCatalog.initialize()` в `bootstrap/game_catalog.gd`:

```gdscript
{
    "definition": ItemsSwords.IceSword.new(),
    "source": {
        "path": "res://content/items_swords.gd",
        "class": "ItemsSwords.IceSword",
    },
},
```

Это элемент существующего массива, передаваемого `registry.replace_catalog()`. В runtime только явно зарегистрированные описания доступны по ID. Появление класса в Game Database не регистрирует его автоматически в игре.

```gdscript
var registry := EntityRegistry.new()
var error := GameCatalog.initialize(registry)
if error != OK:
    printerr(registry.get_last_error())
    return

var item: ItemDesc = registry.get_item(&"item.ice_sword")
if item != null:
    print(item.display_name)
```

Вызов каталога создает ровно одно описание каждого типа и публикует весь каталог после успешной проверки. Все обращения по одному ID возвращают общий объект. Повторный bootstrap пересобирает и полностью заменяет каталог без накопления дубликатов: старые ссылки остаются валидными, новые lookup используют новый каталог. Сохранения и игровые экземпляры должны ссылаться на ID, а не на идентичность объекта описания.

## Общее описание и индивидуальное состояние

Описание считается неизменяемым после создания **по соглашению**. Публичные поля GDScript технически не заморожены. Не меняйте зарегистрированный ID, damage, price и другие поля из игрового процесса.

Количество, прочность, улучшения и текущие характеристики экземпляра находятся в отдельных объектах состояния. В примере ItemState хранит definition_id, quantity, durability и upgrades. Два ItemState с одинаковым definition_id независимы и используют одно общее описание.

FireSword.on_hit получает типизированный EntityEffectTarget и применяет эффект к цели. Он не хранит количество попаданий или цель в общем описании. EntityEffectTarget — демонстрационный контракт; игра может заменить его собственным типом цели. Уникальные методы не запрещены: статический редактор читает только ограниченную форму конструктора.

## Реестр и ожидаемые ошибки

- `register_entity(definition, source)` возвращает Error. Пустое описание/ID отклоняются с ERR_INVALID_PARAMETER. Глобальный дубликат возвращает ERR_ALREADY_EXISTS, не заменяя первую запись.
- `get_last_error()` возвращает независимую копию диагностики с code/message, а при дубликате — ID и existing_source/incoming_source. Ожидаемые ошибки не опираются на assert и не логируются автоматически.
- `replace_catalog(entries)` проверяет отдельный кандидат. Любая ошибка сохраняет старый каталог, его метаданные и объекты. Диагностика включает entry_index. `replace_catalog([])` явно очищает каталог.
- `get_entity(id)` возвращает описание или null. `get_item(id)` / `get_npc(id)` возвращают null также при неправильном типе; для различения используйте общий lookup.
- `get_source(id)` возвращает копию метаданных источника. Source-словари при регистрации копируются глубоко. `get_count()` считает все типы.
- Lookup не стирает последнюю диагностику регистрации. Успешная операция записи очищает ее.

## Сохранение и загрузка ItemState

```gdscript
var state := ItemState.new()
state.definition_id = &"item.fire_sword"
state.quantity = 1
state.durability = 0.75

var text := JSON.stringify(state.to_save_data())
var record: Variant = JSON.parse_string(text)
var restored := ItemState.from_save_data(record, registry)
if restored["error"] == OK:
    var loaded_state: ItemState = restored["state"]
    print(loaded_state.durability)
else:
    # Сохраните raw_record для восстановления/миграции, не удаляйте запись.
    var unresolved_record: Variant = restored["raw_record"]
    printerr(restored["message"], ": ", unresolved_record)
```

`to_save_data()` — сериализатор. Если gameplay произвольно меняет поля состояния, перед записью проверьте построенный словарь через `from_save_data(record, registry)` и обработайте ошибку. Файловое сохранение, транзакции на диске и автоматические миграции не входят в этот пример.

Загрузка возвращает `{error, state, message, raw_record}`. При успехе state — новый независимый ItemState. При ошибке state равен null, raw_record содержит глубокую копию исходной записи. Вызывающая система должна сохранить неподдерживаемые записи отдельно для восстановления, а не молча удалить их при следующем сохранении.

Схема v1:

| Поле | Проверка |
| --- | --- |
| schema_version | Точное целое 1; другая версия — ERR_UNAVAILABLE |
| definition_id | Непустая JSON-строка; неизвестный ID — ERR_DOES_NOT_EXIST; ID не-предмета — ERR_INVALID_DATA |
| quantity | Точное целое 1..2^53−1, включая целочисленный float после JSON |
| durability | Конечное число в [0,1] |
| upgrades | Массив непустых строк |

Bool и строки вместо чисел запрещены. NaN/Inf запрещены. Отсутствующие или неизвестные поля схемы v1 дают ошибку, сохраняя исходные данные. Upgrade ID пока являются тегами состояния: отдельного каталога улучшений нет. Подстановка другого предмета при удаленном ID не выполняется.

## Game Database в редакторе

Каталоги проекта наследуются от встроенного `EntityContainer` (подкласс `RefCounted`). Свойство `category: StringName` задает категорию всех вложенных записей. Движок не содержит списка игровых типов и не требует определенного базового класса для вложенных сущностей.

```gdscript
class_name ProjectCatalog
extends EntityContainer

func _init() -> void:
    category = &"my_category"

class Entry extends RefCounted:
    var id: StringName = &"entry.one"
    var display_name: String = "Entry"
```

Вместо литерала можно использовать строковую константу проекта, включая `ProjectCategories.Category.CUSTOM`, если это константа String/StringName. Числовой enum не является StringName. Контейнер может наследоваться от проектного наследника EntityContainer; категорию можно унаследовать или переопределить.

Game Database содержит ID, Name, Category и Source, поиск и фильтр категорий. При запуске выбран None: таблица пуста до выбора категории; пункта All Categories нет. Type и предопределенные игровые категории отсутствуют. Двойной щелчок открывает исходник. Search Everywhere использует тот же индекс.

Индекс читает объявления без запуска `_init()`, @tool-кода и игровых фабрик. Вложенные классы обнаруживаются по контейнеру; необязательные `id`/`def_id` и `display_name`/`display_name_fallback`/`display_name_key` используются для отображения. Отсутствующее имя заменяется именем класса. Динамические значения остаются неизвестными без предупреждений. Problems показывает ошибки чтения/разбора, некорректные литеральные ID и дубликаты ID.

Refresh обновляет индекс. Файловые изменения и открытые буферы также вызывают обновление. Во время индексации доступен предыдущий целый снимок. Индекс не является runtime-реестром или форматом сохранений: EntityRegistry и игровые типы в этом примере принадлежат проекту.

## Запуск и проверки

Из каталога примера, задав `$OENGINE` как путь к редактору:

```powershell
& $OENGINE --headless --path . --editor --import
& $OENGINE --headless --path . --script res://tests/smoke.gd
& $OENGINE --headless --path . --script res://tests/runtime.gd
& $OENGINE --headless --path .
```

Первый import регистрирует глобальные классы. Main scene создает каталог, выполняет JSON roundtrip, выводит результат и завершает процесс. Smoke проверяет формат и поведение, runtime — каталог и сохранения. Ненулевой exit означает сбой. `.godot/` не хранится в Git; `.gd.uid` храните рядом со скриптами.

В среде с ограниченной записью задайте процессные APPDATA/LOCALAPPDATA (Windows) или XDG_CONFIG_HOME/XDG_DATA_HOME/XDG_CACHE_HOME в доступные временные каталоги. Не меняйте глобальные настройки ради тестового запуска.

## Воспроизводимый benchmark

Инструмент `tools/validate_runtime.py` использует стандартную библиотеку Python. Путь движка и каталог результатов передаются явно. Каталог результатов должен находиться вне исходного проекта:

```powershell
python tools/validate_runtime.py --engine <editor-executable> --work-dir <results-directory> --runs 3
```

Команда сначала проверяет копию этого примера, затем сравнивает 1000 отдельных описаний с 20 тематическими файлами по 50 вложенных классов. Дополнительно доступны `--count`, `--group-size`, `--timeout` и `--project`. Каждый запуск создает новый подкаталог результатов, не удаляя старые файлы. Логи, JSON и временные настройки находятся внутри него.

На Windows можно дополнительно экспортировать и запустить пример с указанным release-шаблоном:

```powershell
python tools/validate_runtime.py --engine <editor-executable> --work-dir <results-directory> --runs 3 --release-template <windows-release-template>
```

Этот параметр не устанавливает шаблоны глобально. Версия шаблона фиксируется в отчете; ее совпадение с исходниками не предполагается автоматически. Экспортная проверка в инструменте пока поддерживает Windows, остальные runtime/benchmark-проверки используют платформу переданного редактора.

Измеряются время первого импорта нового проектного кэша, загрузка скриптов, создание описаний, Godot-tracked static memory и время процесса. Выводятся отдельные выборки, медиана и диапазон. Новый проектный кэш не означает холодный системный дисковый кэш; повторения используют новые процессы при прогретом OS cache. Static memory — не RSS. Эти измерения не доказывают рост FPS и не измеряют скорость Game Database или обновления одного файла.

Game Database diagnostics are shown in the Problems panel, marked [Game Database]. Only actionable problems are reported: unreadable or malformed scripts, invalid literal IDs and duplicate IDs. Dynamic values, inherited defaults and other static-index limitations do not produce diagnostics.

## Автоматическая проверка редактора

Тестовый плагин в `tests/editor_probe/` выключен по умолчанию. Запускатель создает новую копию примера, включает плагин только в ней и сохраняет логи и JSON-отчет:

```powershell
python tools/validate_editor.py --engine <rebuilt-editor-executable> --work-dir <results-outside-project>
```

Проверяются сценарии: фильтры, колонки, переходы к правильной строке, несохраненные ID/имя/строка без сохранения файла, общий индекс Search Everywhere, добавление/переименование/удаление, изменения того же размера, диагностика дубликатов, изоляция ошибки разбора и отсутствие исполнения динамического конструктора. Переносы CRLF учитываются при проверке строк.

Копия использует отдельные настройки редактора и ограничение 120 секунд. Успех требует exit 0 и не менее 27 успешных проверок в JSON. Ошибка синтаксиса в отрицательном тестовом файле ожидаема; ориентироваться нужно на итоговый отчет. Проверяется UI-модель и сигналы в headless-режиме; визуальное оформление, масштабирование и физические двойные щелчки/Shift требуют отдельной интерактивной проверки.


## Entity references in the inspector

Use `@export_entity_id("weapons.swords") var definition_id: StringName` in place of `@export` to enable the searchable Game Database picker. Omit the category to allow any indexed entity. The inspector preserves manual ID entry, offers selection and source-navigation buttons, and warns about missing, duplicate or wrong-category IDs. The scene stores only a StringName; runtime lookup remains project-defined.

Game Database display names inherit from the nearest parent that declares readable name metadata when the current class does not provide it. Within each class the priority is `display_name`, `display_name_fallback`, then `display_name_key`. Local aliases take precedence over parent aliases. Explicit empty names are preserved; dynamic overrides block inherited names instead of showing stale parent values. Parent scripts are read without executing constructors, including local, global-class and path-based inheritance (up to 32 levels).
