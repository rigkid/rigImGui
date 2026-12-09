#pragma once

/**
 * @file PresentImage.h
 * @brief ImGui blit of a GL color texture using RigKit TextureYOrigin.
 * @details Packs must not invent V-flip UVs. Call this (or
 * `presentUvForScreenTopLeft` + AddImage) so 2D TopLeft and 3D BottomLeft
 * attachments both present upright.
 */

#include "rendering/TextureYOrigin.h"

#include <imgui.h>
#include <algorithm>
#include <cstdint>

namespace rigkit {

/**
 * @brief Draw an alpha checkerboard clipped to `[p0, p1]`.
 * @details Shared by LayerStack, DualColorSlots, and image/swatch chrome.
 */
inline void drawCheckerboard(ImDrawList* dl, ImVec2 p0, ImVec2 p1, float step,
							 ImU32 c0 = IM_COL32(72, 72, 76, 255),
							 ImU32 c1 = IM_COL32(52, 52, 56, 255)) {
	if (!dl || p1.x <= p0.x || p1.y <= p0.y) {
		return;
	}
	const float s = std::max(3.f, step);
	dl->PushClipRect(p0, p1, true);
	for (float y = p0.y; y < p1.y; y += s) {
		const int iy = static_cast<int>((y - p0.y) / s);
		for (float x = p0.x; x < p1.x; x += s) {
			const int ix = static_cast<int>((x - p0.x) / s);
			dl->AddRectFilled(ImVec2(x, y), ImVec2(x + s, y + s), ((ix + iy) & 1) ? c1 : c0);
		}
	}
	dl->PopClipRect();
}

/**
 * @brief Draw a GL texture into an ImGui draw list with upright screen Y.
 * @param origin Writer convention of @p texId (`Canvas::colorYOrigin()`,
 *        `MeshPresentTarget::kColorYOrigin`, or TopLeft for CPU uploads).
 * @param uMax / @p vMax Used subrect in [0,1] when the viewport is smaller than the FBO.
 */
inline void addImagePresent(ImDrawList* dl, unsigned texId, ImVec2 p0, ImVec2 p1,
							TextureYOrigin origin, float uMax = 1.f, float vMax = 1.f,
							ImU32 col = IM_COL32_WHITE) {
	if (!dl || !texId) {
		return;
	}
	const PresentUv uv = presentUvForScreenTopLeft(origin, uMax, vMax);
	dl->AddImage(static_cast<ImTextureID>(static_cast<intptr_t>(texId)), p0, p1,
				 ImVec2(uv.u0, uv.v0), ImVec2(uv.u1, uv.v1), col);
}

} // namespace rigkit
