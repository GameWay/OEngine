/**************************************************************************/
/*  game_database_plugin.cpp                                              */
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

#include "game_database_plugin.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/string/translation_server.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/gui/editor_entity_index.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/option_button.h"
#include "scene/gui/tree.h"

namespace {

String selected_filter(const OptionButton *p_filter) {
	return p_filter->get_selected() >= 0 ? String(p_filter->get_selected_metadata()) : String();
}

void update_filter(OptionButton *p_filter, const String &p_none_label, const Array &p_values) {
	const String selected = selected_filter(p_filter);
	p_filter->clear();
	p_filter->add_item(p_none_label);
	p_filter->set_item_metadata(0, String());
	int selected_index = 0;
	for (int i = 0; i < p_values.size(); i++) {
		const String value = p_values[i];
		p_filter->add_item(value);
		p_filter->set_item_metadata(i + 1, value);
		if (value == selected) {
			selected_index = i + 1;
		}
	}
	p_filter->select(selected_index);
}

String field_text(const Dictionary &p_fields, const String &p_key) {
	return p_fields.has(p_key) ? String(p_fields[p_key]) : TTR("Unknown");
}

} // namespace

void GameDatabase::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY:
			_update_theme();
			_refresh();
			break;
		case NOTIFICATION_THEME_CHANGED:
			_update_theme();
			break;
		case NOTIFICATION_VISIBILITY_CHANGED:
			if (is_visible_in_tree() && is_ready()) {
				_refresh();
			}
			break;
	}
}

void GameDatabase::_update_theme() {
	if (!is_inside_tree()) {
		return;
	}
	query->set_right_icon(get_theme_icon(SNAME("Search"), SNAME("EditorIcons")));
	refresh_button->set_button_icon(get_theme_icon(SNAME("Reload"), SNAME("EditorIcons")));
}

void GameDatabase::_refresh() {
	index->refresh();
	status->set_text(TTR("Indexing entities..."));
}

void GameDatabase::_index_changed() {
	Dictionary categories;
	for (const EditorLanguage::EntityDefinition &entry : index->get_entries()) {
		if (entry.fields.has("category")) {
			const String category = entry.fields["category"];
			if (!category.is_empty()) {
				categories[category] = true;
			}
		}
	}
	Array category_values = categories.keys();
	category_values.sort();
	update_filter(category_filter, TTR("None"), category_values);

	_filter_changed();
}

void GameDatabase::_filter_changed() {
	const String search = query->get_text().strip_edges();
	const String category = selected_filter(category_filter);
	entities->clear();
	TreeItem *root = entities->create_item();
	if (category.is_empty()) {
		empty_state->show();
		empty_state->set_text(TTR("Select a category to view entities."));
		status->set_text(vformat(TTR("%d of %d entities"), 0, index->get_entries().size()));
		return;
	}
	int visible_count = 0;
	for (const EditorLanguage::EntityDefinition &entry : index->get_entries()) {
		const String entry_category = entry.fields.get("category", String());
		if (entry_category != category) {
			continue;
		}
		const String id = field_text(entry.fields, "id");
		const String name = !entry.fields.has("display_name") ? entry.class_name : field_text(entry.fields, "display_name");
		if (!search.is_empty() && (id + " " + name + " " + entry.class_name + " " + entry.path).findn(search) == -1) {
			continue;
		}
		TreeItem *row = entities->create_item(root);
		row->set_text(0, id);
		row->set_text(1, name);
		row->set_text(2, field_text(entry.fields, "category"));
		row->set_text(3, vformat("%s:%d", entry.path, entry.line + 1));
		Dictionary source;
		source["path"] = entry.path;
		source["line"] = entry.line;
		row->set_metadata(0, source);
		String tooltip = entry.class_name;
		for (int column = 0; column < entities->get_columns(); column++) {
			row->set_tooltip_text(column, tooltip);
		}
		visible_count++;
	}
	empty_state->set_visible(visible_count == 0);
	empty_state->set_text(index->get_entries().is_empty() ? TTR("No entity definitions found. Extend EntityContainer and add nested entity classes.") : TTR("No entities match the current filters."));
	status->set_text(vformat(TTR("%d of %d entities"), visible_count, index->get_entries().size()));
}

void GameDatabase::_open_source(const String &p_path, int p_line) {
	Ref<Script> script = ResourceLoader::load(p_path);
	if (script.is_valid() && ScriptEditor::get_singleton()->edit(script, p_line, 0)) {
		ScriptEditor::get_singleton()->focus_editor();
	}
}

void GameDatabase::_open_selected() {
	TreeItem *selected = entities->get_selected();
	if (!selected) {
		return;
	}
	const Dictionary source = selected->get_metadata(0);
	_open_source(source["path"], source["line"]);
}

GameDatabase::GameDatabase() {
	set_name("GameDatabase");
	set_title(TTR("Game Database"));
	set_layout_key("GameDatabase");
	set_icon_name("ClassList");
	set_available_layouts(DOCK_LAYOUT_MAIN_SCREEN | DOCK_LAYOUT_FLOATING);
	set_default_slot(DOCK_SLOT_MAIN_SCREEN);

	index = EditorEntityIndex::get_singleton();
	if (!index) {
		index = memnew(EditorEntityIndex);
		index->set_name("EntityIndex");
		add_child(index);
	}
	index->connect("changed", callable_mp(this, &GameDatabase::_index_changed));

	VBoxContainer *content = memnew(VBoxContainer);
	add_child(content);
	HBoxContainer *toolbar = memnew(HBoxContainer);
	content->add_child(toolbar);
	query = memnew(LineEdit);
	query->set_name("Query");
	query->set_placeholder(TTR("Search entity ID, name or class..."));
	query->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	query->set_clear_button_enabled(true);
	query->connect(SceneStringName(text_changed), callable_mp(this, &GameDatabase::_filter_changed).unbind(1));
	toolbar->add_child(query);
	category_filter = memnew(OptionButton);
	category_filter->set_name("CategoryFilter");
	category_filter->add_item(TTR("None"));
	category_filter->set_item_metadata(0, String());
	category_filter->connect(SceneStringName(item_selected), callable_mp(this, &GameDatabase::_filter_changed).unbind(1));
	toolbar->add_child(category_filter);
	refresh_button = memnew(Button);
	refresh_button->set_name("Refresh");
	refresh_button->set_text(TTR("Refresh"));
	refresh_button->set_tooltip_text(TTR("Refresh entity definitions, including unsaved scripts."));
	refresh_button->connect(SceneStringName(pressed), callable_mp(this, &GameDatabase::_refresh));
	toolbar->add_child(refresh_button);

	entities = memnew(Tree);
	entities->set_name("Entities");
	entities->set_columns(4);
	entities->set_hide_root(true);
	entities->set_select_mode(Tree::SELECT_ROW);
	entities->set_column_titles_visible(true);
	entities->set_column_title(0, TTR("ID"));
	entities->set_column_title(1, TTR("Name"));
	entities->set_column_title(2, TTR("Category"));
	entities->set_column_title(3, TTR("Source"));
	for (int column = 0; column < entities->get_columns(); column++) {
		entities->set_column_custom_minimum_width(column, 130 * EDSCALE);
	}
	entities->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	entities->connect("item_activated", callable_mp(this, &GameDatabase::_open_selected));
	content->add_child(entities);
	empty_state = memnew(Label);
	empty_state->set_name("EmptyState");
	empty_state->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	content->add_child(empty_state);
	status = memnew(Label);
	status->set_name("Status");
	content->add_child(status);
	_index_changed();
}

GameDatabaseEditorPlugin::GameDatabaseEditorPlugin() {
	EditorDockManager::get_singleton()->add_dock(memnew(GameDatabase));
}
