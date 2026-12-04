#pragma once
#include <string>

struct ImVec2;

// Small widgets shared by the settings window, the Locations window and the preset editor.
namespace MenuWidgets {
	// Tooltip for the last item (wrapped, after a short hover delay). Empty text does nothing.
	void		Tip(const std::string& text);
	// Muted, wrapped text.
	void		Muted(const char* text);
	void		MutedF(const char* fmt, ...);
	// The ImGui widgets of the same name, dressed western (gradient buttons, star check mark, Rye tabs and headers).
	bool		Button(const char* label);
	bool		Button(const char* label, const ImVec2& size);
	bool		SmallButton(const char* label);
	bool		Checkbox(const char* label, bool* value);
	bool		BeginTabItem(const char* label);
	void		TableHeadersRow();
	bool		SectionHeader(const char* label);	// collapsing header as gold text over a gold line
	// Western title, optionally with a muted wrapped subtitle below.
	void		PageHeader(const char* title, const char* subtitle = nullptr);
	bool		ToggleSwitch(const char* id, bool* value);
	float		ToggleSwitchWidth();
	// Small outlined label (accent colour, or warning colour).
	void		Badge(const char* text, bool warning = false);
	float		BadgeWidth(const char* text);
	// N buttons that share the available width (never narrower than their text + padding).
	// enabled may be null. Returns the index of the clicked button or -1. primary = index drawn with the accent fill or -1.
	int			ToolbarButtons(const char* const* labels, int n, const bool* enabled = nullptr, int primary = -1);
	// Status text (error = warning colour), wrapped. Empty text does nothing.
	void		StatusLine(const std::string& text, bool error);
	// Draggable vertical divider between two panes laid out with SameLine. width is the left pane's width.
	// Returns true while dragging. Call right after the left pane's EndChild.
	bool		SplitterV(const char* id, float* width, float minW, float maxW, float height);
	// Flat tab-like button; the active one has the accent fill and an underline. Returns true when clicked.
	bool		TabButton(const char* label, bool active);
	// One line of text cut with "..." to the width (default: the rest of the line). Returns true when it was cut (the caller
	// shows the full text as a tooltip).
	bool		Ellipsized(const std::string& text, float width = -1.0f);

	// Step of the float sliders (user's call: 0.1, and 0.01 when the whole range is under 1).
	float		FloatSliderStep(float lo, float hi);
	// Nearest multiple of step (from 0), clamped to [lo, hi].
	float		SnapToStep(float v, float step, float lo, float hi);
	// True when v sits on the step grid (shown with one decimal then).
	bool		OnStepGrid(float v, float step);
	// printf format for a value: "%.1f"/"%.2f" when it sits on the 0.1/0.01 grid, else fallback (exact typed values).
	const char*	StepFormat(float v, float step, const char* fallback);
	// Left/Right arrow (with key repeat) while the last item is hovered and no text is being typed: moves v to the
	// previous/next multiple of step, clamped to [lo, hi]. Returns true when v changed. Call right after the slider.
	bool		ArrowStep(float* v, float step, float lo, float hi);
	// SliderFloat whose drag snaps to step (Ctrl+click typing stays exact) and that steps with the arrow keys.
	bool		SliderStepped(const char* id, float* v, float lo, float hi, const char* format, float step, int flags = 0);
}
