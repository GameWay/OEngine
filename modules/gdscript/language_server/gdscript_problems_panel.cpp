/**************************************************************************/
/*  gdscript_problems_panel.cpp                                           */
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

#include "gdscript_problems_panel.h"

#include "gdscript_language_protocol.h"

#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/editor_interface.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/gui/editor_entity_index.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/popup_menu.h"
#include "scene/gui/text_edit.h"
#include "scene/gui/tree.h"
#include "scene/resources/image_texture.h"
#include "servers/display/display_server.h"

static String problem_row_text(TreeItem *p_item) {
	return p_item->get_text(0) + "\t" + p_item->get_text(1) + "\t" + p_item->get_text(2);
}

float GDScriptProblemsPanel::_separator_position(int p_column) const {
	float x = tree->get_theme_stylebox(SceneStringName(panel))->get_margin(SIDE_LEFT) - tree->get_scroll().x;
	for (int i = 0; i <= p_column; i++) {
		x += tree->get_column_width(i);
	}
	return tree->is_layout_rtl() ? tree->get_size().x - x : x;
}

int GDScriptProblemsPanel::_separator_at(const Vector2 &p_position) const {
	for (int i = 0; i < 2; i++) {
		if (Math::abs(p_position.x - _separator_position(i)) <= 4 * EDSCALE) {
			return i;
		}
	}
	return -1;
}

void GDScriptProblemsPanel::_draw_separators() {
	Ref<StyleBox> style = tree->get_theme_stylebox(SceneStringName(panel));
	Color color = tree->get_theme_color(SNAME("guide_color"), SNAME("Tree"));
	for (int i = 0; i < 2; i++) {
		float x = _separator_position(i);
		tree->draw_line(Vector2(x, style->get_margin(SIDE_TOP)), Vector2(x, tree->get_size().y - style->get_margin(SIDE_BOTTOM)), color, MAX(1.0f, EDSCALE));
	}
}

void GDScriptProblemsPanel::_tree_gui_input(const Ref<InputEvent> &p_event) {
	Ref<InputEventMouseButton> button = p_event;
	if (button.is_valid() && button->get_button_index() == MouseButton::LEFT) {
		if (!button->is_pressed() && dragged_separator >= 0) {
			dragged_separator = -1;
			tree->accept_event();
			return;
		}
		int separator = _separator_at(button->get_position());
		if (button->is_pressed() && separator >= 0) {
			dragged_separator = separator;
			drag_start_x = button->get_position().x;
			for (int i = 0; i < 3; i++) {
				drag_widths[i] = tree->get_column_width(i);
			}
			tree->accept_event();
		}
	}
	Ref<InputEventMouseMotion> motion = p_event;
	if (motion.is_null()) {
		return;
	}
	tree->set_default_cursor_shape(dragged_separator >= 0 || _separator_at(motion->get_position()) >= 0 ? Control::CURSOR_HSIZE : Control::CURSOR_ARROW);
	if (dragged_separator < 0) {
		return;
	}
	int left = dragged_separator;
	int right = left + 1;
	int widths[3] = { drag_widths[0], drag_widths[1], drag_widths[2] };
	float delta = (motion->get_position().x - drag_start_x) * (tree->is_layout_rtl() ? -1 : 1);
	delta = CLAMP(delta, 80 * EDSCALE - widths[left], widths[right] - (right == 2 ? 100 : 80) * EDSCALE);
	widths[left] += int(delta);
	widths[right] -= int(delta);
	for (int i = 0; i < 2; i++) {
		tree->set_column_expand(i, false);
		tree->set_column_custom_minimum_width(i, widths[i]);
	}
	// The last column absorbs changes to the dock width after a drag.
	tree->set_column_expand(2, true);
	tree->queue_redraw();
	tree->accept_event();
}

void GDScriptProblemsPanel::_show_context_menu(const Vector2 &p_position, MouseButton p_button) {
	if (p_button != MouseButton::RIGHT) {
		return;
	}
	TreeItem *item = tree->get_item_at_position(p_position);
	context_row = item ? problem_row_text(item) : String();
	context_menu->set_item_disabled(COPY_ROW, !item);
	context_menu->set_item_disabled(COPY_ALL, !tree->get_root() || !tree->get_root()->get_first_child());
	context_menu->set_position(tree->get_screen_position() + p_position);
	context_menu->reset_size();
	context_menu->popup();
}

void GDScriptProblemsPanel::_menu_option(int p_option) {
	String text;
	if (p_option == COPY_ROW) {
		text = context_row;
	} else if (p_option == COPY_ALL && tree->get_root()) {
		for (TreeItem *item = tree->get_root()->get_first_child(); item; item = item->get_next()) {
			if (!text.is_empty()) {
				text += "\n";
			}
			text += problem_row_text(item);
		}
	}
	if (!text.is_empty()) {
		DisplayServer::get_singleton()->clipboard_set(text);
	}
}

void GDScriptProblemsPanel::_diagnostics_updated(const String &p_path, const Array &p_diagnostics, int p_client_id, const String &p_source) {
	if (!p_path.begins_with("res://")) {
		return;
	}
	Snapshot snapshot;
	snapshot.diagnostics = p_diagnostics.duplicate(true);
	snapshot.revision = ++revision;
	snapshot.source_hash = p_source.replace("\r\n", "\n").hash64();
	snapshot.disk_hash = FileAccess::get_file_as_string(p_path.get_slice("::", 0)).replace("\r\n", "\n").hash64();
	if (p_client_id == -1) {
		// A fresh built-in result supersedes older external results too, including
		// an empty publication. Closing the script must not resurrect old errors.
		for (KeyValue<int, HashMap<String, Snapshot>> &source : snapshots) {
			if (source.key != -1) {
				source.value.erase(p_path);
			}
		}
	}
	snapshots[p_client_id][p_path] = snapshot;
	_queue_refresh();
}

void GDScriptProblemsPanel::_diagnostics_cleared(const String &p_path, int p_client_id) {
	if (snapshots.has(p_client_id)) {
		snapshots[p_client_id].erase(p_path);
	}
	_queue_refresh();
}

void GDScriptProblemsPanel::_client_closed(int p_client_id) {
	snapshots.erase(p_client_id);
	_queue_refresh();
}

void GDScriptProblemsPanel::_script_closed(const Ref<Script> &p_script) {
	_diagnostics_cleared(p_script->get_path(), -1);
}

void GDScriptProblemsPanel::_filesystem_changed() {
	if (snapshots.is_empty()) {
		return;
	}
	HashMap<String, uint64_t> buffers;
	if (ScriptEditor::get_singleton() && ScriptEditor::get_singleton()->get_script_container()) {
		for (Control *control : ScriptEditor::get_singleton()->get_script_container()->get_all_editors()) {
			ScriptEditorBase *editor = Object::cast_to<ScriptEditorBase>(control);
			if (!editor) {
				continue;
			}
			Ref<Script> script = editor->get_edited_resource();
			TextEdit *text = Object::cast_to<TextEdit>(editor->get_base_editor());
			if (script.is_valid() && text) {
				buffers[script->get_path()] = text->get_text().replace("\r\n", "\n").hash64();
			}
		}
	}
	HashMap<String, uint64_t> disk_hashes;
	bool changed = false;
	for (KeyValue<int, HashMap<String, Snapshot>> &source : snapshots) {
		Vector<String> stale;
		for (const KeyValue<String, Snapshot> &entry : source.value) {
			const String file = entry.key.get_slice("::", 0);
			if (!FileAccess::exists(file)) {
				stale.push_back(entry.key);
				continue;
			}
			if (!disk_hashes.has(file)) {
				disk_hashes[file] = FileAccess::get_file_as_string(file).replace("\r\n", "\n").hash64();
			}
			if (source.key == -1) {
				const uint64_t *buffer = buffers.getptr(entry.key);
				// Built-in results belong to the validated buffer, or the on-disk
				// source if that script is no longer open. Never retain old results
				// merely because their producer is the built-in editor.
				if ((buffer && *buffer != entry.value.source_hash) || (!buffer && (entry.key == file ? disk_hashes[file] != entry.value.source_hash : disk_hashes[file] != entry.value.disk_hash))) {
					stale.push_back(entry.key);
				}
			} else if (disk_hashes[file] != entry.value.disk_hash) {
				stale.push_back(entry.key);
			}
		}
		for (const String &path : stale) {
			source.value.erase(path);
			changed = true;
		}
	}
	if (changed) {
		_queue_refresh();
	}
}

void GDScriptProblemsPanel::_script_classes_updated() {
	// A changed global-class registry can resolve errors without changing the
	// affected script's text (for example, adding its previously missing base).
	// Wait for producers to validate against the new registry.
	snapshots.clear();
	if (ScriptEditor::get_singleton() && ScriptEditor::get_singleton()->get_script_container()) {
		for (Control *control : ScriptEditor::get_singleton()->get_script_container()->get_all_editors()) {
			if (ScriptEditorBase *editor = Object::cast_to<ScriptEditorBase>(control)) {
				callable_mp(editor, &ScriptEditorBase::validate_script).call_deferred();
			}
		}
	}
	_queue_refresh();
}

void GDScriptProblemsPanel::_queue_refresh() {
	if (!refresh_pending) {
		refresh_pending = true;
		callable_mp(this, &GDScriptProblemsPanel::_refresh).call_deferred();
	}
}

void GDScriptProblemsPanel::_refresh() {
	refresh_pending = false;
	if (!is_inside_tree()) {
		return;
	}
	_filesystem_changed();
	// Output uses RichTextLabel's normal style. Reuse the complete style so
	// background, content padding and corners follow the active editor theme.
	tree->add_theme_style_override(SceneStringName(panel), get_theme_stylebox(SNAME("normal"), SNAME("RichTextLabel")));

	// One current publication per file, never a merged history of messages.
	// A live built-in editor buffer takes precedence over external clients.
	HashMap<String, Snapshot> current;
	for (const KeyValue<int, HashMap<String, Snapshot>> &source : snapshots) {
		if (source.key == -1) {
			continue;
		}
		for (const KeyValue<String, Snapshot> &entry : source.value) {
			if (!current.has(entry.key) || current[entry.key].revision < entry.value.revision) {
				current[entry.key] = entry.value;
			}
		}
	}
	if (snapshots.has(-1)) {
		for (const KeyValue<String, Snapshot> &entry : snapshots[-1]) {
			current[entry.key] = entry.value;
		}
	}
	// Entity indexing is an independent producer, so its current snapshot is
	// appended without replacing script-editor or LSP diagnostics for a file.
	if (EditorEntityIndex *index = EditorEntityIndex::get_singleton()) {
		for (KeyValue<String, Snapshot> &entry : current) {
			// Keep appended diagnostics out of the saved LSP snapshots.
			entry.value.diagnostics = entry.value.diagnostics.duplicate();
		}
		auto append_entity_diagnostic = [&](const String &p_path, int p_line, const String &p_message) {
			Dictionary start;
			start["line"] = p_line;
			start["character"] = 0;
			Dictionary range;
			range["start"] = start;
			Dictionary diagnostic;
			diagnostic["range"] = range;
			diagnostic["severity"] = LSP::DiagnosticSeverity::Warning;
			diagnostic["message"] = "[Game Database] " + p_message;
			current[p_path].diagnostics.push_back(diagnostic);
		};
		for (const EditorLanguage::EntityDiagnostic &diagnostic : index->get_diagnostics()) {
			append_entity_diagnostic(diagnostic.path, diagnostic.line, diagnostic.message);
		}
		for (const EditorLanguage::EntityDefinition &entry : index->get_entries()) {
			for (const String &message : entry.diagnostics) {
				append_entity_diagnostic(entry.path, entry.line, entry.class_name + ": " + message);
			}
		}
	}
	Vector<String> paths;
	for (const KeyValue<String, Snapshot> &entry : current) {
		paths.push_back(entry.key);
	}
	paths.sort();

	tree->clear();
	TreeItem *root = tree->create_item();
	bool errors = false;
	bool warnings = false;
	for (const String &path : paths) {
		for (const Variant &value : current[path].diagnostics) {
			Dictionary diagnostic = value;
			int severity = diagnostic.get("severity", 0);
			if (severity != LSP::DiagnosticSeverity::Error && severity != LSP::DiagnosticSeverity::Warning) {
				continue;
			}
			bool error = severity == LSP::DiagnosticSeverity::Error;
			errors |= error;
			warnings |= !error;
			Dictionary range = diagnostic["range"];
			Dictionary start = range["start"];
			int line = start["line"];
			int column = start["character"];
			TreeItem *item = tree->create_item(root);
			item->set_text(0, diagnostic["message"]);
			item->set_icon(0, get_editor_theme_icon(error ? SNAME("StatusError") : SNAME("StatusWarning")));
			item->set_text(1, path.trim_prefix("res://"));
			item->set_tooltip_text(1, path);
			item->set_text(2, itos(line + 1) + ":" + itos(column + 1));
			Dictionary location;
			location["path"] = path;
			location["line"] = line;
			location["column"] = column;
			item->set_metadata(0, location);
		}
	}
	_update_indicator(errors, warnings);
}

void GDScriptProblemsPanel::_update_indicator(bool p_errors, bool p_warnings) {
	if (!p_errors && !p_warnings) {
		set_dock_icon(Ref<Texture2D>());
		return;
	}
	// Draw literal circles, independent of emoji fonts and platform glyphs.
	int cell = MAX(8, int(8 * EDSCALE));
	Ref<Image> image = Image::create_empty(cell * (int(p_errors) + int(p_warnings)), cell, false, Image::FORMAT_RGBA8);
	image->fill(Color(0, 0, 0, 0));
	for (int i = 0; i < int(p_errors) + int(p_warnings); i++) {
		Color color = get_theme_color(p_errors && i == 0 ? SNAME("error_color") : SNAME("warning_color"), EditorStringName(Editor));
		for (int y = 0; y < cell; y++) {
			for (int x = 0; x < cell; x++) {
				float distance = Vector2(x + 0.5f - cell * 0.5f, y + 0.5f - cell * 0.5f).length();
				Color pixel = color;
				pixel.a *= CLAMP(cell * 0.375f + 0.5f - distance, 0.0f, 1.0f);
				image->set_pixel(i * cell + x, y, pixel);
			}
		}
	}
	set_dock_icon(ImageTexture::create_from_image(image));
}

void GDScriptProblemsPanel::_item_activated() {
	TreeItem *item = tree->get_selected();
	if (!item) {
		return;
	}
	Dictionary location = item->get_metadata(0);
	Ref<Script> script = ResourceLoader::load(location["path"]);
	if (script.is_valid()) {
		ScriptEditor::get_singleton()->focus_script_editor(script);
		EditorInterface::get_singleton()->edit_script(script, int(location["line"]) + 1, int(location["column"]) + 1);
	}
}

void GDScriptProblemsPanel::_notification(int p_what) {
	if (p_what == NOTIFICATION_READY) {
		if (EditorEntityIndex *index = EditorEntityIndex::get_singleton()) {
			index->connect("changed", callable_mp(this, &GDScriptProblemsPanel::_queue_refresh));
		}
		_queue_refresh();
	} else if (p_what == NOTIFICATION_PROCESS) {
		stale_check_time += get_process_delta_time();
		if (stale_check_time >= 0.5) {
			stale_check_time = 0.0;
			_filesystem_changed();
		}
	} else if (p_what == NOTIFICATION_THEME_CHANGED) {
		_queue_refresh();
	}
}

GDScriptProblemsPanel::GDScriptProblemsPanel() {
	set_process(true);
	set_name("Problems");
	set_title(TTRC("Problems"));
	set_layout_key("Problems");
	set_default_slot(DOCK_SLOT_BOTTOM);
	set_available_layouts(DOCK_LAYOUT_HORIZONTAL | DOCK_LAYOUT_FLOATING);
	set_force_show_icon(true);
	set_custom_minimum_size(Size2(0, 120 * EDSCALE));
	set_tooltip_text(TTR("Current diagnostics from the script editor, connected language server clients and the Game Database entity index. Unopened scripts are checked only for entity metadata."));

	tree = memnew(Tree);
	tree->set_name("Diagnostics");
	tree->set_columns(3);
	tree->set_column_titles_visible(true);
	tree->set_column_title(0, TTR("Message"));
	tree->set_column_title(1, TTR("File"));
	tree->set_column_title(2, TTR("Line:Column"));
	tree->set_column_expand_ratio(0, 4);
	tree->set_column_expand_ratio(1, 2);
	tree->set_column_expand(2, false);
	tree->set_column_custom_minimum_width(2, 100 * EDSCALE);
	tree->set_column_clip_content(0, true);
	tree->set_column_clip_content(1, true);
	tree->set_column_clip_content(2, true);
	tree->set_column_custom_minimum_width(0, 80 * EDSCALE);
	tree->set_column_custom_minimum_width(1, 80 * EDSCALE);
	tree->set_hide_root(true);
	tree->set_select_mode(Tree::SELECT_ROW);
	tree->connect("item_activated", callable_mp(this, &GDScriptProblemsPanel::_item_activated));
	tree->set_allow_rmb_select(true);
	tree->connect("gui_input", callable_mp(this, &GDScriptProblemsPanel::_tree_gui_input));
	tree->connect("draw", callable_mp(this, &GDScriptProblemsPanel::_draw_separators));
	tree->connect("item_mouse_selected", callable_mp(this, &GDScriptProblemsPanel::_show_context_menu));
	tree->connect("empty_clicked", callable_mp(this, &GDScriptProblemsPanel::_show_context_menu));
	add_child(tree);

	context_menu = memnew(PopupMenu);
	context_menu->add_item(TTR("Copy Row"), COPY_ROW);
	context_menu->add_item(TTR("Copy All"), COPY_ALL);
	context_menu->connect("id_pressed", callable_mp(this, &GDScriptProblemsPanel::_menu_option));
	add_child(context_menu);

	Ref<GDScriptWorkspace> workspace = GDScriptLanguageProtocol::get_singleton()->get_workspace();
	// LSP can publish on its worker thread. All state and UI mutations occur
	// on the main thread, preserving publication/lifecycle event order.
	workspace->connect("diagnostics_updated", callable_mp(this, &GDScriptProblemsPanel::_diagnostics_updated), CONNECT_DEFERRED);
	workspace->connect("diagnostics_cleared", callable_mp(this, &GDScriptProblemsPanel::_diagnostics_cleared), CONNECT_DEFERRED);
	workspace->connect("diagnostics_client_closed", callable_mp(this, &GDScriptProblemsPanel::_client_closed), CONNECT_DEFERRED);
	ScriptEditor::get_singleton()->connect("script_close", callable_mp(this, &GDScriptProblemsPanel::_script_closed), CONNECT_DEFERRED);
	EditorFileSystem::get_singleton()->connect("filesystem_changed", callable_mp(this, &GDScriptProblemsPanel::_filesystem_changed));
	EditorFileSystem::get_singleton()->connect("script_classes_updated", callable_mp(this, &GDScriptProblemsPanel::_script_classes_updated));
}
