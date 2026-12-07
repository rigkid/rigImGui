#include "Mui.h"

#include "rendering/U_gladGlfw.h"
#include "imgui.h"
#include "core/RigKitEngine.h"
#include "core/RigKitVersion.h"
#include "core/pack/IPack.h"
#include "core/pack/MPack.h"
#include "core/util/AppPaths.h"
#include "core/util/MSettings.h"
#include "core/util/UndoStack.h"
#include "ecs/MEcs.h"
#include "ecs/systems/SEvent.h"
#include "CCamera.h"
#include "COrbitDrive.h"
#include "CSpatialFrame.h"
#include "CTransform.h"
#include "DebugPanel.h"
#include "EntitiesWindow.h"
#include "ExportPng.h"
#include "Handle2D.h"
#include "ImGuiStyleKit.h"
#include "ImMidiMapper.h"
#include "LayersWindow.h"
#include "LogWindow.h"
#include "MidiMapWindow.h"
#include "PreferencesPanel.h"
#include "PresentUiPanels.h"
#include "PropertiesWindow.h"
#include "Rulers.h"
#include "SceneWindow.h"
#include "ShortcutsPanel.h"
#include "ThemePanel.h"
#include "TtfKern.h"
#include "UiDpi.h"
#include "ViewportWindow.h"
#include "WindowManagerPanel.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "imgui_internal.h"
#include "implot.h"

#if __has_include("IconsFontAwesome5.h")
#include "IconsFontAwesome5.h"
#define RAIL_ICON(x) x
#else
#define RAIL_ICON(x) ""
#endif

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <spdlog/spdlog.h>

namespace {

std::string themeNameForPrefs(const std::string& resolved) {
	namespace fs = std::filesystem;
	const std::string dirs[] = {
		AppPaths::getThemesDir(),
		AppPaths::joinPath(AppPaths::getDataDir(), "themes"),
	};
	for (const auto& dir : dirs) {
		std::error_code ec;
		const fs::path rel = fs::relative(fs::path(resolved), fs::path(dir), ec);
		const std::string relStr = rel.generic_string();
		if (!ec && !relStr.empty() && relStr.find("..") == std::string::npos) {
			return relStr;
		}
	}
	return resolved;
}

} // namespace

namespace rigkit {

namespace {
bool iniFileHasDocking(const std::string& path);
}

Mui::Mui() {
	m_windowManager = std::make_unique<MWindow>();
	m_menuBar = std::make_unique<HostMenuBar>(this);
}

Mui::~Mui() { shutdown(); }

void Mui::setRigKitEngine(RigKitEngine* engine) {
	m_engine = engine;
	if (m_windowManager) {
		m_windowManager->setEngine(engine);
	}
	if (m_menuBar) {
		m_menuBar->setEngine(engine);
	}
	if (engine) {
		m_window = engine->getWindow();
		loadRecentFilesFromSettings();
		loadPinnedFoldersFromSettings();
		loadFileBrowserViewFromSettings();
		loadFileBrowserHiddenFromSettings();
		// Remember the last used workspace name; the first render restores
		// the session autosave, or falls back to this snapshot when no
		// session exists yet (queueStartupWorkspace()).
		if (auto* settings = engine->getSettingsManager()) {
			const json ws = settings->getValue("workspace");
			if (ws.is_string()) {
				m_currentWorkspace = ws.get<std::string>();
			}
		}
	}
}

void Mui::init() {
	if (!m_imguiReady) {
		initImGui();
	}
}

void Mui::shutdown() {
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
	{
		namespace fs = std::filesystem;
		const fs::path iniPath(AppPaths::getUiIniPath());
		std::error_code ec;
		fs::create_directories(iniPath.parent_path(), ec);
		m_iniPath = iniPath.string();
		io.IniFilename = m_iniPath.c_str();
	}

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
	m_fileDialogs.installDropTarget(m_window);
	spdlog::info("[rigImGui] ImGui context ready (dpi scale {:.2f})", m_dpiScale);
}

void Mui::shutdownImGui() {
	if (!m_imguiReady) {
		return;
	}
	m_midiMap.reset();
	m_fileDialogs.shutdown();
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

bool Mui::hasActiveToolRail() const {
	if (!m_toolRailOpen) {
		return false;
	}
	if (m_toolActions.empty() && !gizmoChrome() && m_toolRailAccessories.empty()) {
		return false;
	}
	if (m_windowManager) {
		for (const auto& name : m_windowManager->getAllWindowNames()) {
			if (name.rfind("Toolbar", 0) == 0) {
				return false;
			}
		}
	}
	return true;
}

void Mui::dockToolRail(ImGuiID nodeId) {
	if (ImGuiDockNode* node = ImGui::DockBuilderGetNode(nodeId)) {
		node->SetLocalFlags(node->LocalFlags | ImGuiDockNodeFlags_HiddenTabBar);
	}
	ImGui::DockBuilderDockWindow(kToolRailWindowName, nodeId);
}

void Mui::renderToolRail() {
	if (!hasActiveToolRail()) {
		return;
	}
	const auto& rows = m_toolActions;
	const ImGuiViewport* vp = ImGui::GetMainViewport();
	ImGui::SetNextWindowSize(uiSize(480.f, 36.f), ImGuiCond_FirstUseEver);
	if (vp) {
		ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + uiPx(8.f), vp->WorkPos.y + uiPx(8.f)),
								ImGuiCond_FirstUseEver);
	}
	// A lone toolbar is a strip, not a document. The dock tab comes back if
	// another window shares the node.
	ImGuiWindowClass toolClass;
	toolClass.DockNodeFlagsOverrideSet = ImGuiDockNodeFlags_AutoHideTabBar;
	ImGui::SetNextWindowClass(&toolClass);
	// Left inset is the live style WindowPadding, so the first icon lands on
	// the same content edge as every other panel. Only the vertical pad is
	// strip-specific, so the rail still hugs its icons.
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
						ImVec2(ImGui::GetStyle().WindowPadding.x, uiPx(3.f)));
	if (!ImGui::Begin(kToolRailWindowName, &m_toolRailOpen)) {
		ImGui::PopStyleVar();
		ImGui::End();
		return;
	}
	// Icon-only glyphs match the labelled icons (the interface font). Toolbar
	// Icon Size can only raise that glyph. The square is the glyph plus the
	// text button's vertical padding. Extra dock space does not grow it; a
	// thinner strip scales the whole button down. PushFont takes 1x pixels
	// and multiplies by FontScaleDpi, so the glyph size stays unscaled here.
	const float fontBase = (std::max)(1.f, ImGui::GetStyle().FontSizeBase);
	const float glyphDesign = (std::max)(fontBase, std::clamp(m_uiPrefs.toolIconSize, 12.f, 40.f));
	const float glyphMul = glyphDesign / fontBase;
	const float naturalBtn = ImGui::GetFrameHeight() * glyphMul;
	const float labelAcross = (std::max)(uiPx(64.f), naturalBtn + uiPx(20.f));
	if (ImGuiWindow* toolWindow = ImGui::GetCurrentWindow()) {
		ImGuiDockNode* node = toolWindow->DockNode;
		ImGuiDockNode* parent = node ? node->ParentNode : nullptr;
		if (node && parent && parent->SplitAxis == ImGuiAxis_Y && node->Windows.Size == 1 &&
			!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
			const float hug = naturalBtn + ImGui::GetStyle().WindowPadding.y * 2.f + uiPx(4.f);
			if (node->Size.y > hug + uiPx(4.f) && node->Size.y < labelAcross) {
				ImGuiDockNode* other =
					parent->ChildNodes[0] == node ? parent->ChildNodes[1] : parent->ChildNodes[0];
				const float total = other ? node->Size.y + other->Size.y : 0.f;
				if (other && total > hug) {
					node->SizeRef[ImGuiAxis_Y] = hug;
					other->SizeRef[ImGuiAxis_Y] = total - hug;
				}
			}
		}
	}

	// Illustrator-style rail: the live window rect says how to flow. A tall
	// dock (left / right edge) stacks square icon buttons; a wide dock (top /
	// bottom edge) flows them in a row; a roomy rail adds text labels. Grouped
	// tools collapse to their active / remembered member with a corner mark -
	// click arms it, hold or right-click opens the flyout.
	const ImVec2 winSize = ImGui::GetWindowSize();
	const bool horizontal = winSize.x > winSize.y;
	const bool labelled = horizontal ? winSize.y > labelAcross : winSize.x > uiPx(120.f);
	const float room =
		horizontal ? ImGui::GetContentRegionAvail().y : ImGui::GetContentRegionAvail().x;
	const float side = (room > 1.f && room < naturalBtn) ? room : naturalBtn;
	const float fit = (naturalBtn > 1.f) ? side / naturalBtn : 1.f;
	const float pad = ImGui::GetStyle().FramePadding.y * glyphMul * fit;
	const float btn = side;
	if (horizontal) {
		ImGuiDockNode* node = ImGui::GetCurrentWindow()->DockNode;
		if (node && node->IsHiddenTabBar()) {
			// The corner triangle that brings the tab bar back is drawn from
			// the node corner at 0.70 x FontSize (imgui.cpp). The standard
			// WindowPadding above already clears it at normal font sizes, so
			// only push past it when a large font makes it reach the icon.
			const float triangle = ImTrunc(ImGui::GetFontSize() * 0.70f);
			const float lead = (node->Pos.x + triangle) - ImGui::GetCursorScreenPos().x;
			if (lead > 0.f) {
				ImGui::SetCursorPosX(ImGui::GetCursorPosX() + lead);
			}
		}
	}
	if (labelled) {
		// Icon and name share the interface font. Extra dock space does not
		// enlarge the type.
		ImGui::PushFont(nullptr, fontBase);
	} else {
		// Same glyph as the labelled icon, until the strip is thinner than
		// that button. Padding scales with the glyph so the icon is not clipped.
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(pad, pad));
		ImGui::PushFont(nullptr, (std::max)(1.f, glyphDesign * fit));
	}

	// A labelled column only a little wider than the icons still clips the
	// longest name. Grow that dock to the text while the splitter is idle.
	if (labelled && !horizontal && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
		float need = 0.f;
		auto consider = [&](const std::string& text) {
			need = (std::max)(need, uiTextButtonWidth(text.c_str()));
		};
		for (const auto& row : rows) {
			std::string display = row.label;
			if (!row.icon.empty()) {
				display = row.icon + "  " + row.label;
			}
			consider(display);
		}
		const char* lockIcon =
			m_uiPrefs.keepProportion ? RAIL_ICON(ICON_FA_LOCK) : RAIL_ICON(ICON_FA_UNLOCK);
		consider(std::string(lockIcon) + "  Keep proportion");
		ImGuiWindow* toolWindow = ImGui::GetCurrentWindow();
		ImGuiDockNode* node = toolWindow ? toolWindow->DockNode : nullptr;
		ImGuiDockNode* parent = node ? node->ParentNode : nullptr;
		const float avail = ImGui::GetContentRegionAvail().x;
		if (node && parent && parent->SplitAxis == ImGuiAxis_X && need > avail + 1.f) {
			ImGuiDockNode* other =
				parent->ChildNodes[0] == node ? parent->ChildNodes[1] : parent->ChildNodes[0];
			const float want = node->Size.x + (need - avail);
			const float total = other ? node->Size.x + other->Size.x : 0.f;
			if (other && total > want + uiPx(120.f) && want < uiPx(280.f)) {
				node->SizeRef[ImGuiAxis_X] = want;
				other->SizeRef[ImGuiAxis_X] = total - want;
			}
		}
	}

	bool firstInFlow = true;
	auto placeNext = [&](float itemW) {
		if (firstInFlow) {
			firstInFlow = false;
			return;
		}
		if (!horizontal) {
			return; // Buttons stack on their own lines.
		}
		const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
		if (ImGui::GetCursorScreenPos().x + itemW > right) {
			return; // Wrap to the next row.
		}
		ImGui::SameLine();
	};
	auto separate = [&]() {
		if (horizontal) {
			if (!firstInFlow) {
				ImGui::SameLine(0.f, uiPx(10.f));
				firstInFlow = false;
			}
		} else if (!firstInFlow) {
			ImGui::Separator();
		}
	};

	auto toolButton = [&](const ToolMenuAction& row, bool active, bool grouped) {
		std::string display = row.label;
		if (!row.icon.empty()) {
			display = labelled ? (row.icon + "  " + row.label) : row.icon;
		}
		ImVec2 size = ImVec2(btn, btn);
		if (labelled) {
			size = horizontal ? ImVec2(0.f, 0.f) : ImVec2(-1.f, 0.f);
		}
		placeNext(size.x > 0.f ? size.x : uiTextButtonWidth(display.c_str()));
		if (active) {
			ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
		}
		if (labelled && !horizontal) {
			ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.f, 0.5f));
		}
		const bool hit = ImGui::Button(display.c_str(), size);
		if (labelled && !horizontal) {
			ImGui::PopStyleVar();
		}
		if (active) {
			ImGui::PopStyleColor();
		}
		if (grouped) {
			const ImVec2 rmax = ImGui::GetItemRectMax();
			const float s = uiPx(5.f);
			ImGui::GetWindowDrawList()->AddTriangleFilled(ImVec2(rmax.x - s, rmax.y),
														  ImVec2(rmax.x, rmax.y - s), rmax,
														  ImGui::GetColorU32(ImGuiCol_Text, 0.75f));
		}
		if (ImGui::IsItemHovered()) {
			std::string tip = row.label;
			if (!row.shortcut.empty()) {
				tip += " (" + row.shortcut + ")";
			}
			if (grouped) {
				tip += "\nHold or right-click for more tools";
			}
			ImGui::SetTooltip("%s", tip.c_str());
		}
		return hit;
	};

	if (!rows.empty()) {
		std::string prevGroup;
		bool havePrev = false;
		for (size_t i = 0; i < rows.size();) {
			// One flyout cluster = consecutive rows sharing a group name.
			size_t j = i + 1;
			if (!rows[i].group.empty()) {
				while (j < rows.size() && rows[j].group == rows[i].group) {
					++j;
				}
			}
			const bool grouped = (j - i) > 1;
			const std::string& group = rows[i].group;
			if (havePrev && group != prevGroup) {
				separate();
			}
			havePrev = true;
			prevGroup = group;

			// Representative: active member, else the remembered flyout
			// choice, else the first member.
			const ToolMenuAction* rep = &rows[i];
			for (size_t k = i; k < j; ++k) {
				if (rows[k].isActive && rows[k].isActive()) {
					rep = &rows[k];
					break;
				}
			}
			if (grouped && !(rep->isActive && rep->isActive())) {
				const auto choice = m_toolGroupChoice.find(group);
				if (choice != m_toolGroupChoice.end()) {
					for (size_t k = i; k < j; ++k) {
						if (rows[k].id == choice->second) {
							rep = &rows[k];
							break;
						}
					}
				}
			}
			bool anyActive = false;
			for (size_t k = i; k < j; ++k) {
				anyActive = anyActive || (rows[k].isActive && rows[k].isActive());
			}

			ImGui::PushID(grouped ? group.c_str() : rows[i].id.c_str());
			const bool hit = toolButton(*rep, anyActive, grouped);
			if (grouped) {
				if (ImGui::IsItemHovered() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
					if (m_toolHoldId != group) {
						m_toolHoldId = group;
						m_toolHoldSince = ImGui::GetTime();
						m_toolHoldFired = false;
					} else if (!m_toolHoldFired && ImGui::GetTime() - m_toolHoldSince > 0.45) {
						ImGui::OpenPopup("##toolFlyout");
						m_toolHoldFired = true;
					}
				}
				if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
					ImGui::OpenPopup("##toolFlyout");
				}
				if (ImGui::BeginPopup("##toolFlyout")) {
					for (size_t k = i; k < j; ++k) {
						const auto& member = rows[k];
						std::string text = member.label;
						if (!member.icon.empty()) {
							text = member.icon + "  " + member.label;
						}
						const bool active = member.isActive && member.isActive();
						const char* chord =
							member.shortcut.empty() ? nullptr : member.shortcut.c_str();
						if (ImGui::MenuItem(text.c_str(), chord, active)) {
							m_toolGroupChoice[group] = member.id;
							if (member.action) {
								member.action();
							}
						}
					}
					ImGui::EndPopup();
				}
			}
			if (hit && !m_toolHoldFired && rep->action) {
				if (grouped) {
					m_toolGroupChoice[group] = rep->id;
				}
				rep->action();
			}
			ImGui::PopID();
			i = j;
		}
	} else {
		const auto op = m_gizmoOp;
		auto gizmoBtn = [&](const char* label, const char* icon, GizmoOp want, const char* chord) {
			ToolMenuAction row;
			row.label = label;
			row.icon = icon;
			row.shortcut = chord;
			if (toolButton(row, op == want, false)) {
				m_gizmoOp = want;
			}
		};
		gizmoBtn("Select", RAIL_ICON(ICON_FA_MOUSE_POINTER), GizmoOp::Select, "V");
		gizmoBtn("Move", RAIL_ICON(ICON_FA_ARROWS_ALT), GizmoOp::Translate, "W");
		gizmoBtn("Rotate", RAIL_ICON(ICON_FA_SYNC), GizmoOp::Rotate, "E");
		gizmoBtn("Scale", RAIL_ICON(ICON_FA_EXPAND_ARROWS_ALT), GizmoOp::Scale, "R");
	}
	{
		ToolMenuAction row;
		row.label = "Keep proportion";
		row.icon = m_uiPrefs.keepProportion ? RAIL_ICON(ICON_FA_LOCK) : RAIL_ICON(ICON_FA_UNLOCK);
		if (toolButton(row, m_uiPrefs.keepProportion, false)) {
			m_uiPrefs.keepProportion = !m_uiPrefs.keepProportion;
		}
	}
	for (const auto& accessory : m_toolRailAccessories) {
		if (!accessory.draw) {
			continue;
		}
		placeNext(btn);
		ImGui::PushID(accessory.id.c_str());
		accessory.draw(horizontal);
		ImGui::PopID();
	}
	// Clear the flyout hold only after buttons consumed it this frame, so a
	// hold-open release does not also arm the representative tool.
	if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
		m_toolHoldId.clear();
		m_toolHoldFired = false;
	}
	ImGui::PopFont();
	if (!labelled) {
		ImGui::PopStyleVar();
	}
	ImGui::PopStyleVar();
	ImGui::End();
}

void Mui::renderAllWindows() {
	// Opted in + outside Edit Mode to skip panels (clean canvas). Visibility
	// flags untouched.
	if (editModeEnabled() && !m_editMode) {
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

	if (!m_startupWorkspaceQueued) {
		m_startupWorkspaceQueued = true;
		queueStartupWorkspace();
	}

	// Workspace ini swap must also stay outside the frame. A file with
	// [Docking] is a full snapshot - drop one-shot builders so they do not
	// rebuild over it. Visibility-only presets re-seed via the named builder (Vector / Pixel /
	// ...).
	if (!m_pendingWorkspaceLoad.empty()) {
		const std::string path = m_pendingWorkspaceLoad;
		m_pendingWorkspaceLoad.clear();
		const bool hasDocking = iniFileHasDocking(path);
		ImGui::LoadIniSettingsFromDisk(path.c_str());
		if (hasDocking) {
			setDockLayoutBuilder(nullptr);
		} else {
			installWorkspaceDockSeed();
		}
		// Keep the live session file aligned with the loaded snapshot.
		if (!m_iniPath.empty()) {
			ImGui::SaveIniSettingsToDisk(m_iniPath.c_str());
		}
		spdlog::info("[rigImGui] loaded workspace ini '{}'", path);
	}

	ImGui_ImplOpenGL3_NewFrame();
	ImGui_ImplGlfw_NewFrame();
	ImGui::NewFrame();
	m_inImGuiFrame = true;

	// Drain queued MIDI before any widget submits, so mapped values land this frame.
	if (m_midiMap) {
		m_midiMap->update();
	}

	installDefaultShortcuts();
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
	m_fileDialogs.tick();
	if (m_fileDialogs.consumePinnedFoldersChanged()) {
		persistPinnedFolders();
	}
	if (m_fileDialogs.consumeViewModeChanged()) {
		persistFileBrowserView();
	}
	if (m_fileDialogs.consumeShowHiddenChanged()) {
		persistFileBrowserHidden();
	}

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
	m_fileDialogs.installDropTarget(m_window);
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
	if (!ttf.empty() && m_ttfKern.loadFromFile(ttf)) {
		spdlog::info("[rigImGui] Chrome kern table: {} pairs from {}", m_ttfKern.pairCount(), ttf);
		return;
	}
	m_ttfKern.clear();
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
	if (m_ttfKern.pairCount() > 0) {
		font->KerningFn = chromeKernFromTtf;
		font->KerningUserData = &m_ttfKern;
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
	return std::filesystem::path(AppPaths::getWorkspacesDir()) / (name + ".ini");
}

// Windows filesystems match "bruno" to "Bruno.ini", case-sensitive hosts (Pi)
// do not. Resolve to the on-disk casing so both agree on one workspace and
// the menu checkmark matches workspaceNames().
std::string resolveWorkspaceCase(const std::string& name) {
	if (name.empty()) {
		return name;
	}
	std::error_code ec;
	std::filesystem::directory_iterator it(AppPaths::getWorkspacesDir(), ec);
	if (ec) {
		return name;
	}
	for (const auto& entry : it) {
		if (!entry.is_regular_file(ec) || entry.path().extension() != ".ini") {
			continue;
		}
		const std::string stem = entry.path().stem().string();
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
	std::ifstream in(path);
	std::string line;
	while (std::getline(in, line)) {
		if (!line.empty() && line[0] == '[') {
			return true;
		}
	}
	return false;
}

bool iniFileHasDocking(const std::string& path) {
	std::ifstream in(path);
	std::string line;
	while (std::getline(in, line)) {
		if (line.rfind("[Docking]", 0) == 0) {
			return true;
		}
	}
	return false;
}
} // namespace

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
		ui->m_pendingVisibility[title] = (visible != 0);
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
		m_pendingWorkspaceLoad = workspaceIniPath(m_currentWorkspace).string();
		return;
	}
	if (workspaceFileExists(kStandardWorkspace)) {
		m_pendingWorkspaceLoad = workspaceIniPath(kStandardWorkspace).string();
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
	ImGui::SaveIniSettingsToDisk(path.string().c_str());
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
	m_pendingWorkspaceLoad = path.string();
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
	std::filesystem::directory_iterator it(AppPaths::getWorkspacesDir(), ec);
	if (ec) {
		return names;
	}
	for (const auto& entry : it) {
		if (!entry.is_regular_file(ec) || entry.path().extension() != ".ini") {
			continue;
		}
		const std::string stem = entry.path().stem().string();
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

std::shared_ptr<SlotPanel> Mui::ensureSlotPanel(const std::string& windowName,
												const std::string& category) {
	if (!m_windowManager || windowName.empty()) {
		return nullptr;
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

namespace {
constexpr const char* kEditModeStatus = "Edit Mode";
}

bool Mui::editModeEnabled() const { return m_engine && m_engine->editModeEnabled(); }

void Mui::setEditMode(bool on) {
	if (!editModeEnabled()) {
		return;
	}
	m_editMode = on;
}

void Mui::openFileDialog(const std::string& title, std::vector<std::string> filters,
						 FileDialogCallback onSelected) {
	m_fileDialogs.open(title, std::move(filters), std::move(onSelected));
}

void Mui::openFilesDialog(const std::string& title, std::vector<std::string> filters,
						  std::function<void(const std::vector<std::string>&)> onSelected) {
	m_fileDialogs.openMany(title, std::move(filters), std::move(onSelected));
}

void Mui::saveFileDialog(const std::string& title, std::vector<std::string> filters,
						 FileDialogCallback onSelected, const std::string& defaultName) {
	m_fileDialogs.save(title, std::move(filters), std::move(onSelected), defaultName);
}

void Mui::openFolderDialog(const std::string& title, FileDialogCallback onSelected,
						   const std::string& startDir) {
	m_fileDialogs.openFolder(title, std::move(onSelected), startDir);
}

void Mui::setUnclaimedFileDropHandler(
	std::function<void(const std::vector<std::string>&)> handler) {
	m_fileDialogs.setUnclaimedFileDropHandler(std::move(handler));
}

void Mui::registerFileThumbnailDecoder(const std::string& extension, FileThumbnailDecoder decoder) {
	m_fileDialogs.registerThumbnailDecoder(extension, std::move(decoder));
}

void Mui::registerFileAction(const std::string& label, std::function<void()> action,
							 const std::string& shortcut, const std::string& group) {
	for (auto& row : m_fileActions) {
		if (row.label == label && row.group == group) {
			row.shortcut = shortcut;
			row.action = std::move(action);
			return;
		}
	}
	m_fileActions.push_back(FileMenuAction{label, shortcut, group, std::move(action)});
}

void Mui::registerAppAction(const std::string& label, std::function<void()> action,
							const std::string& shortcut, const std::string& group) {
	for (auto& row : m_appActions) {
		if (row.label == label && row.group == group) {
			row.shortcut = shortcut;
			row.action = std::move(action);
			return;
		}
	}
	m_appActions.push_back(FileMenuAction{label, shortcut, group, std::move(action)});
}

void Mui::registerViewAction(const std::string& label, std::function<void()> action,
							 const std::string& shortcut, const std::string& group,
							 std::function<bool()> isChecked) {
	for (auto& row : m_viewActions) {
		if (row.label == label && row.group == group) {
			row.shortcut = shortcut;
			row.action = std::move(action);
			row.isChecked = std::move(isChecked);
			return;
		}
	}
	m_viewActions.push_back(
		FileMenuAction{label, shortcut, group, std::move(action), std::move(isChecked)});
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

void Mui::registerShortcut(const std::string& id, const std::string& label,
						   const std::string& chord, std::function<void()> action) {
	installDefaultShortcuts();
	ImGuiKey key = ImGuiKey_None;
	bool ctrl = false;
	bool shift = false;
	bool alt = false;
	parseMenuChord(chord, key, ctrl, shift, alt);
	m_shortcuts.bind({id, label, key, ctrl, shift, alt, std::move(action)});
}

void Mui::loadRecentFilesFromSettings() {
	m_recentFiles.clear();
	if (!m_engine) {
		return;
	}
	auto* settings = m_engine->getSettingsManager();
	if (!settings) {
		return;
	}
	const json j = settings->getValue("recentFiles");
	if (!j.is_array()) {
		return;
	}
	for (const auto& entry : j) {
		if (!entry.is_string()) {
			continue;
		}
		const std::string path = entry.get<std::string>();
		if (path.empty()) {
			continue;
		}
		m_recentFiles.push_back(path);
		if (static_cast<int>(m_recentFiles.size()) >= kMaxRecentFiles) {
			break;
		}
	}
}

void Mui::persistRecentFiles() {
	if (!m_engine) {
		return;
	}
	auto* settings = m_engine->getSettingsManager();
	if (!settings) {
		return;
	}
	json arr = json::array();
	for (const auto& path : m_recentFiles) {
		arr.push_back(path);
	}
	settings->setValue("recentFiles", arr);
	settings->saveToDisk();
}

void Mui::loadPinnedFoldersFromSettings() {
	if (!m_engine) {
		return;
	}
	auto* settings = m_engine->getSettingsManager();
	if (!settings) {
		return;
	}
	const json j = settings->getValue("pinnedFolders");
	if (!j.is_array()) {
		return;
	}
	std::vector<std::string> paths;
	for (const auto& entry : j) {
		if (!entry.is_string()) {
			continue;
		}
		const std::string path = entry.get<std::string>();
		if (!path.empty()) {
			paths.push_back(path);
		}
	}
	m_fileDialogs.setPinnedFolders(paths);
}

void Mui::persistPinnedFolders() {
	if (!m_engine) {
		return;
	}
	auto* settings = m_engine->getSettingsManager();
	if (!settings) {
		return;
	}
	json arr = json::array();
	for (const auto& path : m_fileDialogs.pinnedFolders()) {
		arr.push_back(path);
	}
	settings->setValue("pinnedFolders", arr);
	settings->saveToDisk();
}

std::vector<std::string> Mui::fileDialogPinnedFolders() const {
	return m_fileDialogs.pinnedFolders();
}

void Mui::setFileDialogPinnedFolders(const std::vector<std::string>& paths) {
	m_fileDialogs.setPinnedFolders(paths);
	persistPinnedFolders();
}

std::string Mui::fileDialogView() const {
	return m_fileDialogs.viewMode() == ImGui::FileBrowser::ViewMode::Icons ? "icons" : "details";
}

void Mui::setFileDialogView(const std::string& mode) {
	m_fileDialogs.setViewMode(mode == "icons" ? ImGui::FileBrowser::ViewMode::Icons
											  : ImGui::FileBrowser::ViewMode::Details);
	persistFileBrowserView();
}

void Mui::loadFileBrowserViewFromSettings() {
	if (!m_engine) {
		return;
	}
	auto* settings = m_engine->getSettingsManager();
	if (!settings) {
		return;
	}
	const json j = settings->getValue("fileBrowserView");
	if (!j.is_string()) {
		return;
	}
	const std::string mode = j.get<std::string>();
	if (mode == "icons") {
		m_fileDialogs.setViewMode(ImGui::FileBrowser::ViewMode::Icons);
	} else {
		m_fileDialogs.setViewMode(ImGui::FileBrowser::ViewMode::Details);
	}
}

void Mui::persistFileBrowserView() {
	if (!m_engine) {
		return;
	}
	auto* settings = m_engine->getSettingsManager();
	if (!settings) {
		return;
	}
	const char* mode =
		m_fileDialogs.viewMode() == ImGui::FileBrowser::ViewMode::Icons ? "icons" : "details";
	settings->setValue("fileBrowserView", mode);
	settings->saveToDisk();
}

void Mui::loadFileBrowserHiddenFromSettings() {
	if (!m_engine) {
		return;
	}
	auto* settings = m_engine->getSettingsManager();
	if (!settings) {
		return;
	}
	const json j = settings->getValue("fileBrowserShowHidden");
	if (!j.is_boolean()) {
		return;
	}
	m_fileDialogs.setShowHidden(j.get<bool>());
}

void Mui::persistFileBrowserHidden() {
	if (!m_engine) {
		return;
	}
	auto* settings = m_engine->getSettingsManager();
	if (!settings) {
		return;
	}
	settings->setValue("fileBrowserShowHidden", m_fileDialogs.showHidden());
	settings->saveToDisk();
}

void Mui::noteRecentFile(const std::string& path) {
	if (path.empty()) {
		return;
	}
	std::error_code ec;
	std::filesystem::path fp(path);
	const std::string stored = std::filesystem::weakly_canonical(fp, ec).string();
	const std::string key = ec ? path : stored;
	m_recentFiles.erase(std::remove(m_recentFiles.begin(), m_recentFiles.end(), key),
						m_recentFiles.end());
	// Also drop any non-canonical duplicate of the same path.
	if (key != path) {
		m_recentFiles.erase(std::remove(m_recentFiles.begin(), m_recentFiles.end(), path),
							m_recentFiles.end());
	}
	m_recentFiles.insert(m_recentFiles.begin(), key);
	if (static_cast<int>(m_recentFiles.size()) > kMaxRecentFiles) {
		m_recentFiles.resize(static_cast<size_t>(kMaxRecentFiles));
	}
	persistRecentFiles();
}

void Mui::clearRecentFiles() {
	if (m_recentFiles.empty()) {
		return;
	}
	m_recentFiles.clear();
	persistRecentFiles();
}

void Mui::setRecentFileOpenHandler(std::function<void(const std::string& path)> handler) {
	m_recentOpenHandler = std::move(handler);
}

void Mui::registerExportAction(const std::string& label, std::function<void()> action) {
	m_exportActions.emplace_back(label, std::move(action));
}

void Mui::addToolRailAccessory(const std::string& id, std::function<void(bool horizontal)> draw) {
	for (auto& row : m_toolRailAccessories) {
		if (row.id == id) {
			row.draw = std::move(draw);
			return;
		}
	}
	m_toolRailAccessories.push_back(ToolRailAccessory{id, std::move(draw)});
}

void Mui::removeToolRailAccessory(const std::string& id) {
	m_toolRailAccessories.erase(
		std::remove_if(m_toolRailAccessories.begin(), m_toolRailAccessories.end(),
					   [&](const ToolRailAccessory& row) { return row.id == id; }),
		m_toolRailAccessories.end());
}

void Mui::registerToolAction(const std::string& id, const std::string& label,
							 const std::string& shortcut, std::function<bool()> isActive,
							 std::function<void()> action, const std::string& icon,
							 const std::string& group) {
	for (auto& row : m_toolActions) {
		if (row.id == id) {
			row.label = label;
			row.shortcut = shortcut;
			row.icon = icon;
			row.group = group;
			row.isActive = std::move(isActive);
			row.action = std::move(action);
			return;
		}
	}
	m_toolActions.push_back(
		ToolMenuAction{id, label, shortcut, icon, group, std::move(isActive), std::move(action)});
}

void Mui::registerEditAction(const std::string& label, const std::string& shortcut,
							 std::function<bool()> isEnabled, std::function<void()> action,
							 const std::string& group) {
	for (auto& row : m_editActions) {
		if (row.label == label && row.group == group) {
			row.shortcut = shortcut;
			row.isEnabled = std::move(isEnabled);
			row.action = std::move(action);
			return;
		}
	}
	m_editActions.push_back(
		EditMenuAction{label, shortcut, group, std::move(isEnabled), std::move(action)});
}

void Mui::registerImageAction(const std::string& label, const std::string& shortcut,
							  std::function<bool()> isEnabled, std::function<void()> action,
							  const std::string& group) {
	for (auto& row : m_imageActions) {
		if (row.label == label && row.group == group) {
			row.shortcut = shortcut;
			row.isEnabled = std::move(isEnabled);
			row.action = std::move(action);
			return;
		}
	}
	m_imageActions.push_back(
		EditMenuAction{label, shortcut, group, std::move(isEnabled), std::move(action)});
}

void Mui::registerItemAction(const std::string& label, const std::string& shortcut,
							 std::function<bool()> isEnabled, std::function<void()> action,
							 const std::string& group) {
	for (auto& row : m_itemActions) {
		if (row.label == label && row.group == group) {
			row.shortcut = shortcut;
			row.isEnabled = std::move(isEnabled);
			row.action = std::move(action);
			return;
		}
	}
	m_itemActions.push_back(
		EditMenuAction{label, shortcut, group, std::move(isEnabled), std::move(action)});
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
		drawSelectedHandle2D(*m_engine->getECSManager(), hx, hy, hs, m_gizmoOp, m_undoStack);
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
						  if (m_undoStack && m_undoStack->canUndo()) {
							  m_undoStack->undo();
						  }
					  }});
	m_shortcuts.bind({"edit.redo", "Redo", ImGuiKey_Y, true, false, false, [this] {
						  if (m_undoStack && m_undoStack->canRedo()) {
							  m_undoStack->redo();
						  }
					  }});
	// Opt-in is a setup()-time call, so it is already settled by the first
	// frame.
	if (editModeEnabled()) {
		m_shortcuts.bind({"view.edit_mode", kEditModeStatus, ImGuiKey_E, true, false, false,
						  [this] { setEditMode(!m_editMode); }});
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

void Mui::ensureDefaultStatusSlots() {
	if (m_defaultStatusReady) {
		return;
	}
	m_defaultStatusReady = true;
	syncFpsChromeFromPrefs();
}

std::string Mui::fpsStatusText() const {
	const int fps = m_engine ? m_engine->getCurrentFrameRate() : 0;
	if (fps <= 0) {
		return "FPS --";
	}
	char buf[32];
	std::snprintf(buf, sizeof(buf), "FPS %d", fps);
	return buf;
}

void Mui::syncFpsChromeFromPrefs() {
	// Status-bar FPS is drawn left-aligned in renderStatusBar (menu indent).
	m_statusBar.removeSlot("fps");
}

namespace {

// ImGui marches an indeterminate bar only when the negative fraction itself changes.
float progressBarFraction(float stored) { return stored < 0.f ? -ImGui::GetTime() : stored; }

bool isLightImGuiTheme() {
	const ImVec4 bg = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
	return (0.299f * bg.x + 0.587f * bg.y + 0.114f * bg.z) > 0.5f;
}

/**
 * @brief Collapse newlines and tabs so status-bar text is always strictly one line.
 */
std::string flattenStatusLine(const std::string& raw, bool& wasMultiline) {
	wasMultiline = false;
	std::string out;
	out.reserve(raw.size());
	bool pendingBreak = false;
	bool sawContent = false;
	for (char c : raw) {
		if (c == '\r' || c == '\n') {
			if (sawContent) {
				pendingBreak = true;
			}
			continue;
		}
		if (c == '\t') {
			c = ' ';
		}
		if (pendingBreak) {
			if (c == ' ') {
				continue;
			}
			while (!out.empty() && out.back() == ' ') {
				out.pop_back();
			}
			out += " - ";
			pendingBreak = false;
			wasMultiline = true;
		}
		if (!sawContent && c == ' ') {
			continue;
		}
		sawContent = true;
		out.push_back(c);
	}
	while (!out.empty() && out.back() == ' ') {
		out.pop_back();
	}
	return out;
}

/**
 * @brief Fit single-line text into @p maxW pixels, truncating with "..." if needed.
 */
std::string fitStatusText(const std::string& line, float maxW, bool& clipped) {
	clipped = false;
	if (line.empty()) {
		return {};
	}
	if (maxW <= 0.f) {
		clipped = true;
		return {};
	}
	if (ImGui::CalcTextSize(line.c_str()).x <= maxW) {
		return line;
	}
	clipped = true;
	constexpr const char* kEllipsis = "...";
	const float ellW = ImGui::CalcTextSize(kEllipsis).x;
	if (maxW <= ellW) {
		return {};
	}
	const float budget = maxW - ellW;
	size_t lo = 0;
	size_t hi = line.size();
	while (lo < hi) {
		size_t mid = lo + (hi - lo + 1) / 2;
		while (mid > lo && (static_cast<unsigned char>(line[mid]) & 0xC0u) == 0x80u) {
			--mid;
		}
		if (mid == lo) {
			break;
		}
		if (ImGui::CalcTextSize(line.c_str(), line.c_str() + mid).x <= budget) {
			lo = mid;
		} else {
			hi = mid - 1;
		}
	}
	while (lo > 0 && (static_cast<unsigned char>(line[lo]) & 0xC0u) == 0x80u) {
		--lo;
	}
	while (lo > 0 && line[lo - 1] == ' ') {
		--lo;
	}
	if (lo == 0) {
		return {};
	}
	return line.substr(0, lo) + kEllipsis;
}

ImVec4 statusTextColor(StatusTone tone, bool light) {
	switch (tone) {
	case StatusTone::Muted:
		return ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
	case StatusTone::Success:
		return light ? ImVec4(0.12f, 0.48f, 0.20f, 1.f) : ImVec4(0.38f, 0.85f, 0.46f, 1.f);
	case StatusTone::Warning:
		return light ? ImVec4(0.76f, 0.42f, 0.04f, 1.f) : ImVec4(0.95f, 0.65f, 0.20f, 1.f);
	case StatusTone::Error:
		return light ? ImVec4(0.74f, 0.16f, 0.14f, 1.f) : ImVec4(0.95f, 0.36f, 0.32f, 1.f);
	case StatusTone::Normal:
	default:
		return ImGui::GetStyleColorVec4(ImGuiCol_Text);
	}
}

bool statusButtonPalette(StatusTone tone, ImVec4& normal, ImVec4& hovered, ImVec4& active) {
	switch (tone) {
	case StatusTone::Success:
		normal = ImVec4(0.22f, 0.55f, 0.28f, 1.f);
		hovered = ImVec4(0.28f, 0.66f, 0.34f, 1.f);
		active = ImVec4(0.16f, 0.42f, 0.20f, 1.f);
		return true;
	case StatusTone::Warning:
		normal = ImVec4(0.76f, 0.46f, 0.10f, 1.f);
		hovered = ImVec4(0.86f, 0.54f, 0.16f, 1.f);
		active = ImVec4(0.62f, 0.36f, 0.07f, 1.f);
		return true;
	case StatusTone::Error:
		normal = ImVec4(0.72f, 0.22f, 0.18f, 1.f);
		hovered = ImVec4(0.85f, 0.30f, 0.24f, 1.f);
		active = ImVec4(0.58f, 0.16f, 0.12f, 1.f);
		return true;
	case StatusTone::Normal:
	case StatusTone::Muted:
	default:
		return false;
	}
}

void drawStatusTooltip(const std::string& text) {
	if (text.empty()) {
		return;
	}
	ImGui::BeginTooltip();
	const float wrapW = std::min(uiPx(480.f), ImGui::GetMainViewport()->WorkSize.x * 0.6f);
	ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + wrapW);
	ImGui::TextUnformatted(text.c_str());
	ImGui::PopTextWrapPos();
	ImGui::EndTooltip();
}

} // namespace

void Mui::drawProgressInStatusBar(float& cursorX, float maxX, float textY, float ctrlY,
								  float ctrlH) {
	if (!m_progress.useStatusBar()) {
		return;
	}
	const Progress::Snapshot snap = m_progress.snapshot();
	if (!snap.visible) {
		return;
	}

	const float gap = uiPx(10.f);
	if (cursorX + uiPx(80.f) >= maxX) {
		return;
	}

	bool ignored = false;
	const std::string title = flattenStatusLine(snap.title, ignored);
	const std::string label = flattenStatusLine(snap.label, ignored);

	if (!title.empty()) {
		const float titleMax = std::max(0.f, maxX - cursorX - uiPx(90.f));
		bool clipped = false;
		const std::string shown = fitStatusText(title, titleMax, clipped);
		if (!shown.empty()) {
			ImGui::SetCursorPos(ImVec2(cursorX, textY));
			ImGui::TextUnformatted(shown.c_str());
			cursorX += ImGui::CalcTextSize(shown.c_str()).x + gap;
		}
	}

	const bool showCancel = snap.cancelable && snap.active;
	const float cancelPadX = uiPx(8.f);
	const float cancelW =
		showCancel ? (ImGui::CalcTextSize("Cancel").x + cancelPadX * 2.f + gap) : 0.f;
	const float availAfterTitle = std::max(0.f, maxX - cursorX - cancelW);
	if (availAfterTitle < uiPx(48.f)) {
		return;
	}

	const float barW = std::min(availAfterTitle, std::max(uiPx(120.f), availAfterTitle * 0.45f));
	ImGui::SetCursorPos(ImVec2(cursorX, ctrlY));
	ImGui::ProgressBar(progressBarFraction(snap.progress), ImVec2(barW, ctrlH), "");
	cursorX += barW + gap;

	if (!label.empty() && cursorX < maxX - cancelW) {
		bool clipped = false;
		const std::string shown = fitStatusText(label, maxX - cancelW - cursorX, clipped);
		if (!shown.empty()) {
			ImGui::SetCursorPos(ImVec2(cursorX, textY));
			ImGui::TextUnformatted(shown.c_str());
			if ((clipped || ignored) && ImGui::IsItemHovered()) {
				drawStatusTooltip(snap.label);
			}
			cursorX += ImGui::CalcTextSize(shown.c_str()).x + gap;
		}
	}

	if (showCancel && cursorX < maxX) {
		const float w =
			std::min(ImGui::CalcTextSize("Cancel").x + cancelPadX * 2.f, maxX - cursorX);
		ImGui::SetCursorPos(ImVec2(cursorX, ctrlY));
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(cancelPadX, 0.f));
		if (ImGui::Button("Cancel##rigProgressStatus", ImVec2(w, ctrlH))) {
			m_progress.requestCancel();
		}
		ImGui::PopStyleVar();
		cursorX += w + gap;
	}
}

void Mui::renderProgressFloating() {
	if (m_progress.useStatusBar()) {
		return;
	}
	const Progress::Snapshot snap = m_progress.snapshot();
	if (!snap.visible) {
		return;
	}

	ImGuiViewport* vp = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f),
							ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	// Fixed width so shorter step labels do not shrink the window each tick.
	ImGui::SetNextWindowSize(ImVec2(420.f, 0.f), ImGuiCond_Appearing);
	ImGui::SetNextWindowSizeConstraints(ImVec2(420.f, 0.f), ImVec2(420.f, FLT_MAX));

	const ImGuiWindowFlags flags = ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoCollapse |
								   ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_AlwaysAutoResize;
	bool open = true;
	if (!ImGui::Begin("Progress###rigProgressFloat", &open, flags)) {
		ImGui::End();
		return;
	}
	if (!open) {
		m_progress.hide();
		ImGui::End();
		return;
	}

	ImGui::TextUnformatted(snap.title.c_str());
	ImGui::ProgressBar(progressBarFraction(snap.progress), ImVec2(-1.f, 0.f));
	ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 400.f);
	ImGui::TextWrapped("%s", snap.label.c_str());
	ImGui::PopTextWrapPos();

	if (snap.cancelable && snap.active) {
		if (ImGui::Button("Cancel##rigProgressFloat", ImVec2(-1.f, 0.f))) {
			m_progress.requestCancel();
		}
	}
	ImGui::End();
}

void Mui::renderStatusBar() {
	if (!statusBarVisible()) {
		return;
	}
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	const float h = (m_statusBarHeight > 0.f) ? m_statusBarHeight : ImGui::GetFrameHeight();
	ImVec2 pos = viewport->WorkPos;
	pos.y += viewport->WorkSize.y - h;
	ImGuiWindowClass wc;
	wc.ParentViewportId = viewport->ID;
	ImGui::SetNextWindowClass(&wc);
	ImGui::SetNextWindowViewport(viewport->ID);
	ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
	ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x, h), ImGuiCond_Always);
	ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
							 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
							 ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing |
							 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

	const ImGuiStyle& style = ImGui::GetStyle();
	const float padX = chromeBarPadX();
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(padX, 0.f));
	if (ImGui::Begin("##rigImGuiStatusBar", nullptr, flags)) {
		// Same stroke as BeginMainMenuBar bottom edge (ImGuiCol_Border / FrameBorderSize).
		{
			const ImVec2 p = ImGui::GetWindowPos();
			const float borderSz = (style.FrameBorderSize > 0.f) ? style.FrameBorderSize : 1.f;
			ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y),
												ImVec2(p.x + ImGui::GetWindowWidth(), p.y),
												ImGui::GetColorU32(ImGuiCol_Border), borderSz);
		}

		const bool lightTheme = isLightImGuiTheme();
		const float lineH = ImGui::GetTextLineHeight();
		const float textY = std::floor(std::max(1.f, (h - lineH) * 0.5f));
		const float ctrlH = std::max(lineH + 2.f, h - 4.f);
		const float ctrlY = std::floor(std::max(1.f, (h - ctrlH) * 0.5f));
		const float btnPadX = uiPx(8.f);
		const float slotGap = style.ItemSpacing.x;
		const float sectionGap = uiPx(12.f);
		const float contentLeft = padX;
		const float contentRight = ImGui::GetWindowContentRegionMax().x;
		const float totalAvail = std::max(0.f, contentRight - contentLeft);

		// Resolve right-side structured slots once for this frame.
		struct ResolvedSlot {
			const StatusSlot* src = nullptr;
			std::string raw;
			std::string single;
			bool wasMultiline = false;
			StatusTone tone = StatusTone::Normal;
			bool isButton = false;
			bool enabled = true;
			bool fixedWidth = false;
			float width = 0.f;
		};
		std::vector<ResolvedSlot> resolved;
		resolved.reserve(m_statusBar.slots().size());
		for (const auto& slot : m_statusBar.slots()) {
			ResolvedSlot r;
			r.src = &slot;
			r.raw = slot.text ? slot.text() : std::string{};
			r.single = flattenStatusLine(r.raw, r.wasMultiline);
			if (r.single.empty()) {
				continue;
			}
			r.tone = slot.tone ? slot.tone() : StatusTone::Normal;
			r.isButton = static_cast<bool>(slot.onClick);
			r.enabled = (!r.isButton || !slot.enabled) ? true : slot.enabled();
			r.fixedWidth = slot.width > 0.f;
			const float naturalW =
				ImGui::CalcTextSize(r.single.c_str()).x + (r.isButton ? btnPadX * 2.f : 0.f);
			r.width = r.fixedWidth ? slot.width : naturalW;
			resolved.push_back(std::move(r));
		}

		const std::string fpsText = (fpsDisplayMode() == 0) ? fpsStatusText() : std::string{};
		const bool showProgress = m_progress.useStatusBar() && m_progress.snapshot().visible;
		float leftReserve = 0.f;
		if (!fpsText.empty()) {
			leftReserve += ImGui::CalcTextSize(fpsText.c_str()).x;
		}
		if (m_editMode) {
			if (leftReserve > 0.f) {
				leftReserve += sectionGap;
			}
			leftReserve += ImGui::CalcTextSize(kEditModeStatus).x;
		}
		if (showProgress) {
			leftReserve += (leftReserve > 0.f ? sectionGap : 0.f) + uiPx(180.f);
		} else if (!m_statusBar.left().empty()) {
			leftReserve += (leftReserve > 0.f ? sectionGap : 0.f) + uiPx(96.f);
		}

		auto sumRight = [&]() {
			float total = 0.f;
			for (size_t i = 0; i < resolved.size(); ++i) {
				total += resolved[i].width;
				if (i + 1 < resolved.size()) {
					total += slotGap;
				}
			}
			return total;
		};

		// Keep action buttons and left chrome readable on narrow viewports by shrinking
		// flexible text slots first, then fixed text slots if still over budget.
		const float rightBudget =
			std::max(0.f, totalAvail - (leftReserve > 0.f ? leftReserve + sectionGap : 0.f));
		float rightTotal = sumRight();
		if (rightTotal > rightBudget && !resolved.empty()) {
			float excess = rightTotal - rightBudget;
			auto shrinkPass = [&](bool fixedTextPass) {
				float flexSum = 0.f;
				const float minSlotW = uiPx(40.f);
				for (const auto& r : resolved) {
					if (!r.isButton && r.fixedWidth == fixedTextPass && r.width > minSlotW) {
						flexSum += r.width - minSlotW;
					}
				}
				if (flexSum <= 0.f || excess <= 0.f) {
					return;
				}
				const float take = std::min(excess, flexSum);
				for (auto& r : resolved) {
					if (!r.isButton && r.fixedWidth == fixedTextPass && r.width > minSlotW) {
						const float avail = r.width - minSlotW;
						r.width -= take * (avail / flexSum);
					}
				}
				excess -= take;
			};
			shrinkPass(false);
			shrinkPass(true);
			rightTotal = sumRight();
		}

		const float rightStartX = std::max(contentLeft, contentRight - rightTotal);
		const float leftMaxX =
			(rightTotal > 0.f) ? std::max(contentLeft, rightStartX - sectionGap) : contentRight;

		// Left side: FPS, Edit Mode, single-line status text, inline progress bar.
		float cursorX = contentLeft;
		auto advanceLeft = [&](float w) { cursorX += w + sectionGap; };

		if (!fpsText.empty() && cursorX < leftMaxX) {
			bool clipped = false;
			const std::string shown = fitStatusText(fpsText, leftMaxX - cursorX, clipped);
			if (!shown.empty()) {
				ImGui::SetCursorPos(ImVec2(cursorX, textY));
				ImGui::TextUnformatted(shown.c_str());
				advanceLeft(ImGui::CalcTextSize(shown.c_str()).x);
			}
		}
		if (m_editMode && cursorX < leftMaxX) {
			bool clipped = false;
			const std::string shown = fitStatusText(kEditModeStatus, leftMaxX - cursorX, clipped);
			if (!shown.empty()) {
				ImGui::SetCursorPos(ImVec2(cursorX, textY));
				ImGui::TextUnformatted(shown.c_str());
				advanceLeft(ImGui::CalcTextSize(shown.c_str()).x);
			}
		}
		if (!m_statusBar.left().empty() && cursorX < leftMaxX) {
			bool wasMultiline = false;
			const std::string single = flattenStatusLine(m_statusBar.left(), wasMultiline);
			const float textMax =
				showProgress ? std::max(0.f, (leftMaxX - cursorX) * 0.45f) : (leftMaxX - cursorX);
			bool clipped = false;
			const std::string shown = fitStatusText(single, textMax, clipped);
			if (!shown.empty()) {
				ImGui::SetCursorPos(ImVec2(cursorX, textY));
				ImGui::TextUnformatted(shown.c_str());
				if ((clipped || wasMultiline) && ImGui::IsItemHovered()) {
					drawStatusTooltip(m_statusBar.left());
				}
				advanceLeft(ImGui::CalcTextSize(shown.c_str()).x);
			}
		}
		if (showProgress && cursorX < leftMaxX) {
			drawProgressInStatusBar(cursorX, leftMaxX, textY, ctrlY, ctrlH);
		}

		// Right side: structured single-line slots owned and styled by Mui.
		float slotX = rightStartX;
		for (const auto& r : resolved) {
			if (slotX >= contentRight) {
				break;
			}
			const float drawW = std::min(r.width, contentRight - slotX);
			if (drawW <= 1.f) {
				slotX += r.width + slotGap;
				continue;
			}
			ImGui::PushID(r.src->id.c_str());
			if (r.isButton) {
				ImGui::SetCursorPos(ImVec2(slotX, ctrlY));
				ImGui::BeginDisabled(!r.enabled);
				ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(btnPadX, 0.f));
				ImVec4 cNorm, cHov, cAct;
				const bool tinted = statusButtonPalette(r.tone, cNorm, cHov, cAct);
				if (tinted) {
					ImGui::PushStyleColor(ImGuiCol_Button, cNorm);
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, cHov);
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, cAct);
					ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f, 1.f, 1.f, 1.f));
				}
				bool clipped = false;
				const std::string label =
					fitStatusText(r.single, std::max(0.f, drawW - btnPadX * 2.f), clipped);
				const std::string& shown = label.empty() ? r.single : label;
				if (ImGui::Button(shown.c_str(), ImVec2(drawW, ctrlH))) {
					r.src->onClick();
				}
				if (tinted) {
					ImGui::PopStyleColor(4);
				}
				ImGui::PopStyleVar();
				ImGui::EndDisabled();
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
					std::string tip = r.src->tooltip ? r.src->tooltip() : std::string{};
					if ((clipped || r.wasMultiline) && tip.empty()) {
						tip = r.raw;
					}
					drawStatusTooltip(tip);
				}
			} else {
				bool clipped = false;
				const std::string shown = fitStatusText(r.single, drawW, clipped);
				if (!shown.empty()) {
					ImGui::SetCursorPos(ImVec2(slotX, textY));
					const ImVec4 col = statusTextColor(r.tone, lightTheme);
					ImGui::PushStyleColor(ImGuiCol_Text, col);
					ImGui::TextUnformatted(shown.c_str());
					ImGui::PopStyleColor();
					if (ImGui::IsItemHovered()) {
						std::string tip = r.src->tooltip ? r.src->tooltip() : std::string{};
						if (clipped || r.wasMultiline) {
							if (tip.empty()) {
								tip = r.raw;
							} else if (tip != r.raw) {
								tip = r.raw + "\n\n" + tip;
							}
						}
						drawStatusTooltip(tip);
					}
				}
			}
			ImGui::PopID();
			slotX += r.width + slotGap;
		}
	}
	ImGui::End();
	ImGui::PopStyleVar(3);
}

} // namespace rigkit
