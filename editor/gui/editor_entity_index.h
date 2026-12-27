/**************************************************************************/
/*  editor_entity_index.h                                                 */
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

#pragma once

#include "core/object/editor_language.h"
#include "core/templates/hash_set.h"
#include "scene/main/node.h"

class EditorFileSystemDirectory;

// Shared, declaration-only project metadata for Game Database and global search.
class EditorEntityIndex : public Node {
	GDCLASS(EditorEntityIndex, Node);

	static EditorEntityIndex *singleton;
	struct SourceCache {
		uint64_t modified = 0;
		uint64_t size = 0;
		uint64_t source_hash = 0;
		bool open = false;
		String source;
		Vector<EditorLanguage::EntityDefinition> entries;
		Vector<EditorLanguage::EntityDiagnostic> diagnostics;
	};
	HashMap<String, SourceCache> cache;
	Vector<String> paths;
	HashMap<String, String> open_sources;
	HashMap<String, EditorLanguage *> open_languages;
	Vector<EditorLanguage::EntityDefinition> entries;
	HashMap<String, Vector<int>> entries_by_id; // Indices into entries, for find_definition().
	Vector<EditorLanguage::EntityDiagnostic> diagnostics;
	int next_path = 0;
	bool indexing = false;
	bool refresh_again = false;
	bool invalidate_cache = false;
	double buffer_poll_time = 0.0;

	void _collect_paths(EditorFileSystemDirectory *p_directory);
	void _index_path(const String &p_path);
	void _publish();
	void _filesystem_changed();
	void _script_classes_updated();
	bool _buffers_changed() const;

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	static EditorEntityIndex *get_singleton() { return singleton; }
	void refresh();
	Dictionary find_definition(const StringName &p_id, const PackedStringArray &p_catalog_paths = PackedStringArray()) const;
	bool is_indexing() const { return indexing; }
	const Vector<EditorLanguage::EntityDefinition> &get_entries() const { return entries; }
	const Vector<EditorLanguage::EntityDiagnostic> &get_diagnostics() const { return diagnostics; }
	static void add_duplicate_diagnostics(Vector<EditorLanguage::EntityDefinition> &r_entries);

	EditorEntityIndex();
	~EditorEntityIndex();
};
