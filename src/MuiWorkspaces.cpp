#include "Mui.h"

#include "core/RigKitEngine.h"
#include "core/util/AppPaths.h"
#include "core/util/MSettings.h"
#include "ImGuiPanel.h"
#include "MWindow.h"

#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <imgui_internal.h>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

namespace rigkit {
namespace {

// Workspace names become filenames; keep them portable. "imgui" is the
// session autosave; "Standard" is the seeded default (deletable only by
// wiping the file on disk - deleteWorkspace refuses it).
bool workspaceNameValid(const std::string& name) {
	if (name.empty() || name == "imgui") {
		return false;
	}
	for (char c : name) {
		if (c == '/' || c == '\\' || c == ':' || c == '.') {
			return false;
		}
	}
	return true;
}

std::filesystem::path workspaceIniPath(const std::string& name) {
	return AppPaths::toPath(AppPaths::getWorkspacesDir()) / AppPaths::toPath(name + ".ini");
}

// Windows filesystems match "bruno" to "Bruno.ini", case-sensitive hosts (Pi)
// do not. Resolve to the on-disk casing so both agree on one workspace and
// the menu checkmark matches workspaceNames().
std::string resolveWorkspaceCase(const std::string& name) {
	if (name.empty()) {
		return name;
	}
	std::error_code ec;
	std::filesystem::directory_iterator it(AppPaths::toPath(AppPaths::getWorkspacesDir()), ec);
	if (ec) {
		return name;
	}
	for (const auto& entry : it) {
		if (!entry.is_regular_file(ec) || entry.path().extension() != ".ini") {
			continue;
		}
		const std::string stem = AppPaths::fromPath(entry.path().stem());
		if (stem.size() == name.size() && std::equal(stem.begin(), stem.end(), name.begin(),
													 [](unsigned char a, unsigned char b) {
														 return std::tolower(a) == std::tolower(b);
													 })) {
			return stem;
		}
	}
	return name;
}

// True when an ini file holds real state (any `[Section]` header). A missing
// or comment-only file (the old shipped default) counts as no session.
bool iniFileHasSections(const std::string& path) {
	std::ifstream in(AppPaths::toPath(path));
	std::string line;
	while (std::getline(in, line)) {
		if (!line.empty() && line[0] == '[') {
			return true;
		}
	}
	return false;
}

bool iniFileHasDocking(const std::string& path) {
	std::ifstream in(AppPaths::toPath(path));
	std::string line;
	while (std::getline(in, line)) {
		if (line.rfind("[Docking]", 0) == 0) {
			return true;
		}
	}
	return false;
}

/// Map retired per-pack Layers/Properties/Colour window IDs onto their
/// canonical SlotPanel IDs so saved user workspaces and imgui.ini migrate
/// seamlessly across upgrades.
std::string canonicalizeLegacyWindowId(const std::string& id) {
	if (id == "Layers###vector.layers" || id == "Layers###pixelplotter.layers" ||
		id == "Layers###plotter_kit.layers") {
		return panel::kLayers;
	}
	if (id == "Properties###vector.properties") {
		return panel::kProperties;
	}
	if (id == "Colour###pixelplotter.colour") {
		return panel::kColor;
	}
	return id;
}

/// Rewrite legacy `[Window][<legacy>]` headers in INI text to their canonical
/// SlotPanel IDs without duplicating a canonical section that already exists.
std::string rewriteLegacyIniText(const std::string& raw) {
	// First pass: check which canonical [Window][...] headers already exist.
	std::unordered_set<std::string> existingWindows;
	{
		std::istringstream scan(raw);
		std::string line;
		while (std::getline(scan, line)) {
			if (!line.empty() && line.back() == '\r') {
				line.pop_back();
			}
			if (line.rfind("[Window][", 0) == 0 && line.back() == ']') {
				existingWindows.insert(line.substr(9, line.size() - 10));
			}
		}
	}

	std::istringstream in(raw);
	std::ostringstream out;
	std::string line;
	bool skipBlock = false;
	while (std::getline(in, line)) {
		const bool hadCr = !line.empty() && line.back() == '\r';
		if (hadCr) {
			line.pop_back();
		}
		if (!line.empty() && line[0] == '[') {
			skipBlock = false;
			if (line.rfind("[Window][", 0) == 0 && line.back() == ']') {
				const std::string winId = line.substr(9, line.size() - 10);
				const std::string canon = canonicalizeLegacyWindowId(winId);
				if (canon != winId) {
					if (existingWindows.count(canon) != 0) {
						// Canonical block already present; drop the legacy duplicate.
						skipBlock = true;
						continue;
					}
					existingWindows.insert(canon);
					out << "[Window][" << canon << "]\n";
					continue;
				}
			}
		}
		if (!skipBlock) {
			out << line << '\n';
		}
	}
	return out.str();
}

} // namespace

bool Mui::loadWorkspaceIniWithAliases(const std::string& path) {
	std::ifstream in(AppPaths::toPath(path), std::ios::binary);
	if (!in) {
		return false;
	}
	std::ostringstream ss;
	ss << in.rdbuf();
	const std::string rewritten = rewriteLegacyIniText(ss.str());
	ImGui::LoadIniSettingsFromMemory(rewritten.data(), rewritten.size());
	return iniFileHasDocking(path);
}

void Mui::installWorkspaceDockSeed() {
	const auto it = m_workspaceDockBuilders.find(m_currentWorkspace);
	if (it == m_workspaceDockBuilders.end() || !it->second) {
		setDockLayoutBuilder(nullptr);
		return;
	}
	const auto seed = it->second;
	setDockLayoutBuilder([this, seed](ImGuiID id) {
		if (id == 0) {
			return;
		}
		seed(id);
		setDockLayoutBuilder(nullptr);
	});
}

void Mui::RigVisibility_ClearAll(ImGuiContext*, ImGuiSettingsHandler* handler) {
	auto* ui = static_cast<Mui*>(handler->UserData);
	if (!ui) {
		return;
	}
	ui->m_pendingVisibility.clear();
	ui->m_rigVisibilitySectionSeen = false;
	ui->m_applyPendingVisibility = false;
}

void Mui::RigVisibility_ReadInit(ImGuiContext*, ImGuiSettingsHandler* handler) {
	auto* ui = static_cast<Mui*>(handler->UserData);
	if (!ui) {
		return;
	}
	ui->m_pendingVisibility.clear();
	ui->m_rigVisibilitySectionSeen = false;
}

void* Mui::RigVisibility_ReadOpen(ImGuiContext*, ImGuiSettingsHandler* handler, const char* name) {
	auto* ui = static_cast<Mui*>(handler->UserData);
	if (!ui || !name || strcmp(name, "Windows") != 0) {
		return nullptr;
	}
	ui->m_rigVisibilitySectionSeen = true;
	ui->m_pendingVisibility.clear();
	return ui;
}

void Mui::RigVisibility_ReadLine(ImGuiContext*, ImGuiSettingsHandler*, void* entry,
								 const char* line) {
	auto* ui = static_cast<Mui*>(entry);
	if (!ui || !line || !line[0]) {
		return;
	}
	const char* eq = strrchr(line, '=');
	if (!eq || eq == line) {
		return;
	}
	std::string title(line, static_cast<size_t>(eq - line));
	while (!title.empty() && (title.back() == ' ' || title.back() == '\t')) {
		title.pop_back();
	}
	int visible = 0;
	if (sscanf(eq + 1, "%d", &visible) == 1) {
		const std::string canon = canonicalizeLegacyWindowId(title);
		// OR-merge legacy aliases so an old file with `Layers=0` + `Layers###pixelplotter.layers=1`
		// resolves to `Layers=1`.
		const auto it = ui->m_pendingVisibility.find(canon);
		const bool prev = (it != ui->m_pendingVisibility.end()) ? it->second : false;
		ui->m_pendingVisibility[canon] = prev || (visible != 0);
	}
}

void Mui::RigVisibility_ApplyAll(ImGuiContext*, ImGuiSettingsHandler* handler) {
	auto* ui = static_cast<Mui*>(handler->UserData);
	if (!ui || !ui->m_rigVisibilitySectionSeen) {
		return;
	}
	ui->m_applyPendingVisibility = true;
}

void Mui::RigVisibility_WriteAll(ImGuiContext*, ImGuiSettingsHandler* handler,
								 ImGuiTextBuffer* out_buf) {
	auto* ui = static_cast<Mui*>(handler->UserData);
	if (!ui || !ui->getWindowManager() || !out_buf) {
		return;
	}
	out_buf->appendf("[%s][Windows]\n", handler->TypeName);
	auto* wm = ui->getWindowManager();
	for (const auto& name : wm->getAllWindowNames()) {
		auto panel = wm->getWindow<ImGuiPanel>(name);
		// Workspaces persist tool chrome, never transient per-document tabs or unlisted panels.
		if ((panel && !panel->isListedInWindowMenu()) ||
			MWindow::isDocumentWindow(name, panel.get())) {
			continue;
		}
		const bool visible = wm->getWindowVisibility(name);
		out_buf->appendf("%s=%d\n", name.c_str(), visible ? 1 : 0);
	}
	out_buf->append("\n");
}

void Mui::registerVisibilitySettingsHandler() {
	ImGuiSettingsHandler handler;
	handler.TypeName = "RigVisibility";
	handler.TypeHash = ImHashStr("RigVisibility");
	handler.ClearAllFn = RigVisibility_ClearAll;
	handler.ReadInitFn = RigVisibility_ReadInit;
	handler.ReadOpenFn = RigVisibility_ReadOpen;
	handler.ReadLineFn = RigVisibility_ReadLine;
	handler.ApplyAllFn = RigVisibility_ApplyAll;
	handler.WriteAllFn = RigVisibility_WriteAll;
	handler.UserData = this;
	ImGui::AddSettingsHandler(&handler);
}

bool Mui::workspaceFileExists(const std::string& name) {
	std::error_code ec;
	return std::filesystem::exists(workspaceIniPath(name), ec);
}

void Mui::queueStartupWorkspace() {
	// The session autosave (imgui.ini) is the source of truth across
	// restarts - when it holds real state, NewFrame loads it natively and no
	// snapshot is queued. Named workspaces are explicit presets applied via
	// loadWorkspace; they only seed the first session.
	if (!m_iniPath.empty() && iniFileHasSections(m_iniPath)) {
		return;
	}
	m_currentWorkspace = resolveWorkspaceCase(m_currentWorkspace);
	if (!m_currentWorkspace.empty() && workspaceNameValid(m_currentWorkspace) &&
		workspaceFileExists(m_currentWorkspace)) {
		m_pendingWorkspaceLoad = AppPaths::fromPath(workspaceIniPath(m_currentWorkspace));
		return;
	}
	if (workspaceFileExists(kStandardWorkspace)) {
		m_pendingWorkspaceLoad = AppPaths::fromPath(workspaceIniPath(kStandardWorkspace));
		m_currentWorkspace = kStandardWorkspace;
		persistCurrentWorkspace();
		return;
	}
	// No session and no named snapshot - leave dock builders to seed
	// Standard.ini.
}

void Mui::applyPendingWindowVisibility() {
	if (!m_applyPendingVisibility || !m_windowManager) {
		return;
	}
	m_applyPendingVisibility = false;
	// Presets list the chrome panels they want. Hide unlisted chrome, then show
	// only names marked visible. Document windows stay managed by their session
	// owner so loading a workspace never hides an open document tab.
	auto skipPanel = [&](const std::string& name) {
		auto panel = m_windowManager->getWindow<ImGuiPanel>(name);
		return (panel && !panel->isListedInWindowMenu()) ||
			   MWindow::isDocumentWindow(name, panel.get());
	};
	if (m_rigVisibilitySectionSeen) {
		for (const auto& name : m_windowManager->getAllWindowNames()) {
			if (skipPanel(name)) {
				continue;
			}
			const auto it = m_pendingVisibility.find(name);
			const bool visible = it != m_pendingVisibility.end() && it->second;
			m_windowManager->setWindowVisible(name, visible);
		}
	} else {
		for (const auto& name : m_windowManager->getAllWindowNames()) {
			if (skipPanel(name)) {
				continue;
			}
			const auto it = m_pendingVisibility.find(name);
			if (it != m_pendingVisibility.end()) {
				m_windowManager->setWindowVisible(name, it->second);
			}
		}
	}
	m_pendingVisibility.clear();
	m_rigVisibilitySectionSeen = false;
}

void Mui::maybeSeedStandardWorkspace() {
	if (m_standardSeedAttempted || !m_imguiReady) {
		return;
	}
	if (workspaceFileExists(kStandardWorkspace)) {
		m_standardSeedAttempted = true;
		return;
	}
	ImGuiDockNode* node = m_dockspaceId ? ImGui::DockBuilderGetNode(m_dockspaceId) : nullptr;
	if (!node || !node->IsSplitNode()) {
		return; // Wait until a builder (or restored ini) settles a split.
	}
	m_standardSeedAttempted = true;
	saveWorkspace(kStandardWorkspace, false);
}

bool Mui::saveWorkspace(const std::string& name, bool notify) {
	if (!m_imguiReady || !workspaceNameValid(name)) {
		return false;
	}
	// Re-saving under different casing must overwrite the existing file, not
	// fork a second one on case-sensitive hosts.
	const std::string resolved = resolveWorkspaceCase(name);
	const std::filesystem::path path = workspaceIniPath(resolved);
	std::error_code ec;
	std::filesystem::create_directories(path.parent_path(), ec);
	const std::string pathUtf8 = AppPaths::fromPath(path);
	ImGui::SaveIniSettingsToDisk(pathUtf8.c_str());
	if (!std::filesystem::exists(path, ec)) {
		if (notify) {
			showNotification("Could not save workspace: " + resolved, NotificationType::Error);
		}
		return false;
	}
	m_currentWorkspace = resolved;
	persistCurrentWorkspace();
	if (notify) {
		showNotification("Workspace saved: " + resolved, NotificationType::Success);
	}
	return true;
}

bool Mui::loadWorkspace(const std::string& name, bool notify) {
	if (!workspaceNameValid(name)) {
		return false;
	}
	const std::string resolved = resolveWorkspaceCase(name);
	const std::filesystem::path path = workspaceIniPath(resolved);
	std::error_code ec;
	if (!std::filesystem::exists(path, ec)) {
		if (notify) {
			showNotification("Workspace not found: " + resolved, NotificationType::Warning);
		}
		return false;
	}
	// Swapping dock state mid-frame corrupts the open draw pass - defer to
	// the frame boundary in render(), same as font reloads.
	m_pendingWorkspaceLoad = AppPaths::fromPath(path);
	m_currentWorkspace = resolved;
	persistCurrentWorkspace();
	return true;
}

bool Mui::deleteWorkspace(const std::string& name) {
	const std::string resolved = resolveWorkspaceCase(name);
	if (!workspaceNameValid(resolved) || resolved == kStandardWorkspace) {
		return false;
	}
	std::error_code ec;
	const bool removed = std::filesystem::remove(workspaceIniPath(resolved), ec);
	if (m_currentWorkspace == resolved) {
		m_currentWorkspace.clear();
		persistCurrentWorkspace();
	}
	return removed && !ec;
}

std::vector<std::string> Mui::workspaceNames() const {
	std::vector<std::string> names;
	std::error_code ec;
	std::filesystem::directory_iterator it(AppPaths::toPath(AppPaths::getWorkspacesDir()), ec);
	if (ec) {
		return names;
	}
	for (const auto& entry : it) {
		if (!entry.is_regular_file(ec) || entry.path().extension() != ".ini") {
			continue;
		}
		const std::string stem = AppPaths::fromPath(entry.path().stem());
		if (stem != "imgui") {
			names.push_back(stem);
		}
	}
	std::sort(names.begin(), names.end());
	return names;
}

void Mui::persistCurrentWorkspace() {
	if (!m_engine) {
		return;
	}
	auto* settings = m_engine->getSettingsManager();
	if (!settings) {
		return;
	}
	settings->setValue("workspace", m_currentWorkspace);
	settings->saveToDisk();
}

} // namespace rigkit
