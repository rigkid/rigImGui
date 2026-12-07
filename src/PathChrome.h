#pragma once

/**
 * @file
 * @brief Universal Bezier anchor, tangent handle, path outline, and pen-preview chrome over
 * `ecs::CPath` and `CanvasMap2D`.
 */

#include <glm/glm.hpp>
#include <imgui.h>

#include "CPath.h"
#include "Canvas2D.h"

namespace rigkit {

/// Selected part on a path command when highlighting Bezier handles/anchors.
enum class PathChromePart : int { None = 0, Endpoint = 1, Control1 = 2, Control2 = 3 };

/// Optional 2D rigid local-to-content transform for paths stored in entity-local space.
struct PathLocalXform2D {
	glm::vec2 offset{0.f, 0.f};
	float angleRad = 0.f;
};

/// Bezier knob and anchor visual style.
struct PathChromeStyle {
	bool showHandles = true;
	bool handlesOnSelectedOnly = false;
	float handlePx = 3.5f;	 ///< Handle knob radius in 1x design px (scaled via uiPx()).
	float nodePx = 3.5f;	 ///< Anchor radius in 1x design px (scaled via uiPx()).
	int handleShape = 0;	 ///< 0 = Circle, 1 = Square.
	int nodeTypeDisplay = 0; ///< 0 = Auto (smooth circle, corner square), 1 = Circles, 2 = Squares.
	ImU32 handleCol = IM_COL32(100, 160, 255, 180);
	ImU32 handleFill = IM_COL32(100, 160, 255, 230);
	ImU32 handleOutline = 0; ///< Optional handle ring (0 = none).
	ImU32 handleSelected = IM_COL32(255, 140, 60, 255);
	ImU32 nodeFill = IM_COL32(32, 32, 40, 255);
	ImU32 nodeOutline = IM_COL32(255, 255, 255, 230);
	ImU32 nodeSelected = IM_COL32(255, 140, 60, 255);
};

/// Screen-constant pick slop in content units (`uiPx(nodePx + 3.5f) / scale`).
float pathChromeHitContent(const CanvasMap2D& map, const PathChromeStyle& style = {});

/// Draw a `CPath` outline directly to `dl` with zero per-frame heap allocations.
void drawPathOutline(ImDrawList* dl, const CanvasMap2D& map, const ecs::CPath& path, ImU32 col,
					 float thicknessPx = 1.5f, const PathLocalXform2D* localXf = nullptr);

/**
 * @brief Draw Bezier anchors and tangent handle stems/knobs for a `CPath`.
 * @param selectedCommand Command index highlighted with `style.nodeSelected` / `handleSelected`,
 * or -1 for none.
 * @param selectedPart Highlights either the anchor or one of its control handles.
 * @param localXf Optional local-to-content rigid transform (null = path is already in content
 * space).
 */
void drawPathAnchors(ImDrawList* dl, const CanvasMap2D& map, const ecs::CPath& path,
					 int selectedCommand = -1, const PathChromeStyle& style = {},
					 PathChromePart selectedPart = PathChromePart::Endpoint,
					 const PathLocalXform2D* localXf = nullptr);

/**
 * @brief Pen drag preview: cubic from previous point plus symmetric handle stems at @p downContent.
 * @param fromContent Previous path endpoint; null draws first-point handle stems only.
 * @param hasOutgoing When true, @p outgoingContent is `c1` of the preview cubic.
 */
void drawPenPreview(ImDrawList* dl, const CanvasMap2D& map, const glm::vec2* fromContent,
					bool hasOutgoing, const glm::vec2& outgoingContent,
					const glm::vec2& downContent, const glm::vec2& mouseContent,
					ImU32 curveCol = IM_COL32(255, 180, 80, 220),
					ImU32 handleCol = IM_COL32(100, 160, 255, 200));

/**
 * @brief Idle pen chrome: last-point handle stems plus a rubber band to the cursor.
 * @param previewCurve When true and @p hasOutgoing is true, draws a live cubic preview to cursor;
 * otherwise draws a straight rubber-band line.
 */
void drawPenRubberBand(ImDrawList* dl, const CanvasMap2D& map, const glm::vec2& fromContent,
					   bool hasOutgoing, const glm::vec2& outgoingContent,
					   const glm::vec2& mouseContent, bool previewCurve = false,
					   ImU32 curveCol = IM_COL32(255, 180, 80, 180),
					   ImU32 handleCol = IM_COL32(100, 160, 255, 200));

} // namespace rigkit
