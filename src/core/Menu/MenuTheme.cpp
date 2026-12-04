#include "MenuTheme.h"
#include "Fonts.h"
#include "RyeFont.h"
#include "../../../lib/imgui/imgui.h"
#include "../../../lib/imgui/imgui_internal.h"	// scroll bar rectangles, vertex gradients
#include <cmath>

// The game headers define min/max macros.
#undef min
#undef max

static ImVec4 gAccent = ImVec4(240 / 255.0f, 188 / 255.0f, 100 / 255.0f, 1.0f);
static ImVec4 gText, gBackground, gSaddle, gAmber, gOutline;	// set by Apply
static float gScale = 1.0f;
static ImFont* gRye = nullptr;
static ImFont* gTitle = nullptr;
static ImFont* gPlain = nullptr;
static bool gPlainBody = false;
static ImVec4 gMuted = ImVec4(0.55f, 0.58f, 0.64f, 1.0f);
static ImVec4 gWarning = ImVec4(0.88f, 0.64f, 0.35f, 1.0f);

static ImVec4 Rgb(const UInt8 c[3], float alpha = 1.0f) { return ImVec4(c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f, alpha); }
static ImVec4 Hex(unsigned rgb, float alpha = 1.0f) {
	return ImVec4(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, alpha);
}
static ImVec4 WithAlpha(ImVec4 c, float a) { c.w = a; return c; }
// Mix toward another color: t = 0 gives a, t = 1 gives b.
static ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t) {
	return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, 1.0f);
}
static ImVec4 Lighten(const ImVec4& c, float t) { return Mix(c, ImVec4(1, 1, 1, 1), t); }

ImVec4 MenuTheme::Accent() { return gAccent; }
ImVec4 MenuTheme::AccentDim() { return WithAlpha(gAccent, 0.35f); }
ImVec4 MenuTheme::Muted() { return gMuted; }
ImVec4 MenuTheme::Warning() { return gWarning; }
ImVec4 MenuTheme::AccentHover() { return Mix(gSaddle, gAccent, 0.45f); }
ImVec4 MenuTheme::Background() { return gBackground; }
ImVec4 MenuTheme::Text() { return gText; }
ImVec4 MenuTheme::Saddle() { return gSaddle; }
ImVec4 MenuTheme::Amber() { return gAmber; }
ImVec4 MenuTheme::Outline() { return gOutline; }

void MenuTheme::LoadFonts(float bodySize) {
	ImGuiIO& io = ImGui::GetIO();
	io.Fonts->Clear();
	const float ryeSize = floorf(bodySize * 0.94f + 0.5f);	// Rye runs wider than Inter
	ImFontConfig rye;
	rye.FontDataOwnedByAtlas = false;
	// Each Rye font gets Inter merged in for the characters Rye lacks.
	auto addRye = [&](float size) {
		ImFont* font = io.Fonts->AddFontFromMemoryTTF((void*)RyeTtf, (int)RyeTtfSize, size, &rye);
		ImFontConfig merge;
		merge.MergeMode = true;
		io.Fonts->AddFontFromMemoryCompressedTTF(InterRegular_compressed_data, InterRegular_compressed_size, size, &merge);
		return font;
	};
	gRye = addRye(ryeSize);
	gTitle = addRye(floorf(bodySize * 1.55f + 0.5f));
	gPlain = io.Fonts->AddFontFromMemoryCompressedTTF(InterRegular_compressed_data, InterRegular_compressed_size, bodySize);
	SetPlainFont(gPlainBody);
}

void MenuTheme::SetPlainFont(bool plain) {
	gPlainBody = plain;
	ImGui::GetIO().FontDefault = BodyFont();
}

ImFont* MenuTheme::BodyFont() { return gPlainBody ? gPlain : gRye; }
ImFont* MenuTheme::HeadingFont() { return gRye; }

void MenuTheme::Gradient(ImDrawList* list, const ImVec2& min, const ImVec2& max, float rounding, unsigned top, unsigned bottom) {
	const int first = list->VtxBuffer.Size;
	list->AddRectFilled(min, max, IM_COL32_WHITE, rounding);
	// ShadeVerts keeps each vertex's alpha, so the colors' alpha is applied after
	ImGui::ShadeVertsLinearColorGradientKeepAlpha(list, first, list->VtxBuffer.Size, min, ImVec2(min.x, max.y), top, bottom);
	const unsigned alpha = (top >> IM_COL32_A_SHIFT) & 0xFF;
	for (int i = first; i < list->VtxBuffer.Size; i++) {
		ImU32& col = list->VtxBuffer[i].col;
		const unsigned a = ((col >> IM_COL32_A_SHIFT) & 0xFF) * alpha / 255;
		col = (col & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
	}
}

void MenuTheme::Star(ImDrawList* list, const ImVec2& center, float radius, unsigned color) {
	ImVec2 points[10];
	for (int i = 0; i < 10; i++) {
		const float k = (i % 2) ? radius * 0.42f : radius;
		const float a = -IM_PI * 0.5f + i * IM_PI / 5.0f;
		points[i] = ImVec2(center.x + k * cosf(a), center.y + k * sinf(a));
	}
	list->AddConcavePolyFilled(points, 10, color);
}

void MenuTheme::Heading(const char* text) {
	ImFont* font = gTitle ? gTitle : ImGui::GetFont();
	const float size = font->FontSize;
	const ImVec2 box = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
	const ImVec2 pos = ImGui::GetCursorScreenPos();
	const float lineH = ImMax(box.y, ImGui::GetFrameHeight());
	const ImVec2 at(floorf(pos.x), floorf(pos.y + (lineH - box.y) * 0.5f));
	ImGui::Dummy(ImVec2(box.x, lineH));
	ImDrawList* list = ImGui::GetWindowDrawList();
	const float o = ImMax(1.0f, floorf(2.0f * gScale));
	const ImU32 edge = ImGui::GetColorU32(gOutline);
	for (int x = -1; x <= 1; x++)
		for (int y = -1; y <= 1; y++)
			if (x || y) list->AddText(font, size, ImVec2(at.x + x * o, at.y + y * o), edge, text);
	const int first = list->VtxBuffer.Size;
	list->AddText(font, size, at, ImGui::GetColorU32(gText), text);
	ImGui::ShadeVertsLinearColorGradientKeepAlpha(list, first, list->VtxBuffer.Size, ImVec2(at.x, at.y + box.y * 0.25f), ImVec2(at.x, at.y + box.y * 0.85f),
		ImGui::GetColorU32(gText), ImGui::GetColorU32(gAmber));
}

void MenuTheme::DecorateScrollbars() {
	ImGuiContext& g = *ImGui::GetCurrentContext();
	const ImGuiStyle& style = g.Style;
	for (ImGuiWindow* window : g.Windows) {
		if (!window->Active || window->Hidden || window->SkipItems) continue;
		for (int n = 0; n < 2; n++) {
			const ImGuiAxis axis = (ImGuiAxis)n;
			if (!(axis == ImGuiAxis_X ? window->ScrollbarX : window->ScrollbarY)) continue;
			// the same arithmetic as ImGui::ScrollbarEx, so this lands on its grab
			const ImRect frame = ImGui::GetWindowScrollbarRect(window, axis);
			if (frame.GetWidth() <= 0.0f || frame.GetHeight() <= 0.0f) continue;
			ImRect bb = frame;
			bb.Expand(ImVec2(-ImClamp(IM_TRUNC((frame.GetWidth() - 2.0f) * 0.5f), 0.0f, 3.0f), -ImClamp(IM_TRUNC((frame.GetHeight() - 2.0f) * 0.5f), 0.0f, 3.0f)));
			const float length = (axis == ImGuiAxis_X) ? bb.GetWidth() : bb.GetHeight();
			const float visible = window->InnerRect.Max[axis] - window->InnerRect.Min[axis];
			const float contents = window->ContentSize[axis] + window->WindowPadding[axis] * 2.0f;
			const float total = ImMax(ImMax(contents, visible), 1.0f);
			const float grab = ImClamp(length * (visible / total), ImMin(bb.GetSize()[axis], style.GrabMinSize), length);
			const float ratio = ImSaturate(window->Scroll[axis] / ImMax(1.0f, total - visible));
			ImVec2 a = bb.Min, b = bb.Max;
			a[axis] = bb.Min[axis] + ratio * (length - grab);
			b[axis] = a[axis] + grab;
			const float thick = (axis == ImGuiAxis_X) ? b.y - a.y : b.x - a.x;
			if (thick < 3.0f) continue;

			const bool lit = g.ActiveId == ImGui::GetWindowScrollbarID(window, axis);
			ImDrawList* list = window->DrawList;
			list->PushClipRect(frame.Min, frame.Max, false);
			Gradient(list, a, b, style.ScrollbarRounding, ImGui::GetColorU32(lit ? gAccent : gAmber), ImGui::GetColorU32(gSaddle));
			list->AddRect(a, b, ImGui::GetColorU32(gAccent), style.ScrollbarRounding);
			if (grab > thick * 1.5f) Star(list, ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f), thick * 0.42f, ImGui::GetColorU32(gText));
			list->PopClipRect();
		}
	}
}

unsigned MenuTheme::CursorFill(bool matchAccent, const UInt8 custom[3]) {
	const ImVec4 c = matchAccent ? gAccent : Rgb(custom);
	return IM_COL32((int)(c.x * 255.0f + 0.5f), (int)(c.y * 255.0f + 0.5f), (int)(c.z * 255.0f + 0.5f), 255);
}

void MenuTheme::Apply(float scale, const Colors& colors) {
	gAccent = Rgb(colors.accent);
	gScale = scale;

	ImGuiStyle style; // fresh defaults so repeated scaling does not compound

	style.WindowPadding = ImVec2(16, 14);
	style.FramePadding = ImVec2(10, 6);
	style.ItemSpacing = ImVec2(10, 9);
	style.ItemInnerSpacing = ImVec2(8, 6);
	style.CellPadding = ImVec2(10, 7);
	style.IndentSpacing = 16;
	style.ScrollbarSize = 14;
	style.GrabMinSize = 14;

	style.WindowRounding = 8;
	style.ChildRounding = 6;
	style.FrameRounding = 6;
	style.PopupRounding = 6;
	style.ScrollbarRounding = 4;
	style.GrabRounding = 4;
	style.TabRounding = 2;

	style.WindowBorderSize = 1;
	style.ChildBorderSize = 1;
	style.PopupBorderSize = 1;
	style.FrameBorderSize = 1;
	style.TabBorderSize = 1;
	style.TabBarBorderSize = 1;
	style.WindowTitleAlign = ImVec2(0.0f, 0.5f);
	style.SeparatorTextBorderSize = 1;

	ImVec4* c = style.Colors;
	const ImVec4 text = Rgb(colors.text);
	const ImVec4 bg = Rgb(colors.background);
	const ImVec4 panel = Rgb(colors.panel);
	const ImVec4 frame = Rgb(colors.frame);
	const ImVec4 black = ImVec4(0, 0, 0, 1);
	gText = text;
	gBackground = bg;
	gSaddle = Mix(frame, gAccent, 0.18f);
	gAmber = Mix(gAccent, frame, 0.18f);
	gOutline = Mix(frame, black, 0.35f);
	const ImVec4 frameHover = Lighten(frame, 0.08f);
	const ImVec4 frameActive = Lighten(frame, 0.16f);
	const ImVec4 line = Mix(panel, gSaddle, 0.8f);
	gMuted = Mix(text, bg, 0.42f);
	gWarning = Mix(Hex(0xE0A458), text, 0.1f);

	c[ImGuiCol_Text] = text;
	c[ImGuiCol_TextDisabled] = Mix(text, bg, 0.6f);
	const float bgA = colors.backgroundAlpha;	// see-through edit mode: only the backgrounds go faint, controls stay as they are
	c[ImGuiCol_WindowBg] = WithAlpha(bg, 0.96f * bgA);
	c[ImGuiCol_ChildBg] = WithAlpha(panel, 0.96f * bgA);
	c[ImGuiCol_PopupBg] = WithAlpha(panel, 0.98f * bgA);
	c[ImGuiCol_Border] = gSaddle;
	c[ImGuiCol_BorderShadow] = Hex(0x000000, 0.0f);
	c[ImGuiCol_FrameBg] = frame;
	c[ImGuiCol_FrameBgHovered] = frameHover;
	c[ImGuiCol_FrameBgActive] = frameActive;
	c[ImGuiCol_TitleBg] = WithAlpha(bg, bgA);
	c[ImGuiCol_TitleBgActive] = WithAlpha(bg, bgA);
	c[ImGuiCol_TitleBgCollapsed] = WithAlpha(bg, bgA);
	c[ImGuiCol_MenuBarBg] = WithAlpha(panel, bgA);
	c[ImGuiCol_ScrollbarBg] = WithAlpha(bg, 0.8f);
	c[ImGuiCol_ScrollbarGrab] = gSaddle;	// DecorateScrollbars draws over the grab
	c[ImGuiCol_ScrollbarGrabHovered] = gSaddle;
	c[ImGuiCol_ScrollbarGrabActive] = gSaddle;
	c[ImGuiCol_CheckMark] = gAccent;
	c[ImGuiCol_SliderGrab] = gAmber;
	c[ImGuiCol_SliderGrabActive] = gAccent;
	c[ImGuiCol_Button] = gSaddle;
	c[ImGuiCol_ButtonHovered] = Mix(gSaddle, gAccent, 0.2f);
	c[ImGuiCol_ButtonActive] = Mix(gSaddle, black, 0.25f);
	c[ImGuiCol_Header] = WithAlpha(gSaddle, 0.9f);
	c[ImGuiCol_HeaderHovered] = WithAlpha(gAccent, 0.30f);
	c[ImGuiCol_HeaderActive] = WithAlpha(gAccent, 0.38f);
	c[ImGuiCol_Separator] = line;
	c[ImGuiCol_SeparatorHovered] = WithAlpha(gAccent, 0.6f);
	c[ImGuiCol_SeparatorActive] = gAccent;
	c[ImGuiCol_ResizeGrip] = Hex(0x000000, 0.0f);
	c[ImGuiCol_ResizeGripHovered] = WithAlpha(gAccent, 0.5f);
	c[ImGuiCol_ResizeGripActive] = WithAlpha(gAccent, 0.8f);
	c[ImGuiCol_TextSelectedBg] = WithAlpha(gAccent, 0.35f);
	c[ImGuiCol_TableHeaderBg] = gSaddle;
	c[ImGuiCol_TableBorderStrong] = line;
	c[ImGuiCol_TableBorderLight] = Mix(line, panel, 0.5f);
	c[ImGuiCol_TableRowBg] = Hex(0x000000, 0.0f);
	c[ImGuiCol_TableRowBgAlt] = WithAlpha(gAccent, 0.05f);
	c[ImGuiCol_Tab] = panel;
	c[ImGuiCol_TabHovered] = Mix(gSaddle, gAccent, 0.3f);
	c[ImGuiCol_TabSelected] = gSaddle;
	c[ImGuiCol_TabSelectedOverline] = gAccent;
	c[ImGuiCol_TabDimmed] = panel;
	c[ImGuiCol_TabDimmedSelected] = Mix(gSaddle, panel, 0.35f);
	c[ImGuiCol_TabDimmedSelectedOverline] = WithAlpha(gAccent, 0.6f);
	c[ImGuiCol_PlotLines] = gAccent;
	c[ImGuiCol_PlotLinesHovered] = Lighten(gAccent, 0.2f);
	c[ImGuiCol_PlotHistogram] = gAccent;
	c[ImGuiCol_PlotHistogramHovered] = Lighten(gAccent, 0.2f);
	c[ImGuiCol_DragDropTarget] = gAccent;
	c[ImGuiCol_NavCursor] = WithAlpha(gAccent, 0.0f);
	c[ImGuiCol_ModalWindowDimBg] = Hex(0x000000, 0.55f);

	style.ScaleAllSizes(scale);
	ImGui::GetStyle() = style;
}
