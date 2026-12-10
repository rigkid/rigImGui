#include "Mui.h"

#include "imgui.h"
#include <spdlog/spdlog.h>

#include "DebugPanel.h"
#include "EntitiesWindow.h"
#include "LayersWindow.h"
#include "LogWindow.h"
#include "MidiMapWindow.h"
#include "PreferencesPanel.h"
#include "PropertiesWindow.h"
#include "SceneWindow.h"
#include "ShortcutsPanel.h"
#include "ThemePanel.h"
#include "ViewportWindow.h"
#include "WindowManagerPanel.h"
#include "imgui_internal.h"

namespace rigkit {

const char* Mui::hostPanelTitle(HostPanel panel) {
	switch (panel) {
	case HostPanel::Log:
		return "Log";
	case HostPanel::Windows:
		return "Windows";
	case HostPanel::Debug:
		return "Debug";
	case HostPanel::Properties:
		return "Properties";
	case HostPanel::Entities:
		return "Entities";
	case HostPanel::Scene:
		return "Scene";
	case HostPanel::Layers:
		return "Layers";
	case HostPanel::Viewport:
		return "Viewport";
	case HostPanel::Shortcuts:
		return "Shortcuts";
	case HostPanel::Theme:
		return "Theme";
	case HostPanel::Preferences:
		return "Preferences";
	case HostPanel::MidiMap:
		return "MIDI Map";
	}
	return "Host";
}

std::shared_ptr<ImGuiPanel> Mui::ensureHostPanel(HostPanel panel) {
	if (!m_windowManager) {
		return nullptr;
	}
	const char* title = hostPanelTitle(panel);
	if (auto existing = m_windowManager->getWindow<ImGuiPanel>(title)) {
		return existing;
	}

	std::shared_ptr<ImGuiPanel> window;
	switch (panel) {
	case HostPanel::Log: {
		auto log = m_windowManager->createWindow<LogWindow>(title, ImGuiWindowFlags_MenuBar);
		if (log) {
			log->setupSpdlogSink();
		}
		window = log;
		break;
	}
	case HostPanel::Windows:
		window = m_windowManager->createWindow<WindowManagerPanel>(title, m_windowManager.get());
		break;
	case HostPanel::Debug:
		window = m_windowManager->createWindow<DebugPanel>(title);
		break;
	case HostPanel::Properties:
		window = m_windowManager->createWindow<PropertiesWindow>(title);
		break;
	case HostPanel::Entities:
		window = m_windowManager->createWindow<EntitiesWindow>(title);
		break;
	case HostPanel::Scene:
		window = m_windowManager->createWindow<SceneWindow>(title);
		break;
	case HostPanel::Layers:
		window = m_windowManager->createWindow<LayersWindow>(title);
		break;
	case HostPanel::Viewport:
		window = m_windowManager->createWindow<ViewportWindow>(title);
		break;
	case HostPanel::Shortcuts: {
		auto shortcuts = m_windowManager->createWindow<ShortcutsPanel>(title);
		if (shortcuts) {
			shortcuts->setShortcutManager(&m_shortcuts);
		}
		window = shortcuts;
		break;
	}
	case HostPanel::Theme:
		window = m_windowManager->createWindow<ThemePanel>(title);
		break;
	case HostPanel::Preferences:
		window = m_windowManager->createWindow<PreferencesPanel>(title);
		break;
	case HostPanel::MidiMap:
		window = m_windowManager->createWindow<MidiMapWindow>(title, this);
		break;
	}

	if (window) {
		window->setCategory("Host");
	}
	return window;
}

void Mui::addHostPanel(HostPanel panel) {
	if (auto window = ensureHostPanel(panel)) {
		window->setVisible(true);
	}
}

void Mui::addHostPanels(std::initializer_list<HostPanel> panels) {
	for (HostPanel panel : panels) {
		addHostPanel(panel);
	}
}

void Mui::addAllHostPanels() {
	if (!m_windowManager) {
		return;
	}

	// Sketch defaults: visible Log / Windows / Properties / Entities / Scene /
	// Layers; others created but hidden (opt-in via View to Windows).
	const struct {
		HostPanel panel;
		bool visible;
	} defaults[] = {
		{HostPanel::Log, true},			 {HostPanel::Windows, true},
		{HostPanel::Debug, false},		 {HostPanel::Properties, true},
		{HostPanel::Entities, true},	 {HostPanel::Scene, true},
		{HostPanel::Layers, true},		 {HostPanel::Viewport, false},
		{HostPanel::Shortcuts, false},	 {HostPanel::Theme, false},
		{HostPanel::Preferences, false}, {HostPanel::MidiMap, false},
	};
	for (const auto& row : defaults) {
		if (auto window = ensureHostPanel(row.panel)) {
			window->setVisible(row.visible);
		}
	}

	if (!m_dockLayoutBuilder && !workspaceFileExists(kStandardWorkspace)) {
		setFirstRunHostDockLayout();
	}
	spdlog::info("[rigImGui] Host panels ready (Log, Windows, Debug, Properties, "
				 "Entities, Scene, Layers, Viewport, Shortcuts, Theme, Preferences, MIDI Map)");
}

void Mui::setFirstRunHostDockLayout(std::vector<std::string> extraRightWindows) {
	m_dockLayoutBuilder = [this, extras = std::move(extraRightWindows)](ImGuiID dockspaceId) {
		ImGuiDockNode* node = ImGui::DockBuilderGetNode(dockspaceId);
		if (!node) {
			return; // DockSpace not created yet
		}
		if (node->IsSplitNode()) {
			// Restored from ini - leave user layout alone; still seed Standard.
			setDockLayoutBuilder(nullptr);
			return;
		}

		const ImGuiViewport* vp = ImGui::GetMainViewport();
		ImGui::DockBuilderRemoveNode(dockspaceId);
		ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
		ImGui::DockBuilderSetNodeSize(dockspaceId, vp->WorkSize);

		ImGuiID body = dockspaceId;
		if (hasActiveToolRail()) {
			ImGuiID top = 0;
			ImGui::DockBuilderSplitNode(dockspaceId, ImGuiDir_Up, 0.08f, &top, &body);
			dockToolRail(top);
		}

		ImGuiID left = 0, center = 0, right = 0, bottom = 0;
		ImGui::DockBuilderSplitNode(body, ImGuiDir_Left, 0.22f, &left, &center);
		// Right strip holds Properties and any extra windows the app passed in.
		ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.36f, &right, &center);
		ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.28f, &bottom, &center);

		ImGui::DockBuilderDockWindow(hostPanelTitle(HostPanel::Scene), left);
		ImGui::DockBuilderDockWindow(hostPanelTitle(HostPanel::Entities), left);
		ImGui::DockBuilderDockWindow(hostPanelTitle(HostPanel::Layers), left);
		ImGui::DockBuilderDockWindow(hostPanelTitle(HostPanel::Windows), left);
		ImGui::DockBuilderDockWindow(hostPanelTitle(HostPanel::Properties), right);
		for (const auto& title : extras) {
			ImGui::DockBuilderDockWindow(title.c_str(), right);
		}
		ImGui::DockBuilderDockWindow(hostPanelTitle(HostPanel::Log), bottom);
		// Leave `center` empty - GL clear / install present (or Viewport if
		// shown).
		ImGui::DockBuilderFinish(dockspaceId);
		setDockLayoutBuilder(nullptr);
	};
}

void Mui::showPreferences() { addHostPanel(HostPanel::Preferences); }

} // namespace rigkit
