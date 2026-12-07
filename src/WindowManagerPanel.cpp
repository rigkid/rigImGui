#include "WindowManagerPanel.h"

#include <imgui.h>
#include <map>
#include <string>
#include <vector>

namespace rigkit {

WindowManagerPanel::WindowManagerPanel(const std::string& title, MWindow* windowManager,
									   ImGuiWindowFlags flags)
	: ImGuiPanel(title, flags), m_windowManager(windowManager) {}

void WindowManagerPanel::renderContents() {
	if (!m_windowManager) {
		ImGui::Text("Window management not available");
		return;
	}
	auto windowNames = m_windowManager->getAllWindowNames();
	if (windowNames.empty()) {
		ImGui::Text("No windows found");
		return;
	}

	std::map<std::string, std::vector<std::string>> byCategory;
	for (const auto& win : windowNames) {
		std::string category = "General";
		if (auto panel = m_windowManager->getWindow<ImGuiPanel>(win)) {
			if (!panel->isListedInWindowMenu()) {
				continue;
			}
			const std::string c = panel->getCategory();
			if (!c.empty()) {
				category = c;
			}
		}
		byCategory[category].push_back(win);
	}

	for (auto& [category, names] : byCategory) {
		if (ImGui::TreeNodeEx(category.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
			for (const auto& win : names) {
				bool isVisible = m_windowManager->getWindowVisibility(win);
				if (ImGui::Checkbox(win.c_str(), &isVisible)) {
					m_windowManager->setWindowVisible(win, isVisible);
				}
			}
			ImGui::TreePop();
		}
	}
}

} // namespace rigkit
