#include "StackListChrome.h"

#include "UiDpi.h"

#include <algorithm>
#include <cstdio>

namespace rigkit {

float stackRowHeight(float thumbSide) { return std::max(ImGui::GetFrameHeight(), thumbSide); }

float stackDepthIndentPx(int depth, float perLevel) {
	if (depth <= 0) {
		return 0.f;
	}
	return static_cast<float>(depth) * perLevel;
}

void stackRowIndent(int depth, float perLevel, float extraPx) {
	const float dx = stackDepthIndentPx(depth, perLevel) + extraPx;
	if (dx > 0.f) {
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + dx);
	}
}

void stackRowCenterY(float rowY, float rowH, float itemH) {
	ImGui::SetCursorPosY(rowY + (rowH - itemH) * 0.5f);
}

bool drawStackFold(bool defaultOpen) {
	ImGuiStorage* st = ImGui::GetStateStorage();
	const ImGuiID id = ImGui::GetID("fold");
	bool open = st->GetBool(id, defaultOpen);
	if (ImGui::ArrowButton("fold", open ? ImGuiDir_Down : ImGuiDir_Right)) {
		open = !open;
		st->SetBool(id, open);
	}
	return open;
}

bool drawStackThumb(ImTextureID tex, float side, const char* placeholderGlyph) {
	if (tex != 0) {
		ImGui::Image(tex, ImVec2(side, side));
		return ImGui::IsItemClicked();
	}
	const ImVec2 p0 = ImGui::GetCursorScreenPos();
	if (placeholderGlyph && placeholderGlyph[0] != '\0') {
		char buf[48];
		std::snprintf(buf, sizeof(buf), "%s###thumb", placeholderGlyph);
		ImGui::Button(buf, ImVec2(side, side));
		return ImGui::IsItemClicked();
	}
	ImGui::Dummy(ImVec2(side, side));
	ImGui::GetWindowDrawList()->AddRect(p0, ImVec2(p0.x + side, p0.y + side),
										IM_COL32(80, 80, 80, 160));
	return ImGui::IsItemClicked();
}

bool drawStackMaskThumb(ImTextureID tex, float side) {
	if (tex != 0) {
		ImGui::Image(tex, ImVec2(side, side));
		return ImGui::IsItemClicked();
	}
	const ImVec2 p0 = ImGui::GetCursorScreenPos();
	ImGui::Dummy(ImVec2(side, side));
	ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
										IM_COL32(80, 80, 80, 160));
	(void)p0;
	return ImGui::IsItemClicked();
}

bool drawStackNameSelect(const char* label, bool selected, float width, float height,
						 ImGuiSelectableFlags flags) {
	return ImGui::Selectable(label, selected, flags, ImVec2(width, height));
}

bool drawStackFooterIcon(const char* id, const char* glyph, const char* fallback) {
	const char* label = (glyph && glyph[0] != '\0') ? glyph : fallback;
	char buf[48];
	std::snprintf(buf, sizeof(buf), "%s###%s", label ? label : "", id ? id : "ico");
	return uiIconButton(buf);
}

bool beginStackList(const char* id, float heightReserve) {
	const float h = (heightReserve > 0.f) ? -heightReserve : 0.f;
	return ImGui::BeginChild(id, ImVec2(0.f, h), ImGuiChildFlags_Borders);
}

void endStackList() { ImGui::EndChild(); }

float stackFooterHeight() {
	return ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
}

} // namespace rigkit
