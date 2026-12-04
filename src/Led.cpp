#include "Led.h"

#include <algorithm>

namespace rigkit {
namespace {

ImU32 ledGlow(ImU32 on) {
	ImVec4 c = ImGui::ColorConvertU32ToFloat4(on);
	c.x = std::min(c.x + 0.35f, 1.f);
	c.y = std::min(c.y + 0.35f, 1.f);
	c.z = std::min(c.z + 0.35f, 1.f);
	c.w *= 0.78f;
	return ImGui::ColorConvertFloat4ToU32(c);
}

ImVec4 labelFromOn(ImU32 on) {
	ImVec4 c = ImGui::ColorConvertU32ToFloat4(on);
	c.x = std::min(c.x + 0.15f, 1.f);
	c.y = std::min(c.y + 0.15f, 1.f);
	c.z = std::min(c.z + 0.15f, 1.f);
	return c;
}

void drawDisc(ImDrawList* dl, ImVec2 centre, float radius, ImU32 fill, ImU32 glow, bool innerGlow) {
	dl->AddCircleFilled(centre, radius, fill);
	if (innerGlow && glow != 0) {
		dl->AddCircleFilled(centre, radius * 0.5f, glow);
	}
}

} // namespace

LedColors ledColorsFrom(ImVec4 onRgba, ImU32 off) {
	LedColors c;
	c.off = off;
	c.on = ImGui::ColorConvertFloat4ToU32(onRgba);
	c.label = onRgba;
	return c;
}

LedColors ledColorsFrom(ImU32 on, ImU32 off) {
	LedColors c;
	c.off = off;
	c.on = on;
	c.label = labelFromOn(on);
	return c;
}

LedColors ledOk() { return ledColorsFrom(IM_COL32(70, 210, 90, 255)); }

LedColors ledWarn() {
	LedColors c = ledColorsFrom(IM_COL32(255, 165, 45, 255));
	c.label = ImVec4(1.f, 0.72f, 0.25f, 1.f);
	return c;
}

LedColors ledError() {
	LedColors c = ledColorsFrom(IM_COL32(235, 70, 70, 255));
	c.label = ImVec4(1.f, 0.45f, 0.45f, 1.f);
	return c;
}

LedColors ledPaused() {
	LedColors c = ledColorsFrom(IM_COL32(255, 185, 45, 255));
	c.label = ImVec4(1.f, 0.78f, 0.25f, 1.f);
	return c;
}

LedColors ledOff() {
	LedColors c;
	c.off = IM_COL32(50, 52, 58, 255);
	c.on = c.off;
	c.label = ImVec4(0.55f, 0.55f, 0.58f, 1.f);
	return c;
}

void drawLedAt(ImVec2 centre, float radius, ImU32 colour, bool innerGlow) {
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const ImU32 glow = innerGlow ? ledGlow(colour) : 0;
	drawDisc(dl, centre, radius, colour, glow, innerGlow);
}

void drawLedGrid(ImVec2 rectMin, ImVec2 rectMax, int cols, int rows, ImU32 colour, float padding,
				 bool innerGlow) {
	if (cols < 1 || rows < 1) {
		return;
	}
	const float w = rectMax.x - rectMin.x;
	const float h = rectMax.y - rectMin.y;
	if (w <= padding * 2.f || h <= padding * 2.f) {
		return;
	}
	const float cellW = (w - padding * static_cast<float>(cols + 1)) / static_cast<float>(cols);
	const float cellH = (h - padding * static_cast<float>(rows + 1)) / static_cast<float>(rows);
	const float r = std::min(cellW, cellH) * 0.42f;
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const ImU32 glow = innerGlow ? ledGlow(colour) : 0;
	for (int y = 0; y < rows; ++y) {
		for (int x = 0; x < cols; ++x) {
			const ImVec2 c(rectMin.x + padding + (static_cast<float>(x) + 0.5f) * cellW +
							   static_cast<float>(x) * padding,
						   rectMin.y + padding + (static_cast<float>(y) + 0.5f) * cellH +
							   static_cast<float>(y) * padding);
			drawDisc(dl, c, r, colour, glow, innerGlow);
		}
	}
}

bool drawLed(const LedColors& colors, const LedOptions& opts) {
	const bool lit = opts.lit;
	const ImU32 fill = lit ? colors.on : colors.off;
	const ImU32 glow =
		(lit && opts.style.innerGlow) ? (colors.glow != 0 ? colors.glow : ledGlow(colors.on)) : 0;
	const float r = ImGui::GetFontSize() * opts.style.radiusScale;
	const float rowH = opts.rowHeight > 0.f ? opts.rowHeight : ImGui::GetTextLineHeight();
	const ImVec2 pos = ImGui::GetCursorScreenPos();
	const float cy = pos.y + rowH * 0.5f;
	drawDisc(ImGui::GetWindowDrawList(), ImVec2(pos.x + r, cy), r, fill, glow,
			 opts.style.innerGlow);
	ImGui::Dummy(ImVec2(r * 2.f + 2.f, rowH));
	const bool hovered = ImGui::IsItemHovered();
	const bool showLabel = opts.label != nullptr && (lit || !opts.labelOnlyWhenLit);
	if (showLabel) {
		ImGui::SameLine(0.f, 4.f);
		ImGui::TextColored(colors.label, "%s", opts.label);
	}
	return hovered;
}

} // namespace rigkit
