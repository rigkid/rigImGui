#pragma once

#include "LayerModel.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace rigkit {

/// Transient UI state owned by a Layers panel (inline rename buffer, etc.).
struct LayerStackState {
	uint64_t renamingId = 0;
	bool hasRenaming = false;
	bool focusRename = false;
	char renameBuf[256] = {};

	void beginRename(uint64_t id, const std::string& currentName);
	void cancelRename();
};

/// Optional visual tuning for `drawLayerStackBody` (all defaults match baseline).
struct LayerStackStyle {
	float thumbSide = 0.f; ///< 0 = compact text row; >0 = thumbnail side in 1x px (scaled by DPI).
	float depthIndentPx = 14.f; ///< Per-level indent in 1x px (scaled by DPI).
	const char* payloadTag = "RIG_LAYER_STACK";
	const char* emptyText = "No layers";
};

/**
 * @brief Compute pinned header height for `LayerHeaderOpts` (0 when no header options active).
 */
float layerStackHeaderHeight(const gui::LayerHeaderOpts& opts, float extraRowsHeight = 0.f);

/**
 * @brief Draw the opt-in pinned top bar (Blend Mode / Opacity / Fill + optional extra row).
 */
void drawLayerStackHeader(const gui::LayerHeaderOpts& opts,
						  const std::function<void()>& extraDraw = nullptr);

/**
 * @brief Draw the unified opt-in Layers list body.
 * @details Callers supply @p rows in **top = front** display order.
 *          Baseline row renders `[eye (left)] [lock] [name]` with a full-row
 *          selection highlight behind the entire row span (no selection icon).
 *          Every extra feature (fold, color chip, thumb, mask, rename, drag-drop,
 *          badge, context menu) is strictly opt-in via `gui::LayerRowDesc`.
 */
void drawLayerStackBody(const char* listId, const std::vector<gui::LayerRowDesc>& rows,
						const gui::LayerStackCallbacks& cb, LayerStackState& state,
						const LayerStackStyle& style = {});

/**
 * @brief Draw the pinned Layers footer strip: baseline `+` (add), optional
 *        domain-specific extra icons, and `Delete` (trash).
 */
void drawLayerStackFooter(const gui::LayerFooterOpts& opts,
						  const std::function<void()>& extraButtons = nullptr);

} // namespace rigkit
