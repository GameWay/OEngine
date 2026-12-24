## Text drawn by hand that fades out where it doesn't fit, like the editor's trees and labels (text_overrun_fade). No class_name: internal helper, addressed via preload.
extends RefCounted


## Draws text from its baseline on item, during its drawing; one wider than max_width fades out there. Returns the width it takes.
static func draw(item: CanvasItem, font: Font, font_size: int, text: String, baseline: Vector2, max_width: float, color: Color) -> float:
	if text.is_empty() or max_width <= 0.0:
		return 0.0
	var width := font.get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x
	if width <= max_width:
		item.draw_string(font, baseline, text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, color)
		return width
	var line := TextLine.new()
	line.add_string(text, font, font_size)
	line.text_overrun_behavior = TextServer.OVERRUN_NO_TRIMMING
	line.width = max_width
	line.draw_faded(item.get_canvas_item(), baseline - Vector2(0, line.get_line_ascent()), minf(2.0 * font.get_height(font_size), max_width * 0.5), color)
	return max_width
