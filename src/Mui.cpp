#include "Mui.h"

#include "rendering/U_gladGlfw.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <spdlog/spdlog.h>

#include "core/RigKitEngine.h"
#include "core/RigKitVersion.h"
#include "core/pack/IPack.h"
#include "core/pack/MPack.h"
#include "core/util/AppPaths.h"
#include "core/util/MSettings.h"
#include "core/util/UndoStack.h"
#include "core/util/View2D.h"
#include "ecs/MEcs.h"
#include "CCamera.h"
#include "COrbitDrive.h"
#include "CSpatialFrame.h"
#include "CTransform.h"
#include "ExportPng.h"
#include "FileDialogs.h"
#include "Handle2D.h"
#include "HostMenuBar.h"
#include "ImGuiStyleKit.h"
#include "ImMidiMapper.h"
#include "PresentUiPanels.h"
#include "Rulers.h"
#include "TtfKern.h"
#include "UiDpi.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "imgui_internal.h"
#include "implot.h"

namespace {

std::string themeNameForPrefs(const std::string& resolved) {
	namespace fs = std::filesystem;
	const std::string dirs[] = {
		AppPaths::getThemesDir(),
		AppPaths::joinPath(AppPaths::getDataDir(), "themes"),
	};
	for (const auto& dir : dirs) {
		std::error_code ec;
		const fs::path rel = fs::relative(AppPaths::toPath(resolved), AppPaths::toPath(dir), ec);
		const std::string relStr = AppPaths::fromPathGeneric(rel);
		if (!ec && !relStr.empty() && relStr.find("..") == std::string::npos) {
			return relStr;
		}
	}
	return resolved;
}

} // namespace

namespace rigkit {

Mui::Mui() {
	m_shell = std::make_shared<gui::GuiShell>();
	m_windowManager = std::make_unique<MWindow>();
	m_menuBar = std::make_unique<HostMenuBar>(this);
	m_fileDialogs = std::make_unique<FileDialogs>();
	m_ttfKern = std::make_unique<TtfKern>();
}

Mui::~Mui() { shutdown(); }

void Mui::setActiveContext(const std::string& domain, uint64_t docId) {
	m_shell->setActiveContext(domain, docId);
}

void Mui::bindShellSurfaceBackend() {
	gui::SurfaceRegistry::Backend b;
	b.saveWorkspace = [this](const std::string& name, bool notify) {
		return saveWorkspace(name, notify);
	};
	b.loadWorkspace = [this](const std::string& name, bool notify) {
		return loadWorkspace(name, notify);
	};
	b.currentWorkspace = [this]() { return currentWorkspace(); };
	b.openFileDialog = [this](const std::string& title, std::vector<std::string> filters,
							  FileDialogCallback cb) {
		openFileDialog(title, std::move(filters), std::move(cb));
	};
	b.openFilesDialog = [this](const std::string& title, std::vector<std::string> filters,
							   std::function<void(const std::vector<std::string>&)> cb) {
		openFilesDialog(title, std::move(filters), std::move(cb));
	};
	b.saveFileDialog = [this](const std::string& title, std::vector<std::string> filters,
							  FileDialogCallback cb, const std::string& defaultName) {
		saveFileDialog(title, std::move(filters), std::move(cb), defaultName);
	};
	b.openFolderDialog = [this](const std::string& title, FileDialogCallback cb,
								const std::string& startDir) {
		openFolderDialog(title, std::move(cb), startDir);
	};
	b.pinnedFolders = [this]() { return fileDialogPinnedFolders(); };
	b.setPinnedFolders = [this](const std::vector<std::string>& paths) {
		setFileDialogPinnedFolders(paths);
	};
	b.fileDialogView = [this]() { return fileDialogView(); };
	b.setFileDialogView = [this](const std::string& mode) { setFileDialogView(mode); };
	b.notify = [this](const std::string& message, NotificationType type, float duration) {
		showNotification(message, type, duration);
	};
	m_shell->surfaces().bindBackend(std::move(b));
}

void Mui::setRigKitEngine(RigKitEngine* engine) {
	m_engine = engine;
	if (m_windowManager) {
		m_windowManager->setEngine(engine);
	}
	if (m_menuBar) {
		m_menuBar->setEngine(engine);
	}
	if (engine) {
		m_shell = rigGui::ensureForEngine(*engine);
		m_syncedShellShortcuts = 0;
		bindShellSurfaceBackend();
		m_window = engine->getWindow();
		m_fileDialogs->bindSettings(engine->getSettingsManager());
		m_shell->commands().setRecentFiles(
			m_fileDialogs->loadRecentFilesFromSettings(kMaxRecentFiles));
		loadWorkspaceFromSettings();
	} else {
		m_fileDialogs->bindSettings(nullptr);
	}
}

void Mui::init() {
	if (!m_imguiReady) {
		initImGui();
	}
}

void Mui::shutdown() {
	if (m_shell) {
		m_shell->surfaces().unbindBackend();
	}
	if (m_imguiReady) {
		shutdownImGui();
	}
}

void Mui::initImGui() {
	if (!m_window) {
		if (m_engine) {
			m_window = m_engine->getWindow();
		}
	}
	if (!m_window) {
		spdlog::error("[rigImGui] No GLFW window for ImGui init");
		return;
	}

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImPlot::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
	io.ConfigDragClickToInputText = true;
	syncViewportsFromPrefs();

	// Persist layout next to the exe (not cwd) so docks survive relaunches.
	configureWorkspaceIniPath();

	// Backends first - newer ImGui sets RendererHasTextures before atlas work.
	ImGui_ImplGlfw_InitForOpenGL(m_window, true);
#if defined(RIGKIT_GLES)
	// Pi native GLES2 or desktop ANGLE - GLSL ES 1.00.
	const bool glBackendOk = ImGui_ImplOpenGL3_Init("#version 100");
#elif defined(__APPLE__)
	// NSGL is core profile only. GLSL 130 needs the compatibility profile.
	const bool glBackendOk = ImGui_ImplOpenGL3_Init("#version 150");
#else
	const bool glBackendOk = ImGui_ImplOpenGL3_Init("#version 130");
#endif
	if (!glBackendOk) {
		// No renderer backend: shutdown would dereference null backend data,
		// so say so here instead of crashing on exit.
		spdlog::error("[rigImGui] ImGui_ImplOpenGL3_Init failed (GL loader?)");
	}

	// The mapper installs its widget value callback on the live context, so it
	// is created here and reset in shutdownImGui() before DestroyContext().
	m_midiMap = std::make_unique<ImMidiMapper>();

	m_dpiScale = ImGui_ImplGlfw_GetContentScaleForWindow(m_window);
	if (m_dpiScale < 0.5f) {
		m_dpiScale = 1.f;
	}
#if GLFW_VERSION_MAJOR >= 3 && GLFW_VERSION_MINOR >= 3
	io.ConfigDpiScaleFonts = true;
	io.ConfigDpiScaleViewports = true;
#endif

	// Fonts then theme (prefs may re-apply in pack setup after
	// registerPreferences).
	ImGuiStyleKit::loadFonts(io, AppPaths::getFontsDir(), m_uiPrefs.fontFile, m_uiPrefs.fontSize,
							 m_uiPrefs.fontWeight);
	for (const auto& hook : m_fontAtlasHooks) {
		if (hook) {
			hook(*io.Fonts);
		}
	}
	m_appliedFontFile = m_uiPrefs.fontFile;
	m_appliedFontSize = m_uiPrefs.fontSize;
	m_appliedFontWeight = m_uiPrefs.fontWeight;
	setImGuiTheme(m_currentTheme);

	registerVisibilitySettingsHandler();

	m_imguiReady = true;
	loadChromeKernTable();
	bindChromeKerning();
	m_fileDialogs->installDropTarget(m_window);
	spdlog::info("[rigImGui] ImGui context ready (dpi scale {:.2f})", m_dpiScale);
}

void Mui::shutdownImGui() {
	if (!m_imguiReady) {
		return;
	}
	m_midiMap.reset();
	m_fileDialogs->shutdown();
	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplGlfw_Shutdown();
	ImPlot::DestroyContext();
	ImGui::DestroyContext();
	m_imguiReady = false;
}

void Mui::handleInput() {
	// Named Kit shortcuts use ImGui key state, which is only valid after
	// NewFrame - see render(). GLFW still feeds ImGui via callbacks.
}

void Mui::setupDockspace() {
	// Host menu is BeginMainMenuBar() - do not also reserve a window MenuBar
	// here (that left an empty strip under the real menu on every app).
	ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoDocking;
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	m_statusBarHeight = statusBarVisible() ? ImGui::GetFrameHeight() : 0.f;
	ImVec2 dockPos = viewport->WorkPos;
	ImVec2 dockSize = viewport->WorkSize;
	if (m_statusBarHeight > 0.f && dockSize.y > m_statusBarHeight) {
		dockSize.y -= m_statusBarHeight;
	}
	ImGui::SetNextWindowPos(dockPos);
	ImGui::SetNextWindowSize(dockSize);
	ImGui::SetNextWindowViewport(viewport->ID);
	window_flags |= ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
					ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
					ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;
	// Passthru central: DockSpace paints the hole; Begin must not fill over the
	// GL bed.
	if (m_dockPassthroughCentral) {
		window_flags |= ImGuiWindowFlags_NoBackground;
	}

	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	ImGui::Begin("DockSpace", nullptr, window_flags);
	ImGui::PopStyleVar(3);

	ImGuiID dockspace_id = ImGui::GetID("RigDockSpace");
	m_dockspaceId = dockspace_id;
	if (m_dockLayoutBuilder) {
		m_dockLayoutBuilder(dockspace_id);
	}
	ImGuiDockNodeFlags dock_flags = ImGuiDockNodeFlags_None;
	if (m_dockPassthroughCentral) {
		// Empty center shows the GL bed; block panels from docking over it.
		dock_flags |=
			ImGuiDockNodeFlags_PassthruCentralNode | ImGuiDockNodeFlags_NoDockingOverCentralNode;
	}
	ImGui::DockSpace(dockspace_id, ImVec2(0.0f, 0.0f), dock_flags);
	m_centralValid = false;
	m_centralDockNodeId = 0;
	if (const ImGuiDockNode* central = ImGui::DockBuilderGetCentralNode(dockspace_id)) {
		m_centralDockNodeId = central->ID;
		if (central->Size.x > 1.f && central->Size.y > 1.f) {
			m_centralX = central->Pos.x;
			m_centralY = central->Pos.y;
			m_centralW = central->Size.x;
			m_centralH = central->Size.y;
			m_centralValid = true;
		}
	}
	maybeSeedStandardWorkspace();
	ImGui::End();
}

void Mui::renderAllWindows() {
	// Opted in + outside Edit Mode to skip panels (clean canvas). Visibility
	// flags untouched.
	if (editModeEnabled() && !editMode()) {
		return;
	}
	if (m_windowManager) {
		m_windowManager->renderAllWindows();
	}
}

void Mui::tickNotifications(float dt) {
	for (auto it = m_notifications.begin(); it != m_notifications.end();) {
		it->timeRemaining -= dt;
		if (it->timeRemaining <= 0.f) {
			it = m_notifications.erase(it);
		} else {
			++it;
		}
	}
}

void Mui::renderNotifications() {
	if (m_notifications.empty()) {
		return;
	}

	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	const float pad = uiPx(28.f);
	float prefW = m_uiPrefs.notificationWidth;
	if (prefW < 160.f) {
		prefW = 160.f;
	}
	if (prefW > 600.f) {
		prefW = 600.f;
	}
	const float maxW = std::min(uiPx(prefW), std::max(1.f, viewport->WorkSize.x - 2.f * pad));
	const float maxH = std::max(1.f, viewport->WorkSize.y - 2.f * pad);

	const ImVec2 anchor(viewport->WorkPos.x + viewport->WorkSize.x - pad,
						viewport->WorkPos.y + pad);
	ImGui::SetNextWindowPos(anchor, ImGuiCond_Always, ImVec2(1.f, 0.f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(0.f, 0.f), ImVec2(maxW, maxH));
	ImGui::SetNextWindowBgAlpha(0.85f);
	ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
							 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav |
							 ImGuiWindowFlags_NoFocusOnAppearing;

	if (ImGui::Begin("##rigImGuiNotifications", nullptr, flags)) {
		ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + maxW);
		for (const auto& n : m_notifications) {
			ImVec4 color(1.f, 1.f, 1.f, 1.f);
			switch (n.type) {
			case NotificationType::Success:
				color = ImVec4(0.4f, 0.9f, 0.5f, 1.f);
				break;
			case NotificationType::Warning:
				color = ImVec4(1.f, 0.85f, 0.3f, 1.f);
				break;
			case NotificationType::Error:
				color = ImVec4(1.f, 0.4f, 0.4f, 1.f);
				break;
			default:
				break;
			}
			ImGui::TextColored(color, "%s", n.message.c_str());
		}
		ImGui::PopTextWrapPos();
	}
	ImGui::End();
}

void Mui::renderModals() {
	for (auto it = m_modals.begin(); it != m_modals.end();) {
		if (!it->open) {
			it = m_modals.erase(it);
			continue;
		}

		ImGui::OpenPopup(it->title.c_str());
		bool open = it->open;
		if (ImGui::BeginPopupModal(it->title.c_str(), &open, ImGuiWindowFlags_AlwaysAutoResize)) {
			// Explicit wrap width - TextWrapped + AlwaysAutoResize otherwise
			// stays tiny.
			ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 400.f);
			ImGui::TextUnformatted(it->message.c_str());
			ImGui::PopTextWrapPos();
			ImGui::Separator();
			const float okW = 120.f;
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - okW);
			if (ImGui::Button("OK", ImVec2(okW, 0))) {
				if (it->onOk) {
					it->onOk();
				}
				open = false;
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
		it->open = open;
		if (!it->open) {
			it = m_modals.erase(it);
		} else {
			++it;
		}
	}

	for (const auto& drawer : m_modalDrawers) {
		if (drawer.draw) {
			drawer.draw();
		}
	}
}

void Mui::renderAbout() {
	if (!m_aboutOpen) {
		return;
	}

	ImGui::OpenPopup("About");
	const ImVec2 want = uiClampToWork(uiSize(640.f, 680.f), 16.f);
	const ImGuiViewport* vp = ImGui::GetMainViewport();
	const float pad = uiPx(16.f);
	const ImVec2 maxSz =
		vp ? ImVec2(std::max(1.f, vp->WorkSize.x - pad), std::max(1.f, vp->WorkSize.y - pad))
		   : want;
	const ImVec2 minSz(std::min(uiPx(360.f), maxSz.x), std::min(uiPx(280.f), maxSz.y));
	ImGui::SetNextWindowSize(want, ImGuiCond_Appearing);
	ImGui::SetNextWindowSizeConstraints(minSz, maxSz);
	bool open = m_aboutOpen;
	if (ImGui::BeginPopupModal("About", &open, 0)) {
		ImGui::TextUnformatted("RigKit");
		ImGui::SameLine();
		ImGui::TextDisabled("%s", rigkit::version());
		ImGui::Spacing();
		const std::string& intro = aboutIntro();
		if (!intro.empty()) {
			ImGui::TextWrapped("%s", intro.c_str());
		} else {
			ImGui::TextWrapped("Creative coding host for Rig.");
			ImGui::Spacing();
			ImGui::TextDisabled("MIT Rigkid Contributors");
			if (m_engine && m_engine->getApp()) {
				const IApp* app = m_engine->getApp();
				const auto& appName = app->getAppName();
				if (!appName.empty()) {
					ImGui::Separator();
					ImGui::TextUnformatted(appName.c_str());
					const auto& appVer = app->getAppVersion();
					if (!appVer.empty()) {
						ImGui::SameLine();
						ImGui::TextDisabled("%s", appVer.c_str());
					}
					const auto& appDesc = app->getAppDescription();
					if (!appDesc.empty()) {
						ImGui::TextWrapped("%s", appDesc.c_str());
					}
					const auto& appLic = app->getAppLicense();
					if (!appLic.empty()) {
						ImGui::TextDisabled("%s", appLic.c_str());
					}
				}
			}
		}
		ImGui::Separator();
		ImGui::TextUnformatted("Pack info");
		const float footer = ImGui::GetFrameHeightWithSpacing();
		if (ImGui::BeginChild("about_packs", ImVec2(0.f, -footer), ImGuiChildFlags_Borders)) {
			if (m_engine && m_engine->getPackManager()) {
				auto packs = m_engine->getPackManager()->getAllPacks();
				std::sort(packs.begin(), packs.end(),
						  [](const std::shared_ptr<IPack>& a, const std::shared_ptr<IPack>& b) {
							  return a->getName() < b->getName();
						  });
				for (const auto& pack : packs) {
					if (!pack) {
						continue;
					}
					ImGui::PushID(pack->getName().c_str());
					std::string header = pack->getName();
					if (!pack->getVersion().empty()) {
						header += "  ";
						header += pack->getVersion();
					}
					if (ImGui::CollapsingHeader(header.c_str())) {
						ImGui::Indent();
						const auto& desc = pack->getDescription();
						if (!desc.empty()) {
							ImGui::TextWrapped("%s", desc.c_str());
							ImGui::Spacing();
						}
						std::string url = pack->getUrl();
						if (url.empty()) {
							url = "https://github.com/rigkid/" + pack->getName();
						} else if (url.size() > 4 && url.compare(url.size() - 4, 4, ".git") == 0) {
							url.resize(url.size() - 4);
						}
						ImGui::TextDisabled("URL");
						ImGui::TextLinkOpenURL(url.c_str());
						ImGui::Spacing();
						ImGui::TextDisabled("License");
						ImGui::TextWrapped("%s", pack->getLicense().c_str());
						ImGui::Unindent();
					}
					ImGui::PopID();
				}
				if (packs.empty()) {
					ImGui::TextDisabled("No packs loaded");
				}
			} else {
				ImGui::TextDisabled("Pack manager unavailable");
			}
		}
		ImGui::EndChild();
		const float okW = 120.f;
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - okW);
		if (ImGui::Button("OK", ImVec2(okW, 0.f))) {
			open = false;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	m_aboutOpen = open;
}

void Mui::render() {
	if (!m_imguiReady) {
		return;
	}

	// Font atlas Clear() must not run between NewFrame and Render.
	if (m_pendingFontReload) {
		m_pendingFontReload = false;
		reloadFonts();
	}

	flushPendingWorkspaceLoad();

	ImGui_ImplOpenGL3_NewFrame();
	ImGui_ImplGlfw_NewFrame();
	ImGui::NewFrame();
	m_inImGuiFrame = true;

	// Drain queued MIDI before any widget submits, so mapped values land this frame.
	if (m_midiMap) {
		m_midiMap->update();
	}

	installDefaultShortcuts();
	syncShellShortcuts();
	m_shortcuts.handleInput();
	ensureDefaultStatusSlots();

	if (m_engine) {
		const float dt = m_engine->getDeltaTime();
		tickNotifications(dt);
		m_progress.tickFrame(dt);
	}

	if (m_menuBar) {
		m_menuBar->render();
	}
	setupDockspace();
	applyPendingWindowVisibility();
	renderAllWindows();
	if (m_engine && m_engine->getECSManager()) {
		presentUiPanels(*m_engine->getECSManager());
	}
	renderToolRail();
	if (m_gizmoDrawer && m_engine) {
		float gx = 0.f, gy = 0.f, gw = 0.f, gh = 0.f;
		const ImGuiViewport* vp = ImGui::GetMainViewport();
		// Bed rect is the GL present only when the central dock shows through.
		if (m_dockPassthroughCentral && centralViewRect(gx, gy, gw, gh)) {
			gx += vp ? vp->Pos.x : 0.f;
			gy += vp ? vp->Pos.y : 0.f;
		} else if (vp) {
			gx = vp->Pos.x;
			gy = vp->Pos.y;
			gw = vp->Size.x;
			gh = vp->Size.y;
		} else {
			gw = static_cast<float>(m_engine->getWindowWidth());
			gh = static_cast<float>(m_engine->getWindowHeight());
		}
		m_gizmoDrawer(gx, gy, gw, gh, m_gizmoOp);
	}
	renderMainViewOverlays();
	if (m_midiMap) {
		m_midiMap->drawStatus();
		m_midiMap->flushTwoWay();
	}
	renderStatusBar();
	renderProgressFloating();
	renderNotifications();
	renderModals();
	renderAbout();
	m_fileDialogs->tick();

	ImGui::Render();
	ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
	m_inImGuiFrame = false;
	if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
		GLFWwindow* backup = glfwGetCurrentContext();
		ImGui::UpdatePlatformWindows();
		ImGui::RenderPlatformWindowsDefault();
		glfwMakeContextCurrent(backup);
	}
	// Viewport OS windows are created above. The drop callback has to be on
	// those windows too, before the next poll.
	m_fileDialogs->installDropTarget(m_window);
	flushExportPng();
}

void Mui::setWindowVisibility(const std::string& windowName, bool visible) {
	if (m_windowManager) {
		m_windowManager->setWindowVisible(windowName, visible);
	}
}

void Mui::setWindowVisibilityAll(bool visible) {
	if (!m_windowManager) {
		return;
	}
	if (visible) {
		m_windowManager->showAllWindows();
	} else {
		m_windowManager->hideAllWindows();
	}
}

bool Mui::getWindowVisibility(const std::string& windowName) const {
	return m_windowManager ? m_windowManager->getWindowVisibility(windowName) : false;
}

std::vector<std::string> Mui::getAllWindowNames() const {
	return m_windowManager ? m_windowManager->getAllWindowNames() : std::vector<std::string>{};
}

MWindow* Mui::getWindowManager() { return m_windowManager.get(); }

const MWindow* Mui::getWindowManager() const { return m_windowManager.get(); }

bool Mui::centralViewRect(float& outX, float& outY, float& outW, float& outH) const {
	if (!m_centralValid) {
		outX = outY = 0.f;
		outW = outH = 0.f;
		return false;
	}
	const ImGuiViewport* vp = ImGui::GetMainViewport();
	const float originX = vp ? vp->Pos.x : 0.f;
	const float originY = vp ? vp->Pos.y : 0.f;
	outX = m_centralX - originX;
	outY = m_centralY - originY;
	outW = m_centralW;
	outH = m_centralH;
	return outW > 1.f && outH > 1.f;
}

void Mui::applyDpiStyle() {
	// ScaleAllSizes is multiplicative and lossy. Prefer a relative step from
	// style._MainScale so applyTheme (colors-only) + applyUiPrefs does not
	// compound WindowPadding on high-DPI (e.g. 2.25x to 5x).
	ImGuiStyle& style = ImGui::GetStyle();
	style.FontScaleDpi = m_dpiScale;
	const float cur = (style._MainScale > 0.01f) ? style._MainScale : 1.f;
	const float factor = m_dpiScale / cur;
	if (factor > 1.01f || factor < 0.99f) {
		style.ScaleAllSizes(factor);
	}
}

void Mui::setImGuiTheme(ImGuiTheme theme) {
	theme = clampImGuiTheme(static_cast<int>(theme));
	const bool changed = m_currentTheme != theme || m_uiPrefs.theme != static_cast<int>(theme);
	m_currentTheme = theme;
	m_uiPrefs.theme = static_cast<int>(theme);
	ImGuiStyleKit::applyTheme(theme);
	if (!m_uiPrefs.themeFile.empty()) {
		const std::string resolved = ImGuiStyleKit::resolveThemePath(m_uiPrefs.themeFile);
		if (!resolved.empty()) {
			ImGuiStyleKit::loadStyleFromFile(resolved, ImGui::GetStyle(), nullptr);
		}
	}
	ImGuiStyleKit::shiftStyleHue(ImGui::GetStyle(), m_uiPrefs.hueShift);
	applyDpiStyle();
	if (changed && m_engine) {
		if (auto* settings = m_engine->getSettingsManager()) {
			settings->markDirty();
		}
	}
}

bool Mui::saveCurrentTheme(const std::string& path, bool notify) {
	const std::string resolved =
		ImGuiStyleKit::themePathForSave(path.empty() ? "custom.json" : path);
	ImGuiStyle toSave = ImGui::GetStyle();
	ImGuiStyleKit::shiftStyleHue(toSave, -m_uiPrefs.hueShift);
	const bool ok =
		ImGuiStyleKit::saveStyleToFile(resolved, toSave, static_cast<int>(m_currentTheme));
	if (ok) {
		m_uiPrefs.themeFile = themeNameForPrefs(resolved);
		if (m_engine) {
			if (auto* settings = m_engine->getSettingsManager()) {
				settings->markDirty();
			}
		}
		if (notify) {
			showNotification("Style saved: " + m_uiPrefs.themeFile, NotificationType::Success);
		}
	} else if (notify) {
		showNotification("Failed to save style", NotificationType::Error);
	}
	return ok;
}

bool Mui::loadTheme(const std::string& path, bool notify) {
	const std::string resolved =
		ImGuiStyleKit::resolveThemePath(path.empty() ? m_uiPrefs.themeFile : path);
	if (resolved.empty()) {
		if (notify) {
			showNotification("No style file specified", NotificationType::Warning);
		}
		return false;
	}
	int baseTheme = static_cast<int>(m_currentTheme);
	ImGuiStyle& style = ImGui::GetStyle();
	if (!ImGuiStyleKit::loadStyleFromFile(resolved, style, &baseTheme)) {
		if (notify) {
			showNotification("Failed to load style", NotificationType::Error);
		}
		return false;
	}
	m_uiPrefs.themeFile = themeNameForPrefs(resolved);
	m_currentTheme = clampImGuiTheme(baseTheme);
	m_uiPrefs.theme = static_cast<int>(m_currentTheme);
	ImGuiStyleKit::shiftStyleHue(style, m_uiPrefs.hueShift);
	// Themes are saved from the live style (already DPI-baked). Mark scale so
	// applyDpiStyle does not multiply padding again.
	style._MainScale = (m_dpiScale > 0.01f) ? m_dpiScale : 1.f;
	applyDpiStyle();
	if (m_engine) {
		if (auto* settings = m_engine->getSettingsManager()) {
			settings->markDirty();
		}
	}
	if (notify) {
		showNotification("Style loaded: " + m_uiPrefs.themeFile, NotificationType::Success);
	}
	return true;
}

void Mui::syncViewportsFromPrefs() {
#if defined(RIGKIT_GLES)
	ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_ViewportsEnable;
#else
	if (m_uiPrefs.detachableWindows) {
		ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
	} else {
		ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_ViewportsEnable;
	}
#endif
}

void Mui::applyUiPrefs() {
	// Theme path: applyTheme (unscaled metrics) to ScaleAllSizes once.
	// Do not ScaleAllSizes again in reloadFonts - that compounds padding on
	// high DPI.
	ImGuiStyleKit::migrateLegacyTheme(m_uiPrefs.theme, m_uiPrefs.themeFile);
	setImGuiTheme(clampImGuiTheme(m_uiPrefs.theme));
	if (m_imguiReady) {
		syncViewportsFromPrefs();
	}
	// File and weight rebuild the atlas. Size is the live font size, applied next frame.
	const bool fontSourceChanged =
		m_uiPrefs.fontFile != m_appliedFontFile || m_uiPrefs.fontWeight != m_appliedFontWeight;
	if (fontSourceChanged) {
		reloadFonts();
	} else {
		bindChromeKerning();
	}
	if (m_imguiReady) {
		const float size = std::clamp(m_uiPrefs.fontSize, 8.f, 128.f);
		ImGui::GetStyle()._NextFrameFontSizeBase = size;
		m_appliedFontSize = m_uiPrefs.fontSize;
	}
	syncProgressFromPrefs();
	syncFpsChromeFromPrefs();
}

void Mui::syncProgressFromPrefs() {
	const bool useBar = m_uiPrefs.showStatusBar && m_uiPrefs.progressUseStatusBar;
	m_progress.setUseStatusBar(useBar);
	m_progress.setAutoHideDelay(m_uiPrefs.progressAutoHideSeconds);
}

bool Mui::reloadFonts() {
	if (!m_imguiReady) {
		return false;
	}
	// Clearing the atlas mid-frame invalidates fonts in the open draw list.
	if (m_inImGuiFrame) {
		m_pendingFontReload = true;
		return true;
	}
	ImGuiIO& io = ImGui::GetIO();
	io.Fonts->Clear();
	const bool ok = ImGuiStyleKit::loadFonts(io, AppPaths::getFontsDir(), m_uiPrefs.fontFile,
											 m_uiPrefs.fontSize, m_uiPrefs.fontWeight);
	for (const auto& hook : m_fontAtlasHooks) {
		if (hook) {
			hook(*io.Fonts);
		}
	}
	if (ok) {
		m_appliedFontFile = m_uiPrefs.fontFile;
		m_appliedFontSize = m_uiPrefs.fontSize;
		m_appliedFontWeight = m_uiPrefs.fontWeight;
	}
	loadChromeKernTable();
	bindChromeKerning();
	return ok;
}

void Mui::loadChromeKernTable() {
	const std::string ttf =
		ImGuiStyleKit::resolveBodyFontPath(AppPaths::getFontsDir(), m_uiPrefs.fontFile);
	if (!ttf.empty() && m_ttfKern->loadFromFile(ttf)) {
		spdlog::info("[rigImGui] Chrome kern table: {} pairs from {}", m_ttfKern->pairCount(), ttf);
		return;
	}
	m_ttfKern->clear();
}

void Mui::setChromeKerning(bool enabled) {
	m_uiPrefs.chromeKerning = enabled;
	if (m_imguiReady) {
		bindChromeKerning();
	}
}

void Mui::setChromeKernFn(ChromeKernFn fn, void* user) {
	m_chromeKernFn = fn;
	m_chromeKernUser = user;
	if (m_imguiReady) {
		bindChromeKerning();
	}
}

int Mui::chromeKernPairCount() const { return m_ttfKern ? m_ttfKern->pairCount() : 0; }

namespace {

float chromeKernFromTtf(ImFont* font, ImWchar left, ImWchar right, float size, void* user) {
	(void)font;
	return static_cast<TtfKern*>(user)->pairPx(left, right, size);
}

} // namespace

void Mui::bindChromeKerning() {
	if (!m_imguiReady) {
		return;
	}
	ImGuiIO& io = ImGui::GetIO();
	ImFont* font = io.FontDefault;
	if (!font && io.Fonts && io.Fonts->Fonts.Size > 0) {
		font = io.Fonts->Fonts[0];
	}
	if (!font) {
		return;
	}
	if (!m_uiPrefs.chromeKerning) {
		font->KerningFn = nullptr;
		font->KerningUserData = nullptr;
		return;
	}
	if (m_chromeKernFn) {
		font->KerningFn = [](ImFont*, ImWchar left, ImWchar right, float size,
							 void* user) -> float {
			auto* self = static_cast<Mui*>(user);
			if (!self || !self->m_chromeKernFn) {
				return 0.f;
			}
			return self->m_chromeKernFn(left, right, size, self->m_chromeKernUser);
		};
		font->KerningUserData = this;
		return;
	}
	if (m_ttfKern->pairCount() > 0) {
		font->KerningFn = chromeKernFromTtf;
		font->KerningUserData = m_ttfKern.get();
		return;
	}
	font->KerningFn = nullptr;
	font->KerningUserData = nullptr;
}

void Mui::registerFontAtlasHook(std::function<void(ImFontAtlas& atlas)> hook) {
	if (hook) {
		m_fontAtlasHooks.push_back(std::move(hook));
	}
	// If ImGui is already up, rebuild so the new hook's fonts appear.
	if (m_imguiReady) {
		reloadFonts();
	}
}

std::shared_ptr<SlotPanel> Mui::ensureSlotPanel(const std::string& windowName,
												const std::string& category) {
	if (!m_windowManager || windowName.empty()) {
		return nullptr;
	}
	if (windowName == panel::kLayers) {
		return std::dynamic_pointer_cast<SlotPanel>(ensureHostPanel(HostPanel::Layers));
	}
	if (windowName == panel::kProperties) {
		return std::dynamic_pointer_cast<SlotPanel>(ensureHostPanel(HostPanel::Properties));
	}
	if (auto existing = m_windowManager->getWindow<SlotPanel>(windowName)) {
		return existing;
	}
	auto panel = m_windowManager->createWindow<SlotPanel>(windowName);
	if (panel && !category.empty()) {
		panel->setCategory(category);
	}
	return panel;
}

void Mui::registerPanelSlot(const std::string& windowName, PanelSlot slot,
							const std::string& category) {
	if (auto panel = ensureSlotPanel(windowName, category)) {
		panel->registerSlot(std::move(slot));
	}
}

void Mui::unregisterPanelSlot(const std::string& windowName, const std::string& slotId) {
	if (!m_windowManager || windowName.empty() || slotId.empty()) {
		return;
	}
	if (auto panel = m_windowManager->getWindow<SlotPanel>(windowName)) {
		panel->unregisterSlot(slotId);
	}
}

void Mui::showNotification(const std::string& message, NotificationType type, float duration) {
	float seconds = duration;
	if (seconds < 0.f) {
		seconds = m_uiPrefs.notificationSeconds;
	}
	if (seconds < 0.5f) {
		seconds = 0.5f;
	}
	m_notifications.push_back({message, type, seconds});
}

void Mui::showModal(const std::string& title, const std::string& message, NotificationType type,
					std::function<void()> onOk) {
	m_modals.push_back({title, message, type, std::move(onOk), true});
}

void Mui::showAbout() { m_aboutOpen = true; }

bool Mui::editModeEnabled() const { return m_engine && m_engine->editModeEnabled(); }

void Mui::setEditMode(bool on) {
	if (!editModeEnabled()) {
		return;
	}
	m_shell->commands().setEditMode(on);
}

void Mui::openFileDialog(const std::string& title, std::vector<std::string> filters,
						 FileDialogCallback onSelected) {
	m_fileDialogs->open(title, std::move(filters), std::move(onSelected));
}

void Mui::openFilesDialog(const std::string& title, std::vector<std::string> filters,
						  std::function<void(const std::vector<std::string>&)> onSelected) {
	m_fileDialogs->openMany(title, std::move(filters), std::move(onSelected));
}

void Mui::saveFileDialog(const std::string& title, std::vector<std::string> filters,
						 FileDialogCallback onSelected, const std::string& defaultName) {
	m_fileDialogs->save(title, std::move(filters), std::move(onSelected), defaultName);
}

void Mui::openFolderDialog(const std::string& title, FileDialogCallback onSelected,
						   const std::string& startDir) {
	m_fileDialogs->openFolder(title, std::move(onSelected), startDir);
}

void Mui::setUnclaimedFileDropHandler(
	std::function<void(const std::vector<std::string>&)> handler) {
	m_fileDialogs->setUnclaimedFileDropHandler(std::move(handler));
}

std::vector<std::string> Mui::fileDialogPinnedFolders() const {
	return m_fileDialogs->pinnedFolders();
}

void Mui::setFileDialogPinnedFolders(const std::vector<std::string>& paths) {
	m_fileDialogs->setPinnedFolders(paths);
	m_fileDialogs->persistPinnedFolders();
}

std::string Mui::fileDialogView() const { return m_fileDialogs->viewModeName(); }

void Mui::setFileDialogView(const std::string& mode) {
	m_fileDialogs->setViewModeName(mode);
	m_fileDialogs->persistFileBrowserView();
}

void Mui::registerFileThumbnailDecoder(const std::string& extension, FileThumbnailDecoder decoder) {
	m_fileDialogs->registerThumbnailDecoder(extension, std::move(decoder));
}

void Mui::registerFileAction(const std::string& label, std::function<void()> action,
							 const std::string& shortcut, const std::string& group,
							 const std::string& contextDomain) {
	m_shell->commands().registerFileAction(label, std::move(action), shortcut, group,
										   contextDomain);
}

void Mui::registerAppAction(const std::string& label, std::function<void()> action,
							const std::string& shortcut, const std::string& group,
							const std::string& contextDomain) {
	m_shell->commands().registerAppAction(label, std::move(action), shortcut, group, contextDomain);
}

void Mui::registerViewAction(const std::string& label, std::function<void()> action,
							 const std::string& shortcut, const std::string& group,
							 std::function<bool()> isChecked, const std::string& contextDomain) {
	m_shell->commands().registerViewAction(label, std::move(action), shortcut, group,
										   std::move(isChecked), contextDomain);
}

namespace {

ImGuiKey keyFromToken(std::string token) {
	for (char& c : token) {
		if (c >= 'a' && c <= 'z') {
			c = static_cast<char>(c - 'a' + 'A');
		}
	}
	if (token.size() == 1 && token[0] >= 'A' && token[0] <= 'Z') {
		return static_cast<ImGuiKey>(ImGuiKey_A + (token[0] - 'A'));
	}
	if (token.size() == 1 && token[0] >= '0' && token[0] <= '9') {
		return static_cast<ImGuiKey>(ImGuiKey_0 + (token[0] - '0'));
	}
	if (token.size() >= 2 && (token[0] == 'F' || token[0] == 'f')) {
		int n = 0;
		for (size_t i = 1; i < token.size(); ++i) {
			if (token[i] < '0' || token[i] > '9') {
				return ImGuiKey_None;
			}
			n = n * 10 + (token[i] - '0');
		}
		if (n >= 1 && n <= 12) {
			return static_cast<ImGuiKey>(ImGuiKey_F1 + (n - 1));
		}
	}
	if (token == "SPACE") {
		return ImGuiKey_Space;
	}
	if (token == "ENTER" || token == "RETURN") {
		return ImGuiKey_Enter;
	}
	if (token == "LEFT") {
		return ImGuiKey_LeftArrow;
	}
	if (token == "RIGHT") {
		return ImGuiKey_RightArrow;
	}
	if (token == "UP") {
		return ImGuiKey_UpArrow;
	}
	if (token == "DOWN") {
		return ImGuiKey_DownArrow;
	}
	if (token == "DELETE" || token == "DEL") {
		return ImGuiKey_Delete;
	}
	if (token == "BACKSPACE") {
		return ImGuiKey_Backspace;
	}
	return ImGuiKey_None;
}

bool parseMenuChord(const std::string& text, ImGuiKey& key, bool& ctrl, bool& shift, bool& alt) {
	ctrl = false;
	shift = false;
	alt = false;
	key = ImGuiKey_None;
	if (text.empty()) {
		return false;
	}
	std::string token;
	auto flush = [&]() {
		if (token.empty()) {
			return;
		}
		std::string lower = token;
		for (char& c : lower) {
			if (c >= 'A' && c <= 'Z') {
				c = static_cast<char>(c - 'A' + 'a');
			}
		}
		if (lower == "ctrl" || lower == "control" || lower == "ctr" || lower == "cmd" ||
			lower == "command" || lower == "super") {
			ctrl = true;
		} else if (lower == "shift") {
			shift = true;
		} else if (lower == "alt") {
			alt = true;
		} else {
			key = keyFromToken(token);
		}
		token.clear();
	};
	for (char c : text) {
		if (c == '+' || c == '-' || c == ' ') {
			flush();
		} else {
			token.push_back(c);
		}
	}
	flush();
	return key != ImGuiKey_None;
}

} // namespace

void Mui::syncShellShortcuts() {
	if (!m_shell) {
		return;
	}
	const auto& list = m_shell->commands().shortcuts();
	while (m_syncedShellShortcuts < list.size()) {
		const auto& sc = list[m_syncedShellShortcuts++];
		ImGuiKey key = ImGuiKey_None;
		bool ctrl = false;
		bool shift = false;
		bool alt = false;
		parseMenuChord(sc.chord, key, ctrl, shift, alt);
		m_shortcuts.bind({sc.id, sc.label, key, ctrl, shift, alt, sc.action});
	}
}

void Mui::registerShortcut(const std::string& id, const std::string& label,
						   const std::string& chord, std::function<void()> action) {
	installDefaultShortcuts();
	m_shell->commands().registerShortcut(id, label, chord, action);
	ImGuiKey key = ImGuiKey_None;
	bool ctrl = false;
	bool shift = false;
	bool alt = false;
	parseMenuChord(chord, key, ctrl, shift, alt);
	m_shortcuts.bind({id, label, key, ctrl, shift, alt, std::move(action)});
	m_syncedShellShortcuts = m_shell->commands().shortcuts().size();
}

void Mui::noteRecentFile(const std::string& path) {
	if (path.empty()) {
		return;
	}
	m_shell->commands().noteRecentFile(path);
	m_fileDialogs->persistRecentFiles(m_shell->commands().recentFiles());
}

void Mui::clearRecentFiles() {
	if (m_shell->commands().recentFiles().empty()) {
		return;
	}
	m_shell->commands().clearRecentFiles();
	m_fileDialogs->persistRecentFiles(m_shell->commands().recentFiles());
}

void Mui::setRecentFileOpenHandler(std::function<void(const std::string& path)> handler) {
	m_shell->commands().setRecentFileOpenHandler(std::move(handler));
}

void Mui::registerExportAction(const std::string& label, std::function<void()> action) {
	m_shell->commands().registerExportAction(label, std::move(action));
}

void Mui::registerToolAction(const std::string& id, const std::string& label,
							 const std::string& shortcut, std::function<bool()> isActive,
							 std::function<void()> action, const std::string& icon,
							 const std::string& group, const std::string& contextDomain) {
	m_shell->commands().registerToolAction(id, label, shortcut, std::move(isActive),
										   std::move(action), icon, group, contextDomain);
}

void Mui::registerEditAction(const std::string& label, const std::string& shortcut,
							 std::function<bool()> isEnabled, std::function<void()> action,
							 const std::string& group, const std::string& contextDomain) {
	m_shell->commands().registerEditAction(label, shortcut, std::move(isEnabled), std::move(action),
										   group, contextDomain);
}

void Mui::registerImageAction(const std::string& label, const std::string& shortcut,
							  std::function<bool()> isEnabled, std::function<void()> action,
							  const std::string& group, const std::string& contextDomain) {
	m_shell->commands().registerImageAction(label, shortcut, std::move(isEnabled),
											std::move(action), group, contextDomain);
}

void Mui::registerItemAction(const std::string& label, const std::string& shortcut,
							 std::function<bool()> isEnabled, std::function<void()> action,
							 const std::string& group, const std::string& contextDomain) {
	m_shell->commands().registerItemAction(label, shortcut, std::move(isEnabled), std::move(action),
										   group, contextDomain);
}

void Mui::registerPreferencesDrawer(const std::string& id, const std::string& label,
									std::function<void()> draw, const std::string& group) {
	unregisterPreferencesDrawer(id);
	m_preferencesDrawers.push_back({id, label, std::move(draw), group});
}

void Mui::unregisterPreferencesDrawer(const std::string& id) {
	m_preferencesDrawers.erase(
		std::remove_if(m_preferencesDrawers.begin(), m_preferencesDrawers.end(),
					   [&](const PreferencesDrawer& d) { return d.id == id; }),
		m_preferencesDrawers.end());
}

void Mui::registerModalDrawer(const std::string& id, std::function<void()> draw) {
	unregisterModalDrawer(id);
	m_modalDrawers.push_back({id, std::move(draw)});
}

void Mui::unregisterModalDrawer(const std::string& id) {
	m_modalDrawers.erase(std::remove_if(m_modalDrawers.begin(), m_modalDrawers.end(),
										[&](const ModalDrawer& d) { return d.id == id; }),
						 m_modalDrawers.end());
}

void Mui::requestExportPng() { m_exportPngPending = true; }

void Mui::flushExportPng() {
	if (!m_exportPngPending || !m_engine) {
		return;
	}
	m_exportPngPending = false;
	const std::string path =
		exportFramebufferPng(m_engine->getFramebufferWidth(), m_engine->getFramebufferHeight());
	if (path.empty()) {
		showNotification("Export PNG failed", NotificationType::Error);
	} else {
		showNotification("Exported " + path, NotificationType::Success);
	}
}

namespace {

float pixelsPerWorldCmAtFocus(MEcs* ecs, float viewW, float viewH) {
	if (!ecs || viewW < 8.f || viewH < 8.f) {
		return 0.f;
	}
	entt::entity cam = entt::null;
	for (auto e : ecs->view<ecs::CTransform, ecs::CCamera>()) {
		if (ecs->getComponent<ecs::CCamera>(e).active) {
			cam = e;
			break;
		}
	}
	if (cam == entt::null) {
		return 0.f;
	}
	const auto& optics = ecs->getComponent<ecs::CCamera>(cam);
	const auto& xf = ecs->getComponent<ecs::CTransform>(cam);
	glm::vec3 focus = glm::vec3(xf.world[3]) - glm::normalize(glm::vec3(xf.world[2])) * 80.f;
	if (ecs->hasComponent<ecs::COrbitDrive>(cam)) {
		focus = ecs->getComponent<ecs::COrbitDrive>(cam).target;
	}
	const glm::mat4 vp = optics.projectionMatrix(viewW / viewH) * ecs::CCamera::viewMatrix(xf);
	const glm::vec3 right = glm::normalize(glm::vec3(xf.world[0]));
	auto toView = [&](const glm::vec3& p, glm::vec2& out) {
		const glm::vec4 clip = vp * glm::vec4(p, 1.f);
		if (std::fabs(clip.w) < 1e-6f) {
			return false;
		}
		const glm::vec3 ndc = glm::vec3(clip) / clip.w;
		out.x = (ndc.x * 0.5f + 0.5f) * viewW;
		out.y = (1.f - (ndc.y * 0.5f + 0.5f)) * viewH;
		return true;
	};
	glm::vec2 a{0.f}, b{0.f};
	if (!toView(focus, a) || !toView(focus + right, b)) {
		return 0.f;
	}
	return glm::length(b - a);
}

} // namespace

void Mui::renderMainViewOverlays() {
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImVec2 origin = viewport->WorkPos;
	ImVec2 size = viewport->WorkSize;
	if (m_statusBarHeight > 0.f && size.y > m_statusBarHeight) {
		size.y -= m_statusBarHeight;
	}

	// Central passthrough is the only host canvas. A document window draws its
	// own strips; painting the whole work area would miss that window.
	if (m_rulersVisible && view2DChrome() && m_dockPassthroughCentral && m_centralValid) {
		const RulerStyle style = rulerStyleFromPrefs(m_uiPrefs);
		ecs::CSpatialFrame frame =
			ecs::CSpatialFrame::native2D(m_contentUnit.empty() ? "px" : m_contentUnit);
		if (m_engine && m_engine->getECSManager()) {
			findSpatialFrame(*m_engine->getECSManager(), frame);
		}
		RulerView rv;
		rv.origin = ImVec2(m_centralX, m_centralY);
		rv.size = ImVec2(m_centralW, m_centralH);
		rv.contentOrigin = rv.origin;
		rv.uiScale = m_dpiScale;
		rv.frame = &frame;
		if (m_contentView) {
			rv.pixPerContentUnit = m_contentView->zoomAbs;
			rv.contentOrigin = ImVec2(m_contentView->ox, m_contentView->oy);
		} else {
			float worldCm = 0.f;
			if (m_engine) {
				worldCm = pixelsPerWorldCmAtFocus(m_engine->getECSManager(), rv.size.x, rv.size.y);
			}
			rv.pixPerDisplayUnit = rulerPixPerWorldCm(style.unit, worldCm, m_dpiScale);
		}
		const ImVec2 mouse = ImGui::GetIO().MousePos;
		ImDrawList* dl = ImGui::GetBackgroundDrawList(const_cast<ImGuiViewport*>(viewport));
		drawRulers(dl, rv, style, mouse);

		RulerGuideState unusedState;
		RulerGuideInputOptions opt;
		opt.showRulers = true;
		opt.showGuides = false;
		opt.allowCreate = false;
		opt.allowPickAndMove = false;
		opt.overlayPopupHost = true;
		opt.popupId = "##RulerUnits";
		opt.rulerUnit = &m_uiPrefs.rulerUnit;
		if (handleRulersAndGuidesInput(nullptr, rv, style, unusedState, {}, opt).unitChanged) {
			m_uiPrefs.rulerUnit = static_cast<int>(clampRulerUnit(m_uiPrefs.rulerUnit));
			if (m_engine) {
				if (auto* settings = m_engine->getSettingsManager()) {
					settings->markDirty();
				}
			}
		}
	}

	if (m_handles2D && view2DChrome() && m_engine && m_engine->getECSManager()) {
		float hx = origin.x;
		float hy = origin.y;
		float hs = 1.f;
		if (m_contentView && m_contentView->zoomAbs > 1e-6f) {
			hx = m_contentView->ox;
			hy = m_contentView->oy;
			hs = m_contentView->zoomAbs;
		}
		drawSelectedHandle2D(*m_engine->getECSManager(), hx, hy, hs, m_gizmoOp, undoStack());
	}

	if (!m_viewportOverlays.empty()) {
		ImVec2 bed = origin;
		ImVec2 bedSize = size;
		if (m_dockPassthroughCentral && m_centralValid) {
			bed = ImVec2(m_centralX, m_centralY);
			bedSize = ImVec2(m_centralW, m_centralH);
		}
		for (auto& ov : m_viewportOverlays) {
			if (ov.draw) {
				ov.draw(bed.x, bed.y, bedSize.x, bedSize.y);
			}
		}
	}
}

int Mui::addViewportOverlay(std::function<void(float x, float y, float w, float h)> draw) {
	if (!draw) {
		return 0;
	}
	const int id = m_nextViewportOverlay++;
	m_viewportOverlays.push_back({id, std::move(draw)});
	return id;
}

void Mui::removeViewportOverlay(int id) {
	if (id == 0) {
		return;
	}
	m_viewportOverlays.erase(
		std::remove_if(m_viewportOverlays.begin(), m_viewportOverlays.end(),
					   [id](const ViewportOverlay& ov) { return ov.id == id; }),
		m_viewportOverlays.end());
}

void Mui::installDefaultShortcuts() {
	if (m_defaultShortcutsReady) {
		return;
	}
	m_defaultShortcutsReady = true;

	m_shortcuts.setOnChanged([this] {
		if (!m_engine) {
			return;
		}
		if (auto* settings = m_engine->getSettingsManager()) {
			settings->setValue("shortcuts", m_shortcuts.exportOverrides());
		}
	});

	m_shortcuts.bind({"edit.undo", "Undo", ImGuiKey_Z, true, false, false, [this] {
						  if (UndoStack* stack = undoStack(); stack && stack->canUndo()) {
							  stack->undo();
						  }
					  }});
	m_shortcuts.bind({"edit.redo", "Redo", ImGuiKey_Y, true, false, false, [this] {
						  if (UndoStack* stack = undoStack(); stack && stack->canRedo()) {
							  stack->redo();
						  }
					  }});
	// Opt-in is a setup()-time call, so it is already settled by the first
	// frame.
	if (editModeEnabled()) {
		m_shortcuts.bind({"view.edit_mode", "Edit Mode", ImGuiKey_E, true, false, false,
						  [this] { setEditMode(!editMode()); }});
	}
	if (gizmoChrome()) {
		m_shortcuts.bind({"tools.select", "Select", ImGuiKey_V, false, false, false,
						  [this] { m_gizmoOp = GizmoOp::Select; }});
		m_shortcuts.bind({"tools.move", "Move", ImGuiKey_W, false, false, false,
						  [this] { m_gizmoOp = GizmoOp::Translate; }});
		m_shortcuts.bind({"tools.rotate", "Rotate", ImGuiKey_E, false, false, false,
						  [this] { m_gizmoOp = GizmoOp::Rotate; }});
		m_shortcuts.bind({"tools.scale", "Scale", ImGuiKey_R, false, false, false,
						  [this] { m_gizmoOp = GizmoOp::Scale; }});
	}
	if (view2DChrome()) {
		m_shortcuts.bind({"view.rulers", "Rulers", ImGuiKey_F2, false, false, false,
						  [this] { m_rulersVisible = !m_rulersVisible; }});
	}
	m_shortcuts.bind({"view.fullscreen", "Full Screen", ImGuiKey_F11, false, false, false, [this] {
						  if (m_engine) {
							  m_engine->toggleFullscreen();
						  }
					  }});

	if (m_engine) {
		if (auto* settings = m_engine->getSettingsManager()) {
			m_shortcuts.importOverrides(settings->getValue("shortcuts"));
		}
	}
}

} // namespace rigkit
