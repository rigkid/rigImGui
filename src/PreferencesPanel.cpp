#include "PreferencesPanel.h"

#include "core/RigKitEngine.h"
#include "core/util/AppPaths.h"
#include "core/util/MSettings.h"
#include "FontPicker.h"
#include "Mui.h"
#include "PropEditors.h"
#include "ThemePicker.h"
#include "UiDpi.h"
#include "rigImGui.h"

#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace rigkit {
namespace {

struct PrefCategory {
	std::string id;
	std::string label;
	bool isDrawer = false;
	bool isGroup = false;
	std::string group;
};

const PrefCategory* findCategory(const std::vector<PrefCategory>& categories,
								 const std::string& id) {
	for (const auto& cat : categories) {
		if (cat.id == id) {
			return &cat;
		}
	}
	return nullptr;
}

} // namespace

PreferencesPanel::PreferencesPanel(const std::string& title, ImGuiWindowFlags flags)
	: ImGuiPanel(title, (flags != 0 ? flags : ImGuiWindowFlags_NoDocking) |
							ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse) {}

void PreferencesPanel::render() {
	if (!isVisible()) {
		return;
	}
	// Prefer a usable settings size, but never larger than the host work area
	// (small examples like osc 800x480 must still fit Preferences).
	const ImVec2 want = uiClampToWork(uiSize(800.f, 560.f), 16.f);
	const ImGuiViewport* vp = ImGui::GetMainViewport();
	const float pad = uiPx(16.f);
	const ImVec2 maxSz =
		vp ? ImVec2(std::max(1.f, vp->WorkSize.x - pad), std::max(1.f, vp->WorkSize.y - pad))
		   : want;
	const ImVec2 minSz(std::min(uiPx(280.f), maxSz.x), std::min(uiPx(200.f), maxSz.y));
	// Floating (NoDocking): always re-center when the panel is shown so a stale
	// imgui.ini position cannot hide it behind docked panels or off-screen.
	if (vp) {
		ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	}
	ImGui::SetNextWindowSize(want, ImGuiCond_Appearing);
	ImGui::SetNextWindowSizeConstraints(minSz, maxSz);
	ImGuiPanel::render();
}

void PreferencesPanel::renderContents() {
	auto* engine = getEngine();
	if (!engine) {
		ImGui::TextDisabled("No engine");
		return;
	}
	auto* settings = engine->getSettingsManager();
	if (!settings) {
		ImGui::TextDisabled("No settings manager");
		return;
	}

	auto* mui = rigImGui::mui(engine);
	std::vector<PrefCategory> categories;
	if (mui) {
		for (const auto& drawer : mui->preferencesDrawers()) {
			if (!drawer.group.empty()) {
				// Grouped drawers render inside the group's page, not the sidebar.
				const std::string gid = "group:" + drawer.group;
				if (!findCategory(categories, gid)) {
					categories.push_back({gid, drawer.group, false, true, drawer.group});
				}
				continue;
			}
			categories.push_back({drawer.id, drawer.label, true});
		}
	}
	for (const auto& section : settings->preferenceSections()) {
		if (!section.group.empty()) {
			const std::string gid = "group:" + section.group;
			if (!findCategory(categories, gid)) {
				categories.push_back({gid, section.group, false, true, section.group});
			}
			continue;
		}
		categories.push_back({section.id, section.label, false, false, {}});
	}
	std::sort(categories.begin(), categories.end(),
			  [](const PrefCategory& a, const PrefCategory& b) { return a.label < b.label; });

	if (categories.empty()) {
		ImGui::TextDisabled("No preference sections registered");
		return;
	}

	if (!findCategory(categories, m_selectedId)) {
		m_selectedId = categories.front().id;
	}

	// Saved imgui.ini sizes from a larger host can still overrun - clamp each frame.
	{
		const ImGuiViewport* vp = ImGui::GetMainViewport();
		if (vp) {
			const float pad = uiPx(16.f);
			const ImVec2 maxSz(std::max(1.f, vp->WorkSize.x - pad),
							   std::max(1.f, vp->WorkSize.y - pad));
			const ImVec2 cur = ImGui::GetWindowSize();
			if (cur.x > maxSz.x + 0.5f || cur.y > maxSz.y + 0.5f) {
				ImGui::SetWindowSize(ImVec2(std::min(cur.x, maxSz.x), std::min(cur.y, maxSz.y)));
			}
		}
	}

	// Table cell padding sits outside the children. Leave that, plus the Save row,
	// or the window grows its own scrollbar beside the detail pane.
	const float reserve =
		ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().CellPadding.y * 2.f;

	const PrefCategory* selected = findCategory(categories, m_selectedId);
	// Resizable table = draggable divider; column width persists via imgui.ini.
	const float sidebar =
		std::min(uiPx(200.f), std::max(uiPx(120.f), ImGui::GetContentRegionAvail().x * 0.32f));
	if (ImGui::BeginTable("##PrefColumns", 2, ImGuiTableFlags_Resizable)) {
		ImGui::TableSetupColumn("##Sidebar", ImGuiTableColumnFlags_WidthFixed, sidebar);
		ImGui::TableSetupColumn("##Detail", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableNextRow();

		ImGui::TableSetColumnIndex(0);
		ImGui::BeginChild("##PrefSidebar", ImVec2(0.f, -reserve), true);
		for (const auto& cat : categories) {
			if (ImGui::Selectable(cat.label.c_str(), cat.id == m_selectedId)) {
				m_selectedId = cat.id;
			}
		}
		ImGui::EndChild();

		ImGui::TableSetColumnIndex(1);
		ImGui::BeginChild("##PrefDetail", ImVec2(0.f, -reserve), true);
		if (selected) {
			ImGui::TextUnformatted(selected->label.c_str());
			ImGui::Separator();

			if (selected->isDrawer && mui) {
				for (const auto& drawer : mui->preferencesDrawers()) {
					if (drawer.id == selected->id && drawer.draw) {
						ImGui::PushID(drawer.id.c_str());
						drawer.draw();
						ImGui::PopID();
						break;
					}
				}
			} else if (selected->isGroup) {
				for (const auto& section : settings->preferenceSections()) {
					if (section.group != selected->group) {
						continue;
					}
					ImGui::PushID(section.id.c_str());
					if (ImGui::CollapsingHeader(section.label.c_str(),
												ImGuiTreeNodeFlags_DefaultOpen)) {
						auto props = settings->preferenceProperties(section.id);
						if (RenderProps(nullptr, props)) {
							settings->notifyPreferenceChanged(section.id);
						}
					}
					ImGui::PopID();
				}
				// Custom drawers targeting this group.
				if (mui) {
					for (const auto& drawer : mui->preferencesDrawers()) {
						if (drawer.group != selected->group || !drawer.draw) {
							continue;
						}
						ImGui::PushID(drawer.id.c_str());
						if (ImGui::CollapsingHeader(drawer.label.c_str())) {
							drawer.draw();
						}
						ImGui::PopID();
					}
				}
			} else {
				ImGui::PushID(selected->id.c_str());
				auto props = settings->preferenceProperties(selected->id);
				if (selected->id == "rigImGui.ui" && mui) {
					std::vector<sProp> rest;
					std::string* fontFile = nullptr;
					float* fontSize = nullptr;
					float* fontWeight = nullptr;
					std::string* themeFile = nullptr;
					float* hueShift = nullptr;
					float* toolIconSize = nullptr;
					for (auto& p : props) {
						if (p.name == "Font File" && p.type == EPT_STRING) {
							fontFile = static_cast<std::string*>(p.data);
						} else if (p.name == "Font Size" && p.type == EPT_FLOAT) {
							fontSize = static_cast<float*>(p.data);
						} else if (p.name == "Font Weight" && p.type == EPT_FLOAT) {
							fontWeight = static_cast<float*>(p.data);
						} else if (p.name == "Theme File" && p.type == EPT_STRING) {
							themeFile = static_cast<std::string*>(p.data);
						} else if (p.name == "Hue Shift" && p.type == EPT_FLOAT) {
							hueShift = static_cast<float*>(p.data);
						} else if (p.name == "Tool Icon Size" && p.type == EPT_FLOAT) {
							toolIconSize = static_cast<float*>(p.data);
						} else {
							rest.push_back(p);
						}
					}
					bool changed = false;
					if (themeFile && ThemePicker::draw("prefScheme", *themeFile)) {
						changed = true;
						mui->setImGuiTheme(mui->getImGuiTheme());
					}
					if (hueShift && ImGui::SliderFloat("Hue Shift", hueShift, 0.f, 1.f, "%.2f")) {
						*hueShift = std::clamp(*hueShift, 0.f, 1.f);
						changed = true;
						mui->setImGuiTheme(mui->getImGuiTheme());
					}
					if (fontFile) {
						changed |= FontPicker::draw("uiFont", *fontFile, fontSize, mui, nullptr,
													fontWeight);
					}
					if (toolIconSize && ImGui::SliderFloat("Toolbar Icon Size", toolIconSize, 12.f,
														   40.f, "%.0f px")) {
						*toolIconSize = std::clamp(*toolIconSize, 12.f, 40.f);
						changed = true;
					}
					if (RenderProps(nullptr, rest)) {
						changed = true;
					}
					if (ImGui::CollapsingHeader("ImGui Style")) {
						// Tweak live style, then snapshot to themes dir.
						ImGui::TextWrapped(
							"Edit the live Dear ImGui style, then Save Style to keep it "
							"(JSON under %s).",
							AppPaths::getThemesDir().c_str());
						std::string& themeFile = mui->uiPrefs().themeFile;
						char nameBuf[256];
						if (themeFile.empty()) {
							std::snprintf(nameBuf, sizeof(nameBuf), "custom.json");
						} else {
							std::snprintf(nameBuf, sizeof(nameBuf), "%s", themeFile.c_str());
						}
						if (ImGui::InputText("Style file", nameBuf, sizeof(nameBuf))) {
							themeFile = nameBuf;
							settings->markDirty();
						}
						if (ImGui::Button("Save Style")) {
							mui->saveCurrentTheme(themeFile.empty() ? "custom.json" : themeFile);
						}
						ImGui::SameLine();
						if (ImGui::Button("Load Style")) {
							mui->loadTheme(themeFile.empty() ? "custom.json" : themeFile);
						}
						ImGui::SameLine();
						if (ImGui::Button("Clear File")) {
							themeFile.clear();
							mui->setImGuiTheme(mui->getImGuiTheme());
							settings->markDirty();
						}
						ImGui::Separator();
						ImGui::ShowStyleEditor();
					}
					if (changed) {
						settings->notifyPreferenceChanged(selected->id);
					}
				} else if (RenderProps(nullptr, props)) {
					settings->notifyPreferenceChanged(selected->id);
				}
				ImGui::PopID();
			}
		}
		ImGui::EndChild();

		ImGui::EndTable();
	}

	const bool dirty = settings->isDirty();
	if (!dirty) {
		ImGui::BeginDisabled();
	}
	if (ImGui::Button("Save Preferences")) {
		settings->saveToDisk();
	}
	if (!dirty) {
		ImGui::EndDisabled();
	}
	ImGui::SameLine();
	if (dirty) {
		ImGui::TextUnformatted("Unsaved changes");
	} else {
		ImGui::TextDisabled("Saved");
	}
}

} // namespace rigkit
