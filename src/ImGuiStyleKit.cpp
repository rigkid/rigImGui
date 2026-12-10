#include "ImGuiStyleKit.h"

#include "imgui.h"
#include "core/util/AppPaths.h"
#include "fontRobotoRegular.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <spdlog/spdlog.h>
#include <unordered_map>
#include <vector>

#ifdef IMGUI_ENABLE_FREETYPE
#include <ft2build.h>
#include "imgui_freetype.h"
#include "imgui_internal.h"
#include FT_FREETYPE_H
#include <freetype/ftmm.h>
#endif

#if __has_include("IconsFontAwesome5.h")
#include "IconsFontAwesome5.h"
#define RIGIMGUI_HAS_ICON_HEADERS 1
#else
#define RIGIMGUI_HAS_ICON_HEADERS 0
#endif

namespace rigkit {
namespace ImGuiStyleKit {
namespace {

void applyBaseMetrics() {
	ImGuiStyle& style = ImGui::GetStyle();
	style.WindowPadding = ImVec2(10.0f, 10.0f);
	style.FramePadding = ImVec2(8.0f, 5.0f);
	style.CellPadding = ImVec2(6.0f, 3.0f);
	style.ItemSpacing = ImVec2(8.0f, 6.0f);
	style.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
	style.TouchExtraPadding = ImVec2(0.0f, 0.0f);
	style.IndentSpacing = 9.0f; // half an AnchorPad cell (18)
	style.ScrollbarSize = 14.0f;
	style.GrabMinSize = 10.0f;

	style.WindowBorderSize = 1.0f;
	style.ChildBorderSize = 1.0f;
	style.PopupBorderSize = 1.0f;
	// Frame border keeps InputText / Combo visible when FrameBg is close to
	// WindowBg or PopupBg (file dialogs, dark theme).
	style.FrameBorderSize = 1.0f;
	style.TabBorderSize = 0.0f;

	style.WindowRounding = 5.0f;
	style.ChildRounding = 4.0f;
	style.FrameRounding = 3.0f;
	style.PopupRounding = 4.0f;
	style.ScrollbarRounding = 6.0f;
	style.GrabRounding = 3.0f;
	style.TabRounding = 3.0f;

	style.WindowTitleAlign = ImVec2(0.02f, 0.5f);
	style.ButtonTextAlign = ImVec2(0.5f, 0.5f);
	style.SelectableTextAlign = ImVec2(0.0f, 0.0f);
	style.DisplaySafeAreaPadding = ImVec2(4.0f, 4.0f);
}

void applyDarkColors() {
	ImGuiStyle& style = ImGui::GetStyle();
	ImVec4* c = style.Colors;

	const ImVec4 bg(0.12f, 0.13f, 0.15f, 1.00f);
	const ImVec4 bg2(0.16f, 0.17f, 0.20f, 1.00f);
	const ImVec4 bg3(0.20f, 0.22f, 0.26f, 1.00f);
	const ImVec4 fg(0.92f, 0.93f, 0.94f, 1.00f);
	const ImVec4 muted(0.55f, 0.58f, 0.62f, 1.00f);
	const ImVec4 accent(0.30f, 0.72f, 0.68f, 1.00f);
	const ImVec4 accentHi(0.40f, 0.82f, 0.76f, 1.00f);
	const ImVec4 accentDim(0.22f, 0.48f, 0.46f, 1.00f);

	c[ImGuiCol_Text] = fg;
	c[ImGuiCol_TextDisabled] = muted;
	c[ImGuiCol_WindowBg] = bg;
	c[ImGuiCol_ChildBg] = ImVec4(bg.x, bg.y, bg.z, 0.00f);
	c[ImGuiCol_PopupBg] = bg;
	c[ImGuiCol_Border] = ImVec4(0.28f, 0.30f, 0.34f, 0.70f);
	c[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
	c[ImGuiCol_FrameBg] = bg2;
	c[ImGuiCol_FrameBgHovered] = bg3;
	c[ImGuiCol_FrameBgActive] = ImVec4(0.24f, 0.28f, 0.32f, 1.00f);
	c[ImGuiCol_TitleBg] = ImVec4(0.09f, 0.10f, 0.11f, 1.00f);
	c[ImGuiCol_TitleBgActive] = ImVec4(0.14f, 0.18f, 0.18f, 1.00f);
	c[ImGuiCol_TitleBgCollapsed] = ImVec4(0.09f, 0.10f, 0.11f, 0.75f);
	c[ImGuiCol_MenuBarBg] = ImVec4(0.10f, 0.11f, 0.13f, 1.00f);
	c[ImGuiCol_ScrollbarBg] = ImVec4(0.10f, 0.11f, 0.12f, 0.60f);
	c[ImGuiCol_ScrollbarGrab] = ImVec4(0.35f, 0.38f, 0.42f, 1.00f);
	c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.42f, 0.46f, 0.50f, 1.00f);
	c[ImGuiCol_ScrollbarGrabActive] = accent;
	c[ImGuiCol_CheckMark] = accent;
	c[ImGuiCol_SliderGrab] = accentDim;
	c[ImGuiCol_SliderGrabActive] = accent;
	c[ImGuiCol_Button] = bg3;
	c[ImGuiCol_ButtonHovered] = ImVec4(0.26f, 0.40f, 0.40f, 1.00f);
	c[ImGuiCol_ButtonActive] = accentDim;
	c[ImGuiCol_Header] = ImVec4(0.22f, 0.32f, 0.32f, 0.70f);
	c[ImGuiCol_HeaderHovered] = ImVec4(0.28f, 0.42f, 0.40f, 0.85f);
	c[ImGuiCol_HeaderActive] = accentDim;
	c[ImGuiCol_Separator] = ImVec4(0.30f, 0.32f, 0.36f, 0.60f);
	c[ImGuiCol_SeparatorHovered] = accent;
	c[ImGuiCol_SeparatorActive] = accentHi;
	c[ImGuiCol_ResizeGrip] = ImVec4(0.30f, 0.32f, 0.36f, 0.40f);
	c[ImGuiCol_ResizeGripHovered] = accent;
	c[ImGuiCol_ResizeGripActive] = accentHi;
	c[ImGuiCol_Tab] = bg2;
	c[ImGuiCol_TabHovered] = ImVec4(0.28f, 0.42f, 0.40f, 0.90f);
	c[ImGuiCol_TabActive] = ImVec4(0.22f, 0.34f, 0.33f, 1.00f);
	c[ImGuiCol_TabUnfocused] = bg;
	c[ImGuiCol_TabUnfocusedActive] = bg2;
	c[ImGuiCol_DockingPreview] = ImVec4(accent.x, accent.y, accent.z, 0.40f);
	c[ImGuiCol_DockingEmptyBg] = ImVec4(0.10f, 0.11f, 0.12f, 1.00f);
	c[ImGuiCol_PlotLines] = accentHi;
	c[ImGuiCol_PlotLinesHovered] = accent;
	c[ImGuiCol_PlotHistogram] = accentDim;
	c[ImGuiCol_PlotHistogramHovered] = accent;
	c[ImGuiCol_TableHeaderBg] = bg2;
	c[ImGuiCol_TableBorderStrong] = ImVec4(0.28f, 0.30f, 0.34f, 1.00f);
	c[ImGuiCol_TableBorderLight] = ImVec4(0.22f, 0.24f, 0.28f, 1.00f);
	c[ImGuiCol_TableRowBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
	c[ImGuiCol_TableRowBgAlt] = ImVec4(1.00f, 1.00f, 1.00f, 0.03f);
	c[ImGuiCol_TextSelectedBg] = ImVec4(accent.x, accent.y, accent.z, 0.35f);
	c[ImGuiCol_DragDropTarget] = accentHi;
	c[ImGuiCol_NavHighlight] = accent;
	c[ImGuiCol_NavWindowingHighlight] = ImVec4(1.00f, 1.00f, 1.00f, 0.70f);
	c[ImGuiCol_NavWindowingDimBg] = ImVec4(0.20f, 0.20f, 0.20f, 0.20f);
	c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.08f, 0.08f, 0.10f, 0.55f);
}

void applyLightColors() {
	ImGuiStyle& style = ImGui::GetStyle();
	ImVec4* c = style.Colors;

	const ImVec4 bg(0.94f, 0.95f, 0.96f, 1.00f);
	const ImVec4 panel(1.00f, 1.00f, 1.00f, 1.00f);
	const ImVec4 text(0.14f, 0.16f, 0.18f, 1.00f);
	const ImVec4 muted(0.48f, 0.50f, 0.54f, 1.00f);
	const ImVec4 accent(0.12f, 0.52f, 0.50f, 1.00f);
	const ImVec4 accentHi(0.16f, 0.62f, 0.58f, 1.00f);

	c[ImGuiCol_Text] = text;
	c[ImGuiCol_TextDisabled] = muted;
	c[ImGuiCol_WindowBg] = panel;
	c[ImGuiCol_ChildBg] = ImVec4(bg.x, bg.y, bg.z, 0.00f);
	c[ImGuiCol_PopupBg] = panel;
	c[ImGuiCol_Border] = ImVec4(0.78f, 0.80f, 0.84f, 1.00f);
	c[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
	c[ImGuiCol_FrameBg] = bg;
	c[ImGuiCol_FrameBgHovered] = ImVec4(0.88f, 0.92f, 0.92f, 1.00f);
	c[ImGuiCol_FrameBgActive] = ImVec4(0.82f, 0.90f, 0.89f, 1.00f);
	c[ImGuiCol_TitleBg] = ImVec4(0.90f, 0.92f, 0.93f, 1.00f);
	c[ImGuiCol_TitleBgActive] = ImVec4(0.78f, 0.88f, 0.86f, 1.00f);
	c[ImGuiCol_TitleBgCollapsed] = bg;
	c[ImGuiCol_MenuBarBg] = ImVec4(0.92f, 0.93f, 0.94f, 1.00f);
	c[ImGuiCol_ScrollbarBg] = bg;
	c[ImGuiCol_ScrollbarGrab] = ImVec4(0.70f, 0.74f, 0.78f, 1.00f);
	c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.60f, 0.66f, 0.70f, 1.00f);
	c[ImGuiCol_ScrollbarGrabActive] = accent;
	c[ImGuiCol_CheckMark] = accent;
	c[ImGuiCol_SliderGrab] = accent;
	c[ImGuiCol_SliderGrabActive] = accentHi;
	c[ImGuiCol_Button] = ImVec4(0.88f, 0.91f, 0.92f, 1.00f);
	c[ImGuiCol_ButtonHovered] = ImVec4(0.78f, 0.90f, 0.88f, 1.00f);
	c[ImGuiCol_ButtonActive] = accentHi;
	c[ImGuiCol_Header] = ImVec4(0.82f, 0.90f, 0.89f, 1.00f);
	c[ImGuiCol_HeaderHovered] = ImVec4(0.74f, 0.88f, 0.86f, 1.00f);
	c[ImGuiCol_HeaderActive] = accent;
	c[ImGuiCol_Separator] = ImVec4(0.78f, 0.80f, 0.84f, 1.00f);
	c[ImGuiCol_SeparatorHovered] = accent;
	c[ImGuiCol_SeparatorActive] = accentHi;
	c[ImGuiCol_ResizeGrip] = ImVec4(0.70f, 0.74f, 0.78f, 0.40f);
	c[ImGuiCol_ResizeGripHovered] = accent;
	c[ImGuiCol_ResizeGripActive] = accentHi;
	c[ImGuiCol_Tab] = bg;
	c[ImGuiCol_TabHovered] = ImVec4(0.74f, 0.88f, 0.86f, 1.00f);
	c[ImGuiCol_TabActive] = panel;
	c[ImGuiCol_TabUnfocused] = bg;
	c[ImGuiCol_TabUnfocusedActive] = panel;
	c[ImGuiCol_DockingPreview] = ImVec4(accent.x, accent.y, accent.z, 0.35f);
	c[ImGuiCol_DockingEmptyBg] = bg;
	c[ImGuiCol_PlotLines] = accent;
	c[ImGuiCol_PlotHistogram] = accentHi;
	c[ImGuiCol_TableHeaderBg] = bg;
	c[ImGuiCol_TableBorderStrong] = ImVec4(0.78f, 0.80f, 0.84f, 1.00f);
	c[ImGuiCol_TableBorderLight] = ImVec4(0.86f, 0.88f, 0.90f, 1.00f);
	c[ImGuiCol_TextSelectedBg] = ImVec4(accent.x, accent.y, accent.z, 0.28f);
	c[ImGuiCol_DragDropTarget] = accentHi;
	c[ImGuiCol_NavHighlight] = accent;
	c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.20f, 0.20f, 0.22f, 0.35f);
}

#ifdef IMGUI_ENABLE_FREETYPE
float g_uiFontWeight = 400.f;
ImFontLoader g_weightLoader{};
bool g_weightLoaderReady = false;

struct FtFaceView {
	FT_Face FtFace;
};

struct FtLibView {
	FT_Library Library;
};

bool fontSrcInitWght(ImFontAtlas* atlas, ImFontConfig* src) {
	const ImFontLoader* base = ImGuiFreeType::GetFontLoader();
	if (!base || !base->FontSrcInit || !base->FontSrcInit(atlas, src)) {
		return false;
	}
	if (src->MergeMode || !src->FontLoaderData || !atlas->FontLoaderData) {
		return true;
	}
	FT_Face ft = static_cast<FtFaceView*>(src->FontLoaderData)->FtFace;
	FT_Library lib = static_cast<FtLibView*>(atlas->FontLoaderData)->Library;
	if (!ft || !lib) {
		return true;
	}
	FT_MM_Var* mm = nullptr;
	if (FT_Get_MM_Var(ft, &mm) != 0 || !mm) {
		return true;
	}
	std::vector<FT_Fixed> coords(mm->num_axis);
	if (FT_Get_Var_Design_Coordinates(ft, mm->num_axis, coords.data()) != 0) {
		for (FT_UInt i = 0; i < mm->num_axis; ++i) {
			coords[i] = mm->axis[i].def;
		}
	}
	bool haveWght = false;
	for (FT_UInt i = 0; i < mm->num_axis; ++i) {
		if (mm->axis[i].tag != FT_MAKE_TAG('w', 'g', 'h', 't')) {
			continue;
		}
		float w = g_uiFontWeight;
		const float mn = static_cast<float>(mm->axis[i].minimum) / 65536.f;
		const float mx = static_cast<float>(mm->axis[i].maximum) / 65536.f;
		w = std::clamp(w, mn, mx);
		coords[i] = static_cast<FT_Fixed>(w * 65536.f);
		haveWght = true;
	}
	if (haveWght) {
		FT_Set_Var_Design_Coordinates(ft, mm->num_axis, coords.data());
	}
	FT_Done_MM_Var(lib, mm);
	return true;
}

void bindWeightLoader(ImFontAtlas* atlas, float weight) {
	g_uiFontWeight = std::clamp(weight, 100.f, 900.f);
	const ImFontLoader* base = ImGuiFreeType::GetFontLoader();
	if (!base || !atlas) {
		return;
	}
	if (!g_weightLoaderReady) {
		g_weightLoader = *base;
		g_weightLoader.FontSrcInit = fontSrcInitWght;
		g_weightLoaderReady = true;
	}
	atlas->SetFontLoader(&g_weightLoader);
}

#endif

std::filesystem::path canonicalOrNormal(const std::filesystem::path& p) {
	std::error_code ec;
	const std::filesystem::path resolved = std::filesystem::weakly_canonical(p, ec);
	if (!ec && !resolved.empty()) {
		return resolved;
	}
	return p.lexically_normal();
}

std::filesystem::path findFontFile(const std::string& fontsSearchDir, const char* fileName) {
	namespace fs = std::filesystem;
	std::vector<fs::path> candidates;
	if (!fontsSearchDir.empty()) {
		candidates.emplace_back(AppPaths::toPath(fontsSearchDir) / fileName);
	}
	candidates.emplace_back(fs::path("packs/rigImGui/fonts") / fileName);
	candidates.emplace_back(fs::path("assets/fonts") / fileName);
	for (const auto& p : candidates) {
		std::error_code ec;
		if (fs::is_regular_file(p, ec)) {
			return canonicalOrNormal(p);
		}
	}
	return {};
}

std::vector<std::filesystem::path> themeSearchDirs() {
	namespace fs = std::filesystem;
	std::vector<fs::path> dirs;
	dirs.emplace_back(AppPaths::toPath(AppPaths::getThemesDir()));
	dirs.emplace_back(AppPaths::toPath(AppPaths::joinPath(AppPaths::getDataDir(), "themes")));
	dirs.emplace_back("packs/rigImGui/themes");
	return dirs;
}

bool isThemeJson(const std::filesystem::path& p) {
	auto e = AppPaths::fromPath(p.extension());
	for (char& c : e) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return e == ".json";
}

void fillThemeMeta(ThemeFile& t, const json& j) {
	auto take = [&](const char* key, std::string& dst) {
		if (j.contains(key) && j[key].is_string()) {
			dst = j[key].get<std::string>();
		}
	};
	take("name", t.name);
	take("credit", t.credit);
	take("source", t.source);
	take("license", t.license);
}

ThemeFile makeThemeFile(const std::filesystem::path& p, bool shipped) {
	ThemeFile t;
	t.fileName = AppPaths::fromPath(p.filename());
	t.path = AppPaths::fromPath(canonicalOrNormal(p));
	t.name = AppPaths::fromPath(p.stem());
	t.shipped = shipped;
	std::ifstream in(p);
	if (in.is_open()) {
		try {
			json j;
			in >> j;
			if (j.is_object()) {
				fillThemeMeta(t, j);
			}
		} catch (const std::exception&) {
		}
	}
	if (t.name.empty()) {
		t.name = t.fileName;
	}
	return t;
}

} // namespace

void applyStyleExtras(ImGuiTheme theme) {
	applyBaseMetrics();
	if (theme == ImGuiTheme::Light) {
		ImGuiStyle& style = ImGui::GetStyle();
		style.FrameBorderSize = 1.0f;
		style.WindowRounding = 4.0f;
	}
}

void applyTheme(ImGuiTheme theme) {
	if (theme == ImGuiTheme::Light) {
		ImGui::StyleColorsLight();
		applyLightColors();
	} else {
		ImGui::StyleColorsDark();
		applyDarkColors();
	}
	applyStyleExtras(theme);
}

void shiftStyleHue(ImGuiStyle& style, float turns) {
	if (turns == 0.f) {
		return;
	}
	turns -= std::floor(turns);
	if (turns == 0.f) {
		return;
	}
	for (int i = 0; i < ImGuiCol_COUNT; ++i) {
		ImVec4& col = style.Colors[i];
		float h = 0.f, s = 0.f, v = 0.f;
		ImGui::ColorConvertRGBtoHSV(col.x, col.y, col.z, h, s, v);
		h += turns;
		if (h >= 1.f) {
			h -= 1.f;
		}
		ImGui::ColorConvertHSVtoRGB(h, s, v, col.x, col.y, col.z);
	}
}

void migrateLegacyTheme(int& theme, std::string& themeFile) {
	std::string fileName = themeFile;
	const auto slash = fileName.find_last_of("/\\");
	if (slash != std::string::npos) {
		fileName = fileName.substr(slash + 1);
	}
	for (char& c : fileName) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	if (fileName == "corporate.json" || fileName == "enemy-mouse.json") {
		themeFile.clear();
	}
	if (theme < 2) {
		return;
	}
	if (themeFile.empty() && (theme == 3 || theme == 4)) {
		themeFile = "dracula.json";
	}
	theme = 0;
}

std::vector<ThemeFile> listThemeFiles() {
	namespace fs = std::filesystem;
	std::unordered_map<std::string, ThemeFile> byName;
	const auto dirs = themeSearchDirs();
	for (int i = static_cast<int>(dirs.size()) - 1; i >= 0; --i) {
		const bool shipped = (i != 0);
		std::error_code ec;
		if (!fs::is_directory(dirs[static_cast<size_t>(i)], ec)) {
			continue;
		}
		for (const auto& ent : fs::directory_iterator(dirs[static_cast<size_t>(i)], ec)) {
			if (!ent.is_regular_file(ec) || !isThemeJson(ent.path())) {
				continue;
			}
			ThemeFile t = makeThemeFile(ent.path(), shipped);
			byName[t.fileName] = std::move(t);
		}
	}
	std::vector<ThemeFile> out;
	out.reserve(byName.size());
	for (auto& kv : byName) {
		out.push_back(std::move(kv.second));
	}
	std::sort(out.begin(), out.end(),
			  [](const ThemeFile& a, const ThemeFile& b) { return a.name < b.name; });
	return out;
}

std::string resolveThemePath(const std::string& pathOrName) {
	namespace fs = std::filesystem;
	if (pathOrName.empty()) {
		return {};
	}
	fs::path p = AppPaths::toPath(pathOrName);
	std::error_code ec;
	if (p.is_absolute()) {
		if (fs::is_regular_file(p, ec)) {
			return AppPaths::fromPath(canonicalOrNormal(p));
		}
		return AppPaths::fromPath(p.lexically_normal());
	}
	for (const auto& dir : themeSearchDirs()) {
		const fs::path cand = dir / p;
		if (fs::is_regular_file(cand, ec)) {
			return AppPaths::fromPath(canonicalOrNormal(cand));
		}
	}
	return AppPaths::fromPath((AppPaths::toPath(AppPaths::getThemesDir()) / p).lexically_normal());
}

std::string themePathForSave(const std::string& pathOrName) {
	namespace fs = std::filesystem;
	const std::string name = pathOrName.empty() ? "custom.json" : pathOrName;
	fs::path p = AppPaths::toPath(name);
	if (p.is_absolute()) {
		return AppPaths::fromPath(p.lexically_normal());
	}
	return AppPaths::fromPath((AppPaths::toPath(AppPaths::getThemesDir()) / p).lexically_normal());
}

const ThemeFile* findThemeFile(const std::vector<ThemeFile>& files, const std::string& pathOrName) {
	if (pathOrName.empty()) {
		return nullptr;
	}
	const std::string resolved = resolveThemePath(pathOrName);
	for (const auto& f : files) {
		if (f.fileName == pathOrName || f.path == pathOrName || f.path == resolved) {
			return &f;
		}
	}
	return nullptr;
}

json styleToJson(const ImGuiStyle& style, int baseTheme) {
	json j;
	j["version"] = 1;
	j["baseTheme"] = baseTheme;

	json colors = json::object();
	for (int i = 0; i < ImGuiCol_COUNT; ++i) {
		const ImVec4& c = style.Colors[i];
		colors[ImGui::GetStyleColorName(i)] = {c.x, c.y, c.z, c.w};
	}
	j["colors"] = std::move(colors);

	// Full ShowStyleEditor surface (portable JSON, not a binary dump).
	json s;
	s["Alpha"] = style.Alpha;
	s["DisabledAlpha"] = style.DisabledAlpha;
	s["WindowPadding"] = {style.WindowPadding.x, style.WindowPadding.y};
	s["WindowRounding"] = style.WindowRounding;
	s["WindowBorderSize"] = style.WindowBorderSize;
	s["WindowBorderHoverPadding"] = style.WindowBorderHoverPadding;
	s["WindowMinSize"] = {style.WindowMinSize.x, style.WindowMinSize.y};
	s["WindowTitleAlign"] = {style.WindowTitleAlign.x, style.WindowTitleAlign.y};
	s["WindowMenuButtonPosition"] = static_cast<int>(style.WindowMenuButtonPosition);
	s["ChildRounding"] = style.ChildRounding;
	s["ChildBorderSize"] = style.ChildBorderSize;
	s["PopupRounding"] = style.PopupRounding;
	s["PopupBorderSize"] = style.PopupBorderSize;
	s["FramePadding"] = {style.FramePadding.x, style.FramePadding.y};
	s["FrameRounding"] = style.FrameRounding;
	s["FrameBorderSize"] = style.FrameBorderSize;
	s["ItemSpacing"] = {style.ItemSpacing.x, style.ItemSpacing.y};
	s["ItemInnerSpacing"] = {style.ItemInnerSpacing.x, style.ItemInnerSpacing.y};
	s["CellPadding"] = {style.CellPadding.x, style.CellPadding.y};
	s["TouchExtraPadding"] = {style.TouchExtraPadding.x, style.TouchExtraPadding.y};
	s["IndentSpacing"] = style.IndentSpacing;
	s["ColumnsMinSpacing"] = style.ColumnsMinSpacing;
	s["ScrollbarSize"] = style.ScrollbarSize;
	s["ScrollbarRounding"] = style.ScrollbarRounding;
	s["GrabMinSize"] = style.GrabMinSize;
	s["GrabRounding"] = style.GrabRounding;
	s["LogSliderDeadzone"] = style.LogSliderDeadzone;
	s["ImageBorderSize"] = style.ImageBorderSize;
	s["TabRounding"] = style.TabRounding;
	s["TabBorderSize"] = style.TabBorderSize;
	s["TabCloseButtonMinWidthSelected"] = style.TabCloseButtonMinWidthSelected;
	s["TabCloseButtonMinWidthUnselected"] = style.TabCloseButtonMinWidthUnselected;
	s["TabBarBorderSize"] = style.TabBarBorderSize;
	s["TabBarOverlineSize"] = style.TabBarOverlineSize;
	s["TableAngledHeadersAngle"] = style.TableAngledHeadersAngle;
	s["TableAngledHeadersTextAlign"] = {style.TableAngledHeadersTextAlign.x,
										style.TableAngledHeadersTextAlign.y};
	s["TreeLinesFlags"] = static_cast<int>(style.TreeLinesFlags);
	s["TreeLinesSize"] = style.TreeLinesSize;
	s["TreeLinesRounding"] = style.TreeLinesRounding;
	s["ColorButtonPosition"] = static_cast<int>(style.ColorButtonPosition);
	s["ButtonTextAlign"] = {style.ButtonTextAlign.x, style.ButtonTextAlign.y};
	s["SelectableTextAlign"] = {style.SelectableTextAlign.x, style.SelectableTextAlign.y};
	s["SeparatorTextBorderSize"] = style.SeparatorTextBorderSize;
	s["SeparatorTextAlign"] = {style.SeparatorTextAlign.x, style.SeparatorTextAlign.y};
	s["SeparatorTextPadding"] = {style.SeparatorTextPadding.x, style.SeparatorTextPadding.y};
	s["DisplayWindowPadding"] = {style.DisplayWindowPadding.x, style.DisplayWindowPadding.y};
	s["DisplaySafeAreaPadding"] = {style.DisplaySafeAreaPadding.x, style.DisplaySafeAreaPadding.y};
	s["DockingSeparatorSize"] = style.DockingSeparatorSize;
	s["MouseCursorScale"] = style.MouseCursorScale;
	s["AntiAliasedLines"] = style.AntiAliasedLines;
	s["AntiAliasedLinesUseTex"] = style.AntiAliasedLinesUseTex;
	s["AntiAliasedFill"] = style.AntiAliasedFill;
	s["CurveTessellationTol"] = style.CurveTessellationTol;
	s["CircleTessellationMaxError"] = style.CircleTessellationMaxError;
	s["HoverStationaryDelay"] = style.HoverStationaryDelay;
	s["HoverDelayShort"] = style.HoverDelayShort;
	s["HoverDelayNormal"] = style.HoverDelayNormal;
	j["style"] = std::move(s);
	return j;
}

bool jsonToStyle(const json& j, ImGuiStyle& style, int* outBaseTheme) {
	if (!j.is_object()) {
		return false;
	}
	if (outBaseTheme && j.contains("baseTheme")) {
		*outBaseTheme = j["baseTheme"].get<int>();
	}

	if (j.contains("colors") && j["colors"].is_object()) {
		std::unordered_map<std::string, int> nameToCol;
		nameToCol.reserve(static_cast<size_t>(ImGuiCol_COUNT));
		for (int i = 0; i < ImGuiCol_COUNT; ++i) {
			nameToCol[ImGui::GetStyleColorName(i)] = i;
		}
		for (auto it = j["colors"].begin(); it != j["colors"].end(); ++it) {
			auto found = nameToCol.find(it.key());
			if (found == nameToCol.end() || !it.value().is_array() || it.value().size() < 4) {
				continue;
			}
			const auto& a = it.value();
			style.Colors[found->second] =
				ImVec4(a[0].get<float>(), a[1].get<float>(), a[2].get<float>(), a[3].get<float>());
		}
	}

	if (j.contains("style") && j["style"].is_object()) {
		const auto& s = j["style"];
		auto setF = [&](const char* key, float& dst) {
			if (s.contains(key)) {
				dst = s[key].get<float>();
			}
		};
		auto setV2 = [&](const char* key, ImVec2& dst) {
			if (s.contains(key) && s[key].is_array() && s[key].size() >= 2) {
				dst = ImVec2(s[key][0].get<float>(), s[key][1].get<float>());
			}
		};
		auto setI = [&](const char* key, int& dst) {
			if (s.contains(key)) {
				dst = s[key].get<int>();
			}
		};
		auto setB = [&](const char* key, bool& dst) {
			if (s.contains(key)) {
				dst = s[key].get<bool>();
			}
		};
		setF("Alpha", style.Alpha);
		setF("DisabledAlpha", style.DisabledAlpha);
		setV2("WindowPadding", style.WindowPadding);
		setF("WindowRounding", style.WindowRounding);
		setF("WindowBorderSize", style.WindowBorderSize);
		setF("WindowBorderHoverPadding", style.WindowBorderHoverPadding);
		setV2("WindowMinSize", style.WindowMinSize);
		setV2("WindowTitleAlign", style.WindowTitleAlign);
		{
			int v = static_cast<int>(style.WindowMenuButtonPosition);
			setI("WindowMenuButtonPosition", v);
			style.WindowMenuButtonPosition = static_cast<ImGuiDir>(v);
		}
		setF("ChildRounding", style.ChildRounding);
		setF("ChildBorderSize", style.ChildBorderSize);
		setF("PopupRounding", style.PopupRounding);
		setF("PopupBorderSize", style.PopupBorderSize);
		setV2("FramePadding", style.FramePadding);
		setF("FrameRounding", style.FrameRounding);
		setF("FrameBorderSize", style.FrameBorderSize);
		setV2("ItemSpacing", style.ItemSpacing);
		setV2("ItemInnerSpacing", style.ItemInnerSpacing);
		setV2("CellPadding", style.CellPadding);
		setV2("TouchExtraPadding", style.TouchExtraPadding);
		setF("IndentSpacing", style.IndentSpacing);
		setF("ColumnsMinSpacing", style.ColumnsMinSpacing);
		setF("ScrollbarSize", style.ScrollbarSize);
		setF("ScrollbarRounding", style.ScrollbarRounding);
		setF("GrabMinSize", style.GrabMinSize);
		setF("GrabRounding", style.GrabRounding);
		setF("LogSliderDeadzone", style.LogSliderDeadzone);
		setF("ImageBorderSize", style.ImageBorderSize);
		setF("TabRounding", style.TabRounding);
		setF("TabBorderSize", style.TabBorderSize);
		setF("TabCloseButtonMinWidthSelected", style.TabCloseButtonMinWidthSelected);
		setF("TabCloseButtonMinWidthUnselected", style.TabCloseButtonMinWidthUnselected);
		setF("TabBarBorderSize", style.TabBarBorderSize);
		setF("TabBarOverlineSize", style.TabBarOverlineSize);
		setF("TableAngledHeadersAngle", style.TableAngledHeadersAngle);
		setV2("TableAngledHeadersTextAlign", style.TableAngledHeadersTextAlign);
		{
			int v = static_cast<int>(style.TreeLinesFlags);
			setI("TreeLinesFlags", v);
			style.TreeLinesFlags = static_cast<ImGuiTreeNodeFlags>(v);
		}
		setF("TreeLinesSize", style.TreeLinesSize);
		setF("TreeLinesRounding", style.TreeLinesRounding);
		{
			int v = static_cast<int>(style.ColorButtonPosition);
			setI("ColorButtonPosition", v);
			style.ColorButtonPosition = static_cast<ImGuiDir>(v);
		}
		setV2("ButtonTextAlign", style.ButtonTextAlign);
		setV2("SelectableTextAlign", style.SelectableTextAlign);
		setF("SeparatorTextBorderSize", style.SeparatorTextBorderSize);
		setV2("SeparatorTextAlign", style.SeparatorTextAlign);
		setV2("SeparatorTextPadding", style.SeparatorTextPadding);
		setV2("DisplayWindowPadding", style.DisplayWindowPadding);
		setV2("DisplaySafeAreaPadding", style.DisplaySafeAreaPadding);
		setF("DockingSeparatorSize", style.DockingSeparatorSize);
		setF("MouseCursorScale", style.MouseCursorScale);
		setB("AntiAliasedLines", style.AntiAliasedLines);
		setB("AntiAliasedLinesUseTex", style.AntiAliasedLinesUseTex);
		setB("AntiAliasedFill", style.AntiAliasedFill);
		setF("CurveTessellationTol", style.CurveTessellationTol);
		setF("CircleTessellationMaxError", style.CircleTessellationMaxError);
		setF("HoverStationaryDelay", style.HoverStationaryDelay);
		setF("HoverDelayShort", style.HoverDelayShort);
		setF("HoverDelayNormal", style.HoverDelayNormal);
	}
	return true;
}

bool saveStyleToFile(const std::string& path, const ImGuiStyle& style, int baseTheme) {
	if (path.empty()) {
		return false;
	}
	const std::filesystem::path fsPath = AppPaths::toPath(path);
	std::error_code ec;
	std::filesystem::create_directories(fsPath.parent_path(), ec);
	std::ofstream out(fsPath);
	if (!out.is_open()) {
		spdlog::error("[rigImGui] Failed to save theme to {}", path);
		return false;
	}
	out << styleToJson(style, baseTheme).dump(2);
	spdlog::info("[rigImGui] Saved theme to {}", path);
	return true;
}

bool loadStyleFromFile(const std::string& path, ImGuiStyle& style, int* outBaseTheme) {
	if (path.empty()) {
		return false;
	}
	std::ifstream in(AppPaths::toPath(path));
	if (!in.is_open()) {
		spdlog::warn("[rigImGui] Theme file not found: {}", path);
		return false;
	}
	try {
		json j;
		in >> j;
		if (!jsonToStyle(j, style, outBaseTheme)) {
			spdlog::error("[rigImGui] Invalid theme JSON: {}", path);
			return false;
		}
		spdlog::info("[rigImGui] Loaded theme from {}", path);
		return true;
	} catch (const std::exception& e) {
		spdlog::error("[rigImGui] Theme load error ({}): {}", path, e.what());
		return false;
	}
}

bool loadFonts(ImGuiIO& io, const std::string& fontsSearchDir, const std::string& bodyFontPath,
			   float sizePixels, float weight) {
	float uiSize = sizePixels;
	if (uiSize < 8.0f) {
		uiSize = 8.0f;
	}
	if (uiSize > 48.0f) {
		uiSize = 48.0f;
	}
	weight = std::clamp(weight, 100.f, 900.f);

#ifdef IMGUI_ENABLE_FREETYPE
	bindWeightLoader(io.Fonts, weight);
#else
	(void)weight;
#endif

	bool loadedBody = false;
	namespace fs = std::filesystem;

	// Basic Latin + Latin-1, plus common UI punctuation ( - , ...,  to ) that otherwise
	// shows as missing-glyph diamonds / question marks with default ranges.
	static const ImWchar kBodyGlyphRanges[] = {
		0x0020, 0x00FF, // Basic Latin + Latin-1 Supplement
		0x2010, 0x2027, // hyphen / en-dash / em-dash / ellipsis
		0x2190, 0x2193, //  from  ↑ to ↓
		0,
	};

	auto tryAddFile = [&](const fs::path& p) -> bool {
		std::error_code ec;
		if (!fs::is_regular_file(p, ec)) {
			return false;
		}
		const std::string pUtf8 = AppPaths::fromPath(p);
		if (io.Fonts->AddFontFromFileTTF(pUtf8.c_str(), uiSize, nullptr, kBodyGlyphRanges)) {
			spdlog::info("[rigImGui] Loaded UI font from {}", pUtf8);
			return true;
		}
		return false;
	};

	if (!bodyFontPath.empty()) {
		fs::path custom = AppPaths::toPath(bodyFontPath);
		if (custom.is_absolute()) {
			loadedBody = tryAddFile(custom);
		} else {
			loadedBody = tryAddFile(AppPaths::toPath(fontsSearchDir) / custom);
			if (!loadedBody) {
				loadedBody = tryAddFile(custom);
			}
		}
		if (!loadedBody) {
			spdlog::warn("[rigImGui] Custom font not found: {} - falling back to default",
						 bodyFontPath);
		}
	}

	if (!loadedBody) {
		const auto interPath = findFontFile(fontsSearchDir, "InterVariable.ttf");
		if (!interPath.empty()) {
			loadedBody = tryAddFile(interPath);
		}
	}

	if (!loadedBody) {
		const auto robotoPath = findFontFile(fontsSearchDir, "Roboto-Regular.ttf");
		if (!robotoPath.empty()) {
			loadedBody = tryAddFile(robotoPath);
		}
	}

	if (!loadedBody && sizeof(fontRobotoRegular) > 32) {
		ImFontConfig cfg;
		cfg.FontDataOwnedByAtlas = false;
		io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(fontRobotoRegular),
									   static_cast<int>(sizeof(fontRobotoRegular)), uiSize, &cfg,
									   kBodyGlyphRanges);
		loadedBody = true;
		spdlog::info("[rigImGui] Loaded embedded Roboto UI font");
	}

	if (!loadedBody) {
		io.Fonts->AddFontDefault();
		spdlog::warn("[rigImGui] No body TTF - using ImGui default font");
	}

#if RIGIMGUI_HAS_ICON_HEADERS
	const auto faPath = findFontFile(fontsSearchDir, FONT_ICON_FILE_NAME_FAS);
	if (!faPath.empty()) {
		ImFontConfig icons;
		icons.MergeMode = true;
		icons.PixelSnapH = true;
		icons.GlyphMinAdvanceX = uiSize;
		// FA solid sits high in the em box next to Roboto; nudge so icon
		// buttons with equal FramePadding look optically centred.
		icons.GlyphOffset.y = uiSize * 0.08f;
		static const ImWchar ranges[] = {ICON_MIN_FA, ICON_MAX_FA, 0};
		const std::string faUtf8 = AppPaths::fromPath(faPath);
		io.Fonts->AddFontFromFileTTF(faUtf8.c_str(), uiSize, &icons, ranges);
		spdlog::info("[rigImGui] Merged Font Awesome from {}", faUtf8);
	} else {
		spdlog::warn("[rigImGui] No {} - IconFont headers present but glyphs inactive",
					 FONT_ICON_FILE_NAME_FAS);
	}
#else
	(void)fontsSearchDir;
#endif
	return loadedBody;
}

std::string resolveBodyFontPath(const std::string& fontsSearchDir,
								const std::string& bodyFontPath) {
	namespace fs = std::filesystem;
	std::error_code ec;
	auto existsFile = [&](const fs::path& p) -> std::string {
		if (fs::is_regular_file(p, ec)) {
			return AppPaths::fromPath(canonicalOrNormal(p));
		}
		return {};
	};

	if (!bodyFontPath.empty()) {
		fs::path custom = AppPaths::toPath(bodyFontPath);
		if (custom.is_absolute()) {
			if (auto s = existsFile(custom); !s.empty()) {
				return s;
			}
		} else {
			if (auto s = existsFile(AppPaths::toPath(fontsSearchDir) / custom); !s.empty()) {
				return s;
			}
			if (auto s = existsFile(custom); !s.empty()) {
				return s;
			}
		}
	}

	const auto inter = findFontFile(fontsSearchDir, "InterVariable.ttf");
	if (!inter.empty()) {
		return AppPaths::fromPath(inter);
	}
	const auto roboto = findFontFile(fontsSearchDir, "Roboto-Regular.ttf");
	if (!roboto.empty()) {
		return AppPaths::fromPath(roboto);
	}
	return {};
}

} // namespace ImGuiStyleKit
} // namespace rigkit
