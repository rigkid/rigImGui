#include "LayerEyeLock.h"

#include "UiDpi.h"

#include <imgui.h>
#include <IconsFontAwesome5.h>

namespace rigkit {
namespace {

/**
 * @brief Square ghost icon at frame height (matches Selectable / ColorButton row).
 * @details SmallButton + a shrunk font made short white chrome on light themes.
 * Use an explicit side so the hit box lines up with the rest of the layer row.
 */
bool ghostIconButton(const char* id, bool on, const char* iconOn, const char* iconOff,
					 float offAlpha = 0.55f) {
	const ImVec4 lit = ImGui::GetStyleColorVec4(ImGuiCol_Text);
	const ImVec4 muted = ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
	const ImVec4 dim(muted.x, muted.y, muted.z, muted.w * offAlpha);
	const ImVec4 hov(lit.x, lit.y, lit.z, 0.08f);
	const ImVec4 act(lit.x, lit.y, lit.z, 0.16f);
	ImGui::PushID(id);
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hov);
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, act);
	ImGui::PushStyleColor(ImGuiCol_Text, on ? lit : dim);
	ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
	const char* glyph = on ? iconOn : iconOff;
	// Label is only the glyph; id lives on PushID so rows stay unique.
	const bool hit = uiIconButton(glyph);
	ImGui::PopStyleVar();
	ImGui::PopStyleColor(4);
	ImGui::PopID();
	return hit;
}

} // namespace

bool drawLayerEye(bool& visible) {
	const bool hit = ghostIconButton("vis", visible, ICON_FA_EYE, ICON_FA_EYE_SLASH, 0.55f);
	if (hit) {
		visible = !visible;
	}
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip(visible ? "Visible" : "Hidden");
	}
	return hit;
}

bool drawLayerLock(bool& locked) {
	const bool hit = ghostIconButton("lock", locked, ICON_FA_LOCK, ICON_FA_UNLOCK, 0.38f);
	if (hit) {
		locked = !locked;
	}
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip(locked ? "Locked" : "Unlocked");
	}
	return hit;
}

LayerEyeLockEdit drawLayerEyeLock(bool& visible, bool& locked) {
	LayerEyeLockEdit edit;
	edit.visibilityToggled = drawLayerEye(visible);
	ImGui::SameLine(0.f, ImGui::GetStyle().ItemInnerSpacing.x);
	edit.lockToggled = drawLayerLock(locked);
	return edit;
}

} // namespace rigkit
