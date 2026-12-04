#pragma once

struct ImVec4;
struct ImVec2;
struct ImFont;
struct ImDrawList;

// The western look: palette, fonts and the drawing ImGui's style cannot express. Everything follows the five menu colors.
namespace MenuTheme {
	struct Colors {
		UInt8	accent[3];
		UInt8	background[3];
		UInt8	panel[3];
		UInt8	frame[3];
		UInt8	text[3];
		float	backgroundAlpha = 1.0f;	// see-through edit mode: window, panel and popup backgrounds times this
	};

	// Applies the theme built from the five base colors (0..255 RGB), scaled for the screen height.
	// Hover, pressed, border and muted shades are derived from them.
	void		Apply(float scale, const Colors& colors);
	// The mouse cursor fill: the accent color, or the given color when matchAccent is false.
	unsigned	CursorFill(bool matchAccent, const UInt8 custom[3]);

	// Rye (body, headings, big title) and Inter for the plain body font. Call again when the scale changes.
	void		LoadFonts(float bodySize);
	// Body text in Inter instead of Rye. Call before ImGui::NewFrame. Headings, buttons and tabs stay in Rye.
	void		SetPlainFont(bool plain);
	ImFont*		BodyFont();
	ImFont*		HeadingFont();

	// A title: big Rye, dark outline, text-to-amber gradient. An item like ImGui::Text.
	void		Heading(const char* text);
	void		Star(ImDrawList* list, const ImVec2& center, float radius, unsigned color);
	// Rounded rectangle shaded from top to bottom.
	void		Gradient(ImDrawList* list, const ImVec2& min, const ImVec2& max, float rounding, unsigned top, unsigned bottom);
	// Gradient grab, gold edge and star over every visible scroll bar. Call once, just before ImGui::EndFrame.
	void		DecorateScrollbars();

	// Colors the UI code draws with directly.
	ImVec4		Accent();
	ImVec4		AccentDim();
	ImVec4		AccentHover();	// hover fill of an accent button: the text stays readable on it
	ImVec4		Muted();
	ImVec4		Warning();
	ImVec4		Background();
	ImVec4		Text();
	ImVec4		Saddle();
	ImVec4		Amber();
	ImVec4		Outline();
}
