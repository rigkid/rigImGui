#pragma once

#include <imgui.h>

namespace rigkit {

/**
 * @brief On and off colours for one status LED.
 * @details `glow` 0 builds a lighter disc from `on`. The label colour is used
 * only when drawLed is given a label.
 */
struct LedColors {
	ImU32 off = IM_COL32(50, 52, 58, 255);
	ImU32 on = IM_COL32(70, 210, 90, 255);
	ImU32 glow = 0;
	ImVec4 label = ImVec4(0.45f, 1.f, 0.55f, 1.f);
};

/** @brief Size of the disc relative to the current font. */
struct LedStyle {
	float radiusScale = 0.30f;
	bool innerGlow = true;
};

/**
 * @brief Layout options for one drawLed call.
 * @details Does not store state between frames.
 */
struct LedOptions {
	const char* label = nullptr;
	bool lit = true;
	bool labelOnlyWhenLit = true;
	/// 0 uses the text line height. Pass GetFrameHeight() beside a Selectable.
	float rowHeight = 0.f;
	LedStyle style;
};

/** @brief Colours from an on colour. Off stays the dark disc. */
LedColors ledColorsFrom(ImVec4 onRgba, ImU32 off = IM_COL32(50, 52, 58, 255));
/** @brief Colours from an on colour. The label is a lighter version of `on`. */
LedColors ledColorsFrom(ImU32 on, ImU32 off = IM_COL32(50, 52, 58, 255));

LedColors ledOk();
LedColors ledWarn();
LedColors ledError();
LedColors ledPaused();
LedColors ledOff();

/**
 * @brief Inline status LED. Advances the layout cursor.
 * @details Lit draws `colors.on` (and a smaller glow). Unlit draws `colors.off`
 * with no glow. An optional label sits to the right. Does not decide what
 * the light means.
 * @return True when the disc is hovered.
 */
bool drawLed(const LedColors& colors, const LedOptions& opts = {});

/// @brief Same as drawLed with colours built from @p onRgba.
inline bool drawLed(ImVec4 onRgba, const LedOptions& opts = {}) {
	return drawLed(ledColorsFrom(onRgba), opts);
}

/**
 * @brief One LED at a screen-space centre.
 * @details Does not advance the layout cursor.
 */
void drawLedAt(ImVec2 centre, float radius, ImU32 colour, bool innerGlow = true);

/**
 * @brief Fill a screen rectangle with a uniform LED grid.
 * @details Does not advance the layout cursor. Does nothing when `cols` or
 * `rows` is below 1, or the rectangle is smaller than the padding.
 */
void drawLedGrid(ImVec2 rectMin, ImVec2 rectMax, int cols, int rows, ImU32 colour,
				 float padding = 4.f, bool innerGlow = true);

} // namespace rigkit
