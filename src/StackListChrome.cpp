#include "StackListChrome.h"

#include "UiDpi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace rigkit {

float stackRowHeight(float thumbSide) { return std::max(ImGui::GetFrameHeight(), thumbSide); }

float stackDepthIndentPx(int depth, float perLevel) {
	if (depth <= 0) {
		return 0.f;
	}
	return static_cast<float>(depth) * uiPx(perLevel);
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

	const float h = ImGui::GetFrameHeight();
	const float w = std::max(uiPx(16.f), h * 0.72f);
	const ImVec2 pos = ImGui::GetCursorScreenPos();
	if (ImGui::InvisibleButton("fold", ImVec2(w, h))) {
		open = !open;
		st->SetBool(id, open);
	}
	const bool hovered = ImGui::IsItemHovered();
	const bool held = ImGui::IsItemActive();

	ImDrawList* dl = ImGui::GetWindowDrawList();
	const ImVec4 text = ImGui::GetStyleColorVec4(ImGuiCol_Text);
	const ImVec4 muted = ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
	if (hovered || held) {
		const ImU32 bg = ImGui::GetColorU32(ImVec4(text.x, text.y, text.z, held ? 0.16f : 0.08f));
		dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), bg, ImGui::GetStyle().FrameRounding);
	}

	const float cx = std::floor(pos.x + w * 0.5f);
	const float cy = std::floor(pos.y + h * 0.5f);
	const float r = std::max(3.f, ImGui::GetFontSize() * 0.23f);
	const ImU32 triCol = ImGui::GetColorU32((open || hovered) ? text : muted);
	if (open) {
		dl->AddTriangleFilled(ImVec2(cx - r, cy - r * 0.55f), ImVec2(cx + r, cy - r * 0.55f),
							  ImVec2(cx, cy + r * 0.75f), triCol);
	} else {
		dl->AddTriangleFilled(ImVec2(cx - r * 0.55f, cy - r), ImVec2(cx + r * 0.75f, cy),
							  ImVec2(cx - r * 0.55f, cy + r), triCol);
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
	ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.f, 0.5f));
	const bool hit = ImGui::Selectable(label, selected, flags, ImVec2(width, height));
	ImGui::PopStyleVar();
	return hit;
}

bool drawStackFooterIcon(const char* id, const char* glyph, const char* fallback) {
	const char* label = (glyph && glyph[0] != '\0') ? glyph : fallback;
	char buf[48];
	std::snprintf(buf, sizeof(buf), "%s###%s", label ? label : "", id ? id : "ico");
	const ImVec4 text = ImGui::GetStyleColorVec4(ImGuiCol_Text);
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(text.x, text.y, text.z, 0.08f));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(text.x, text.y, text.z, 0.16f));
	ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
	const bool hit = uiIconButton(buf);
	ImGui::PopStyleVar();
	ImGui::PopStyleColor(3);
	return hit;
}

bool beginStackList(const char* id, float heightReserve) {
	const float h = (heightReserve > 0.f) ? -heightReserve : 0.f;
	return ImGui::BeginChild(id, ImVec2(0.f, h), ImGuiChildFlags_None);
}

void endStackList() { ImGui::EndChild(); }

float stackFooterHeight() {
	return ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
}

} // namespace rigkit
