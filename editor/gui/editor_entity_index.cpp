/**************************************************************************/
/*  editor_entity_index.cpp                                               */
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

#include "editor_entity_index.h"

#include "core/config/engine.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/script/script_editor_plugin.h"
#include "scene/gui/text_edit.h"

EditorEntityIndex *EditorEntityIndex::singleton = nullptr;

void EditorEntityIndex::_bind_methods() {
	ClassDB::bind_method(D_METHOD("find_definition", "definition_id", "catalog_paths"), &EditorEntityIndex::find_definition, DEFVAL(PackedStringArray()));
	ADD_SIGNAL(MethodInfo("changed"));
}

EditorEntityIndex::EditorEntityIndex() {
	ERR_FAIL_COND(singleton != nullptr);
	singleton = this;
	Engine::get_singleton()->add_singleton(Engine::Singleton("EditorEntityIndex", this));
	set_process(true);
}

EditorEntityIndex::~EditorEntityIndex() {
	if (singleton == this) {
		if (Engine::get_singleton() && Engine::get_singleton()->has_singleton("EditorEntityIndex")) {
			Engine::get_singleton()->remove_singleton("EditorEntityIndex");
		}
		singleton = nullptr;
	}
}

Dictionary EditorEntityIndex::find_definition(const StringName &p_id, const PackedStringArray &p_catalog_paths) const {
	Dictionary result;
	if (p_id == StringName()) {
		return result;
	}
	// Scene scripts can call this every frame, so don't go through all the entries.
	const Vector<int> *indices = entries_by_id.getptr(String(p_id));
	if (!indices) {
		return result;
	}
	for (const int index : *indices) {
		const EditorLanguage::EntityDefinition &entry = entries[index];
		if (!p_catalog_paths.is_empty() && !p_catalog_paths.has(entry.path)) {
			continue;
		}
		if (!result.is_empty()) {
			return Dictionary(); // Never choose an arbitrary declaration for a duplicate ID.
		}
		result["path"] = entry.path;
		result["class_name"] = entry.class_name;
		result["line"] = entry.line;
	}
	return result;
}

void EditorEntityIndex::_collect_paths(EditorFileSystemDirectory *p_directory) {
	if (!p_directory) {
		return;
	}
	for (int i = 0; i < p_directory->get_subdir_count(); i++) {
		_collect_paths(p_directory->get_subdir(i));
	}
	for (int i = 0; i < p_directory->get_file_count(); i++) {
		if (ClassDB::is_parent_class(p_directory->get_file_type(i), "Script")) {
			paths.push_back(p_directory->get_file_path(i));
		}
	}
}

void EditorEntityIndex::refresh() {
	if (indexing) {
		refresh_again = true;
		return;
	}
	if (invalidate_cache) {
		cache.clear();
		invalidate_cache = false;
	}
	paths.clear();
	open_sources.clear();
	open_languages.clear();
	if (EditorFileSystem::get_singleton()) {
		_collect_paths(EditorFileSystem::get_singleton()->get_filesystem());
	}
	if (ScriptEditor::get_singleton() && ScriptEditor::get_singleton()->get_script_container()) {
		DocumentEditorContainer *container = ScriptEditor::get_singleton()->get_script_container();
		for (Control *control : container->get_all_editors()) {
			ScriptEditorBase *editor = Object::cast_to<ScriptEditorBase>(control);
			if (!editor) {
				continue;
			}
			Ref<Script> script = editor->get_edited_resource();
			if (script.is_null()) {
				continue;
			}
			const String path = script->get_path();
			TextEdit *text = Object::cast_to<TextEdit>(editor->get_base_editor());
			open_sources[path] = text ? text->get_text() : script->get_source_code();
			open_languages[path] = script->get_language()->get_editor_language();
			if (!paths.has(path)) {
				paths.push_back(path);
			}
		}
	}
	HashSet<String> existing;
	for (const String &path : paths) {
		existing.insert(path);
	}
	Vector<String> removed;
	for (const KeyValue<String, SourceCache> &source : cache) {
		if (!existing.has(source.key)) {
			removed.push_back(source.key);
		}
	}
	for (const String &path : removed) {
		cache.erase(path);
	}
	paths.sort();
	next_path = 0;
	indexing = true;
}

void EditorEntityIndex::_index_path(const String &p_path) {
	EditorLanguage *language = open_languages.has(p_path) ? open_languages[p_path] : nullptr;
	for (int i = 0; !language && i < ScriptServer::get_language_count(); i++) {
		ScriptLanguage *candidate = ScriptServer::get_language(i);
		if (candidate->get_extension() == p_path.get_slice("::", 0).get_extension()) {
			language = candidate->get_editor_language();
		}
	}
	if (!language) {
		cache.erase(p_path);
		return;
	}
	const String *open_source = open_sources.getptr(p_path);
	const uint64_t modified = open_source ? 0 : FileAccess::get_modified_time(p_path);
	Ref<FileAccess> file;
	uint64_t size = 0;
	if (!open_source) {
		file = FileAccess::open(p_path, FileAccess::READ);
		if (file.is_null()) {
			SourceCache failed;
			EditorLanguage::EntityDiagnostic diagnostic;
			diagnostic.path = p_path;
			diagnostic.message = "Cannot read script for entity indexing.";
			failed.diagnostics.push_back(diagnostic);
			cache[p_path] = failed;
			return;
		}
		size = file->get_length();
	}
	const String source = open_source ? *open_source : file->get_as_text();
	const uint64_t source_hash = source.hash64();
	const SourceCache *previous = cache.getptr(p_path);
	// Content fingerprint catches same-timestamp/same-size writes as well.
	if (previous && previous->open == bool(open_source) && previous->source_hash == source_hash && (open_source ? previous->source == *open_source : previous->modified == modified && previous->size == size)) {
		return;
	}
	SourceCache updated;
	updated.open = open_source != nullptr;
	updated.modified = modified;
	updated.size = size;
	updated.source_hash = source_hash;
	updated.source = open_source ? source : String();
	language->get_entity_definitions(source, p_path, updated.entries, updated.diagnostics);
	cache[p_path] = updated;
}

void EditorEntityIndex::add_duplicate_diagnostics(Vector<EditorLanguage::EntityDefinition> &r_entries) {
	HashMap<String, Vector<int>> by_id;
	for (int i = 0; i < r_entries.size(); i++) {
		if (r_entries[i].fields.has("id")) {
			const String id = r_entries[i].fields["id"];
			by_id[id].push_back(i);
		}
	}
	for (const KeyValue<String, Vector<int>> &group : by_id) {
		if (group.value.size() < 2) {
			continue;
		}
		for (int index : group.value) {
			for (int other : group.value) {
				if (other != index) {
					const EditorLanguage::EntityDefinition &duplicate = r_entries[other];
					r_entries.write[index].diagnostics.push_back(vformat("Duplicate ID '%s': also declared at %s:%d (%s).", group.key, duplicate.path, duplicate.line + 1, duplicate.class_name));
				}
			}
		}
	}
}

void EditorEntityIndex::_publish() {
	entries.clear();
	entries_by_id.clear();
	diagnostics.clear();
	for (const String &path : paths) {
		const SourceCache *source = cache.getptr(path);
		if (!source) {
			continue;
		}
		for (const EditorLanguage::EntityDefinition &entry : source->entries) {
			if (entry.fields.has("id")) {
				entries_by_id[String(entry.fields["id"])].push_back(entries.size());
			}
			entries.push_back(entry);
		}
		for (const EditorLanguage::EntityDiagnostic &diagnostic : source->diagnostics) {
			diagnostics.push_back(diagnostic);
		}
	}
	add_duplicate_diagnostics(entries);
	indexing = false;
	emit_signal("changed");
	if (refresh_again) {
		refresh_again = false;
		refresh();
	}
}

bool EditorEntityIndex::_buffers_changed() const {
	if (!ScriptEditor::get_singleton() || !ScriptEditor::get_singleton()->get_script_container()) {
		return !open_sources.is_empty();
	}
	int count = 0;
	for (Control *control : ScriptEditor::get_singleton()->get_script_container()->get_all_editors()) {
		ScriptEditorBase *editor = Object::cast_to<ScriptEditorBase>(control);
		if (!editor) {
			continue;
		}
		Ref<Script> script = editor->get_edited_resource();
		if (script.is_null()) {
			continue;
		}
		count++;
		const String *previous = open_sources.getptr(script->get_path());
		TextEdit *text = Object::cast_to<TextEdit>(editor->get_base_editor());
		if (!previous || *previous != (text ? text->get_text() : script->get_source_code())) {
			return true;
		}
	}
	return count != open_sources.size();
}

void EditorEntityIndex::_script_classes_updated() {
	// Classification now depends on registered global base declarations too.
	invalidate_cache = true;
	refresh();
}

void EditorEntityIndex::_filesystem_changed() {
	// Container categories and constants may depend on another script.
	invalidate_cache = true;
	refresh();
}

void EditorEntityIndex::_notification(int p_what) {
	if (p_what == NOTIFICATION_READY) {
		if (EditorFileSystem::get_singleton()) {
			EditorFileSystem::get_singleton()->connect("filesystem_changed", callable_mp(this, &EditorEntityIndex::_filesystem_changed));
			EditorFileSystem::get_singleton()->connect("script_classes_updated", callable_mp(this, &EditorEntityIndex::_script_classes_updated));
		}
		refresh();
	} else if (p_what == NOTIFICATION_PROCESS) {
		if (indexing) {
			const uint64_t deadline = OS::get_singleton()->get_ticks_usec() + 4000;
			while (next_path < paths.size()) {
				_index_path(paths[next_path++]);
				if (OS::get_singleton()->get_ticks_usec() >= deadline) {
					break;
				}
			}
			if (next_path == paths.size()) {
				_publish();
			}
		} else {
			buffer_poll_time += get_process_delta_time();
			if (buffer_poll_time >= 0.75) {
				buffer_poll_time = 0.0;
				if (_buffers_changed()) {
					// Re-evaluate categories inherited from edited containers/constants.
					invalidate_cache = true;
					refresh();
				}
			}
		}
	}
}
