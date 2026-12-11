#pragma once

#include <imgui.h>
#include <entt/entt.hpp>
#include <functional>

namespace rigkit {

class MEcs;

namespace ecs {
struct CSpatialFrame;
}

struct UiPrefs;

/// Display unit for host / canvas rulers (persisted as UiPrefs.rulerUnit).
enum class RulerUnit { Px = 0, Mm, Cm, In };

inline constexpr int kRulerUnitCount = 4;

inline RulerUnit clampRulerUnit(int unit) {
	if (unit < 0 || unit >= kRulerUnitCount) {
		return RulerUnit::Px;
	}
	return static_cast<RulerUnit>(unit);
}

inline constexpr const char* const kRulerUnitNames[] = {"Px", "Mm", "Cm", "In"};

/**
 * @brief Visual parameters for top/left ruler strips (derived from UiPrefs).
 * @details Values are 1x design pixels; draw/hit functions scale by RulerView::uiScale.
 */
struct RulerStyle {
	RulerUnit unit = RulerUnit::Mm;
	float thickness = 18.f;
	bool minorTicks = true;
	float majorPx = 50.f;
	bool originCrosshair = false; ///< Draw accent crosshair at RulerView::contentOrigin.
};

/// Build a RulerStyle from host UiPrefs (thickness, minor ticks, major spacing, unit).
RulerStyle rulerStyleFromPrefs(const UiPrefs& prefs);

/**
 * @brief Screen geometry and spatial frame for a 2D canvas with rulers and guides.
 * @details Axis direction (`screenYUp()`) and content unit (`unit`) are read
 * directly from `frame` (`ecs::CSpatialFrame`, RigWorks `rig.spatial.frame`).
 * When `frame` is null, defaults to `native2D("px")` (screen Y-down, pixels).
 */
struct RulerView {
	ImVec2 origin{0.f, 0.f};		///< Canvas top-left in screen px.
	ImVec2 size{0.f, 0.f};			///< Canvas width/height in screen px.
	ImVec2 contentOrigin{0.f, 0.f}; ///< Screen px of display (0, 0) (tracks pan/zoom/coord origin).
	float pixPerContentUnit = 1.f;	///< Screen px per 1 content unit (zoom).
	float pixPerDisplayUnit =
		0.f; ///< Optional explicit px/display-unit (<= 0 derives from frame + style.unit).
	float uiScale = 1.f; ///< Window / UI DPI scale.
	const ecs::CSpatialFrame* frame =
		nullptr; ///< Axis + content unit (RigWorks `rig.spatial.frame`).
	const char* unitLabel =
		nullptr; ///< Optional tick suffix override (e.g. "u" for upm); null = style.unit.
};

/**
 * @brief Find the first CSpatialFrame component in `ecs` (document root frame).
 * @return true if found and written to `out`.
 */
bool findSpatialFrame(MEcs& ecs, ecs::CSpatialFrame& out);

/**
 * @brief Transient interaction state for ruler drag-out and guide moves.
 * @details Stored per canvas/document view (not static). Call `reset()` on document switch.
 */
struct RulerGuideState {
	bool dragging = false;
	bool creating = false; ///< True = dragging new guide from ruler; false = moving existing guide.
	bool vertical =
		true; ///< True = vertical line (from left ruler); false = horizontal (from top ruler).
	entt::entity entity = entt::null;
	entt::entity selected = entt::null;
	float beforePos = 0.f;
	float livePos = 0.f;
	ImVec2 lastMouse{0.f, 0.f};

	void reset() {
		dragging = false;
		creating = false;
		vertical = true;
		entity = entt::null;
		selected = entt::null;
		beforePos = 0.f;
		livePos = 0.f;
		lastMouse = ImVec2(0.f, 0.f);
	}
};

/**
 * @brief Document-specific mapping and lifecycle hooks for CGuide entities.
 * @details Single-origin canvases only need `guideOrigin` (or leave `hasGuideOrigin = false`
 * to default to `RulerView::contentOrigin`) and optional `filter` / `onCreate`.
 * Multi-origin views (e.g. 2-page spreads) supply `guideToScreen`, `screenToGuide`,
 * and `screenToNewGuide`.
 */
struct GuideAdapter {
	bool hasGuideOrigin = false;
	ImVec2 guideOrigin{
		0.f, 0.f}; ///< Screen px of guide (0, 0) when different from RulerView::contentOrigin.
	float pixPerGuideUnit =
		0.f; ///< Optional px per guide unit (<= 0 uses RulerView::pixPerContentUnit).

	/// Return false to exclude guides belonging to another doc / page / layer.
	std::function<bool(entt::entity)> filter;

	/// Map an existing guide entity (vertical, position) to screen X (vertical) or Y (horizontal).
	/// Return false to hide/skip the guide (e.g. page not currently visible).
	std::function<bool(entt::entity, bool vertical, float pos, float& outScreenCoord)>
		guideToScreen;

	/// Map mouse screen pos to new content position for an existing guide being moved.
	std::function<bool(entt::entity, bool vertical, ImVec2 mouse, float& outPos)> screenToGuide;

	/// Map mouse screen pos to content position for a new guide dragged from a ruler.
	std::function<bool(bool vertical, ImVec2 mouse, float& outPos)> screenToNewGuide;

	/// Create and persist a new CGuide entity. If unset, creates a default entity with CGuide in
	/// `ecs`.
	std::function<entt::entity(bool vertical, float pos, ImVec2 releaseMouse)> onCreate;

	/// Called when moving an existing guide finishes with a changed position (for undo / dirty
	/// flags).
	std::function<void(entt::entity, float beforePos, float afterPos)> onMoveCommit;

	/// Called when a guide is dropped back onto its ruler to delete (beforePos is restored first).
	/// If unset, destroys the entity directly in `ecs`.
	std::function<void(entt::entity, float beforePos)> onDelete;

	/// Called when a guide is selected (clicked or created).
	std::function<void(entt::entity)> onSelect;

	/// Optional status-bar feedback (e.g. "Guide placed", "Guide deleted").
	std::function<void(const char*)> onStatus;
};

struct RulerGuideInputOptions {
	bool showRulers = true;
	bool showGuides = true;
	bool allowCreate = true;	  ///< Allow dragging new guides out from ruler strips.
	bool allowPickAndMove = true; ///< Allow clicking/dragging existing guides on canvas.
	bool allowInput = true; ///< Gate new mouse interactions (e.g. false when popup covers canvas).
	bool overlayPopupHost =
		false;			  ///< True when called outside an ImGui window (dockspace passthrough).
	float hitPadPx = 6.f; ///< Guide pick radius in 1x design px (scaled by uiScale).
	const char* popupId = nullptr; ///< Optional RMB context popup id (e.g. "##RulerMenu").
	int* rulerUnit = nullptr;	   ///< Optional persisted UiPrefs::rulerUnit edited by RMB popup.
	std::function<void()>
		extraMenuFn; ///< Optional extra items appended inside the RMB ruler popup.
};

struct RulerGuideResult {
	bool overRuler = false;	 ///< Mouse is currently over top or left ruler strip.
	bool activeDrag = false; ///< Currently creating or moving a guide (suppress canvas tools/pan).
	bool consumedClick = false; ///< This frame consumed a LMB/RMB click on a ruler or guide.
	bool unitChanged = false;	///< RMB popup changed `*rulerUnit`.
};

/**
 * @brief Screen pixels per display unit for content that is measured in pixels.
 * @param contentZoomAbs View2D::zoomAbs (1 = identity screen mapping).
 * @param dpiScale Window content scale (HiDPI); used with 96 CSS PPI.
 */
float rulerPixPerDisplayUnit(RulerUnit unit, float contentZoomAbs, float dpiScale);

/**
 * @brief Screen pixels per display unit when 1 world unit is 1 cm (CAD / 3D).
 * @param pixelsPerWorldCm How many view pixels a 1 cm world offset covers at the focus.
 * @details Px falls back to identity screen pixels. `pixelsPerWorldCm <= 0` uses the
 * paper mapping (`rulerPixPerDisplayUnit` at zoom 1).
 */
float rulerPixPerWorldCm(RulerUnit unit, float pixelsPerWorldCm, float dpiScale);

/**
 * @brief Screen pixels per display unit when content is page / world units.
 * @param zoomAbs View2D::zoomAbs (screen pixels per content unit).
 * @param contentUnit `"in"`, `"mm"`, `"cm"`, `"pt"`, `"ft"`, `"m"`, or `"px"`.
 */
float rulerPixPerContentUnit(RulerUnit display, float zoomAbs, const char* contentUnit,
							 float dpiScale = 1.f);

const char* rulerUnitLabel(RulerUnit unit);

float rulerStripThickness(float uiScale = 1.f, float baseThickness = 18.f);

/// True if mouse is over the top or left ruler strip (corner counts as both).
bool rulerHitStrip(ImVec2 origin, ImVec2 size, ImVec2 mouse, float uiScale = 1.f,
				   float baseThickness = 18.f);

/**
 * @brief Right-click unit picker popup (call every frame; OpenPopup when strip hit).
 * @param extraMenuFn Optional callback to append document-specific menu items (e.g. coordinate
 * origin).
 * @return true if the unit value changed.
 */
bool rulerUnitPopup(const char* popupId, int& rulerUnit,
					const std::function<void()>& extraMenuFn = {});

/**
 * @brief Pick the nearest visible CGuide entity within `hitPadPx * uiScale` screen pixels.
 * @return Matching entity or entt::null.
 */
entt::entity pickGuide(MEcs& ecs, const RulerView& view, const GuideAdapter& adapter, ImVec2 mouse,
					   float hitPadPx = 6.f);

/**
 * @brief Handle ruler drag-out creation, existing guide pick/move/drop-to-delete, and RMB unit
 * menu.
 * @details Standard convention: top ruler creates horizontal guides (drop back on top ruler to
 * delete); left ruler creates vertical guides (drop back on left ruler to delete). Esc cancels and
 * restores. Passing `ecs = nullptr` handles ruler hit-testing and RMB popup only.
 */
RulerGuideResult handleRulersAndGuidesInput(MEcs* ecs, const RulerView& view,
											const RulerStyle& style, RulerGuideState& state,
											const GuideAdapter& adapter = {},
											const RulerGuideInputOptions& opt = {});

/**
 * @brief Draw all visible CGuide lines, active drag-out preview, and delete-zone badge.
 * @details Call before `drawRulers` so ruler strips sit cleanly over guide endpoints.
 */
void drawGuides(ImDrawList* dl, MEcs* ecs, const RulerView& view, const RulerStyle& style,
				const RulerGuideState& state, const GuideAdapter& adapter = {},
				bool showGuides = true);

/**
 * @brief Draw top/left ruler strips over a 2D canvas region.
 * @details Tick spacing rounds cleanly in display units, honors RulerStyle (thickness,
 * minor ticks, major spacing, origin crosshair), and derives Y-up vs Y-down from `view.frame`.
 * Strip / tick / accent colours come from the live ImGui style (`MenuBarBg`, `Text`,
 * `CheckMark`, ...) so Dark / Light / JSON themes apply without a private palette.
 */
void drawRulers(ImDrawList* dl, const RulerView& view, const RulerStyle& style, ImVec2 mouse);

/// True when at least one CGuide matching `adapter.filter` exists in `ecs`.
bool hasGuides(MEcs& ecs, const GuideAdapter& adapter = {});

/// Delete all guides matching `adapter.filter` (via `adapter.onDelete` if set). Returns count
/// deleted.
int clearGuides(MEcs& ecs, const GuideAdapter& adapter = {});

/// Delete `state.selected` if valid (via `adapter.onDelete` if set).
bool deleteSelectedGuide(MEcs& ecs, RulerGuideState& state, const GuideAdapter& adapter = {});

} // namespace rigkit
