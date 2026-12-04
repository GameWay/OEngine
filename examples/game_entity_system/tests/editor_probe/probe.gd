@tool
extends EditorPlugin

var checks: Array[Dictionary] = []
var failures: Array[String] = []
var database: Control
var entity_tree: Tree
var query: LineEdit
var category_filter: OptionButton
var diagnostics: Tree
var refresh_button: Button
var original_swords: String = ""
var editor_buffer: CodeEdit
var started: int = 0

func _enter_tree() -> void:
    call_deferred("_run")

func _check(condition: bool, label: String, detail: String = "") -> void:
    checks.append({"check": label, "passed": condition, "detail": detail})
    print("EDITOR_PROBE: %s %s %s" % ["PASS" if condition else "FAIL", label, detail])
    if not condition:
        failures.append(label)

func _find(root: Node, node_name: String) -> Node:
    if root.name == node_name:
        return root
    for child in root.get_children(true):
        var result = _find(child, node_name)
        if result != null:
            return result
    return null

func _wait_until(predicate: Callable, label: String, timeout_ms: int = 15000) -> bool:
    var deadline = Time.get_ticks_msec() + timeout_ms
    while Time.get_ticks_msec() < deadline:
        if predicate.call():
            return true
        await get_tree().create_timer(0.05).timeout
    _check(false, label, "Timed out")
    return false

func _rows() -> Array[TreeItem]:
    var result: Array[TreeItem] = []
    if entity_tree == null or entity_tree.get_root() == null:
        return result
    var row = entity_tree.get_root().get_first_child()
    while row != null:
        result.append(row)
        row = row.get_next()
    return result

func _row_by_id(entity_id: String) -> TreeItem:
    for row in _rows():
        if row.get_text(0) == entity_id:
            return row
    return null

func _source_line(source: String, declaration: String) -> int:
    # Native FileAccess reads preserve CRLF; compare normalized lines only.
    return Array(source.replace("\r\n", "\n").split("\n")).find(declaration)

func _select_filter(filter: OptionButton, value: String) -> bool:
    for i in range(filter.item_count):
        if String(filter.get_item_metadata(i)) == value:
            filter.select(i)
            filter.item_selected.emit(i)
            return true
    return false

func _set_query(value: String) -> void:
    query.text = value
    query.text_changed.emit(value)

func _refresh() -> void:
    refresh_button.pressed.emit()

func _diagnostic_text() -> String:
    var text = ""
    if diagnostics == null or diagnostics.get_root() == null:
        return text
    var row = diagnostics.get_root().get_first_child()
    while row != null:
        text += row.get_text(0) + " " + row.get_text(1) + "\n"
        row = row.get_next()
    return text

func _write(path: String, text: String) -> void:
    var file = FileAccess.open(path, FileAccess.WRITE)
    if file == null:
        _check(false, "Write isolated fixture", path)
        return
    file.store_string(text)
    file.close()

func _scan() -> void:
    var filesystem = get_editor_interface().get_resource_filesystem()
    if filesystem.is_scanning():
        await _wait_until(func(): return not filesystem.is_scanning(), "Wait existing scan")
    filesystem.scan()
    await get_tree().create_timer(0.15).timeout
    await _wait_until(func(): return not filesystem.is_scanning(), "Wait fixture scan")
    _refresh()
    await get_tree().create_timer(0.15).timeout

func _fixture(entity_id: String, title: String = "Probe") -> String:
    return "extends EntityContainer\nfunc _init():\n\tcategory = &\"weapons.swords\"\nclass Extra extends ItemDesc:\n\tfunc _init() -> void:\n\t\tid = &\"%s\"\n\t\tdisplay_name = \"%s\"\n\t\tcategory = &\"weapons.swords\"\n" % [entity_id, title]

func _finish() -> void:
    if editor_buffer != null and is_instance_valid(editor_buffer) and not original_swords.is_empty():
        editor_buffer.text = original_swords
    var report = {"checks": checks, "failures": failures, "passed": failures.is_empty(),
        "elapsed_ms": Time.get_ticks_msec() - started,
        "engine": Engine.get_version_info()}
    _write("res://probe_report.json", JSON.stringify(report, "  "))
    print("EDITOR_PROBE_RESULT: %d checks, %d failures" % [checks.size(), failures.size()])
    get_tree().quit(0 if failures.is_empty() else 1)

func _run() -> void:
    started = Time.get_ticks_msec()
    var base = get_editor_interface().get_base_control()
    if not await _wait_until(func(): return _find(base, "GameDatabase") != null, "Game Database exists"):
        _finish()
        return
    database = _find(base, "GameDatabase") as Control
    entity_tree = _find(database, "Entities") as Tree
    query = _find(database, "Query") as LineEdit
    category_filter = _find(database, "CategoryFilter") as OptionButton
    var problems = _find(base, "Problems")
    diagnostics = _find(problems, "Diagnostics") as Tree if problems != null else null
    _check(_find(database, "Diagnostics") == null, "Game Database has no diagnostics panel")
    refresh_button = _find(database, "Refresh") as Button
    _check(entity_tree != null and query != null and category_filter != null
        and diagnostics != null and refresh_button != null, "Stable UI controls exist")
    if entity_tree == null or refresh_button == null:
        _finish()
        return
    _refresh()
    await _wait_until(func(): return category_filter.item_count >= 3, "Categories indexed")
    _check(category_filter.get_selected_metadata() == "" and category_filter.get_item_text(0) == "None" and _rows().is_empty(), "None selected and table empty at startup")
    _check(_select_filter(category_filter, "weapons.swords"), "Initial category selected")
    _check(_rows().size() == 3, "Only selected category is displayed")
    var fire = _row_by_id("item.fire_sword")
    _check(fire != null, "Fire sword found")
    if fire != null:
        _check(entity_tree.columns == 3, "Only universal entity columns")
        var source: Dictionary = fire.get_metadata(0)
        original_swords = FileAccess.get_file_as_string("res://content/items_swords.gd")
        var expected_line = _source_line(original_swords, "class FireSword extends ItemDesc:")
        _check(fire.get_text(2) == "res://content/items_swords.gd:%d" % (expected_line + 1), "Source column")
        _check(source.get("path") == "res://content/items_swords.gd" and source.get("line") == expected_line,
            "Zero-based source metadata", "expected line=%d actual=%s" % [expected_line, JSON.stringify(source)])
    _check(_select_filter(category_filter, "weapons.swords"), "Sword category available")
    _check(_rows().size() == 3, "Combined type/category filters yield three")
    _set_query("FireSword")
    _check(_rows().size() == 1, "Class-name search yields one")
    _select_filter(category_filter, "")
    _set_query("")
    _check(_rows().is_empty(), "None clears the table")
    _select_filter(category_filter, "weapons.swords")

    # Open a real script through the panel, then mutate only its unsaved CodeEdit.
    fire = _row_by_id("item.fire_sword")
    if fire != null:
        entity_tree.set_selected(fire, 0)
        entity_tree.item_activated.emit()
        await get_tree().create_timer(0.2).timeout
        var script_editor = get_editor_interface().get_script_editor()
        var current = script_editor.get_current_script()
        _check(current != null and current.resource_path == "res://content/items_swords.gd", "Panel navigation opens source")
        var active = script_editor.get_current_editor()
        if active != null:
            editor_buffer = active.get_base_editor() as CodeEdit
        if editor_buffer != null:
            var old_fire_line = _source_line(original_swords, "class FireSword extends ItemDesc:")
            _check(editor_buffer.get_caret_line() == old_fire_line, "Panel navigation caret matches class",
                "expected=%d actual=%d" % [old_fire_line, editor_buffer.get_caret_line()])
            var edited = "# unsaved probe line\n" + original_swords.replace("item.fire_sword", "item.flame_sword").replace("Огненный меч", "Пламенный меч")
            editor_buffer.text = edited
            await _wait_until(func(): return _row_by_id("item.flame_sword") != null, "Unsaved buffer indexed")
            var changed = _row_by_id("item.flame_sword")
            _check(changed != null and _row_by_id("item.fire_sword") == null, "Unsaved ID replaces old ID")
            if changed != null:
                _check(changed.get_text(1) == "Пламенный меч" and int(changed.get_metadata(0).get("line")) == old_fire_line + 1,
                    "Unsaved name and shifted source line", "expected line=%d actual line=%s name=%s" % [old_fire_line + 1, changed.get_metadata(0).get("line"), changed.get_text(1)])
            _check(FileAccess.get_file_as_string("res://content/items_swords.gd") == original_swords, "Index does not save buffer")
            await _check_global_search("item.flame_sword", "Пламенный меч", old_fire_line + 1)
            editor_buffer.text = original_swords
            await _wait_until(func(): return _row_by_id("item.fire_sword") != null, "Restore buffer")
        else:
            _check(false, "Public CodeEdit available")

    # Add, overwrite with equal length, rename, duplicate and delete isolated files.
    var extra_path = "res://probe_extra.gd"
    _write(extra_path, _fixture("item.probe_one"))
    await _scan()
    await _wait_until(func(): return _row_by_id("item.probe_one") != null, "Added file indexed")
    _check(_rows().size() == 4 and _row_by_id("item.probe_one") != null, "Added file indexed")
    var old_stamp = FileAccess.get_modified_time(extra_path)
    var old_size = FileAccess.get_file_as_bytes(extra_path).size()
    _write(extra_path, _fixture("item.probe_two"))
    _refresh()
    await _wait_until(func(): return _row_by_id("item.probe_two") != null, "Same-size content refresh")
    _check(_row_by_id("item.probe_one") == null and FileAccess.get_file_as_bytes(extra_path).size() == old_size,
        "Same-size edit replaces stale ID", "mtime same: %s" % [old_stamp == FileAccess.get_modified_time(extra_path)])
    var renamed_path = "res://probe_renamed.gd"
    var rename_error = DirAccess.rename_absolute(ProjectSettings.globalize_path(extra_path), ProjectSettings.globalize_path(renamed_path))
    _check(rename_error == OK, "Fixture rename")
    await _scan()
    await _wait_until(func(): return _row_by_id("item.probe_two") != null and _row_by_id("item.probe_two").get_metadata(0).get("path") == renamed_path, "Renamed source updated")
    var renamed = _row_by_id("item.probe_two")
    _check(renamed != null and renamed.get_metadata(0).get("path") == renamed_path, "Rename preserves ID and updates path")
    _write("res://probe_duplicate.gd", _fixture("item.probe_two"))
    await _scan()
    await _wait_until(func(): return _rows().size() == 5 and _diagnostic_text().contains("Duplicate ID"), "Duplicate diagnostics ready")
    var duplicate_messages = _diagnostic_text()
    _check(duplicate_messages.contains("probe_duplicate.gd") and duplicate_messages.contains("probe_renamed.gd")
        and duplicate_messages.count("Duplicate ID") >= 2, "Duplicate diagnostics reference both sources")
    _write("res://probe_broken.gd", "extends EntityContainer\nclass Broken extends ItemDesc:\n\tfunc _init(\n")
    await _scan()
    await _wait_until(func(): return _diagnostic_text().contains("probe_broken.gd"), "Broken-file diagnostics ready")
    _check(_row_by_id("item.fire_sword") != null and _rows().size() == 5
        and _diagnostic_text().contains("probe_broken.gd"), "Syntax error isolated from valid files")
    _write("res://probe_dynamic.gd", "@tool\nextends EntityContainer\nfunc _init():\n\tcategory = &\"weapons.swords\"\nclass Dynamic extends ItemDesc:\n\tfunc _init() -> void:\n\t\tid = compute_id()\n\tfunc compute_id() -> StringName:\n\t\tvar file = FileAccess.open(\"res://probe_SIDE_EFFECT.txt\", FileAccess.WRITE)\n\t\tfile.store_string(\"executed\")\n\t\treturn &\"item.dynamic\"\n")
    await _scan()
    await _wait_until(func(): return _rows().size() == 6, "Dynamic definition indexed as unknown")
    var dynamic_unknown = false
    for row in _rows():
        if row.get_metadata(0).get("path") == "res://probe_dynamic.gd":
            dynamic_unknown = row.get_text(0) != "item.dynamic"
    _check(dynamic_unknown and not _diagnostic_text().contains("probe_dynamic.gd"), "Dynamic metadata remains unknown")
    _check(not FileAccess.file_exists("res://probe_SIDE_EFFECT.txt"), "Index never executes dynamic constructor")
    for fixture_path in [renamed_path, "res://probe_duplicate.gd", "res://probe_broken.gd", "res://probe_dynamic.gd"]:
        DirAccess.remove_absolute(ProjectSettings.globalize_path(fixture_path))
    await _scan()
    await _wait_until(func(): return _rows().size() == 3, "Deleted fixtures removed")
    _check(_rows().size() == 3 and not _diagnostic_text().contains("probe_"), "Deletion removes entities and diagnostics")
    # Publish through the real workspace signal to exercise producer lifecycle.
    var workspace = Engine.get_singleton("GDScriptLanguageProtocol").get_workspace()
    var stale_path = "res://probe_stale.gd"
    var old_source = "extends RefCounted\nconst VALUE = 1\n"
    var new_source = "extends RefCounted\nconst VALUE = 2\n"
    var stale_diagnostic = [{"severity": 1, "message": "PROBLEMS_STALE_TEST", "range": {"start": {"line": 1, "character": 0}}}]
    _write(stale_path, old_source)
    workspace.emit_signal("diagnostics_updated", stale_path, stale_diagnostic, -1, old_source)
    await _wait_until(func(): return _diagnostic_text().contains("PROBLEMS_STALE_TEST"), "Built-in diagnostic published")
    _write(stale_path, new_source)
    await _wait_until(func(): return not _diagnostic_text().contains("PROBLEMS_STALE_TEST"), "External edit clears stale built-in diagnostics without filesystem scan")
    _check(not _diagnostic_text().contains("PROBLEMS_STALE_TEST"), "Same-size source edit invalidates built-in results")
    workspace.emit_signal("diagnostics_updated", stale_path, stale_diagnostic, 8421, new_source)
    await _wait_until(func(): return _diagnostic_text().contains("PROBLEMS_STALE_TEST"), "External client diagnostic published")
    workspace.emit_signal("diagnostics_updated", stale_path, [], -1, new_source)
    await _wait_until(func(): return not _diagnostic_text().contains("PROBLEMS_STALE_TEST"), "Empty publication clears errors")
    workspace.emit_signal("diagnostics_cleared", stale_path, -1)
    await get_tree().create_timer(0.1).timeout
    _check(not _diagnostic_text().contains("PROBLEMS_STALE_TEST"), "Closing clean producer does not resurrect older client errors")
    workspace.emit_signal("diagnostics_updated", stale_path, stale_diagnostic, 8421, new_source)
    await _wait_until(func(): return _diagnostic_text().contains("PROBLEMS_STALE_TEST"), "Client diagnostic republished")
    _write(stale_path, old_source)
    await _wait_until(func(): return not _diagnostic_text().contains("PROBLEMS_STALE_TEST"), "External edit clears stale client diagnostics")
    _check(not _diagnostic_text().contains("PROBLEMS_STALE_TEST"), "Same-size source edit invalidates client results")
    DirAccess.remove_absolute(ProjectSettings.globalize_path(stale_path))
    if editor_buffer != null:
        editor_buffer.text = original_swords + "\nfunc _problems_regression() -> void:\n    print(PROBLEMS_UNDECLARED_SYMBOL)\n"
        editor_buffer.get_parent().emit_signal("validate_script")
        await _wait_until(func(): return _diagnostic_text().contains("PROBLEMS_UNDECLARED_SYMBOL"), "Actual built-in validation publishes an unsaved error")
        await get_tree().create_timer(0.7).timeout
        _check(_diagnostic_text().contains("PROBLEMS_UNDECLARED_SYMBOL"), "Current unsaved errors survive stale-result polling", _diagnostic_text())
        get_editor_interface().get_resource_filesystem().emit_signal("script_classes_updated")
        await get_tree().create_timer(1.0).timeout
        await _wait_until(func(): return _diagnostic_text().contains("PROBLEMS_UNDECLARED_SYMBOL"), "Registry update revalidates actual open-script errors")
        _check(_diagnostic_text().contains("PROBLEMS_UNDECLARED_SYMBOL"), "Registry refresh preserves real problems after validation", _diagnostic_text())
        editor_buffer.text = original_swords
        editor_buffer.get_parent().emit_signal("validate_script")
        await _wait_until(func(): return not _diagnostic_text().contains("PROBLEMS_UNDECLARED_SYMBOL"), "Fixing unsaved code removes actual problems")
        _check(not _diagnostic_text().contains("PROBLEMS_UNDECLARED_SYMBOL"), "Fixed buffer clears actual producer diagnostics")
    var container = EntityContainer.new()
    _check(container.category == &"", "Native category defaults to empty StringName")
    container.category = &"custom"
    _check(typeof(container.category) == TYPE_STRING_NAME and container.category == &"custom", "Native category binding")
    _check(_find(database, "TypeFilter") == null, "No engine game-type filter")
    _write("res://probe_categories.gd", "class_name ProbeCategoryConstants\nextends RefCounted\nclass Category:\n\tconst CUSTOM = &\"project_custom\"\n")
    _write("res://probe_container_base.gd", "extends EntityContainer\nfunc _init():\n\tcategory = ProbeCategoryConstants.Category.CUSTOM\n")
    _write("res://probe_custom.gd", "extends \"res://probe_container_base.gd\"\nclass Arbitrary extends RefCounted:\n\tvar id = &\"custom.entry\"\n")
    await _scan()
    await _wait_until(func(): return _select_filter(category_filter, "project_custom"), "Custom category available")
    await _wait_until(func(): return _row_by_id("custom.entry") != null, "Arbitrary entity in inherited container")
    var custom = _row_by_id("custom.entry")
    _check(custom != null and String(category_filter.get_selected_metadata()) == "project_custom", "Category resolves external nested StringName constant")
    _write("res://probe_categories.gd", "class_name ProbeCategoryConstants\nextends RefCounted\nclass Category:\n\tconst CUSTOM = &\"project_updated\"\n")
    await _scan()
    await _wait_until(func(): return _select_filter(category_filter, "project_updated"), "Updated category available")
    await _wait_until(func(): return _row_by_id("custom.entry") != null and String(category_filter.get_selected_metadata()) == "project_updated", "Dependent category updates after constant edit")
    _check(_row_by_id("custom.entry") != null and String(category_filter.get_selected_metadata()) == "project_updated", "Category changes propagate")
    for fixture_path in ["res://probe_categories.gd", "res://probe_container_base.gd", "res://probe_custom.gd"]:
        DirAccess.remove_absolute(ProjectSettings.globalize_path(fixture_path))
    await _scan()
    await _check_inherited_entity_names()
    await _check_entity_picker()
    _finish()

func _check_global_search(entity_id: String, title: String, expected_line: int) -> void:
    var root = get_editor_interface().get_base_control().get_tree().root
    var search = _find(root, "GlobalSearch")
    var dialog = _find(root, "GlobalSearchDialog") as ConfirmationDialog
    _check(search != null and dialog != null, "Search Everywhere controls exist")
    if dialog == null:
        return
    var tabs = _find(dialog, "Categories") as TabBar
    var search_query = _find(dialog, "Query") as LineEdit
    var results = _find(dialog, "Results") as ItemList
    if tabs == null or search_query == null or results == null:
        _check(false, "Search controls available")
        return
    dialog.popup_centered(Vector2i(850, 570))
    tabs.current_tab = 6
    search_query.text = entity_id
    search_query.text_changed.emit(entity_id)
    await _wait_until(func(): return results.item_count == 1, "Search resolves unsaved entity")
    _check(results.item_count == 1 and results.get_item_text(0).contains(entity_id)
        and results.get_item_text(0).contains(title), "Search uses shared unsaved entity index")
    if results.item_count == 1:
        results.select(0)
        results.item_activated.emit(0)
        await get_tree().create_timer(0.15).timeout
        var scripts = get_editor_interface().get_script_editor()
        var current = scripts.get_current_script()
        var active = scripts.get_current_editor()
        var code = active.get_base_editor() as CodeEdit if active != null else null
        _check(current != null and current.resource_path == "res://content/items_swords.gd"
            and code != null and code.get_caret_line() == expected_line,
            "Search navigation opens shifted unsaved declaration",
            "expected line=%d actual=%s" % [expected_line, code.get_caret_line() if code != null else "no CodeEdit"])
    dialog.hide()

func _check_entity_picker() -> void:
    var path = "res://probe_entity_reference.gd"
    _write(path, "@tool\nextends Node\nconst CATEGORY = &\"weapons.swords\"\n@export_entity_id(CATEGORY) var definition_id: StringName\n@export_entity_id var any_id: StringName\n")
    await _scan()
    var script = load(path) as GDScript
    _check(script != null and script.can_instantiate(), "Entity annotation compiles")
    if script == null or not script.can_instantiate():
        return
    var target = script.new()
    var scene_root = get_editor_interface().get_edited_scene_root()
    scene_root.add_child(target)
    target.owner = scene_root
    var hint_ok = false
    var any_ok = false
    for info in target.get_property_list():
        if info.name == "definition_id":
            hint_ok = info.type == TYPE_STRING_NAME and info.hint == PROPERTY_HINT_ENTITY_ID and info.hint_string == "weapons.swords"
        if info.name == "any_id":
            any_ok = info.hint == PROPERTY_HINT_ENTITY_ID and info.hint_string == ""
    _check(hint_ok and any_ok, "Category constant and optional annotation hints preserved")
    var invalid = GDScript.new()
    invalid.source_code = "extends RefCounted\n@export_entity_id var wrong_type: int\n"
    _check(invalid.reload() == ERR_PARSE_ERROR, "Entity annotation rejects non-StringName properties")
    var inspector = get_editor_interface().get_inspector()
    inspector.edit(target)
    await _wait_until(func(): return _find(inspector, "EntityMenuButton") != null, "Entity inspector editor created")
    var pick = _find(inspector, "EntityMenuButton") as Button
    if pick == null:
        inspector.edit(null)
        target.free()
        return
    var property = pick.get_parent()
    while property != null and not property is EditorProperty:
        property = property.get_parent()
    var picker = _find(property, "EntityDropdown") as PopupPanel
    var results = _find(property, "EntityResults") as Tree
    var search = _find(property, "EntityQuery") as LineEdit
    var warning = _find(property, "EntityIDWarning") as Label
    _check(_find(property, "ClearEntity") == null, "No separate Clear button")
    var entity_menu = _find(property, "EntityContextMenu") as PopupMenu
    pick.pressed.emit()
    entity_menu.hide()
    entity_menu.id_pressed.emit(0)
    await _wait_until(func(): return results.get_root() != null and results.get_root().get_child_count() == 3, "Picker filters indexed category")
    _check(results.columns == 2 and results.get_root().get_child_count() == 3, "Picker contains only selected category and two columns")
    search.text = "FireSword"
    search.text_changed.emit(search.text)
    _check(results.get_root().get_child_count() == 1, "Picker searches class or ID")
    search.text = "Огненный меч"
    search.text_changed.emit(search.text)
    _check(results.get_root().get_child_count() == 1, "Picker searches display names")
    var chosen = results.get_root().get_first_child()
    chosen.select(0)
    await _wait_until(func(): return target.definition_id == &"item.fire_sword", "Choosing entity writes StringName")
    _check(target.definition_id == &"item.fire_sword" and typeof(target.definition_id) == TYPE_STRING_NAME, "Selection preserves StringName ID")
    var history_manager = get_undo_redo()
    var history = history_manager.get_history_undo_redo(history_manager.get_object_history_id(target))
    history.undo()
    _check(target.definition_id == &"", "Entity selection supports undo")
    history.redo()
    _check(target.definition_id == &"item.fire_sword", "Entity selection supports redo")
    property.update_property()
    _check(not warning.visible and not entity_menu.is_item_disabled(1), "Valid ID has source navigation and no warning")
    var scene = PackedScene.new()
    _check(scene.pack(target) == OK and ResourceSaver.save(scene, "res://probe_reference.tscn") == OK, "Entity reference scene saves")
    var restored = (load("res://probe_reference.tscn") as PackedScene).instantiate()
    _check(restored.definition_id == &"item.fire_sword", "Saved scene preserves entity ID")
    restored.free()
    target.definition_id = &"npc.city.guard"
    property.update_property()
    await _wait_until(func(): return warning.visible, "Wrong-category warning updated")
    _check(warning.visible and entity_menu.is_item_disabled(1), "Wrong-category ID is flagged")
    var input = _find(property, "EntityIDValue") as LineEdit
    input.text = "missing.entity"
    input.text_changed.emit(input.text)
    await _wait_until(func(): return target.definition_id == &"missing.entity", "Manual ID entry updates StringName")
    property.update_property()
    await _wait_until(func(): return warning.visible, "Missing-ID warning updated")
    _check(warning.visible, "Missing entity ID is flagged")
    input.text = ""
    input.text_changed.emit(input.text)
    await _wait_until(func(): return target.definition_id == &"", "Manual clearing removes entity ID")
    property.update_property()
    _check(target.definition_id == &"" and not warning.visible, "Empty reference is valid")
    target.definition_id = &"item.fire_sword"
    property.update_property()
    _write("res://probe_picker_duplicate.gd", "extends EntityContainer\nfunc _init():\n\tcategory = &\"weapons.swords\"\nclass Duplicate:\n\tvar id = &\"item.fire_sword\"\n")
    await _scan()
    await _wait_until(func(): return warning.visible, "Duplicate ID updates inspector warning")
    pick.pressed.emit()
    entity_menu.hide()
    entity_menu.id_pressed.emit(0)
    search.text = "item.fire_sword"
    search.text_changed.emit(search.text)
    _check(results.get_root().get_child_count() == 2 and not results.get_root().get_first_child().is_selectable(0), "Duplicate IDs cannot be chosen")
    picker.hide()
    DirAccess.remove_absolute(ProjectSettings.globalize_path("res://probe_picker_duplicate.gd"))
    await _scan()
    await _wait_until(func(): return not warning.visible, "Removing duplicate restores valid reference")
    entity_menu.id_pressed.emit(1)
    await get_tree().create_timer(0.1).timeout
    _check(get_editor_interface().get_script_editor().get_current_script().resource_path == "res://content/items_swords.gd", "Entity source button opens declaration")
    property.set_read_only(true)
    _check(entity_menu.is_item_disabled(0) and not input.editable, "Read-only properties disable editing")
    inspector.edit(null)
    target.free()
    DirAccess.remove_absolute(ProjectSettings.globalize_path(path))
    DirAccess.remove_absolute(ProjectSettings.globalize_path("res://probe_reference.tscn"))

func _check_inherited_entity_names() -> void:
    _write("res://probe_named_base.gd", "class_name ProbeNamedBase\nextends RefCounted\nvar display_name: String = \"Parent label\"\n")
    var catalog = "extends EntityContainer\nfunc _init():\n\tcategory = &\"inheritance\"\n"
    catalog += "class LocalBase extends RefCounted:\n\tvar display_name_fallback = \"Local fallback\"\n"
    catalog += "class LocalChild extends LocalBase:\n\tvar id = &\"inherit.local\"\n"
    catalog += "class Mid extends ProbeNamedBase:\n\tpass\nclass Inherited extends Mid:\n\tvar id = &\"inherit.global\"\n"
    catalog += "class Override extends ProbeNamedBase:\n\tvar id = &\"inherit.override\"\n\tvar display_name_key = \"CHILD_KEY\"\n"
    catalog += "class Empty extends ProbeNamedBase:\n\tvar id = &\"inherit.empty\"\n\tfunc _init():\n\t\tdisplay_name = \"\"\n"
    catalog += "class Dynamic extends ProbeNamedBase:\n\tvar id = &\"inherit.dynamic\"\n\tfunc _init():\n\t\tdisplay_name = compute_name()\n\tfunc compute_name():\n\t\treturn \"runtime\"\n"
    catalog += "class PathChild extends \"res://probe_named_base.gd\":\n\tvar id = &\"inherit.path\"\n"
    _write("res://probe_named_catalog.gd", catalog)
    await _scan()
    await _wait_until(func(): return _select_filter(category_filter, "inheritance"), "Inherited-name category indexed")
    var local = _row_by_id("inherit.local")
    var inherited = _row_by_id("inherit.global")
    var overridden = _row_by_id("inherit.override")
    var empty_name = _row_by_id("inherit.empty")
    var dynamic_name = _row_by_id("inherit.dynamic")
    var path_child = _row_by_id("inherit.path")
    _check(local != null and local.get_text(1) == "Local fallback", "Name inherits from local parent")
    _check(inherited != null and inherited.get_text(1) == "Parent label", "Name inherits through multiple global and local parents")
    _check(overridden != null and overridden.get_text(1) == "CHILD_KEY", "Local name alias overrides parent name")
    _check(empty_name != null and empty_name.get_text(1) == "", "Explicit empty name overrides parent")
    _check(dynamic_name != null and dynamic_name.get_text(1) == "Dynamic", "Dynamic override does not display stale inherited name")
    _check(path_child != null and path_child.get_text(1) == "Parent label", "Name inherits from path-based parent")
    _write("res://probe_named_base.gd", "class_name ProbeNamedBase\nextends RefCounted\nvar display_name: String = \"Updated parent\"\n")
    await _scan()
    await _wait_until(func(): return _row_by_id("inherit.global") != null and _row_by_id("inherit.global").get_text(1) == "Updated parent", "Parent name change propagated")
    _check(_row_by_id("inherit.global") != null and _row_by_id("inherit.global").get_text(1) == "Updated parent", "Updating parent refreshes inherited names")
    for path in ["res://probe_named_base.gd", "res://probe_named_catalog.gd"]:
        DirAccess.remove_absolute(ProjectSettings.globalize_path(path))
    await _scan()
