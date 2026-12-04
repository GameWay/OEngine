/**************************************************************************/
/*  editor_property_entity_id.h                                         */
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

#include "editor/inspector/editor_inspector.h"

class Button;
class PopupPanel;
class EditorEntityIndex;
class Label;
class LineEdit;
class Tree;
class PopupMenu;

class EditorPropertyEntityID : public EditorProperty {
	GDCLASS(EditorPropertyEntityID, EditorProperty);

	String category;
	EditorEntityIndex *index = nullptr;
	LineEdit *value = nullptr;
	Button *menu_button = nullptr;
	PopupMenu *menu = nullptr;
	Label *warning = nullptr;
	PopupPanel *dropdown = nullptr;
	LineEdit *query = nullptr;
	Tree *results = nullptr;
	Label *empty = nullptr;
	bool read_only = false;

	Dictionary _resolve(const String &p_id) const;
	void _text_changed(const String &p_text);
	void _open_menu();
	void _menu_selected(int p_id);
	void _open_picker();
	void _filter();
	void _choose();
	void _open_source();
	void _index_changed();

protected:
	void _notification(int p_what);
	void _set_read_only(bool p_read_only) override;

public:
	void update_property() override;
	EditorPropertyEntityID(const String &p_category = String());
};
