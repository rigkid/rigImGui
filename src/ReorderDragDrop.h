#pragma once

#include <imgui.h>

namespace rigkit {

enum class DropZone { Before, Into, After };

/** @brief Result of an index-based list reorder drop. */
struct IndexDropResult {
	bool accepted = false;
	int dragged = -1;
	int target = -1;
	DropZone zone = DropZone::Before;
};

/**
 * @brief Flat- or nested-list drag-reorder (layers, pipeline steps, effect chains).
 * @details Call immediately after the row's interactive ImGui item.
 * Before/After zones use the top/bottom thirds of [rowMinY, rowMaxY];
 * when @p allowNest is true, the middle third emits DropZone::Into.
 */
IndexDropResult ReorderDragDropIndexRow(const char* payloadTag, int index, const char* previewLabel,
										float rowMinY, float rowMaxY, bool allowNest = false);

} // namespace rigkit
