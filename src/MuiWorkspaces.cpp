#include "Mui.h"

#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <imgui_internal.h>
#include <spdlog/spdlog.h>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/RigKitEngine.h"
#include "core/util/AppPaths.h"
#include "core/util/MSettings.h"
#include "ImGuiPanel.h"
#include "MWindow.h"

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

bool loadWorkspaceIniWithAliases(const std::string& path) {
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

} // namespace

struct Mui::WorkspaceState {
	std::string currentWorkspace;	  ///< Active workspace name; empty = unnamed
	std::string pendingWorkspaceLoad; ///< Ini path applied before next NewFrame
	std::string iniPath;			  ///< Stable storage for io.IniFilename pointer
	std::unordered_map<std::string, bool> pendingVisibility; ///< From [RigVisibility]
	bool rigVisibilitySectionSeen = false; ///< Set while parsing a RigVisibility block
	bool applyPendingVisibility = false;   ///< Apply hide-all / show-listed after LoadIni
	bool startupWorkspaceQueued = false;   ///< First-frame session/preset restore ran
	bool standardSeedAttempted = false;	   ///< One-shot Standard.ini creation
	std::unordered_map<std::string, std::function<void(ImGuiID)>> dockBuilders;

	static void persistCurrent(Mui& ui) {
		if (!ui.m_engine) {
			return;
		}
		auto* settings = ui.m_engine->getSettingsManager();
		if (!settings) {
			return;
		}
		settings->setValue("workspace", ui.workspaceState().currentWorkspace);
		settings->saveToDisk();
	}

	static void installDockSeed(Mui& ui) {
		auto& ws = ui.workspaceState();
		const auto it = ws.dockBuilders.find(ws.currentWorkspace);
		if (it == ws.dockBuilders.end() || !it->second) {
			ui.setDockLayoutBuilder(nullptr);
			return;
		}
		const auto seed = it->second;
		ui.setDockLayoutBuilder([&ui, seed](ImGuiID id) {
			if (id == 0) {
				return;
			}
			seed(id);
			ui.setDockLayoutBuilder(nullptr);
		});
	}

	static void queueStartup(Mui& ui) {
		auto& ws = ui.workspaceState();
		// The session autosave (imgui.ini) is the source of truth across
		// restarts - when it holds real state, NewFrame loads it natively and no
		// snapshot is queued. Named workspaces are explicit presets applied via
		// loadWorkspace; they only seed the first session.
		if (!ws.iniPath.empty() && iniFileHasSections(ws.iniPath)) {
			return;
		}
		ws.currentWorkspace = resolveWorkspaceCase(ws.currentWorkspace);
		if (!ws.currentWorkspace.empty() && workspaceNameValid(ws.currentWorkspace) &&
			Mui::workspaceFileExists(ws.currentWorkspace)) {
			ws.pendingWorkspaceLoad = AppPaths::fromPath(workspaceIniPath(ws.currentWorkspace));
			return;
		}
		if (Mui::workspaceFileExists(Mui::kStandardWorkspace)) {
			ws.pendingWorkspaceLoad = AppPaths::fromPath(workspaceIniPath(Mui::kStandardWorkspace));
			ws.currentWorkspace = Mui::kStandardWorkspace;
			persistCurrent(ui);
			return;
		}
		// No session and no named snapshot - leave dock builders to seed
		// Standard.ini.
	}

	static void clearAll(ImGuiContext*, ImGuiSettingsHandler* handler) {
		auto* ui = static_cast<Mui*>(handler->UserData);
		if (!ui) {
			return;
		}
		auto& ws = ui->workspaceState();
		ws.pendingVisibility.clear();
		ws.rigVisibilitySectionSeen = false;
		ws.applyPendingVisibility = false;
	}

	static void readInit(ImGuiContext*, ImGuiSettingsHandler* handler) {
		auto* ui = static_cast<Mui*>(handler->UserData);
		if (!ui) {
			return;
		}
		auto& ws = ui->workspaceState();
		ws.pendingVisibility.clear();
		ws.rigVisibilitySectionSeen = false;
	}

	static void* readOpen(ImGuiContext*, ImGuiSettingsHandler* handler, const char* name) {
		auto* ui = static_cast<Mui*>(handler->UserData);
		if (!ui || !name || strcmp(name, "Windows") != 0) {
			return nullptr;
		}
		auto& ws = ui->workspaceState();
		ws.rigVisibilitySectionSeen = true;
		ws.pendingVisibility.clear();
		return ui;
	}

	static void readLine(ImGuiContext*, ImGuiSettingsHandler*, void* entry, const char* line) {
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
			// OR-merge legacy aliases so an old file with `Layers=0` +
			// `Layers###pixelplotter.layers=1` resolves to `Layers=1`.
			auto& ws = ui->workspaceState();
			const auto it = ws.pendingVisibility.find(canon);
			const bool prev = (it != ws.pendingVisibility.end()) ? it->second : false;
			ws.pendingVisibility[canon] = prev || (visible != 0);
		}
	}

	static void applyAll(ImGuiContext*, ImGuiSettingsHandler* handler) {
		auto* ui = static_cast<Mui*>(handler->UserData);
		if (!ui || !ui->workspaceState().rigVisibilitySectionSeen) {
			return;
		}
		ui->workspaceState().applyPendingVisibility = true;
	}

	static void writeAll(ImGuiContext*, ImGuiSettingsHandler* handler, ImGuiTextBuffer* out_buf) {
		auto* ui = static_cast<Mui*>(handler->UserData);
		if (!ui || !ui->getWindowManager() || !out_buf) {
			return;
		}
		out_buf->appendf("[%s][Windows]\n", handler->TypeName);
		auto* wm = ui->getWindowManager();
		for (const auto& name : wm->getAllWindowNames()) {
			auto panel = wm->getWindow<ImGuiPanel>(name);
			// Workspaces persist tool chrome, never transient per-document tabs or unlisted
			// panels.
			if ((panel && !panel->isListedInWindowMenu()) ||
				MWindow::isDocumentWindow(name, panel.get())) {
				continue;
			}
			const bool visible = wm->getWindowVisibility(name);
			out_buf->appendf("%s=%d\n", name.c_str(), visible ? 1 : 0);
		}
		out_buf->append("\n");
	}
};

void Mui::WorkspaceStateDeleter::operator()(WorkspaceState* p) const { delete p; }

Mui::WorkspaceState& Mui::workspaceState() {
	if (!m_workspace) {
		m_workspace.reset(new WorkspaceState());
	}
	return *m_workspace;
}

std::string Mui::currentWorkspace() const {
	return m_workspace ? m_workspace->currentWorkspace : std::string{};
}

void Mui::setWorkspaceDockBuilder(std::string name, std::function<void(ImGuiID dockspaceId)> fn) {
	if (name.empty()) {
		return;
	}
	auto& builders = workspaceState().dockBuilders;
	if (!fn) {
		builders.erase(name);
		return;
	}
	builders[std::move(name)] = std::move(fn);
}

void Mui::loadWorkspaceFromSettings() {
	if (!m_engine) {
		return;
	}
	// Remember the last used workspace name; the first render restores
	// the session autosave, or falls back to this snapshot when no
	// session exists yet (queueStartup).
	if (auto* settings = m_engine->getSettingsManager()) {
		const json ws = settings->getValue("workspace");
		if (ws.is_string()) {
			workspaceState().currentWorkspace = ws.get<std::string>();
		}
	}
}

void Mui::configureWorkspaceIniPath() {
	namespace fs = std::filesystem;
	const fs::path iniPath = AppPaths::toPath(AppPaths::getUiIniPath());
	std::error_code ec;
	fs::create_directories(iniPath.parent_path(), ec);
	auto& ws = workspaceState();
	ws.iniPath = AppPaths::fromPath(iniPath);
	ImGui::GetIO().IniFilename = ws.iniPath.c_str();
}

void Mui::registerVisibilitySettingsHandler() {
	ImGuiSettingsHandler handler;
	handler.TypeName = "RigVisibility";
	handler.TypeHash = ImHashStr("RigVisibility");
	handler.ClearAllFn = WorkspaceState::clearAll;
	handler.ReadInitFn = WorkspaceState::readInit;
	handler.ReadOpenFn = WorkspaceState::readOpen;
	handler.ReadLineFn = WorkspaceState::readLine;
	handler.ApplyAllFn = WorkspaceState::applyAll;
	handler.WriteAllFn = WorkspaceState::writeAll;
	handler.UserData = this;
	ImGui::AddSettingsHandler(&handler);
}

void Mui::flushPendingWorkspaceLoad() {
	auto& ws = workspaceState();
	if (!ws.startupWorkspaceQueued) {
		ws.startupWorkspaceQueued = true;
		WorkspaceState::queueStartup(*this);
	}

	// Workspace ini swap must also stay outside the frame. A file with
	// [Docking] is a full snapshot - drop one-shot builders so they do not
	// rebuild over it. Visibility-only presets re-seed via the named builder (Vector / Pixel /
	// ...).
	if (!ws.pendingWorkspaceLoad.empty()) {
		const std::string path = ws.pendingWorkspaceLoad;
		ws.pendingWorkspaceLoad.clear();
		const bool hasDocking = loadWorkspaceIniWithAliases(path);
		if (hasDocking) {
			setDockLayoutBuilder(nullptr);
		} else {
			WorkspaceState::installDockSeed(*this);
		}
		// Keep the live session file aligned with the loaded snapshot.
		if (!ws.iniPath.empty()) {
			ImGui::SaveIniSettingsToDisk(ws.iniPath.c_str());
		}
		spdlog::info("[rigImGui] loaded workspace ini '{}'", path);
	}
}

bool Mui::workspaceFileExists(const std::string& name) {
	std::error_code ec;
	return std::filesystem::exists(workspaceIniPath(name), ec);
}

void Mui::applyPendingWindowVisibility() {
	auto& ws = workspaceState();
	if (!ws.applyPendingVisibility || !m_windowManager) {
		return;
	}
	ws.applyPendingVisibility = false;
	// Presets list the chrome panels they want. Hide unlisted chrome, then show
	// only names marked visible. Document windows stay managed by their session
	// owner so loading a workspace never hides an open document tab.
	auto skipPanel = [&](const std::string& name) {
		auto panel = m_windowManager->getWindow<ImGuiPanel>(name);
		return (panel && !panel->isListedInWindowMenu()) ||
			   MWindow::isDocumentWindow(name, panel.get());
	};
	if (ws.rigVisibilitySectionSeen) {
		for (const auto& name : m_windowManager->getAllWindowNames()) {
			if (skipPanel(name)) {
				continue;
			}
			const auto it = ws.pendingVisibility.find(name);
			const bool visible = it != ws.pendingVisibility.end() && it->second;
			m_windowManager->setWindowVisible(name, visible);
		}
	} else {
		for (const auto& name : m_windowManager->getAllWindowNames()) {
			if (skipPanel(name)) {
				continue;
			}
			const auto it = ws.pendingVisibility.find(name);
			if (it != ws.pendingVisibility.end()) {
				m_windowManager->setWindowVisible(name, it->second);
			}
		}
	}
	ws.pendingVisibility.clear();
	ws.rigVisibilitySectionSeen = false;
}

void Mui::maybeSeedStandardWorkspace() {
	auto& ws = workspaceState();
	if (ws.standardSeedAttempted || !m_imguiReady) {
		return;
	}
	if (workspaceFileExists(kStandardWorkspace)) {
		ws.standardSeedAttempted = true;
		return;
	}
	ImGuiDockNode* node = m_dockspaceId ? ImGui::DockBuilderGetNode(m_dockspaceId) : nullptr;
	if (!node || !node->IsSplitNode()) {
		return; // Wait until a builder (or restored ini) settles a split.
	}
	ws.standardSeedAttempted = true;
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
	workspaceState().currentWorkspace = resolved;
	WorkspaceState::persistCurrent(*this);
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
	auto& ws = workspaceState();
	ws.pendingWorkspaceLoad = AppPaths::fromPath(path);
	ws.currentWorkspace = resolved;
	WorkspaceState::persistCurrent(*this);
	return true;
}

bool Mui::deleteWorkspace(const std::string& name) {
	const std::string resolved = resolveWorkspaceCase(name);
	if (!workspaceNameValid(resolved) || resolved == kStandardWorkspace) {
		return false;
	}
	std::error_code ec;
	const bool removed = std::filesystem::remove(workspaceIniPath(resolved), ec);
	auto& ws = workspaceState();
	if (ws.currentWorkspace == resolved) {
		ws.currentWorkspace.clear();
		WorkspaceState::persistCurrent(*this);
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

} // namespace rigkit
