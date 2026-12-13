/**************************************************************************/
/*  editor_property_entity_id.cpp                                       */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "editor_property_entity_id.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/gui/editor_entity_index.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/popup.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/tree.h"
#include "scene/gui/popup_menu.h"

Dictionary EditorPropertyEntityID::_resolve(const String &p_id) const {
	Dictionary result;
	if (!index || p_id.is_empty()) {
		return result;
	}
	int count = 0;
	for (const EditorLanguage::EntityDefinition &entry : index->get_entries()) {
		if (String(entry.fields.get("id", String())) != p_id) {
			continue;
		}
		count++;
		if (category.is_empty() || String(entry.fields.get("category", String())) == category) {
			result["path"] = entry.path;
			result["line"] = entry.line;
		}
	}
	return count == 1 ? result : Dictionary();
}
void EditorPropertyEntityID::_text_changed(const String &p_text) {
	if (!read_only) {
		emit_changed(get_edited_property(), StringName(p_text));
	}
}
void EditorPropertyEntityID::_open_menu() {
	menu->set_item_disabled(0, read_only);
	menu->set_item_disabled(1, _resolve(value->get_text()).is_empty());
	menu->set_position(menu_button->get_screen_position() + Vector2(0, menu_button->get_size().y));
	menu->reset_size();
	menu->popup();
}

void EditorPropertyEntityID::_menu_selected(int p_id) {
	if (p_id == 0) {
		_open_picker();
	} else if (p_id == 1) {
		_open_source();
	}
}

void EditorPropertyEntityID::_open_picker() {
	if (read_only) {
		return;
	}
	query->clear();
	_filter();
	dropdown->set_position(value->get_screen_position() + Vector2(0, value->get_size().y));
	dropdown->popup(Rect2i(dropdown->get_position(), Vector2i(MAX(int(value->get_size().x + menu_button->get_size().x), int(420 * EDSCALE)), int(300 * EDSCALE))));
	query->grab_focus();
	if (index) {
		index->refresh();
	}
}
void EditorPropertyEntityID::_filter() {
	results->clear();
	TreeItem *root = results->create_item();
	int count = 0;
	const String search = query->get_text().strip_edges();
	if (index) {
		HashMap<String, int> id_counts;
		for (const EditorLanguage::EntityDefinition &entry : index->get_entries()) {
			id_counts[String(entry.fields.get("id", String()))]++;
		}
		for (const EditorLanguage::EntityDefinition &entry : index->get_entries()) {
			const String entry_category = entry.fields.get("category", String());
			const String id = entry.fields.get("id", String());
			const String name = entry.fields.get("display_name", entry.class_name);
			if (id.is_empty() || (!category.is_empty() && entry_category != category) || (!search.is_empty() && (id + " " + name + " " + entry.class_name + " " + entry_category).findn(search) == -1)) {
				continue;
			}
			TreeItem *row = results->create_item(root);
			row->set_text(0, id);
			row->set_text(1, name);
			row->set_metadata(0, id);
			const bool valid = id_counts[id] == 1;
			for (int column = 0; column < 2; column++) {
				row->set_selectable(column, valid);
				row->set_tooltip_text(column, valid ? id + "\n" + name + "\n" + vformat("%s:%d", entry.path, entry.line + 1) : TTR("This entity ID has duplicate declarations."));
			}
			count++;
		}
	}
	empty->set_visible(count == 0);
	empty->set_text(index && index->is_indexing() ? TTR("Indexing entities...") : TTR("No matching entities found."));
}
void EditorPropertyEntityID::_choose() {
	TreeItem *row = results->get_selected();
	if (read_only || !row || _resolve(row->get_metadata(0)).is_empty()) {
		return;
	}
	emit_changed(get_edited_property(), StringName(String(row->get_metadata(0))));
	update_property();
	dropdown->hide();
}
void EditorPropertyEntityID::_open_source() {
	Dictionary location = _resolve(value->get_text());
	if (location.is_empty()) {
		return;
	}
	Ref<Script> script = ResourceLoader::load(location["path"]);
	if (script.is_valid() && ScriptEditor::get_singleton()->edit(script, location["line"], 0)) {
		ScriptEditor::get_singleton()->focus_editor();
	}
}
void EditorPropertyEntityID::_index_changed() {
	if (get_edited_object()) {
		update_property();
	}
	if (dropdown->is_visible()) {
		_filter();
	}
}
void EditorPropertyEntityID::update_property() {
	const String id = get_edited_property_value();
	if (value->get_text() != id) {
		value->set_text(id);
	}
	value->set_tooltip_text(id);
	const bool valid = !_resolve(id).is_empty();
	menu->set_item_disabled(1, !valid);
	warning->set_visible(!id.is_empty() && !valid && index && !index->is_indexing());
	warning->set_text(category.is_empty() ? TTR("Entity ID is missing or ambiguous in Game Database.") : vformat(TTR("Entity ID is missing, ambiguous or outside category '%s'."), category));
}
void EditorPropertyEntityID::_set_read_only(bool p_read_only) {
	read_only = p_read_only;
	value->set_editable(!read_only);
	menu->set_item_disabled(0, read_only);
	if (read_only) {
		dropdown->hide();
	}
}
void EditorPropertyEntityID::_notification(int p_what) {
	if (p_what == NOTIFICATION_READY || p_what == NOTIFICATION_THEME_CHANGED) {
		menu_button->set_button_icon(get_editor_theme_icon(SNAME("GuiTabMenuHl")));
		warning->add_theme_color_override(SNAME("font_color"), get_theme_color(SNAME("warning_color"), SNAME("Editor")));
	}
	if (p_what == NOTIFICATION_READY) {
		index = EditorEntityIndex::get_singleton();
		if (index) {
			index->connect("changed", callable_mp(this, &EditorPropertyEntityID::_index_changed));
		}
		if (get_edited_object()) {
			update_property();
		}
	}
}
EditorPropertyEntityID::EditorPropertyEntityID(const String &p_category) {
	category = p_category;
	VBoxContainer *content = memnew(VBoxContainer);
	add_child(content);
	HBoxContainer *row = memnew(HBoxContainer);
	content->add_child(row);
	value = memnew(LineEdit);
	value->set_name("EntityIDValue");
	value->set_h_size_flags(SIZE_EXPAND_FILL);
	value->set_placeholder(TTR("Entity ID"));
	value->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	value->connect(SceneStringName(text_changed), callable_mp(this, &EditorPropertyEntityID::_text_changed));
	row->add_child(value);
	add_focusable(value);
	menu_button = memnew(Button);
	menu_button->set_flat(true);
	menu_button->set_name("EntityMenuButton");
	menu_button->set_tooltip_text(TTR("Entity reference options."));
	menu_button->connect(SceneStringName(pressed), callable_mp(this, &EditorPropertyEntityID::_open_menu));
	row->add_child(menu_button);
	add_focusable(menu_button);
	menu = memnew(PopupMenu);
	menu->set_name("EntityContextMenu");
	menu->add_item(TTR("Choose Entity..."), 0);
	menu->add_item(TTR("Open Entity Declaration"), 1);
	menu->connect("id_pressed", callable_mp(this, &EditorPropertyEntityID::_menu_selected));
	add_child(menu);
	warning = memnew(Label);
	warning->set_name("EntityIDWarning");
	warning->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	warning->hide();
	content->add_child(warning);
	dropdown = memnew(PopupPanel);
	dropdown->set_name("EntityDropdown");
	add_child(dropdown);
	VBoxContainer *picker = memnew(VBoxContainer);
	dropdown->add_child(picker);
	query = memnew(LineEdit);
	query->set_name("EntityQuery");
	query->set_placeholder(TTR("Search entity ID or name..."));
	query->set_clear_button_enabled(true);
	query->connect(SceneStringName(text_changed), callable_mp(this, &EditorPropertyEntityID::_filter).unbind(1));
	picker->add_child(query);
	results = memnew(Tree);
	results->set_name("EntityResults");
	results->set_columns(2);
	results->set_hide_root(true);
	results->set_select_mode(Tree::SELECT_ROW);
	results->set_column_titles_visible(true);
	results->set_column_expand_ratio(0, 2);
	results->set_column_expand_ratio(1, 2);
	for (int column = 0; column < 2; column++) {
		results->set_column_clip_content(column, true);
	}
	results->set_column_title(0, TTR("ID"));
	results->set_column_title(1, TTR("Name"));
	results->set_custom_minimum_size(Size2(380, 220) * EDSCALE);
	results->set_v_size_flags(SIZE_EXPAND_FILL);
	results->connect("item_selected", callable_mp(this, &EditorPropertyEntityID::_choose));
	results->connect("item_activated", callable_mp(this, &EditorPropertyEntityID::_choose));
	picker->add_child(results);
	empty = memnew(Label);
	picker->add_child(empty);
}
