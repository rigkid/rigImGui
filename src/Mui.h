#pragma once

#include <deque>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/IMui.h"
#include "core/json.h"
#include "core/util/Progress.h"
#include "core/util/View2D.h"
#include "ecs/PropertyReflection.h"
#include "FileDialogs.h"
#include "HostMenuBar.h"
#include "ImGuiStyleKit.h"
#include "MWindow.h"
#include "PanelIds.h"
#include "Rulers.h"
#include "ShortcutManager.h"
#include "SlotPanel.h"
#include "StatusBar.h"
#include "TtfKern.h"
#include "rigGui.h"

struct GLFWwindow;
struct ImFontAtlas;
struct ImGuiContext;
class ImMidiMapper;
struct ImGuiSettingsHandler;
struct ImGuiTextBuffer;

namespace rigkit {
class RigKitEngine;
class UndoStack;
namespace ecs {
class SEvent;
}
} // namespace rigkit

namespace rigkit {

struct Notification {
	std::string message;
	NotificationType type;
	float timeRemaining;
};

struct Modal {
	std::string title;
	std::string message;
	NotificationType type;
	std::function<void()> onOk;
	bool open = true;
};

/** @brief Built-in host panels created on demand by Mui::addHostPanel. */
enum class HostPanel {
	Log,
	Windows,
	Debug,
	Properties,
	Entities,
	Scene,
	Layers,
	Viewport,
	Shortcuts,
	Theme,
	Preferences,
	MidiMap
};

/// Pack-owned preference POD (registered on MSettings as "rigImGui.ui" / label "Interface").
struct UiPrefs {
	int theme = 0;		   // ImGuiTheme as int (0=Dark, 1=Light)
	std::string themeFile; // empty = base only; else color-scheme JSON
						   // (user/themes or data/themes)
	float hueShift = 0.f;  ///< Turns added to theme colors after the scheme loads. 0 leaves them.
	std::string fontFile;  // empty = Inter Variable (or Roboto); else TTF under data/fonts
	float fontSize = 16.0f;
	float fontWeight = 400.f;  ///< OpenType wght (100-900). Needs a variable font + FreeType.
	bool chromeKerning = true; ///< Pair kerning on chrome labels (TTF `kern` or setChromeKernFn)
	bool confirmQuit = false;
	float notificationSeconds = 3.0f;
	float notificationWidth = 320.f;				 ///< logical px; clamped 160-600, scaled by DPI
	int rulerUnit = static_cast<int>(RulerUnit::Mm); // default mm for plotter hosts
	float rulerThickness = 18.f;
	bool rulerMinorTicks = true;
	float rulerMajorPx = 50.f; ///< target pixels between major ticks
	bool progressUseStatusBar = true;
	float progressAutoHideSeconds = 2.0f;
	bool showStatusBar = true;
	/// 0 = Status Bar, 1 = Menu Bar, 2 = Off
	int fpsDisplay = 0;
	/// ImGui multi-viewport: drag panels into their own OS windows. Desktop only.
	bool detachableWindows = true;
	/// Corner drags keep the starting aspect. Shift still does this for one gesture.
	bool keepProportion = false;
	/// Icon-only glyph in 1x pixels. Buttons match the interface font first;
	/// this only raises them. A thinner strip scales that button down.
	float toolIconSize = 16.f;

	std::vector<sProp> GetProperties() {
		static constexpr const char* kThemeNames[] = {
			"Dark",
			"Light",
		};
		static constexpr const char* kFpsDisplayNames[] = {
			"Status Bar",
			"Menu Bar",
			"Off",
		};
		static_assert(sizeof(kThemeNames) / sizeof(kThemeNames[0]) == kImGuiThemeCount);
		static_assert(sizeof(kRulerUnitNames) / sizeof(kRulerUnitNames[0]) == kRulerUnitCount);
		return {
			{0, "Theme", EPT_ENUM, &theme, kThemeNames, kImGuiThemeCount},
			{1, "Theme File", EPT_STRING, &themeFile},
			{18, "Hue Shift", EPT_FLOAT, &hueShift},
			{2, "Font File", EPT_STRING, &fontFile},
			{3, "Font Size", EPT_FLOAT, &fontSize},
			{16, "Font Weight", EPT_FLOAT, &fontWeight},
			{15, "Chrome Kerning", EPT_BOOL, &chromeKerning},
			{4, "Confirm Quit", EPT_BOOL, &confirmQuit},
			{5, "Notification Seconds", EPT_FLOAT, &notificationSeconds},
			{14, "Notification Width", EPT_FLOAT, &notificationWidth},
			{6, "Ruler Unit", EPT_ENUM, &rulerUnit, kRulerUnitNames, kRulerUnitCount},
			{7, "Ruler Thickness", EPT_FLOAT, &rulerThickness},
			{8, "Ruler Minor Ticks", EPT_BOOL, &rulerMinorTicks},
			{9, "Ruler Major Spacing (px)", EPT_FLOAT, &rulerMajorPx},
			{10, "Progress In Status Bar", EPT_BOOL, &progressUseStatusBar},
			{11, "Progress Auto-Hide Seconds", EPT_FLOAT, &progressAutoHideSeconds},
			{12, "Show Status Bar", EPT_BOOL, &showStatusBar},
			{13, "FPS Display", EPT_ENUM, &fpsDisplay, kFpsDisplayNames, 3},
#if !defined(RIGKIT_GLES)
			{17, "Detachable Windows", EPT_BOOL, &detachableWindows},
#endif
			{19, "Keep Proportion", EPT_BOOL, &keepProportion},
			{20, "Tool Icon Size", EPT_FLOAT, &toolIconSize},
		};
	}
};

/// rigImGui IMui fulfillment - default RigKit UI pack.
/// Themes/fonts/style extras: ImGuiStyleKit.
class Mui : public IMui {
  public:
	/** @brief Alias of pack thumbnail types (see ThumbnailCache.h). */
	using FileThumbnailPixels = rigkit::FileThumbnailPixels;
	using FileThumbnailDecoder = rigkit::FileThumbnailDecoder;
	using FileDialogCallback = gui::FileDialogCallback;

	/** @brief Gizmo op (Select V, Move W, Rotate E, Scale R). ImGui chrome only. */
	enum class GizmoOp { Select, Translate, Rotate, Scale };

	/**
	 * @brief One character on the monitor grid (character-grid chrome).
	 * @details `x,y` is the cell top-left in window pixels, Y down. `w,h` is the cell.
	 */
	struct MonitorGlyph {
		char32_t ch = 0;
		float x = 0.f;
		float y = 0.f;
		float w = 0.f;
		float h = 0.f;
	};

	Mui();
	~Mui() override;

	void init() override;
	void shutdown() override;
	void handleInput() override;
	void render() override;
	void setRigKitEngine(RigKitEngine* engine) override;

	const char* chromeId() const override { return "imgui"; }

	RigKitEngine* getRigKitEngine() const override { return m_engine; }

	/// Shared toolkit-free UI shell (commands, active context, surface backend).
	gui::GuiShell& shell() { return *m_shell; }
	const gui::GuiShell& shell() const { return *m_shell; }

	/// Active document domain/id driving domain-scoped SlotPanels, tool rail, and menus.
	void setActiveContext(const std::string& domain, uint64_t docId = 0);
	const std::string& activeContextDomain() const { return m_shell->activeContext().domain; }
	uint64_t activeContextDocId() const { return m_shell->activeContext().docId; }

	void setWindowVisibility(const std::string& windowName, bool visible) override;
	void setWindowVisibilityAll(bool visible) override;
	bool getWindowVisibility(const std::string& windowName) const override;
	std::vector<std::string> getAllWindowNames() const override;

	MWindow* getWindowManager();
	const MWindow* getWindowManager() const;

	void initImGui();
	void shutdownImGui();
	void setupDockspace();
	void renderAllWindows();
	void renderToolRail();

	void setImGuiTheme(ImGuiTheme theme);
	ImGuiTheme getImGuiTheme() const { return m_currentTheme; }
	/// Save / load custom theme JSON. Relative paths resolve under AppPaths::getThemesDir().
	bool saveCurrentTheme(const std::string& path, bool notify = true);
	bool loadTheme(const std::string& path, bool notify = true);
	/// Apply UiPrefs theme enum + optional themeFile / font settings.
	/// Font atlas rebuild is deferred until the next frame (safe mid-UI).
	void applyUiPrefs();
	/// Reload body font (+ icons) from UiPrefs. Defers if a frame is open.
	bool reloadFonts();
	/// Bind pair kerning on the body ImFont (TTF `kern` or setChromeKernFn).
	void bindChromeKerning();
	void loadChromeKernTable();

	/**
	 * @brief Save the current dock layout and window visibility as a named workspace.
	 * @details Workspaces are snapshots stored as `<name>.ini` under
	 * AppPaths::getWorkspacesDir() (ImGui dock tree plus `[RigVisibility]`).
	 * They are explicit presets: startup restores the session autosave
	 * (`imgui.ini`); a named workspace only seeds the first session, before
	 * any autosave exists. Names match files on disk case-insensitively so
	 * Windows and Pi agree on one file per name.
	 * @param notify When true, show a success/error notification.
	 * @return False when the name is invalid or the file could not be written.
	 */
	bool saveWorkspace(const std::string& name, bool notify = true);
	/**
	 * @brief Apply a saved workspace at the next frame boundary.
	 * @details Restores dock layout and, when the file has `[RigVisibility]`,
	 * hides every registered window then shows only those marked visible.
	 * Files without `[Docking]` keep that visibility swap and run the
	 * workspace dock seed registered via `setWorkspaceDockBuilder`.
	 * @param notify When true, warn if the workspace file is missing.
	 * @return False when the name is invalid or no such workspace exists.
	 */
	bool loadWorkspace(const std::string& name, bool notify = true);
	/// Remove a saved workspace. `Standard` and session `imgui` cannot be deleted.
	bool deleteWorkspace(const std::string& name);
	/// Active workspace name; empty when the session layout is unnamed.
	std::string currentWorkspace() const { return m_currentWorkspace; }
	/// Saved workspace names, sorted (session `imgui.ini` excluded).
	std::vector<std::string> workspaceNames() const;
	/// Built-in default workspace name (seeded once from the first settled layout).
	static constexpr const char* kStandardWorkspace = "Standard";

	/**
	 * @brief Create (if needed) and show one built-in host panel.
	 * @details Idempotent. Does not install a dock layout - call
	 * setFirstRunHostDockLayout / setDockLayoutBuilder separately when needed.
	 */
	void addHostPanel(HostPanel panel);
	/** @brief Create and show several host panels. */
	void addHostPanels(std::initializer_list<HostPanel> panels);
	/**
	 * @brief Create every host panel at sketch defaults.
	 * @details Installs first-run dock layout only when no builder is set and
	 * `Standard.ini` is missing (seed path). Later launches restore the
	 * session autosave instead.
	 */
	void addAllHostPanels();

	/// Ensure Preferences exists and show it (File to Preferences...).
	void showPreferences();

	/**
	 * @brief Show a transient notification in the host chrome.
	 * @param message Body text (wrapped to Notification Width).
	 * @param type Severity tint.
	 * @param duration Seconds visible; negative uses UiPrefs::notificationSeconds.
	 */
	void showNotification(const std::string& message,
						  NotificationType type = NotificationType::Info, float duration = -1.f);
	void showModal(const std::string& title, const std::string& message,
				   NotificationType type = NotificationType::Info,
				   std::function<void()> onOk = nullptr);

	/** @brief Help to About - RigKit version, app identity, loaded packs. */
	void showAbout();

	/**
	 * @brief When true, dock central node shows the GL framebuffer (plot bed).
	 * @details Maps to ImGuiDockNodeFlags_PassthruCentralNode.
	 */
	void setDockPassthroughCentral(bool enabled) override { m_dockPassthroughCentral = enabled; }
	bool dockPassthroughCentral() const override { return m_dockPassthroughCentral; }

	/**
	 * @brief ImGui dock node id of the central node (0 until DockSpace builds it).
	 * @details Updated each frame by setupDockspace() before renderAllWindows().
	 */
	ImGuiID centralDockNodeId() const { return m_centralDockNodeId; }

	/**
	 * @brief Build default docks once before DockSpace submits (same GetID scope).
	 * @details Called each frame until the builder clears itself / no-ops. Packs
	 * that need an OF-style first layout register here from setup().
	 */
	void setDockLayoutBuilder(std::function<void(ImGuiID dockspaceId)> fn) {
		m_dockLayoutBuilder = std::move(fn);
	}

	/**
	 * @brief Dock seed for a named workspace.
	 * @details Used when `loadWorkspace` applies an ini that has no `[Docking]`
	 * tree - visibility-only presets still get a correct first layout. Pass an
	 * empty function to remove a seed. Names match workspace files
	 * case-sensitively after `resolveWorkspaceCase`.
	 */
	void setWorkspaceDockBuilder(std::string name, std::function<void(ImGuiID dockspaceId)> fn) {
		if (name.empty()) {
			return;
		}
		if (!fn) {
			m_workspaceDockBuilders.erase(name);
			return;
		}
		m_workspaceDockBuilders[std::move(name)] = std::move(fn);
	}

	/**
	 * @brief One-shot host dock layout used to seed `Standard.ini` when missing.
	 * @details No-ops when a dock split already exists (restored ini / prior seed).
	 * @param extraRightWindows Optional titles docked with Properties on the right.
	 * Call after those windows exist.
	 */
	void setFirstRunHostDockLayout(std::vector<std::string> extraRightWindows = {});

	/// Window title/id of the shared host tool rail (`renderToolRail`).
	static constexpr const char* kToolRailWindowName = panel::kToolbar;

	/**
	 * @brief Create (if needed) a basic host `SlotPanel` identified by @p windowName.
	 * @details Use canonical IDs from `PanelIds.h` (e.g. `panel::kBrushes`,
	 * `panel::kBrushSettings`, `panel::kLibrary`). Does not change visibility if
	 * the window already exists.
	 */
	std::shared_ptr<SlotPanel> ensureSlotPanel(const std::string& windowName,
											   const std::string& category = "Tools");
	/**
	 * @brief Register a pack drawer into a basic host `SlotPanel`.
	 * @details Creates the `SlotPanel` on demand if missing. One available slot
	 * draws directly; two or more slots become tabs inside the same window.
	 * Re-registering the same `slot.id` replaces the entry.
	 */
	void registerPanelSlot(const std::string& windowName, PanelSlot slot,
						   const std::string& category = "Tools");
	/** @brief Remove a pack drawer from a basic host `SlotPanel`. */
	void unregisterPanelSlot(const std::string& windowName, const std::string& slotId);

	/**
	 * @brief Dock the host tool rail into @p nodeId with its tab bar hidden.
	 * @details Call inside a DockBuilder pass before `DockBuilderFinish` so the
	 * first frame and seeded `Standard.ini` start with the tab bar collapsed
	 * while keeping `AutoHideTabBar` active for later user re-docking.
	 */
	static void dockToolRail(ImGuiID nodeId);

	void setUndoStack(UndoStack* stack) { m_shell->commands().setUndoStack(stack); }
	UndoStack* undoStack() const { return m_shell->commands().undoStack(); }

	void setEditMode(bool enabled);
	bool editMode() const { return m_shell->commands().editMode(); }

	/// Reads the engine's opt-in flag - Mui keeps no copy.
	bool editModeEnabled() const;

	void openFileDialog(const std::string& title, std::vector<std::string> filters,
						FileDialogCallback onSelected);
	/**
	 * @brief Open dialog that can return more than one file.
	 * @details Ctrl+click, Shift+click, and Ctrl+A. Save and folder dialogs stay
	 * single-path. Cancel runs no callback. Lives on Mui: a second chrome is not
	 * expected to grow a multi-path dialog.
	 */
	void openFilesDialog(const std::string& title, std::vector<std::string> filters,
						 std::function<void(const std::vector<std::string>&)> onSelected);
	void saveFileDialog(const std::string& title, std::vector<std::string> filters,
						FileDialogCallback onSelected, const std::string& defaultName = {});
	void openFolderDialog(const std::string& title, FileDialogCallback onSelected,
						  const std::string& startDir = {});
	/**
	 * @brief Files dropped on the window while no file dialog is open.
	 * @details The open dialog still takes a drop when it is showing. Paths
	 * match Open. An empty handler clears it.
	 */
	void
	setUnclaimedFileDropHandler(std::function<void(const std::vector<std::string>& paths)> handler);
	std::vector<std::string> fileDialogPinnedFolders() const;
	void setFileDialogPinnedFolders(const std::vector<std::string>& paths);
	std::string fileDialogView() const;
	void setFileDialogView(const std::string& mode);
	/**
	 * @brief Register a CPU decoder for file-browser Icons (e.g. `.svg`).
	 * @details Extension is case-insensitive. Re-register replaces. Not on IMui.
	 */
	void registerFileThumbnailDecoder(const std::string& extension, FileThumbnailDecoder decoder);

	void registerFileAction(const std::string& label, std::function<void()> action,
							const std::string& shortcut = {}, const std::string& group = {});
	void registerFileAction(const std::string& label, std::function<void()> action,
							const std::string& shortcut, const std::string& group,
							const std::string& contextDomain);
	void registerAppAction(const std::string& label, std::function<void()> action,
						   const std::string& shortcut = {}, const std::string& group = {});
	void registerAppAction(const std::string& label, std::function<void()> action,
						   const std::string& shortcut, const std::string& group,
						   const std::string& contextDomain);
	void noteRecentFile(const std::string& path);
	void clearRecentFiles();
	void setRecentFileOpenHandler(std::function<void(const std::string& path)> handler);
	void registerExportAction(const std::string& label, std::function<void()> action);
	void registerToolAction(const std::string& id, const std::string& label,
							const std::string& shortcut, std::function<bool()> isActive,
							std::function<void()> action, const std::string& icon = {},
							const std::string& group = {});
	void registerToolAction(const std::string& id, const std::string& label,
							const std::string& shortcut, std::function<bool()> isActive,
							std::function<void()> action, const std::string& icon,
							const std::string& group, const std::string& contextDomain);

	/**
	 * @brief Extra widget on the tool rail, same row as the tool buttons.
	 * @details @p horizontal is true when the rail is wider than it is tall.
	 * The same @p id replaces a previous accessory. Does not draw tools.
	 */
	void addToolRailAccessory(const std::string& id, std::function<void(bool horizontal)> draw,
							  const std::string& contextDomain = {});
	void removeToolRailAccessory(const std::string& id);
	void registerEditAction(const std::string& label, const std::string& shortcut,
							std::function<bool()> isEnabled, std::function<void()> action,
							const std::string& group = {});
	void registerEditAction(const std::string& label, const std::string& shortcut,
							std::function<bool()> isEnabled, std::function<void()> action,
							const std::string& group, const std::string& contextDomain);
	/**
	 * @brief Register an Image menu row (e.g. Image Size). Not on IMui.
	 * @details Top-level Image menu appears only when at least one row is registered.
	 */
	void registerImageAction(const std::string& label, const std::string& shortcut,
							 std::function<bool()> isEnabled, std::function<void()> action,
							 const std::string& group = {}, const std::string& contextDomain = {});
	/**
	 * @brief Register an Item menu row (e.g. Duplicate). Not on IMui.
	 * @details Top-level Item menu appears only when at least one row is registered.
	 */
	void registerItemAction(const std::string& label, const std::string& shortcut,
							std::function<bool()> isEnabled, std::function<void()> action,
							const std::string& group = {}, const std::string& contextDomain = {});
	void registerViewAction(const std::string& label, std::function<void()> action,
							const std::string& shortcut = {}, const std::string& group = {},
							std::function<bool()> isChecked = {});
	void registerViewAction(const std::string& label, std::function<void()> action,
							const std::string& shortcut, const std::string& group,
							std::function<bool()> isChecked, const std::string& contextDomain);
	void registerShortcut(const std::string& id, const std::string& label, const std::string& chord,
						  std::function<void()> action);
	/**
	 * @brief Gizmo op for the tool rail / 2D handles. Not on IMui.
	 * @details Toolbar rail rows show when Edit Mode is on or a gizmo drawer is set.
	 */
	void setGizmoOp(GizmoOp op) { m_gizmoOp = op; }
	GizmoOp gizmoOp() const { return m_gizmoOp; }

	/**
	 * @brief Extra font-atlas hooks registered by the host.
	 * @details Called during font load / reload, before the atlas is used.
	 * Multiple packs may register; order is FIFO.
	 */
	void registerFontAtlasHook(std::function<void(ImFontAtlas& atlas)> hook);

	/**
	 * @brief Extra advance (pixels at `sizePx`) for a chrome label pair.
	 * @details 0 = no kern. Bind VarFont `GetKernTablePairPx` /
	 * `GetGposPairExtraPx` here. Absent = TTF `kern` table when present.
	 * ImGui-only — not on `IMui`.
	 */
	using ChromeKernFn = float (*)(unsigned left, unsigned right, float sizePx, void* user);

	void setChromeKerning(bool enabled);
	bool chromeKerning() const { return m_uiPrefs.chromeKerning; }
	void setChromeKernFn(ChromeKernFn fn, void* user);
	/** @brief Loaded `kern` pairs, or 0 when using a custom fn / none. */
	int chromeKernPairCount() const { return m_ttfKern.pairCount(); }

	Progress* progress() override { return &m_progress; }

	/**
	 * @brief Shared MIDI mapper owned by the host, or nullptr before the ImGui context exists.
	 * @details Created in initImGui() so its widget value callback is installed on the
	 * live context; Mui::render() calls update(), drawStatus() and flushTwoWay() once
	 * per frame. Apps feed it with pushCC()/pushNoteOn() from their MIDI backend and
	 * configure output, persistence and editor extras on it. The host opens no MIDI
	 * device and saves no mapping file - both stay with the app.
	 */
	ImMidiMapper* midiMap() { return m_midiMap.get(); }

	/**
	 * @brief Optional About dialog intro (Help to About). Not on IMui.
	 * @details Empty keeps the host blurb; non-empty replaces the intro block.
	 */
	void setAboutIntro(std::string text) { m_shell->commands().setAboutIntro(std::move(text)); }
	const std::string& aboutIntro() const { return m_shell->commands().aboutIntro(); }

	/**
	 * @brief Copy non-space monitor cells into @p out, up to @p cap.
	 * @return How many glyphs were written. 0 for this ImGui chrome (not a cell grid).
	 */
	int copyMonitorGlyphs(MonitorGlyph* out, int cap) const {
		(void)out;
		(void)cap;
		return 0;
	}

	/**
	 * @brief Extra Preferences sections (ImGui draw; not MSettings persistence).
	 * @details Use for project-scoped UI that should appear under App >
	 * Preferences without writing rigkit_settings.json. A non-empty @p group
	 * nests the drawer as a collapsing header inside that group's page
	 * instead of adding a sidebar entry.
	 */
	void registerPreferencesDrawer(const std::string& id, const std::string& label,
								   std::function<void()> draw, const std::string& group = {});
	void unregisterPreferencesDrawer(const std::string& id);
	struct PreferencesDrawer {
		std::string id;
		std::string label;
		std::function<void()> draw;
		std::string group;
	};
	const std::vector<PreferencesDrawer>& preferencesDrawers() const {
		return m_preferencesDrawers;
	}

	/**
	 * @brief Host-scoped modal drawers rendered once per frame in renderModals().
	 * @details Use for app/pack modals triggered from menus or status actions so
	 * they never piggyback on the status bar or borrow its zero padding.
	 */
	void registerModalDrawer(const std::string& id, std::function<void()> draw);
	void unregisterModalDrawer(const std::string& id);

	/** @brief Optional per-frame gizmo draw (apps wire MeshGizmo here). */
	void
	setGizmoDrawer(std::function<void(float x, float y, float w, float h, GizmoOp op)> drawer) {
		m_gizmoDrawer = std::move(drawer);
	}

	/**
	 * @brief Window-client rect of the empty central dock (GL bed) when valid.
	 * @details Subtracts main viewport origin so coords match GLFW cursor space.
	 */
	bool centralViewRect(float& outX, float& outY, float& outW, float& outH) const override;

	/**
	 * @brief Draw on the GL bed during UI render (after dock layout).
	 * @details Callback gets the bed rect in ImGui screen space. Returns a
	 * non-zero id; 0 is none.
	 */
	int addViewportOverlay(std::function<void(float x, float y, float w, float h)> draw);
	void removeViewportOverlay(int id);

	ShortcutManager& shortcuts() { return m_shortcuts; }
	const ShortcutManager& shortcuts() const { return m_shortcuts; }
	StatusBar& statusBar() { return m_statusBar; }
	const StatusBar& statusBar() const { return m_statusBar; }

	/**
	 * @brief Optional right-aligned status text in the host main menu bar.
	 * @details Called each frame while the menu bar is open. Empty string hides it.
	 */
	void setMenuBarRightStatus(std::function<std::string()> text) {
		m_menuBarRightStatus = std::move(text);
	}
	const std::function<std::string()>& menuBarRightStatus() const { return m_menuBarRightStatus; }

	bool rulersVisible() const { return m_rulersVisible; }
	void setRulersVisible(bool v) { m_rulersVisible = v; }
	bool handles2DVisible() const { return m_handles2D; }
	void setHandles2DVisible(bool v) { m_handles2D = v; }

	/** @brief Rulers and 2D handles. A bound content view or Edit Mode. */
	bool view2DChrome() const { return editModeEnabled() || m_contentView != nullptr; }
	/** @brief Select / Move / Rotate / Scale. Edit Mode or a gizmo drawer. */
	bool gizmoChrome() const { return editModeEnabled() || static_cast<bool>(m_gizmoDrawer); }

	bool toolRailVisible() const { return m_toolRailOpen; }
	void setToolRailVisible(bool v) { m_toolRailOpen = v; }

	/**
	 * @brief Bind the central bed's View2D so host rulers / 2D handles match the sheet.
	 * @details Pass the live view each frame (or a stable pointer). @p contentUnit is
	 * the page unit (`"in"`, `"mm"`, `"cm"`, `"px"`). Null view falls back to CAD cm.
	 */
	void setContentView(const View2D* view, const char* contentUnit = "px") {
		m_contentView = view;
		m_contentUnit = (contentUnit && contentUnit[0]) ? contentUnit : "px";
	}
	const View2D* contentView() const { return m_contentView; }

	/** @brief Queue a full-window PNG export after this frame's UI present. */
	void requestExportPng();

	using FileMenuAction = gui::MenuAction;
	using ToolMenuAction = gui::ToolAction;
	using EditMenuAction = gui::EditAction;

	const std::vector<FileMenuAction>& fileActions() const {
		return m_shell->commands().fileActions();
	}
	const std::vector<FileMenuAction>& appActions() const {
		return m_shell->commands().appActions();
	}
	const std::vector<FileMenuAction>& viewActions() const {
		return m_shell->commands().viewActions();
	}
	const std::vector<ToolMenuAction>& toolActions() const {
		return m_shell->commands().toolActions();
	}
	const std::vector<EditMenuAction>& editActions() const {
		return m_shell->commands().editActions();
	}
	const std::vector<EditMenuAction>& imageActions() const {
		return m_shell->commands().imageActions();
	}
	const std::vector<EditMenuAction>& itemActions() const {
		return m_shell->commands().itemActions();
	}
	const std::vector<std::string>& recentFiles() const {
		return m_shell->commands().recentFiles();
	}
	const std::function<void(const std::string&)>& recentFileOpenHandler() const {
		return m_shell->commands().recentFileOpenHandler();
	}

	/**
	 * @brief Let the app answer the Quit menu item (for example to ask about unsaved work).
	 * @details With a handler set, Quit calls it instead of closing the window; the handler
	 * closes the window itself once quitting is fine. Does not intercept the window X or
	 * Alt+F4 - those are the app's to catch through the window close callback.
	 */
	void setQuitHandler(std::function<void()> handler) {
		m_shell->commands().setQuitHandler(std::move(handler));
	}
	const std::function<void()>& quitHandler() const { return m_shell->commands().quitHandler(); }

	/**
	 * @brief Extra rows at the end of the View menu, drawn while that menu is open.
	 * @details The host lists things that change per frame (scripts, plates).
	 */
	void setViewMenuExtra(std::function<void()> draw) { m_viewMenuExtra = std::move(draw); }
	const std::function<void()>& viewMenuExtra() const { return m_viewMenuExtra; }

	const std::vector<std::pair<std::string, std::function<void()>>>& exportActions() const {
		return m_shell->commands().exportActions();
	}

	UiPrefs& uiPrefs() { return m_uiPrefs; }
	const UiPrefs& uiPrefs() const { return m_uiPrefs; }
	float dpiScale() const { return m_dpiScale; }

	/** @brief Engine frame rate for status bar / menu bar chrome. */
	std::string fpsStatusText() const;

  private:
	void renderNotifications();
	void renderModals();
	void renderAbout();
	void renderStatusBar();
	void renderProgressFloating();
	void drawProgressInStatusBar(float& cursorX, float maxX, float textY, float ctrlY, float ctrlH);
	void renderMainViewOverlays();
	void tickNotifications(float dt);
	void applyDpiStyle();
	void syncViewportsFromPrefs();
	void installDefaultShortcuts();
	void ensureDefaultStatusSlots();
	void syncFpsChromeFromPrefs();
	void flushExportPng();
	void syncProgressFromPrefs();
	void loadRecentFilesFromSettings();
	void persistRecentFiles();
	void loadPinnedFoldersFromSettings();
	void persistPinnedFolders();
	void loadFileBrowserViewFromSettings();
	void persistFileBrowserView();
	void loadFileBrowserHiddenFromSettings();
	void persistFileBrowserHidden();
	void bindShellSurfaceBackend();
	void syncShellShortcuts();
	bool loadWorkspaceIniWithAliases(const std::string& path);
	void persistCurrentWorkspace();
	void registerVisibilitySettingsHandler();
	void queueStartupWorkspace();
	void applyPendingWindowVisibility();
	void maybeSeedStandardWorkspace();
	static bool workspaceFileExists(const std::string& name);

	static void RigVisibility_ClearAll(ImGuiContext* ctx, ImGuiSettingsHandler* handler);
	static void RigVisibility_ReadInit(ImGuiContext* ctx, ImGuiSettingsHandler* handler);
	static void* RigVisibility_ReadOpen(ImGuiContext* ctx, ImGuiSettingsHandler* handler,
										const char* name);
	static void RigVisibility_ReadLine(ImGuiContext* ctx, ImGuiSettingsHandler* handler,
									   void* entry, const char* line);
	static void RigVisibility_ApplyAll(ImGuiContext* ctx, ImGuiSettingsHandler* handler);
	static void RigVisibility_WriteAll(ImGuiContext* ctx, ImGuiSettingsHandler* handler,
									   ImGuiTextBuffer* out_buf);

	static const char* hostPanelTitle(HostPanel panel);
	std::shared_ptr<ImGuiPanel> ensureHostPanel(HostPanel panel);
	bool statusBarVisible() const { return m_uiPrefs.showStatusBar; }
	/// 0 Status Bar, 1 Menu Bar, 2 Off
	int fpsDisplayMode() const {
		return (m_uiPrefs.fpsDisplay < 0 || m_uiPrefs.fpsDisplay > 2) ? 0 : m_uiPrefs.fpsDisplay;
	}

	RigKitEngine* m_engine = nullptr;
	std::shared_ptr<gui::GuiShell> m_shell;
	size_t m_syncedShellShortcuts = 0;
	std::unique_ptr<MWindow> m_windowManager;
	std::unique_ptr<HostMenuBar> m_menuBar;
	GLFWwindow* m_window = nullptr;
	ImGuiTheme m_currentTheme = ImGuiTheme::Dark;
	std::string m_currentWorkspace;		///< Active workspace name; empty = unnamed
	std::string m_pendingWorkspaceLoad; ///< Ini path applied before next NewFrame
	std::string m_iniPath;				///< Stable storage for io.IniFilename pointer
	std::unordered_map<std::string, bool> m_pendingVisibility; ///< From [RigVisibility]
	bool m_rigVisibilitySectionSeen = false; ///< Set while parsing a RigVisibility block
	bool m_applyPendingVisibility = false;	 ///< Apply hide-all / show-listed after LoadIni
	bool m_startupWorkspaceQueued = false;	 ///< First-frame session/preset restore ran
	bool m_standardSeedAttempted = false;	 ///< One-shot Standard.ini creation

	std::deque<Notification> m_notifications;
	std::deque<Modal> m_modals;
	bool m_aboutOpen = false;

	std::unique_ptr<ImMidiMapper>
		m_midiMap; ///< Created with the ImGui context, reset before DestroyContext.
	ShortcutManager m_shortcuts;
	StatusBar m_statusBar;
	Progress m_progress;
	std::function<std::string()> m_menuBarRightStatus;
	FileDialogs m_fileDialogs;
	bool m_defaultShortcutsReady = false;
	bool m_defaultStatusReady = false;
	bool m_rulersVisible = false;
	bool m_handles2D = true;
	bool m_toolRailOpen = true;
	std::string m_toolHoldId;	  ///< Rail button currently held toward a flyout.
	double m_toolHoldSince = 0.0; ///< ImGui time the hold started.
	bool m_toolHoldFired = false; ///< Flyout already opened for this hold.
	/// Last flyout member chosen per group (group -> tool id); rail click re-arms it.
	std::unordered_map<std::string, std::string> m_toolGroupChoice;
	const View2D* m_contentView = nullptr;
	std::string m_contentUnit = "px";
	bool m_exportPngPending = false;
	GizmoOp m_gizmoOp = GizmoOp::Select;
	std::function<void(float, float, float, float, GizmoOp)> m_gizmoDrawer;
	struct ViewportOverlay {
		int id = 0;
		std::function<void(float, float, float, float)> draw;
	};
	std::vector<ViewportOverlay> m_viewportOverlays;
	int m_nextViewportOverlay = 1;
	struct ToolRailAccessory {
		std::string id;
		std::function<void(bool horizontal)> draw;
		std::string contextDomain;
	};
	std::vector<ToolRailAccessory> m_toolRailAccessories;
	std::vector<PreferencesDrawer> m_preferencesDrawers;
	struct ModalDrawer {
		std::string id;
		std::function<void()> draw;
	};
	std::vector<ModalDrawer> m_modalDrawers;
	std::function<void()> m_viewMenuExtra;
	static constexpr int kMaxRecentFiles = 10;

	void installWorkspaceDockSeed();
	bool hasActiveToolRail() const;

	bool m_imguiReady = false;
	bool m_dockPassthroughCentral = false;
	bool m_inImGuiFrame = false;
	bool m_pendingFontReload = false;
	std::function<void(ImGuiID)> m_dockLayoutBuilder;
	std::unordered_map<std::string, std::function<void(ImGuiID)>> m_workspaceDockBuilders;
	ImGuiID m_dockspaceId = 0;
	ImGuiID m_centralDockNodeId = 0;
	float m_centralX = 0.f;
	float m_centralY = 0.f;
	float m_centralW = 0.f;
	float m_centralH = 0.f;
	bool m_centralValid = false;
	float m_dpiScale = 1.f;
	float m_statusBarHeight = 0.f;
	UiPrefs m_uiPrefs;
	std::string m_appliedFontFile;
	float m_appliedFontSize = -1.f;
	float m_appliedFontWeight = -1.f;
	TtfKern m_ttfKern;
	ChromeKernFn m_chromeKernFn = nullptr;
	void* m_chromeKernUser = nullptr;
	std::vector<std::function<void(ImFontAtlas&)>> m_fontAtlasHooks;
};

} // namespace rigkit
