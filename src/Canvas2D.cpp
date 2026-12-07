#include "Canvas2D.h"

#include "UiDpi.h"

#include <algorithm>
#include <cmath>

namespace rigkit {
namespace {

void normalizeRect(const ImVec2& a, const ImVec2& b, ImVec2& r0, ImVec2& r1) {
	r0 = ImVec2(std::min(a.x, b.x), std::min(a.y, b.y));
	r1 = ImVec2(std::max(a.x, b.x), std::max(a.y, b.y));
}

} // namespace

void canvasZoom(CanvasView2D& view, const ecs::CSpatialFrame& frame, const glm::vec2& localPx,
				float factor, const CanvasNavConfig& cfg) {
	if (factor == 1.f || factor <= 0.f || view.scale <= 0.f) {
		return;
	}
	const bool yUp = frame.screenYUp();
	const float oldScale = view.scale;
	const float syOld = yUp ? -oldScale : oldScale;
	const glm::vec2 pt{(localPx.x - view.originPx.x) / oldScale,
					   (localPx.y - view.originPx.y) / syOld};
	view.scale = std::clamp(oldScale * factor, cfg.minScale, cfg.maxScale);
	if (yUp) {
		view.originPx.x = localPx.x - pt.x * view.scale;
		view.originPx.y = localPx.y + pt.y * view.scale;
	} else {
		view.originPx = localPx - pt * view.scale;
	}
}

void canvasWheel(CanvasView2D& view, const ecs::CSpatialFrame& frame, const glm::vec2& localPx,
				 float wheel, const CanvasNavConfig& cfg) {
	if (wheel == 0.f) {
		return;
	}
	canvasZoom(view, frame, localPx, wheel > 0.f ? cfg.wheelFactor : (1.f / cfg.wheelFactor), cfg);
}

void canvasPan(CanvasView2D& view, const glm::vec2& deltaPx) {
	view.originPx.x += deltaPx.x;
	view.originPx.y += deltaPx.y;
}

CanvasNavState canvasHandleNavigation(CanvasView2D& view, const ecs::CSpatialFrame& frame,
									  const ImVec2& canvasPos, bool hovered, bool active,
									  bool allowLeftPan, bool allowKeys,
									  const CanvasNavConfig& cfg) {
	CanvasNavState out{};
	const ImGuiIO& io = ImGui::GetIO();
	const glm::vec2 localPx{io.MousePos.x - canvasPos.x, io.MousePos.y - canvasPos.y};

	if (hovered && io.MouseWheel != 0.f) {
		canvasWheel(view, frame, localPx, io.MouseWheel, cfg);
		out.navigated = true;
	}
	if (hovered && io.MouseWheelH != 0.f) {
		constexpr float kWheelPanPx = 40.f;
		canvasPan(view, {io.MouseWheelH * kWheelPanPx, 0.f});
		out.navigated = true;
	}
	if ((hovered || active) && allowKeys && !io.WantTextInput) {
		const bool zoomIn =
			ImGui::IsKeyPressed(ImGuiKey_Equal) || ImGui::IsKeyPressed(ImGuiKey_KeypadAdd);
		const bool zoomOut =
			ImGui::IsKeyPressed(ImGuiKey_Minus) || ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract);
		if (zoomIn || zoomOut) {
			canvasZoom(view, frame, localPx, zoomIn ? cfg.wheelFactor : (1.f / cfg.wheelFactor),
					   cfg);
			out.navigated = true;
		}
	}

	const bool spaceChord =
		cfg.allowSpaceLeftPan && allowKeys && !io.WantTextInput && ImGui::IsKeyDown(ImGuiKey_Space);
	const bool ctrlChord = cfg.allowCtrlLeftPan && io.KeyCtrl;
	const bool panChord = ctrlChord || spaceChord;
	const bool middlePan = ImGui::IsMouseDown(ImGuiMouseButton_Middle);
	const bool leftPan = allowLeftPan && (panChord || cfg.allowUnmodifiedLeftPan) &&
						 ImGui::IsMouseDown(ImGuiMouseButton_Left);
	out.panChordHeld = allowLeftPan && panChord;
	out.panning = active && (middlePan || leftPan);
	if (out.panning) {
		if (io.MouseDelta.x != 0.f || io.MouseDelta.y != 0.f) {
			canvasPan(view, {io.MouseDelta.x, io.MouseDelta.y});
			out.navigated = true;
		}
		ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
	} else if (hovered && allowLeftPan && spaceChord) {
		ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
	}

	if (out.navigated) {
		view.fitted = true;
	}
	return out;
}

void canvasFit(CanvasView2D& view, const ecs::CSpatialFrame& frame, const ImVec2& canvasSize,
			   const CanvasRect2D& world, float marginPx, const CanvasNavConfig& cfg) {
	if (canvasSize.x < 40.f || canvasSize.y < 40.f) {
		return;
	}
	const float worldW = std::max(1.f, std::fabs(world.maxX - world.minX));
	const float worldH = std::max(1.f, std::fabs(world.maxY - world.minY));
	const float availW = std::max(1.f, canvasSize.x - 2.f * marginPx);
	const float availH = std::max(1.f, canvasSize.y - 2.f * marginPx);
	const float sx = availW / worldW;
	const float sy = availH / worldH;
	view.scale = std::clamp(std::min(sx, sy), cfg.minScale, cfg.maxScale);
	const float midX = (world.minX + world.maxX) * 0.5f;
	const float midY = (world.minY + world.maxY) * 0.5f;
	view.originPx.x = canvasSize.x * 0.5f - midX * view.scale;
	if (frame.screenYUp()) {
		view.originPx.y = canvasSize.y * 0.5f + midY * view.scale;
	} else {
		view.originPx.y = canvasSize.y * 0.5f - midY * view.scale;
	}
}

void drawCanvasGrid(ImDrawList* dl, const CanvasMap2D& map, const CanvasRect2D& rect, float step,
					ImU32 col) {
	if (!dl || map.scale <= 0.f || step < 0.05f) {
		return;
	}
	const float x0 = std::min(rect.minX, rect.maxX);
	const float x1 = std::max(rect.minX, rect.maxX);
	const float y0 = std::min(rect.minY, rect.maxY);
	const float y1 = std::max(rect.minY, rect.maxY);
	for (float x = x0 + step; x < x1 - 0.01f; x += step) {
		dl->AddLine(map.toScreen({x, y0}), map.toScreen({x, y1}), col, 1.f);
	}
	for (float y = y0 + step; y < y1 - 0.01f; y += step) {
		dl->AddLine(map.toScreen({x0, y}), map.toScreen({x1, y}), col, 1.f);
	}
}

void drawCanvasSheet(ImDrawList* dl, const CanvasMap2D& map, const CanvasRect2D& rect,
					 ImU32 fillCol, ImU32 borderCol, float borderPx) {
	if (!dl || map.scale <= 0.f) {
		return;
	}
	ImVec2 r0;
	ImVec2 r1;
	normalizeRect(map.toScreen({rect.minX, rect.minY}), map.toScreen({rect.maxX, rect.maxY}), r0,
				  r1);
	if ((fillCol & IM_COL32_A_MASK) != 0) {
		dl->AddRectFilled(r0, r1, fillCol);
	}
	if ((borderCol & IM_COL32_A_MASK) != 0 && borderPx > 0.f) {
		dl->AddRect(r0, r1, borderCol, 0.f, 0, borderPx);
	}
}

void drawCanvasSheetGuides(ImDrawList* dl, const CanvasMap2D& map, const CanvasRect2D& pageRect,
						   const CanvasInsets2D& margins, const CanvasInsets2D& bleed,
						   const CanvasInsets2D& slug, const CanvasSheetGuideStyle& style) {
	if (!dl || map.scale <= 0.f) {
		return;
	}
	const float x0 = std::min(pageRect.minX, pageRect.maxX);
	const float x1 = std::max(pageRect.minX, pageRect.maxX);
	const float y0 = std::min(pageRect.minY, pageRect.maxY);
	const float y1 = std::max(pageRect.minY, pageRect.maxY);
	const float w = x1 - x0;
	const float h = y1 - y0;

	auto drawOutset = [&](const CanvasInsets2D& out, ImU32 col, float px) {
		const float l = std::max(0.f, out.left);
		const float r = std::max(0.f, out.right);
		const float t = std::max(0.f, out.top);
		const float b = std::max(0.f, out.bottom);
		const float minY = map.yUp ? (y0 - b) : (y0 - t);
		const float maxY = map.yUp ? (y1 + t) : (y1 + b);
		ImVec2 r0;
		ImVec2 r1;
		normalizeRect(map.toScreen({x0 - l, minY}), map.toScreen({x1 + r, maxY}), r0, r1);
		dl->AddRect(r0, r1, col, 0.f, 0, px);
	};

	if (style.showSlug && !slug.allZero()) {
		drawOutset(slug, style.slugCol, style.slugPx);
	}
	if (style.showBleed && !bleed.allZero()) {
		drawOutset(bleed, style.bleedCol, style.bleedPx);
	}
	if (style.showMargins && !margins.allZero()) {
		const float l = std::max(0.f, margins.left);
		const float r = std::max(0.f, margins.right);
		const float t = std::max(0.f, margins.top);
		const float b = std::max(0.f, margins.bottom);
		if (l + r < w && t + b < h) {
			const float minY = map.yUp ? (y0 + b) : (y0 + t);
			const float maxY = map.yUp ? (y1 - t) : (y1 - b);
			ImVec2 r0;
			ImVec2 r1;
			normalizeRect(map.toScreen({x0 + l, minY}), map.toScreen({x1 - r, maxY}), r0, r1);
			dl->AddRect(r0, r1, style.marginCol, 0.f, 0, style.marginPx);
		}
	}
}

void drawCanvasMarquee(ImDrawList* dl, const CanvasMap2D& map, const glm::vec2& a,
					   const glm::vec2& b, ImU32 fillCol, ImU32 borderCol) {
	if (!dl || map.scale <= 0.f) {
		return;
	}
	ImVec2 r0;
	ImVec2 r1;
	normalizeRect(map.toScreen(a), map.toScreen(b), r0, r1);
	dl->AddRectFilled(r0, r1, fillCol);
	dl->AddRect(r0, r1, borderCol, 0.f, 0, uiPx(1.5f));
}

void drawCanvasToolCursor(ImDrawList* dl, const ImVec2& mousePos, const CanvasCursorSpec& spec) {
	ImGui::SetMouseCursor(spec.osCursor);
	if (!dl) {
		return;
	}
	if (spec.crosshair) {
		const float arm = uiPx(7.f);
		const float gap = uiPx(2.5f);
		const ImU32 halo = IM_COL32(255, 255, 255, 210);
		const ImU32 col = IM_COL32(30, 34, 42, 235);
		dl->AddLine(ImVec2(mousePos.x - arm, mousePos.y), ImVec2(mousePos.x - gap, mousePos.y),
					halo, 2.4f);
		dl->AddLine(ImVec2(mousePos.x + gap, mousePos.y), ImVec2(mousePos.x + arm, mousePos.y),
					halo, 2.4f);
		dl->AddLine(ImVec2(mousePos.x, mousePos.y - arm), ImVec2(mousePos.x, mousePos.y - gap),
					halo, 2.4f);
		dl->AddLine(ImVec2(mousePos.x, mousePos.y + gap), ImVec2(mousePos.x, mousePos.y + arm),
					halo, 2.4f);
		dl->AddLine(ImVec2(mousePos.x - arm, mousePos.y), ImVec2(mousePos.x - gap, mousePos.y), col,
					1.2f);
		dl->AddLine(ImVec2(mousePos.x + gap, mousePos.y), ImVec2(mousePos.x + arm, mousePos.y), col,
					1.2f);
		dl->AddLine(ImVec2(mousePos.x, mousePos.y - arm), ImVec2(mousePos.x, mousePos.y - gap), col,
					1.2f);
		dl->AddLine(ImVec2(mousePos.x, mousePos.y + gap), ImVec2(mousePos.x, mousePos.y + arm), col,
					1.2f);
	}
	if (spec.ringRadiusPx > 0.f) {
		dl->AddCircle(mousePos, std::max(1.f, spec.ringRadiusPx), spec.ringCol, 0, 1.5f);
	}
	const ImVec2 at(mousePos.x + uiPx(14.f), mousePos.y + uiPx(14.f));
	if (!spec.glyph || spec.glyph[0] == '\0') {
		if (spec.hollowBadge) {
			const ImVec2 a(at.x + uiPx(10.f), at.y + uiPx(4.f));
			const ImVec2 b(at.x + uiPx(4.f), at.y + uiPx(10.f));
			dl->AddTriangleFilled(at, a, b, IM_COL32(245, 245, 250, 255));
			dl->AddTriangle(at, a, b, IM_COL32(30, 32, 40, 255), 1.25f);
		}
		return;
	}
	const ImU32 shadow = IM_COL32(20, 22, 28, 220);
	const ImU32 ink = spec.hollowBadge ? IM_COL32(245, 245, 250, 255) : IM_COL32(30, 32, 40, 255);
	dl->AddText(ImVec2(at.x + 1.f, at.y + 1.f), shadow, spec.glyph);
	dl->AddText(at, ink, spec.glyph);
	if (spec.suffix && spec.suffix[0] != '\0') {
		const float w = ImGui::CalcTextSize(spec.glyph).x;
		dl->AddText(ImVec2(at.x + w + uiPx(2.f) + 1.f, at.y + 1.f), shadow, spec.suffix);
		dl->AddText(ImVec2(at.x + w + uiPx(2.f), at.y), ink, spec.suffix);
	}
}

} // namespace rigkit
