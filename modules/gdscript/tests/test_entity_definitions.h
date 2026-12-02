/**************************************************************************/
/*  test_entity_definitions.h                                              */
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

#ifdef TOOLS_ENABLED

#include "../editor/gdscript_editor_language.h"

#include "core/object/entity_container.h"
#include "editor/gui/editor_entity_index.h"
#include "tests/test_macros.h"

namespace TestEntityDefinitions {

TEST_CASE("[Editor][EntityIndex] EntityContainer exposes a StringName category") {
	Ref<EntityContainer> container;
	container.instantiate();
	CHECK(container->get_category() == StringName());
	container->set("category", StringName("project_category"));
	CHECK(container->get_category() == StringName("project_category"));
	CHECK(container->get("category").get_type() == Variant::STRING_NAME);
}

TEST_CASE("[Editor][EntityIndex] Containers discover arbitrary nested classes") {
	Vector<EditorLanguage::EntityDefinition> entries;
	Vector<EditorLanguage::EntityDiagnostic> diagnostics;
	GDScriptEditorLanguage::get_singleton()->get_entity_definitions(
			"extends EntityContainer\nconst GROUP = &\"custom_group\"\n"
			"func _init():\n\tcategory = GROUP\n"
			"class ProjectSpecific extends RefCounted:\n\tvar id = &\"custom.one\"\n"
			"class Another:\n\tfunc _init():\n\t\tdef_id = &\"custom.two\"\n\t\tfaction = compute_value()\n",
			"res://catalog.gd", entries, diagnostics);
	REQUIRE(diagnostics.is_empty());
	REQUIRE(entries.size() == 2);
	CHECK(String(entries[0].fields["category"]) == "custom_group");
	CHECK(String(entries[1].fields["category"]) == "custom_group");
	CHECK(String(entries[0].fields["id"]) == "custom.one");
	CHECK(String(entries[1].fields["id"]) == "custom.two");
	CHECK(entries[1].diagnostics.is_empty());
}

TEST_CASE("[Editor][EntityIndex] Game base names do not identify containers") {
	Vector<EditorLanguage::EntityDefinition> entries;
	Vector<EditorLanguage::EntityDiagnostic> diagnostics;
	GDScriptEditorLanguage::get_singleton()->get_entity_definitions(
			"extends RefCounted\nclass Sword extends ItemDef:\n\tvar def_id = &\"ignored\"\n",
			"res://ordinary.gd", entries, diagnostics);
	CHECK(entries.is_empty());
}

TEST_CASE("[Editor][EntityIndex] Local container inheritance and nested constant categories") {
	Vector<EditorLanguage::EntityDefinition> entries;
	Vector<EditorLanguage::EntityDiagnostic> diagnostics;
	GDScriptEditorLanguage::get_singleton()->get_entity_definitions(
			"extends RefCounted\nclass Groups:\n\tconst CUSTOM = &\"my_category\"\n"
			"class Base extends EntityContainer:\n\tfunc _init():\n\t\tcategory = Groups.CUSTOM\n"
			"class Catalog extends Base:\n\tclass Entry extends RefCounted:\n\t\tvar id = &\"one\"\n",
			"res://catalog.gd", entries, diagnostics);
	REQUIRE(entries.size() == 1);
	CHECK(String(entries[0].fields["category"]) == "my_category");
	CHECK(entries[0].class_name == "Catalog.Entry");
}

TEST_CASE("[Editor][EntityIndex] Dynamic values remain silent and invalid literal IDs are diagnosed") {
	Vector<EditorLanguage::EntityDefinition> entries;
	Vector<EditorLanguage::EntityDiagnostic> diagnostics;
	GDScriptEditorLanguage::get_singleton()->get_entity_definitions(
			"extends EntityContainer\nclass Dynamic:\n\tfunc _init():\n\t\tid = compute_id()\n"
			"class Invalid:\n\tvar id = 42\n",
			"res://catalog.gd", entries, diagnostics);
	REQUIRE(entries.size() == 2);
	CHECK_FALSE(entries[0].fields.has("id"));
	CHECK(entries[0].diagnostics.is_empty());
	REQUIRE(entries[1].diagnostics.size() == 1);
	CHECK(entries[1].diagnostics[0].contains("nonempty string"));
}

TEST_CASE("[Editor][EntityIndex] Parse errors replace stale declarations with diagnostics") {
	Vector<EditorLanguage::EntityDefinition> entries;
	Vector<EditorLanguage::EntityDiagnostic> diagnostics;
	GDScriptEditorLanguage::get_singleton()->get_entity_definitions(
			"extends EntityContainer\nclass Broken:\n\tfunc _init(\n", "res://broken.gd", entries, diagnostics);
	CHECK(entries.is_empty());
	REQUIRE_FALSE(diagnostics.is_empty());
}

TEST_CASE("[Editor][EntityIndex] Duplicate IDs diagnose both sources") {
	Vector<EditorLanguage::EntityDefinition> entries;
	EditorLanguage::EntityDefinition a;
	a.path = "res://first.gd";
	a.class_name = "First.Entry";
	a.line = 2;
	a.fields["id"] = "same";
	EditorLanguage::EntityDefinition b = a;
	b.path = "res://second.gd";
	b.line = 9;
	entries.push_back(a);
	entries.push_back(b);
	EditorEntityIndex::add_duplicate_diagnostics(entries);
	REQUIRE(entries[0].diagnostics.size() == 1);
	REQUIRE(entries[1].diagnostics.size() == 1);
	CHECK(entries[0].diagnostics[0].contains("res://second.gd:10"));
	CHECK(entries[1].diagnostics[0].contains("res://first.gd:3"));
}

} // namespace TestEntityDefinitions

#endif // TOOLS_ENABLED
