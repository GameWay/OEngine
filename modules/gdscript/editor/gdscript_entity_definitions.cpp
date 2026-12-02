/**************************************************************************/
/*  gdscript_entity_definitions.cpp                                      */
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

#include "gdscript_editor_language.h"

#include "core/io/file_access.h"
#include "editor/script/script_editor_plugin.h"
#include "scene/gui/text_edit.h"

#include "modules/gdscript/gdscript_parser.h"

namespace {
using Parser = GDScriptParser;

// Read project declarations only. Never instantiate containers or entity scripts.
class EntityDeclarations {
	HashMap<String, Parser *> dependencies;
	HashMap<const Parser::ClassNode *, String> paths;

	String source_path(const Parser::ClassNode *p_class) const {
		while (p_class->outer) {
			p_class = p_class->outer;
		}
		const String *path = paths.getptr(p_class);
		return path ? *path : String();
	}

	const Parser::ClassNode *read_script(const String &p_path) {
		if (Parser **cached = dependencies.getptr(p_path)) {
			return (*cached)->get_tree();
		}
		String source;
		bool open_buffer = false;
		if (ScriptEditor::get_singleton() && ScriptEditor::get_singleton()->get_script_container()) {
			for (Control *control : ScriptEditor::get_singleton()->get_script_container()->get_all_editors()) {
				ScriptEditorBase *editor = Object::cast_to<ScriptEditorBase>(control);
				if (!editor) {
					continue;
				}
				Ref<Script> script = editor->get_edited_resource();
				if (script.is_valid() && script->get_path() == p_path) {
					TextEdit *text = Object::cast_to<TextEdit>(editor->get_base_editor());
					source = text ? text->get_text() : script->get_source_code();
					open_buffer = true;
					break;
				}
			}
		}
		if (!open_buffer) {
			Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::READ);
			if (file.is_null()) {
				return nullptr;
			}
			source = file->get_as_text();
		}
		Parser *parser = memnew(Parser);
		if (parser->parse(source, p_path, true) != OK) {
			memdelete(parser);
			return nullptr;
		}
		dependencies[p_path] = parser;
		paths[parser->get_tree()] = p_path;
		return parser->get_tree();
	}

	const Parser::ClassNode *base_class(const Parser::ClassNode *p_class) {
		const Parser::ClassNode *base = nullptr;
		int next = 0;
		if (!p_class->extends_path.is_empty()) {
			String path = p_class->extends_path;
			if (path.is_relative_path()) {
				path = source_path(p_class).get_base_dir().path_join(path).simplify_path();
			}
			base = read_script(path);
		} else if (!p_class->extends.is_empty()) {
			const StringName name = p_class->extends[0]->name;
			next = 1;
			for (const Parser::ClassNode *scope = p_class->outer; scope; scope = scope->outer) {
				if (scope->has_member(name) && scope->get_member(name).type == Parser::ClassNode::Member::CLASS) {
					base = scope->get_member(name).m_class;
					break;
				}
			}
			if (!base && ScriptServer::is_global_class(name)) {
				base = read_script(ScriptServer::get_global_class_path(name));
			}
		}
		for (int i = next; base && i < p_class->extends.size(); i++) {
			const StringName name = p_class->extends[i]->name;
			base = base->has_member(name) && base->get_member(name).type == Parser::ClassNode::Member::CLASS ? base->get_member(name).m_class : nullptr;
		}
		return base;
	}

	bool is_container(const Parser::ClassNode *p_class, int p_depth = 0) {
		if (!p_class || p_depth > 32) {
			return false;
		}
		if (p_class->extends_path.is_empty() && p_class->extends.size() == 1 && p_class->extends[0]->name == StringName("EntityContainer")) {
			return true;
		}
		return is_container(base_class(p_class), p_depth + 1);
	}

	// Resolve string constants, nested constant classes and literal dictionaries.
	// Expressions involving calls or runtime state remain unknown and silent.
	Variant constant_value(const Parser::ExpressionNode *p_expression, const Parser::ClassNode *p_scope, int p_depth = 0) {
		if (!p_expression || p_depth > 32) {
			return Variant();
		}
		if (p_expression->type == Parser::Node::LITERAL) {
			return static_cast<const Parser::LiteralNode *>(p_expression)->value;
		}
		if (p_expression->type == Parser::Node::DICTIONARY) {
			Dictionary result;
			for (const Parser::DictionaryNode::Pair &pair : static_cast<const Parser::DictionaryNode *>(p_expression)->elements) {
				Variant key = constant_value(pair.key, p_scope, p_depth + 1);
				if (key.get_type() != Variant::NIL) {
					result[key] = constant_value(pair.value, p_scope, p_depth + 1);
				}
			}
			return result;
		}
		if (p_expression->type == Parser::Node::SUBSCRIPT) {
			const Parser::SubscriptNode *subscript = static_cast<const Parser::SubscriptNode *>(p_expression);
			Variant base = constant_value(subscript->base, p_scope, p_depth + 1);
			Variant key = subscript->is_attribute ? Variant(String(subscript->attribute->name)) : constant_value(subscript->index, p_scope, p_depth + 1);
			if (base.get_type() == Variant::DICTIONARY) {
				return Dictionary(base).get(key, Variant());
			}
			const Parser::ClassNode *scope = expression_class(subscript->base, p_scope, p_depth + 1);
			if (scope && subscript->is_attribute && scope->has_member(subscript->attribute->name)) {
				const Parser::ClassNode::Member &member = scope->get_member(subscript->attribute->name);
				if (member.type == Parser::ClassNode::Member::CONSTANT) {
					return constant_value(member.constant->initializer, scope, p_depth + 1);
				}
			}
		}
		if (p_expression->type == Parser::Node::IDENTIFIER) {
			const StringName name = static_cast<const Parser::IdentifierNode *>(p_expression)->name;
			for (const Parser::ClassNode *scope = p_scope; scope; scope = scope->outer) {
				if (scope->has_member(name) && scope->get_member(name).type == Parser::ClassNode::Member::CONSTANT) {
					return constant_value(scope->get_member(name).constant->initializer, scope, p_depth + 1);
				}
			}
		}
		return Variant();
	}

	const Parser::ClassNode *expression_class(const Parser::ExpressionNode *p_expression, const Parser::ClassNode *p_scope, int p_depth) {
		if (!p_expression || p_depth > 32) {
			return nullptr;
		}
		if (p_expression->type == Parser::Node::IDENTIFIER) {
			const StringName name = static_cast<const Parser::IdentifierNode *>(p_expression)->name;
			for (const Parser::ClassNode *scope = p_scope; scope; scope = scope->outer) {
				if (scope->has_member(name) && scope->get_member(name).type == Parser::ClassNode::Member::CLASS) {
					return scope->get_member(name).m_class;
				}
			}
			if (ScriptServer::is_global_class(name)) {
				return read_script(ScriptServer::get_global_class_path(name));
			}
		} else if (p_expression->type == Parser::Node::SUBSCRIPT) {
			const Parser::SubscriptNode *subscript = static_cast<const Parser::SubscriptNode *>(p_expression);
			const Parser::ClassNode *scope = expression_class(subscript->base, p_scope, p_depth + 1);
			if (scope && subscript->is_attribute && scope->has_member(subscript->attribute->name) && scope->get_member(subscript->attribute->name).type == Parser::ClassNode::Member::CLASS) {
				return scope->get_member(subscript->attribute->name).m_class;
			}
		}
		return nullptr;
	}

	static bool is_name_field(const StringName &p_field) {
		return p_field == StringName("display_name") || p_field == StringName("display_name_fallback") || p_field == StringName("display_name_key");
	}

	Dictionary fields(const Parser::ClassNode *p_class, bool p_keep_name_overrides = false) {
		Dictionary unknown;
		if (p_keep_name_overrides) {
			unknown["display_name"] = Variant();
		}
		Dictionary result;
		for (const Parser::ClassNode::Member &member : p_class->members) {
			if (member.type == Parser::ClassNode::Member::VARIABLE) {
				Variant value = constant_value(member.variable->initializer, p_class);
				if (value.get_type() != Variant::NIL || (p_keep_name_overrides && is_name_field(member.variable->identifier->name))) {
					result[String(member.variable->identifier->name)] = value;
				}
			}
		}
		if (!p_class->has_function("_init")) {
			return result;
		}
		const Parser::FunctionNode *init = p_class->get_member("_init").function;
		if (!init->parameters.is_empty()) {
			return unknown;
		}
		if (init->body) {
			for (const Parser::Node *statement : init->body->statements) {
				if (statement->type == Parser::Node::PASS || statement->type == Parser::Node::CALL) {
					continue;
				}
				if (statement->type != Parser::Node::ASSIGNMENT) {
					return unknown;
				}
				const Parser::AssignmentNode *assignment = static_cast<const Parser::AssignmentNode *>(statement);
				StringName field;
				if (assignment->assignee && assignment->assignee->type == Parser::Node::IDENTIFIER) {
					field = static_cast<const Parser::IdentifierNode *>(assignment->assignee)->name;
				} else if (assignment->assignee && assignment->assignee->type == Parser::Node::SUBSCRIPT) {
					const Parser::SubscriptNode *target = static_cast<const Parser::SubscriptNode *>(assignment->assignee);
					if (target->is_attribute && target->base && target->base->type == Parser::Node::SELF) {
						field = target->attribute->name;
					}
				}
				if (field != StringName()) {
					Variant value = assignment->operation == Parser::AssignmentNode::OP_NONE ? constant_value(assignment->assigned_value, p_class) : Variant();
					if (value.get_type() == Variant::NIL) {
						if (field == StringName("category") || (p_keep_name_overrides && is_name_field(field))) {
							result[String(field)] = Variant(); // Dynamic overrides must not expose inherited metadata.
						} else {
							result.erase(String(field));
						}
					} else {
						result[String(field)] = value;
					}
				}
			}
		}
		return result;
	}

	Variant entity_name(const Parser::ClassNode *p_class, int p_depth = 0) {
		if (!p_class || p_depth > 32) {
			return Variant();
		}
		const Dictionary local = fields(p_class, true);
		bool overridden = false;
		for (const char *key : { "display_name", "display_name_fallback", "display_name_key" }) {
			if (local.has(key)) {
				overridden = true;
				const Variant value = local[key];
				if (value.get_type() == Variant::STRING || value.get_type() == Variant::STRING_NAME) {
					return value;
				}
			}
		}
		if (overridden) {
			return Variant();
		}
		return entity_name(base_class(p_class), p_depth + 1);
	}

	Variant container_category(const Parser::ClassNode *p_class, int p_depth = 0) {
		if (!p_class || p_depth > 32) {
			return Variant();
		}
		Dictionary local = fields(p_class);
		if (local.has("category")) {
			return local["category"];
		}
		return container_category(base_class(p_class), p_depth + 1);
	}

	void collect(const Parser::ClassNode *p_class, const String &p_qualified, const String &p_path, bool p_in_container, const Variant &p_category, Vector<EditorLanguage::EntityDefinition> &r_entities) {
		String qualified = p_qualified;
		if (p_class->identifier) {
			qualified = qualified.is_empty() ? String(p_class->identifier->name) : qualified + "." + String(p_class->identifier->name);
		}
		const bool container = is_container(p_class);
		Variant category = container ? container_category(p_class) : p_category;
		if (p_in_container && !container) {
			EditorLanguage::EntityDefinition entity;
			entity.path = p_path;
			entity.class_name = qualified;
			entity.line = MAX(0, p_class->start_line - 1);
			entity.fields = fields(p_class);
			// Identity and display metadata are optional authoring conventions;
			// neither controls discovery or classification of entity classes.
			if (!entity.fields.has("id") && entity.fields.has("def_id")) {
				entity.fields["id"] = entity.fields["def_id"];
			}
			entity.fields.erase("display_name");
			const Variant name = entity_name(p_class);
			if (name.get_type() == Variant::STRING || name.get_type() == Variant::STRING_NAME) {
				entity.fields["display_name"] = name;
			}
			entity.fields.erase("category");
			if (category.get_type() == Variant::STRING || category.get_type() == Variant::STRING_NAME) {
				entity.fields["category"] = category;
			}
			if (entity.fields.has("id")) {
				Variant id = entity.fields["id"];
				if ((id.get_type() != Variant::STRING && id.get_type() != Variant::STRING_NAME) || String(id).is_empty()) {
					entity.fields.erase("id");
					entity.diagnostics.push_back("Entity ID must be a nonempty string literal.");
				}
			}
			r_entities.push_back(entity);
		}
		for (const Parser::ClassNode::Member &member : p_class->members) {
			if (member.type == Parser::ClassNode::Member::CLASS) {
				collect(member.m_class, qualified, p_path, container || p_in_container, category, r_entities);
			}
		}
	}

public:
	void read(const Parser::ClassNode *p_root, const String &p_path, Vector<EditorLanguage::EntityDefinition> &r_entities) {
		paths[p_root] = p_path;
		collect(p_root, String(), p_path, false, Variant(), r_entities);
	}

	~EntityDeclarations() {
		for (const KeyValue<String, Parser *> &dependency : dependencies) {
			memdelete(dependency.value);
		}
	}
};
} // namespace

void GDScriptEditorLanguage::get_entity_definitions(const String &p_code, const String &p_path, Vector<EntityDefinition> &r_entities, Vector<EntityDiagnostic> &r_diagnostics) const {
	Parser parser;
	if (parser.parse(p_code, p_path, true) != OK) {
		for (const Parser::ParserError &parse_error : parser.get_errors()) {
			EntityDiagnostic diagnostic;
			diagnostic.path = p_path;
			diagnostic.line = MAX(0, parse_error.start_line - 1);
			diagnostic.message = parse_error.message;
			r_diagnostics.push_back(diagnostic);
		}
		return;
	}
	if (parser.get_tree()) {
		EntityDeclarations reader;
		reader.read(parser.get_tree(), p_path, r_entities);
	}
}
