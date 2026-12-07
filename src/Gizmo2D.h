#pragma once

/**
 * @file
 * @brief Universal media-agnostic 2D transform gizmo (8-handle scale + rotate stem + numeric
 * fields) emitting plain `BoxXform2D` values over `CanvasMap2D` / `CanvasRect2D`.
 */

#include <glm/glm.hpp>
#include <imgui.h>
#include <cstdint>
#include <functional>

#include "Canvas2D.h"

namespace rigkit {

/// Active 2D transform gesture.
enum class GizmoDrag2D : uint8_t { None = 0, Move, Scale, Rotate };

/**
 * @brief Plain 2D box transform emitted by `Gizmo2D` and `GizmoNumeric2D`.
 * @details Handle indexing (content space):
 *   0 = (minX, minY), 1 = (maxX, minY), 2 = (maxX, maxY), 3 = (minX, maxY),
 *   4 = (midX, minY), 5 = (maxX, midY), 6 = (midX, maxY), 7 = (minX, midY).
 * Consumers apply `delta` (Move), `(scaleOrigin, scale)` (Scale), or
 * `(rotateCenter, angleRad)` (Rotate) to paths, text, images, layout frames, or rasters.
 */
struct BoxXform2D {
	GizmoDrag2D kind = GizmoDrag2D::None;
	int handle = -1;
	CanvasRect2D startBox{};
	CanvasRect2D liveBox{};
	glm::vec2 delta{0.f, 0.f};
	glm::vec2 scaleOrigin{0.f, 0.f};
	glm::vec2 scale{1.f, 1.f};
	glm::vec2 rotateCenter{0.f, 0.f};
	float angleRad = 0.f;
	bool proportional = false; ///< Shift (aspect lock / 15-deg rotate snap).
	bool aboutCentre = false;  ///< Alt (scale about centre).
};

/// Visual and hit-test styling for `Gizmo2D`.
struct Gizmo2DStyle {
	float handleRadiusPx = 4.f;		  ///< 1x design px (scaled via uiPx()).
	float scaleHitPadPx = 2.f;		  ///< Extra hit radius in 1x design px.
	float rotateStemPx = 18.f;		  ///< Stem length above visual top edge (1x design px).
	float rotateCornerOuterPx = 30.f; ///< Outer corner rotate ring radius (1x design px).
	float minBoxExtent = 0.05f;		  ///< Minimum abs width/height in content units during scale.
	bool showRotate = true;			  ///< False for non-rotatable boxes (e.g. crop rect).
	bool drawBox = true;			  ///< False if caller draws its own outline.
	ImU32 boxCol = IM_COL32(255, 200, 80, 220);
	ImU32 handleFill = IM_COL32(255, 200, 80, 255);
	ImU32 handleOutline = 0; ///< Optional 1px handle outline (0 = none).
	ImU32 rotateFill = IM_COL32(255, 200, 80, 255);
	ImU32 rotateOutline = IM_COL32(40, 40, 40, 200);
	float boxThicknessPx = 1.5f;
};

/// Compute the 8 handle points of @p box in content coordinates (0-3 corners, 4-7 mid-edges).
void gizmoBoxHandlePositions(const CanvasRect2D& box, glm::vec2 out[8]);

/// Compute the fixed scale anchor point for @p handle (or box center when @p aboutCentre).
glm::vec2 gizmoScaleOrigin(const CanvasRect2D& box, int handle, bool aboutCentre);

/// Resize cursor for handle index 0..7, accounting for `CanvasMap2D::yUp`.
ImGuiMouseCursor gizmoScaleCursor(int handle, bool yUp = false);

/// Apply the resize cursor for handle index 0..7.
void gizmoSetScaleCursor(int handle, bool yUp = false);

/// Screen-space 8 handle points for a screen rect `(minPx, maxPx)` (0-3 corners TL/TR/BR/BL, 4-7
/// T/R/B/L).
void gizmoScreenHandlePoints(ImVec2 minPx, ImVec2 maxPx, ImVec2 out[8]);

/// Hit-test the 8 screen-space handles of `(minPx, maxPx)`; returns 0..7 or -1.
int gizmoHitScreenHandle(ImVec2 minPx, ImVec2 maxPx, ImVec2 mousePx, float padPx = 6.f);

/// Draw 8 screen-space handles on `(minPx, maxPx)` using @p style.
void gizmoDrawScreenHandles(ImDrawList* dl, ImVec2 minPx, ImVec2 maxPx,
							const Gizmo2DStyle& style = {});

/// Compute the rotate-stem endpoint outward from the (c0, c1) top edge of a screen quad.
ImVec2 gizmoQuadRotateHandle(const ImVec2 corners[4], float stemPx = 24.f);

/// Hit-test 4 arbitrary screen-space quad corners (e.g. rotated selection); returns 0..3 or -1.
int gizmoHitQuadCorners(const ImVec2 corners[4], ImVec2 mousePx, float radiusPx = 8.f);

/// Hit-test a single screen-space circular handle (e.g. rotate knob).
bool gizmoHitScreenKnob(ImVec2 knobPx, ImVec2 mousePx, float radiusPx = 8.f);

/// Draw a rotated 4-corner quad outline + corner knobs + optional rotate stem using @p style.
void gizmoDrawQuadChrome(ImDrawList* dl, const ImVec2 corners[4], const Gizmo2DStyle& style = {},
						 ImVec2* outRotateKnob = nullptr);

/**
 * @brief Media-agnostic 8-handle + rotate-stem selection gizmo.
 * @details Shift = proportional on corners / 15° snap on rotate; Alt = scale about centre.
 * `drag()` computes a plain `BoxXform2D` — callers own geometry snapshotting and application.
 */
struct Gizmo2D {
	Gizmo2DStyle style;
	BoxXform2D xform;
	glm::vec2 startContent{0.f, 0.f};
	float startRotRad = 0.f;

	bool active() const { return xform.kind != GizmoDrag2D::None; }
	void end();

	/** @brief Draw bbox + 8 handles + optional rotate stem. Updates hover cursor when @p
	 * allowHover. */
	void draw(ImDrawList* dl, const CanvasMap2D& map, const CanvasRect2D& box,
			  bool allowHover) const;

	/** @brief Hit-test scale handles (0..7) or return -1. */
	int hitScaleHandle(const CanvasMap2D& map, const CanvasRect2D& box,
					   const ImVec2& mousePx) const;

	/** @brief Hit-test rotate stem knob or outer corner rotate zones. */
	bool hitRotate(const CanvasMap2D& map, const CanvasRect2D& box, const ImVec2& mousePx) const;

	/**
	 * @brief Begin a Scale or Rotate drag if a handle/rotate zone was clicked.
	 * @param ctrlRotate when true, Ctrl+click on a scale handle starts Rotate.
	 */
	bool beginClick(const CanvasMap2D& map, const CanvasRect2D& box, const ImVec2& mousePx,
					const glm::vec2& mouseContent, bool shift, bool alt, bool ctrlRotate = false);

	/** @brief Begin translating the selection (click inside bbox, not on a handle). */
	void beginMove(const CanvasRect2D& box, const glm::vec2& mouseContent);

	/**
	 * @brief Compute updated `BoxXform2D` for the active drag and set the OS cursor.
	 * @return true while a drag is active and @p outXform is populated.
	 */
	bool drag(const CanvasMap2D& map, const glm::vec2& mouseContent, bool shift, bool alt,
			  BoxXform2D& outXform);
};

/**
 * @brief ImGui X / Y / W / H / Rotate fields (via `DragFloatExpr`) emitting `BoxXform2D`.
 */
struct GizmoNumeric2D {
	float rotateDeg = 0.f;
	bool showRotate = true;

	/**
	 * @brief Draw fields; calls @p onApply with each changed `BoxXform2D` (Move / Scale / Rotate).
	 * @return true when any field changed this frame.
	 */
	bool drawFields(CanvasRect2D& box, bool valid,
					const std::function<void(const BoxXform2D&)>& onApply);
};

} // namespace rigkit
