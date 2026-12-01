#include "LayerEyeLock.h"

#include <imgui.h>
#include <IconsFontAwesome5.h>

namespace rigkit {
namespace {

bool ghostIconButton(const char* id, bool on, const char* iconOn, const char* iconOff) {
	const ImVec4 dim(0.45f, 0.45f, 0.45f, 1.f);
	const ImVec4 lit = ImGui::GetStyleColorVec4(ImGuiCol_Text);
	ImGui::PushID(id);
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 1, 1, 0.12f));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1, 1, 1, 0.2f));
	ImGui::PushStyleColor(ImGuiCol_Text, on ? lit : dim);
	const float font = ImGui::GetStyle().FontSizeBase * 0.75f;
	ImGui::PushFont(nullptr, font);
	const bool hit = ImGui::SmallButton(on ? iconOn : iconOff);
	ImGui::PopFont();
	ImGui::PopStyleColor(4);
	ImGui::PopID();
	return hit;
}

} // namespace

bool drawLayerEye(bool& visible) {
	const bool hit = ghostIconButton("##vis", visible, ICON_FA_EYE, ICON_FA_EYE_SLASH);
	if (hit) {
		visible = !visible;
	}
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip(visible ? "Visible" : "Hidden");
	}
	return hit;
}

bool drawLayerLock(bool& locked) {
	const bool hit = ghostIconButton("##lock", locked, ICON_FA_LOCK, ICON_FA_UNLOCK);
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
