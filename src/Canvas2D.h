#pragma once

/**
 * @file
 * @brief Universal 2D canvas coordinate mapper, navigation, grid, sheet guides, marquee, and tool
 * cursor chrome.
 * @details Axis orientation (`screenYUp()`) comes strictly from `ecs::CSpatialFrame`
 * (`rig.spatial.frame`). Do not store parallel `yUp` / `flipY` booleans in UI state.
 */

#include <glm/glm.hpp>
#include <imgui.h>
#include <entt/entt.hpp>

#include "CSpatialFrame.h"
#include "CViewFrame.h"
#include "Rulers.h"

namespace rigkit {

/// Axis-aligned rectangle in 2D content coordinates.
struct CanvasRect2D {
	float minX = 0.f;
	float minY = 0.f;
	float maxX = 210.f;
	float maxY = 297.f;

	float width() const { return maxX - minX; }
	float height() const { return maxY - minY; }
};

/// Planar 4-edge insets/outsets in content units (top, right, bottom, left).
struct CanvasInsets2D {
	float top = 0.f;
	float right = 0.f;
	float bottom = 0.f;
	float left = 0.f;

	bool allZero() const { return top == 0.f && right == 0.f && bottom == 0.f && left == 0.f; }
};

/**
 * @brief Camera state for a 2D canvas.
 * @details Axis orientation is read from `ecs::CSpatialFrame` when mapping or navigating.
 */
struct CanvasView2D {
	float scale = 1.f;			  ///< Screen px per 1 content unit.
	glm::vec2 originPx{0.f, 0.f}; ///< Canvas-local screen px of content (0, 0).
	bool fitted = false;		  ///< True once framed/navigated (skips initial auto-fit).
};

/**
 * @brief Immutable single-frame coordinate mapper between 2D content units and screen pixels.
 */
struct CanvasMap2D {
	ImVec2 canvasPos{0.f, 0.f};	  ///< Canvas top-left in ImGui screen space.
	ImVec2 canvasSize{0.f, 0.f};  ///< Canvas width/height in screen px.
	glm::vec2 originPx{0.f, 0.f}; ///< Canvas-local screen px of content (0, 0).
	float scale = 1.f;			  ///< Screen px per 1 content unit.
	bool yUp = false;			  ///< Derived from `CSpatialFrame::screenYUp()`.

	static CanvasMap2D fromView(ImVec2 canvasPos, ImVec2 canvasSize, const CanvasView2D& view,
								const ecs::CSpatialFrame& frame) {
		CanvasMap2D m;
		m.canvasPos = canvasPos;
		m.canvasSize = canvasSize;
		m.originPx = view.originPx;
		m.scale = view.scale;
		m.yUp = frame.screenYUp();
		return m;
	}

	static CanvasMap2D fromOriginAndScale(ImVec2 canvasPos, ImVec2 canvasSize,
										  ImVec2 contentOriginScreen, float scale,
										  const ecs::CSpatialFrame& frame) {
		CanvasMap2D m;
		m.canvasPos = canvasPos;
		m.canvasSize = canvasSize;
		m.originPx = {contentOriginScreen.x - canvasPos.x, contentOriginScreen.y - canvasPos.y};
		m.scale = scale;
		m.yUp = frame.screenYUp();
		return m;
	}

	glm::vec2 toLocalPx(const glm::vec2& content) const {
		const float sy = yUp ? -scale : scale;
		return {originPx.x + content.x * scale, originPx.y + content.y * sy};
	}

	glm::vec2 localPxToContent(const glm::vec2& localPx) const {
		if (scale <= 0.f) {
			return {};
		}
		const float sy = yUp ? -scale : scale;
		return {(localPx.x - originPx.x) / scale, (localPx.y - originPx.y) / sy};
	}

	ImVec2 toScreen(const glm::vec2& content) const {
		const glm::vec2 px = toLocalPx(content);
		return {canvasPos.x + px.x, canvasPos.y + px.y};
	}

	glm::vec2 toContent(const ImVec2& screen) const {
		return localPxToContent({screen.x - canvasPos.x, screen.y - canvasPos.y});
	}

	glm::vec2 deltaPxToContent(const glm::vec2& deltaPx) const {
		if (scale <= 0.f) {
			return {};
		}
		return {deltaPx.x / scale, (yUp ? -deltaPx.y : deltaPx.y) / scale};
	}

	/// Build a RulerView matching this canvas mapping.
	RulerView toRulerView(float uiScale, const ecs::CSpatialFrame* frame,
						  const char* unitLabel = nullptr, float pixPerDisplayUnit = 0.f) const {
		RulerView rv;
		rv.origin = canvasPos;
		rv.size = canvasSize;
		rv.contentOrigin = toScreen({0.f, 0.f});
		rv.pixPerContentUnit = scale;
		rv.pixPerDisplayUnit = pixPerDisplayUnit;
		rv.uiScale = uiScale;
		rv.frame = frame;
		rv.unitLabel = unitLabel;
		return rv;
	}

	/// Build a CViewFrame snapshot for leaf export (SVG / G-code).
	ecs::CViewFrame toViewFrame(entt::entity sourceEntity = entt::null) const {
		ecs::CViewFrame vf;
		vf.active = true;
		vf.source = ecs::CViewFrame::Source::Plane;
		vf.sourceEntity = sourceEntity;
		vf.viewportW = canvasSize.x;
		vf.viewportH = canvasSize.y;
		const glm::vec2 tl = toContent(canvasPos);
		const glm::vec2 br = toContent({canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y});
		vf.planeMinX = tl.x;
		vf.planeMinY = tl.y;
		vf.planeMaxX = br.x;
		vf.planeMaxY = br.y;
		return vf;
	}
};

struct CanvasNavConfig {
	float minScale = 0.05f;
	float maxScale = 40.f;
	float wheelFactor = 1.1f;
	bool allowUnmodifiedLeftPan = false; ///< True when active tool is hand / idle pan.
	bool allowCtrlLeftPan = true;
	bool allowSpaceLeftPan = true;
};

/**
 * @brief One-frame result from `canvasHandleNavigation`.
 * @details Use `blocksLeftClick()` to guard LMB canvas tools so pan chords
 * (Ctrl+LMB or Space+LMB) pan the surface instead of starting a tool gesture.
 */
struct CanvasNavState {
	bool panning = false;	   ///< True while MMB / Ctrl+LMB / Space+LMB / hand pan is dragging.
	bool panChordHeld = false; ///< True while Ctrl or Space pan chord is held (when allowed).
	bool navigated = false;	   ///< True when pan or zoom modified the view this frame.

	bool blocksLeftClick() const { return panning || panChordHeld; }
};

/// Multiply scale by @p factor, keeping @p localPx (canvas-local) fixed in content space.
void canvasZoom(CanvasView2D& view, const ecs::CSpatialFrame& frame, const glm::vec2& localPx,
				float factor, const CanvasNavConfig& cfg = {});

/// Wheel zoom keeping @p localPx (canvas-local) fixed in content space.
void canvasWheel(CanvasView2D& view, const ecs::CSpatialFrame& frame, const glm::vec2& localPx,
				 float wheel, const CanvasNavConfig& cfg = {});

/// Pan by screen-pixel delta.
void canvasPan(CanvasView2D& view, const glm::vec2& deltaPx);

/**
 * @brief Standard 2D navigation over an `InvisibleButton` canvas:
 * wheel zoom, horizontal-wheel pan, keyboard `+`/`-` zoom, and pan via
 * MMB, Ctrl+LMB, Space+LMB, or unmodified LMB (when `cfg.allowUnmodifiedLeftPan`).
 * @param allowLeftPan Set false while an active tool/gizmo/guide drag owns LMB.
 * @param allowKeys Set false during inline canvas text editing.
 */
CanvasNavState canvasHandleNavigation(CanvasView2D& view, const ecs::CSpatialFrame& frame,
									  const ImVec2& canvasPos, bool hovered, bool active,
									  bool allowLeftPan = true, bool allowKeys = true,
									  const CanvasNavConfig& cfg = {});

/// Fit @p world content rect into @p canvasSize with @p marginPx padding.
void canvasFit(CanvasView2D& view, const ecs::CSpatialFrame& frame, const ImVec2& canvasSize,
			   const CanvasRect2D& world, float marginPx = 24.f, const CanvasNavConfig& cfg = {});

/// Draw a background grid inside @p rect spaced by @p step content units.
void drawCanvasGrid(ImDrawList* dl, const CanvasMap2D& map, const CanvasRect2D& rect, float step,
					ImU32 col);

/// Draw a filled and/or stroked sheet / artboard / page rectangle in content space.
void drawCanvasSheet(ImDrawList* dl, const CanvasMap2D& map, const CanvasRect2D& rect,
					 ImU32 fillCol, ImU32 borderCol, float borderPx = 1.5f);

struct CanvasSheetGuideStyle {
	bool showMargins = true;
	bool showBleed = true;
	bool showSlug = false;
	ImU32 marginCol = IM_COL32(60, 140, 220, 200);
	ImU32 bleedCol = IM_COL32(220, 80, 80, 180);
	ImU32 slugCol = IM_COL32(160, 100, 200, 160);
	float marginPx = 1.2f;
	float bleedPx = 1.2f;
	float slugPx = 1.f;
};

/**
 * @brief Draw slug (outset), bleed (outset), and margin (inset) guide rects around @p pageRect.
 * @details Honors `map.yUp` so `top` always maps to the visual top edge and `bottom` to the visual
 * bottom edge in both Y-up (PDF / CAD / bed) and Y-down (SVG / screen / layout) frames.
 */
void drawCanvasSheetGuides(ImDrawList* dl, const CanvasMap2D& map, const CanvasRect2D& pageRect,
						   const CanvasInsets2D& margins, const CanvasInsets2D& bleed,
						   const CanvasInsets2D& slug, const CanvasSheetGuideStyle& style = {});

/// Draw a semi-transparent selection marquee rectangle in content space.
void drawCanvasMarquee(ImDrawList* dl, const CanvasMap2D& map, const glm::vec2& a,
					   const glm::vec2& b, ImU32 fillCol = IM_COL32(80, 160, 255, 40),
					   ImU32 borderCol = IM_COL32(80, 160, 255, 220));

/**
 * @brief Generic 2D tool cursor specification (OS cursor + optional crosshair, ring, and badge).
 * @details Apps map their own tool enum to `CanvasCursorSpec` so `rigImGui` stays domain-agnostic.
 */
struct CanvasCursorSpec {
	ImGuiMouseCursor osCursor = ImGuiMouseCursor_Arrow;
	const char* glyph = nullptr;  ///< Optional IconFont glyph drawn beside pointer.
	const char* suffix = nullptr; ///< Optional "+" / "-" suffix next to glyph.
	bool crosshair = false;		  ///< Draw precision crosshair hairs at mousePos.
	bool hollowBadge = false;	  ///< Light glyph ink on dark shadow (e.g. Direct Select).
	float ringRadiusPx = 0.f;	  ///< >0 draws a circular brush / dab ring at mousePos.
	ImU32 ringCol = IM_COL32(64, 200, 255, 220);
};

/// Apply OS cursor and draw optional crosshair, brush ring, and IconFont badge at @p mousePos.
void drawCanvasToolCursor(ImDrawList* dl, const ImVec2& mousePos, const CanvasCursorSpec& spec);

} // namespace rigkit
