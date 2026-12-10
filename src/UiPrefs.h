#pragma once

#include <functional>
#include <string>
#include <vector>

#include "core/IMui.h"
#include "ecs/PropertyReflection.h"
#include "ImGuiStyleKit.h"
#include "Rulers.h"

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

} // namespace rigkit
