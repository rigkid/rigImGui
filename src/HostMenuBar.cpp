#include "HostMenuBar.h"

#include "rendering/U_gladGlfw.h"
#include "core/RigKitEngine.h"
#include "core/util/UndoStack.h"
#include "ecs/MEcs.h"
#include "CCamera.h"
#include "ImGuiStyleKit.h"
#include "MWindow.h"
#include "Mui.h"
#include "UiDpi.h"

#include <imgui.h>
#include <filesystem>
#include <string>
#include <unordered_set>
#include <vector>

namespace rigkit {
namespace {

void emitFileMenuItem(const Mui::FileMenuAction& row) {
	const char* chord = row.shortcut.empty() ? nullptr : row.shortcut.c_str();
	const bool selected = row.isChecked ? row.isChecked() : false;
	if (ImGui::MenuItem(row.label.c_str(), chord, selected) && row.action) {
		row.action();
	}
}

void emitEditMenuItem(const Mui::EditMenuAction& row) {
	const bool enabled = !row.isEnabled || row.isEnabled();
	const char* chord = row.shortcut.empty() ? nullptr : row.shortcut.c_str();
	if (ImGui::MenuItem(row.label.c_str(), chord, false, enabled) && row.action) {
		row.action();
	}
}

/// Flat rows stay in order; first sight of a @c group opens one submenu for all its members.
template <typename Row, typename EmitFn>
bool emitMenuRows(const std::vector<Row>& rows, const gui::ActiveContext& ctx, EmitFn emitItem) {
	std::unordered_set<std::string> emittedGroups;
	bool emittedAny = false;
	for (size_t i = 0; i < rows.size(); ++i) {
		const auto& row = rows[i];
		if (!ctx.matchesDomain(row.contextDomain)) {
			continue;
		}
		emittedAny = true;
		if (row.group.empty()) {
			emitItem(row);
			continue;
		}
		if (!emittedGroups.insert(row.group).second) {
			continue;
		}
		if (!ImGui::BeginMenu(row.group.c_str())) {
			continue;
		}
		for (size_t j = i; j < rows.size(); ++j) {
			if (rows[j].group == row.group && ctx.matchesDomain(rows[j].contextDomain)) {
				emitItem(rows[j]);
			}
		}
		ImGui::EndMenu();
	}
	return emittedAny;
}

template <typename Row>
bool hasMatchingRow(const std::vector<Row>& rows, const gui::ActiveContext& ctx) {
	for (const auto& row : rows) {
		if (ctx.matchesDomain(row.contextDomain)) {
			return true;
		}
	}
	return false;
}

} // namespace

HostMenuBar::HostMenuBar(Mui* ui) : m_ui(ui) {}

void HostMenuBar::render() {
	if (!ImGui::BeginMainMenuBar()) {
		return;
	}

	const ImGuiStyle& style = ImGui::GetStyle();
	// BeginMenu adds ItemSpacing/2; File glyphs land on chromeBarPadX().
	const float padX = chromeMenuBarCursorX();
	ImGui::SetCursorPosX(padX);

	renderAppMenu();
	renderFileMenu();
	renderEditMenu();
	renderItemMenu();
	renderImageMenu();
	renderViewMenu();
	renderHelpMenu();

	if (m_ui) {
		std::string status;
		const int fpsMode = (m_ui->uiPrefs().fpsDisplay < 0 || m_ui->uiPrefs().fpsDisplay > 2)
								? 0
								: m_ui->uiPrefs().fpsDisplay;
		if (fpsMode == 1) {
			status = m_ui->fpsStatusText();
		}
		const auto& statusFn = m_ui->menuBarRightStatus();
		if (statusFn) {
			const std::string appStatus = statusFn();
			if (!appStatus.empty()) {
				if (!status.empty()) {
					status += "  |  ";
				}
				status += appStatus;
			}
		}
		if (!status.empty()) {
			const float textW = ImGui::CalcTextSize(status.c_str()).x;
			// Unframed text: extra FramePadding so glyphs sit like a menu/button label.
			const float padRight = padX + style.FramePadding.x;
			ImGui::SameLine(ImGui::GetWindowWidth() - textW - padRight);
			ImGui::TextDisabled("%s", status.c_str());
		}
	}

	ImGui::EndMainMenuBar();

	// Popups cannot open inside a closing menu; open at root level instead.
	if (m_openWorkspaceSavePopup) {
		m_openWorkspaceSavePopup = false;
		m_workspaceNameBuf[0] = '\0';
		ImGui::OpenPopup("Save Workspace As");
	}
	renderWorkspaceSavePopup();
}

void HostMenuBar::renderWorkspaceMenu() {
	if (!ImGui::BeginMenu("Workspace")) {
		return;
	}
	if (!m_ui) {
		ImGui::TextDisabled("UI manager unavailable");
		ImGui::EndMenu();
		return;
	}
	const auto names = m_ui->workspaceNames();
	const std::string& current = m_ui->currentWorkspace();
	for (const auto& name : names) {
		if (ImGui::MenuItem(name.c_str(), nullptr, name == current)) {
			m_ui->loadWorkspace(name);
		}
	}
	if (names.empty()) {
		ImGui::TextDisabled("No saved workspaces");
	}
	ImGui::Separator();
	if (ImGui::MenuItem("Save Workspace As...")) {
		m_openWorkspaceSavePopup = true;
	}
	bool canDelete = false;
	for (const auto& name : names) {
		if (name != Mui::kStandardWorkspace) {
			canDelete = true;
			break;
		}
	}
	if (ImGui::BeginMenu("Delete Workspace", canDelete)) {
		for (const auto& name : names) {
			if (name == Mui::kStandardWorkspace) {
				continue;
			}
			if (ImGui::MenuItem(name.c_str())) {
				Mui* ui = m_ui;
				ui->showModal("Delete Workspace", "Delete workspace \"" + name + "\"?",
							  NotificationType::Warning,
							  [ui, name]() { ui->deleteWorkspace(name); });
			}
		}
		ImGui::EndMenu();
	}
	ImGui::EndMenu();
}

void HostMenuBar::renderWorkspaceSavePopup() {
	if (!m_ui) {
		return;
	}
	const ImGuiViewport* vp = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (!ImGui::BeginPopupModal("Save Workspace As", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		return;
	}
	ImGui::TextUnformatted("Workspace name");
	if (ImGui::IsWindowAppearing()) {
		ImGui::SetKeyboardFocusHere();
	}
	const bool submitted =
		ImGui::InputText("##workspace_name", m_workspaceNameBuf, sizeof(m_workspaceNameBuf),
						 ImGuiInputTextFlags_EnterReturnsTrue);
	const bool hasName = m_workspaceNameBuf[0] != '\0';
	ImGui::BeginDisabled(!hasName);
	if ((ImGui::Button("Save") || submitted) && hasName) {
		if (m_ui->saveWorkspace(m_workspaceNameBuf)) {
			ImGui::CloseCurrentPopup();
		}
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Cancel")) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

void HostMenuBar::renderAppMenu() {
	const char* appLabel = "App";
	if (m_engine && m_engine->getApp()) {
		const auto& name = m_engine->getApp()->settings().appName;
		if (!name.empty()) {
			appLabel = name.c_str();
		}
	}
	if (!ImGui::BeginMenu(appLabel)) {
		return;
	}
	if (m_ui) {
		const auto& ctx = m_ui->shell().activeContext();
		if (emitMenuRows(m_ui->appActions(), ctx, emitFileMenuItem)) {
			ImGui::Separator();
		}
	}
	renderWorkspaceMenu();
	if (ImGui::MenuItem("Preferences...")) {
		if (m_ui) {
			m_ui->showPreferences();
		}
	}
	ImGui::Separator();
	if (ImGui::MenuItem("Quit", "Alt+F4")) {
		if (m_ui && m_ui->quitHandler()) {
			m_ui->quitHandler()();
		} else if (m_engine && m_engine->getWindow()) {
			glfwSetWindowShouldClose(m_engine->getWindow(), GLFW_TRUE);
		}
	}
	ImGui::EndMenu();
}

void HostMenuBar::renderFileMenu() {
	if (!ImGui::BeginMenu("File")) {
		return;
	}
	if (m_ui) {
		const auto& ctx = m_ui->shell().activeContext();
		if (emitMenuRows(m_ui->fileActions(), ctx, emitFileMenuItem)) {
			ImGui::Separator();
		}

		const auto& recent = m_ui->recentFiles();
		if (ImGui::BeginMenu("Open Recent", !recent.empty())) {
			for (size_t i = 0; i < recent.size(); ++i) {
				const std::string& path = recent[i];
				std::string label;
				try {
					label = std::filesystem::path(path).filename().string();
				} catch (...) {
					label.clear();
				}
				if (label.empty()) {
					label = path;
				}
				// Unique id when basenames collide; tooltip shows the full path.
				const std::string item = label + "##recent_" + std::to_string(i);
				if (ImGui::MenuItem(item.c_str())) {
					if (const auto& handler = m_ui->recentFileOpenHandler()) {
						handler(path);
					}
				}
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("%s", path.c_str());
				}
			}
			ImGui::Separator();
			if (ImGui::MenuItem("Clear Recent", nullptr, false, !recent.empty())) {
				m_ui->clearRecentFiles();
			}
			ImGui::EndMenu();
		}
	}
	if (ImGui::BeginMenu("Export")) {
		if (ImGui::MenuItem("PNG (framebuffer)...")) {
			if (m_ui) {
				m_ui->requestExportPng();
			}
		}
		if (m_ui) {
			for (const auto& row : m_ui->exportActions()) {
				if (ImGui::MenuItem(row.first.c_str())) {
					if (row.second) {
						row.second();
					}
				}
			}
		}
		ImGui::EndMenu();
	}
	ImGui::EndMenu();
}

void HostMenuBar::renderEditMenu() {
	if (!ImGui::BeginMenu("Edit")) {
		return;
	}

	UndoStack* stack = m_ui ? m_ui->undoStack() : nullptr;
	std::string undoLabel = "Undo";
	std::string redoLabel = "Redo";
	if (stack && stack->canUndo() && !stack->undoLabel().empty()) {
		undoLabel = "Undo " + stack->undoLabel();
	}
	if (stack && stack->canRedo() && !stack->redoLabel().empty()) {
		redoLabel = "Redo " + stack->redoLabel();
	}

	const char* undoChord = "Ctrl+Z";
	const char* redoChord = "Ctrl+Y";
	const char* editModeChord = "Ctrl+E";
	std::string undoChordOwned;
	std::string redoChordOwned;
	std::string editModeChordOwned;
	if (m_ui) {
		undoChordOwned = m_ui->shortcuts().chordLabelFor("edit.undo");
		redoChordOwned = m_ui->shortcuts().chordLabelFor("edit.redo");
		editModeChordOwned = m_ui->shortcuts().chordLabelFor("view.edit_mode");
		if (!undoChordOwned.empty()) {
			undoChord = undoChordOwned.c_str();
		}
		if (!redoChordOwned.empty()) {
			redoChord = redoChordOwned.c_str();
		}
		if (!editModeChordOwned.empty()) {
			editModeChord = editModeChordOwned.c_str();
		}
	}

	if (ImGui::MenuItem(undoLabel.c_str(), undoChord, false, stack && stack->canUndo())) {
		stack->undo();
	}
	if (ImGui::MenuItem(redoLabel.c_str(), redoChord, false, stack && stack->canRedo())) {
		stack->redo();
	}

	if (m_ui && hasMatchingRow(m_ui->editActions(), m_ui->shell().activeContext())) {
		ImGui::Separator();
		emitMenuRows(m_ui->editActions(), m_ui->shell().activeContext(), emitEditMenuItem);
	}

	if (m_ui && m_ui->editModeEnabled()) {
		ImGui::Separator();
		const bool editMode = m_ui->editMode();
		if (ImGui::MenuItem("Edit Mode", editModeChord, editMode)) {
			m_ui->setEditMode(!editMode);
		}
	}

	ImGui::EndMenu();
}

void HostMenuBar::renderItemMenu() {
	if (!m_ui || !hasMatchingRow(m_ui->itemActions(), m_ui->shell().activeContext())) {
		return;
	}
	if (!ImGui::BeginMenu("Item")) {
		return;
	}
	emitMenuRows(m_ui->itemActions(), m_ui->shell().activeContext(), emitEditMenuItem);
	ImGui::EndMenu();
}

void HostMenuBar::renderImageMenu() {
	if (!m_ui || !hasMatchingRow(m_ui->imageActions(), m_ui->shell().activeContext())) {
		return;
	}
	if (!ImGui::BeginMenu("Image")) {
		return;
	}
	emitMenuRows(m_ui->imageActions(), m_ui->shell().activeContext(), emitEditMenuItem);
	ImGui::EndMenu();
}

void HostMenuBar::renderViewMenu() {
	if (!ImGui::BeginMenu("View")) {
		return;
	}

	if (m_ui && (!m_ui->toolActions().empty() || m_ui->gizmoChrome())) {
		bool rail = m_ui->toolRailVisible();
		if (ImGui::MenuItem("Toolbar", nullptr, rail)) {
			m_ui->setToolRailVisible(!rail);
		}
	}

	if (m_ui && m_ui->view2DChrome()) {
		bool rulers = m_ui->rulersVisible();
		if (ImGui::MenuItem("Rulers", "F2", rulers)) {
			m_ui->setRulersVisible(!rulers);
		}
		bool handles = m_ui->handles2DVisible();
		if (ImGui::MenuItem("2D Handles", nullptr, handles)) {
			m_ui->setHandles2DVisible(!handles);
		}
		ImGui::Separator();
	}

	if (m_engine) {
		if (ImGui::MenuItem("Full Screen", "F11", m_engine->isFullscreen())) {
			m_engine->toggleFullscreen();
		}
		ImGui::Separator();
	}

	if (m_engine && m_engine->getECSManager()) {
		auto* ecs = m_engine->getECSManager();
		ecs::CCamera* cam = nullptr;
		auto cameras = ecs->view<ecs::CCamera>();
		for (auto entity : cameras) {
			auto& c = cameras.get<ecs::CCamera>(entity);
			if (c.active) {
				cam = &c;
				break;
			}
		}
		if (cam && ImGui::BeginMenu("Shade")) {
			using Shade = ecs::CCamera::Shade;
			if (ImGui::MenuItem("Solid", nullptr, cam->shade == Shade::Solid)) {
				cam->shade = Shade::Solid;
			}
			if (ImGui::MenuItem("Wireframe", nullptr, cam->shade == Shade::Wireframe)) {
				cam->shade = Shade::Wireframe;
			}
			if (ImGui::MenuItem("Sketch", nullptr, cam->shade == Shade::Sketch)) {
				cam->shade = Shade::Sketch;
			}
			ImGui::EndMenu();
		}
	}

	if (m_ui && hasMatchingRow(m_ui->viewActions(), m_ui->shell().activeContext())) {
		ImGui::Separator();
		emitMenuRows(m_ui->viewActions(), m_ui->shell().activeContext(), emitFileMenuItem);
	}

	if (m_ui && m_ui->viewMenuExtra()) {
		ImGui::Separator();
		m_ui->viewMenuExtra()();
	}

	if (ImGui::BeginMenu("Windows")) {
		if (m_ui && m_ui->getWindowManager()) {
			auto* wm = m_ui->getWindowManager();
			auto names = wm->getAllWindowNames();
			std::vector<std::string> docs;
			std::vector<std::string> other;
			docs.reserve(names.size());
			other.reserve(names.size());
			for (const auto& name : names) {
				auto panel = wm->getWindow<ImGuiPanel>(name);
				if (panel && !panel->isListedInWindowMenu()) {
					continue;
				}
				// Document surfaces live under Documents so a closed/hidden
				// tab can be focused again without cluttering tool windows.
				if (MWindow::isDocumentWindow(name, panel.get())) {
					docs.push_back(name);
				} else {
					other.push_back(name);
				}
			}
			auto windowLabel = [](const std::string& name) {
				const size_t cut = name.find("###");
				return cut == std::string::npos ? name : name.substr(0, cut);
			};
			if (ImGui::BeginMenu("Documents")) {
				if (docs.empty()) {
					ImGui::TextDisabled("No documents");
				} else {
					for (const auto& name : docs) {
						const bool visible = wm->getWindowVisibility(name);
						const std::string label = windowLabel(name) + "###win_" + name;
						// Always show/focus - X closes the document; this is for
						// finding a window that is open but hard to see.
						if (ImGui::MenuItem(label.c_str(), nullptr, visible)) {
							wm->setWindowVisible(name, true);
						}
					}
				}
				ImGui::EndMenu();
			}
			if (!other.empty()) {
				ImGui::Separator();
			}
			for (const auto& name : other) {
				bool visible = wm->getWindowVisibility(name);
				const std::string label = windowLabel(name);
				if (ImGui::MenuItem(label.c_str(), nullptr, visible)) {
					wm->setWindowVisible(name, !visible);
				}
			}
			if (names.empty()) {
				ImGui::TextDisabled("No windows");
			}
		} else {
			ImGui::TextDisabled("Window manager unavailable");
		}
		ImGui::EndMenu();
	}

	if (ImGui::BeginMenu("Theme")) {
		if (m_ui) {
			const int current = static_cast<int>(m_ui->getImGuiTheme());
			if (ImGui::MenuItem("Dark", nullptr, current == 0)) {
				m_ui->setImGuiTheme(ImGuiTheme::Dark);
			}
			if (ImGui::MenuItem("Light", nullptr, current == 1)) {
				m_ui->setImGuiTheme(ImGuiTheme::Light);
			}
			ImGui::Separator();
			const std::string& scheme = m_ui->uiPrefs().themeFile;
			if (ImGui::MenuItem("None", nullptr, scheme.empty())) {
				m_ui->uiPrefs().themeFile.clear();
				m_ui->setImGuiTheme(m_ui->getImGuiTheme());
			}
			for (const auto& f : ImGuiStyleKit::listThemeFiles()) {
				const bool sel = scheme == f.fileName || scheme == f.path;
				if (ImGui::MenuItem(f.name.c_str(), nullptr, sel)) {
					m_ui->uiPrefs().themeFile = f.fileName;
					m_ui->setImGuiTheme(m_ui->getImGuiTheme());
				}
			}
		}
		ImGui::EndMenu();
	}

	if (m_engine && m_engine->uiChromes().size() > 1) {
		if (ImGui::BeginMenu("Chrome")) {
			const auto chromes = m_engine->uiChromes();
			for (const auto& id : chromes) {
				const bool sel =
					m_engine->uiChrome() == id || (id == "imgui" && m_engine->uiChrome().empty());
				if (ImGui::MenuItem(id.c_str(), nullptr, sel)) {
					m_engine->requestUiChrome(id);
				}
			}
			ImGui::EndMenu();
		}
	}

	ImGui::EndMenu();
}

void HostMenuBar::renderHelpMenu() {
	if (!ImGui::BeginMenu("Help")) {
		return;
	}
	if (ImGui::MenuItem("About...")) {
		if (m_ui) {
			m_ui->showAbout();
		}
	}
	ImGui::EndMenu();
}

} // namespace rigkit
