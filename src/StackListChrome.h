#pragma once

#include <imgui.h>

namespace rigkit {

/**
 * @brief Shared stack / list chrome for Layers, Scene-like trees, and pack panels.
 * @details Photoshop-style zones as free helpers: indent / fold, preview thumb,
 *          mask thumb, name select, footer icons, borderless list shell. Callers
 *          own POD, undo, and thumbnail baking (pass ImTextureID only).
 *          Sibling standard chrome: CameraViewWindow, IMui::registerToolAction
 *          (Toolbar), HostPanel::Layers / Scene. Does not own a panel class and
 *          does not bake GPU thumbs.
 */

/** @brief Row height: max(frame height, @p thumbSide). */
float stackRowHeight(float thumbSide = 0.f);

/** @brief Pixels of left indent for @p depth (default 14 px per level). */
float stackDepthIndentPx(int depth, float perLevel = 14.f);

/**
 * @brief Advance the cursor X by depth indent (+ @p extraPx).
 * @details Use for flat stacks and clip-to nesting. Scene TreeNode owns its
 *          own indent; call this only for manual rows.
 */
void stackRowIndent(int depth, float perLevel = 14.f, float extraPx = 0.f);

/**
 * @brief Vertically center the next item in a row that started at @p rowY.
 */
void stackRowCenterY(float rowY, float rowH, float itemH);

/**
 * @brief Group / disclosure fold arrow under the current ImGui ID.
 * @return True when children should draw.
 */
bool drawStackFold(bool defaultOpen = true);

/**
 * @brief Layer / entity preview slot.
 * @param tex Non-zero draws ImGui::Image; else a framed placeholder (@p glyph or empty).
 * @return True when the thumb was clicked.
 */
bool drawStackThumb(ImTextureID tex, float side, const char* placeholderGlyph = nullptr);

/**
 * @brief Mask preview slot (slightly smaller than layer thumb by convention).
 * @param tex Non-zero draws the mask; else an empty framed rect.
 * @return True when the mask slot was clicked.
 */
bool drawStackMaskThumb(ImTextureID tex, float side);

/**
 * @brief Name hit-target at fixed height (Selectable).
 * @param flags Pass ImGuiSelectableFlags_AllowDoubleClick when renaming on double-click.
 */
bool drawStackNameSelect(const char* label, bool selected, float width, float height,
						 ImGuiSelectableFlags flags = 0);

/**
 * @brief Square footer / chrome icon at frame height.
 * @details Label is `glyph###id` so rows stay unique under PushID. Falls back to
 *          @p fallback when @p glyph is null or empty.
 */
bool drawStackFooterIcon(const char* id, const char* glyph, const char* fallback);

/**
 * @brief Borderless scrolling stack body.
 * @param heightReserve Extra bottom reserve when the panel does not use
 *        ImGuiPanel::renderFooter (0 when the panel owns the footer strip).
 */
bool beginStackList(const char* id, float heightReserve = 0.f);
void endStackList();

/** @brief Default ImGuiPanel::footerHeight for one icon row + spacing. */
float stackFooterHeight();

} // namespace rigkit
