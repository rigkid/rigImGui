#include "Gizmo2D.h"

#include <algorithm>
#include <cmath>

#include "ImGuiExpr.h"
#include "UiDpi.h"

namespace rigkit {
namespace {

constexpr float kPi = 3.14159265f;

bool boxValid(const CanvasRect2D& b) {
	return std::abs(b.width()) > 1e-6f || std::abs(b.height()) > 1e-6f;
}

glm::vec2 rotateKnobContent(const CanvasMap2D& map, const CanvasRect2D& box,
							const Gizmo2DStyle& style) {
	const float stemPx = uiPx(style.rotateStemPx);
	const float stemContent = stemPx / std::max(0.05f, map.scale);
	const float topY = map.yUp ? box.maxY : box.minY;
	const float upSign = map.yUp ? 1.f : -1.f;
	return {box.minX + box.width() * 0.5f, topY + upSign * stemContent};
}

} // namespace

void gizmoBoxHandlePositions(const CanvasRect2D& box, glm::vec2 out[8]) {
	const float x0 = box.minX;
	const float y0 = box.minY;
	const float x1 = box.maxX;
	const float y1 = box.maxY;
	const float mx = (x0 + x1) * 0.5f;
	const float my = (y0 + y1) * 0.5f;
	out[0] = {x0, y0};
	out[1] = {x1, y0};
	out[2] = {x1, y1};
	out[3] = {x0, y1};
	out[4] = {mx, y0};
	out[5] = {x1, my};
	out[6] = {mx, y1};
	out[7] = {x0, my};
}

glm::vec2 gizmoScaleOrigin(const CanvasRect2D& box, int handle, bool aboutCentre) {
	const float x0 = box.minX;
	const float y0 = box.minY;
	const float x1 = box.maxX;
	const float y1 = box.maxY;
	const float mx = (x0 + x1) * 0.5f;
	const float my = (y0 + y1) * 0.5f;
	if (aboutCentre) {
		return {mx, my};
	}
	switch (handle) {
	case 0:
		return {x1, y1};
	case 1:
		return {x0, y1};
	case 2:
		return {x0, y0};
	case 3:
		return {x1, y0};
	case 4:
		return {mx, y1};
	case 5:
		return {x0, my};
	case 6:
		return {mx, y0};
	case 7:
		return {x1, my};
	default:
		return {x0, y0};
	}
}

ImGuiMouseCursor gizmoScaleCursor(int handle, bool yUp) {
	if (handle < 0 || handle >= 8) {
		return ImGuiMouseCursor_Arrow;
	}
	static const ImGuiMouseCursor kYDown[8] = {
		ImGuiMouseCursor_ResizeNWSE, ImGuiMouseCursor_ResizeNESW, ImGuiMouseCursor_ResizeNWSE,
		ImGuiMouseCursor_ResizeNESW, ImGuiMouseCursor_ResizeNS,	  ImGuiMouseCursor_ResizeEW,
		ImGuiMouseCursor_ResizeNS,	 ImGuiMouseCursor_ResizeEW};
	static const ImGuiMouseCursor kYUp[8] = {
		ImGuiMouseCursor_ResizeNESW, ImGuiMouseCursor_ResizeNWSE, ImGuiMouseCursor_ResizeNESW,
		ImGuiMouseCursor_ResizeNWSE, ImGuiMouseCursor_ResizeNS,	  ImGuiMouseCursor_ResizeEW,
		ImGuiMouseCursor_ResizeNS,	 ImGuiMouseCursor_ResizeEW};
	return yUp ? kYUp[handle] : kYDown[handle];
}

void gizmoSetScaleCursor(int handle, bool yUp) {
	if (handle >= 0 && handle < 8) {
		ImGui::SetMouseCursor(gizmoScaleCursor(handle, yUp));
	}
}

void gizmoScreenHandlePoints(ImVec2 minPx, ImVec2 maxPx, ImVec2 out[8]) {
	const float x0 = std::min(minPx.x, maxPx.x);
	const float x1 = std::max(minPx.x, maxPx.x);
	const float y0 = std::min(minPx.y, maxPx.y);
	const float y1 = std::max(minPx.y, maxPx.y);
	const float mx = (x0 + x1) * 0.5f;
	const float my = (y0 + y1) * 0.5f;
	out[0] = {x0, y0};
	out[1] = {x1, y0};
	out[2] = {x1, y1};
	out[3] = {x0, y1};
	out[4] = {mx, y0};
	out[5] = {x1, my};
	out[6] = {mx, y1};
	out[7] = {x0, my};
}

int gizmoHitScreenHandle(ImVec2 minPx, ImVec2 maxPx, ImVec2 mousePx, float padPx) {
	ImVec2 pts[8];
	gizmoScreenHandlePoints(minPx, maxPx, pts);
	const float r2 = padPx * padPx;
	for (int i = 0; i < 8; ++i) {
		const float dx = mousePx.x - pts[i].x;
		const float dy = mousePx.y - pts[i].y;
		if (dx * dx + dy * dy <= r2) {
			return i;
		}
	}
	return -1;
}

void gizmoDrawScreenHandles(ImDrawList* dl, ImVec2 minPx, ImVec2 maxPx, const Gizmo2DStyle& style) {
	if (!dl) {
		return;
	}
	const float r = uiPx(style.handleRadiusPx);
	ImVec2 pts[8];
	gizmoScreenHandlePoints(minPx, maxPx, pts);
	for (int i = 0; i < 8; ++i) {
		const ImVec2 a(pts[i].x - r, pts[i].y - r);
		const ImVec2 b(pts[i].x + r, pts[i].y + r);
		dl->AddRectFilled(a, b, style.handleFill);
		if (style.handleOutline != 0) {
			dl->AddRect(a, b, style.handleOutline, 0.f, 0, uiPx(1.f));
		}
	}
}

ImVec2 gizmoQuadRotateHandle(const ImVec2 corners[4], float stemPx) {
	const ImVec2 topMid((corners[0].x + corners[1].x) * 0.5f, (corners[0].y + corners[1].y) * 0.5f);
	const float ex = corners[1].x - corners[0].x;
	const float ey = corners[1].y - corners[0].y;
	const float len = std::hypot(ex, ey);
	float nx = 0.f;
	float ny = -1.f;
	if (len > 1e-4f) {
		nx = ey / len;
		ny = -ex / len;
	}
	const float stem = uiPx(stemPx);
	return {topMid.x + nx * stem, topMid.y + ny * stem};
}

int gizmoHitQuadCorners(const ImVec2 corners[4], ImVec2 mousePx, float radiusPx) {
	const float r = uiPx(radiusPx);
	const float r2 = r * r;
	for (int i = 0; i < 4; ++i) {
		const float dx = mousePx.x - corners[i].x;
		const float dy = mousePx.y - corners[i].y;
		if (dx * dx + dy * dy <= r2) {
			return i;
		}
	}
	return -1;
}

bool gizmoHitScreenKnob(ImVec2 knobPx, ImVec2 mousePx, float radiusPx) {
	const float r = uiPx(radiusPx);
	const float dx = mousePx.x - knobPx.x;
	const float dy = mousePx.y - knobPx.y;
	return dx * dx + dy * dy <= r * r;
}

void gizmoDrawQuadChrome(ImDrawList* dl, const ImVec2 corners[4], const Gizmo2DStyle& style,
						 ImVec2* outRotateKnob) {
	const ImVec2 rotKnob = gizmoQuadRotateHandle(corners, style.rotateStemPx);
	if (outRotateKnob) {
		*outRotateKnob = rotKnob;
	}
	if (!dl) {
		return;
	}
	const float lineW = uiPx(style.boxThicknessPx);
	if (style.drawBox) {
		dl->AddPolyline(corners, 4, style.boxCol, ImDrawFlags_Closed, lineW);
	}
	const float r = uiPx(style.handleRadiusPx);
	if (style.showRotate) {
		const ImVec2 topMid((corners[0].x + corners[1].x) * 0.5f,
							(corners[0].y + corners[1].y) * 0.5f);
		dl->AddLine(topMid, rotKnob, style.rotateFill, lineW);
		dl->AddCircleFilled(rotKnob, r, style.rotateFill);
		if (style.rotateOutline != 0) {
			dl->AddCircle(rotKnob, r, style.rotateOutline, 0, uiPx(1.f));
		}
	}
	for (int i = 0; i < 4; ++i) {
		dl->AddCircleFilled(corners[i], r, style.handleFill);
		if (style.handleOutline != 0) {
			dl->AddCircle(corners[i], r, style.handleOutline, 0, uiPx(1.f));
		}
	}
}

void Gizmo2D::end() {
	xform = {};
	startContent = {0.f, 0.f};
	startRotRad = 0.f;
}

int Gizmo2D::hitScaleHandle(const CanvasMap2D& map, const CanvasRect2D& box,
							const ImVec2& mousePx) const {
	if (!boxValid(box) || map.scale <= 0.f) {
		return -1;
	}
	glm::vec2 pts[8];
	gizmoBoxHandlePositions(box, pts);
	const float hitR = uiPx(style.handleRadiusPx + style.scaleHitPadPx);
	const float r2 = hitR * hitR;
	for (int i = 0; i < 8; ++i) {
		const ImVec2 s = map.toScreen(pts[i]);
		const float dx = mousePx.x - s.x;
		const float dy = mousePx.y - s.y;
		if (dx * dx + dy * dy <= r2) {
			return i;
		}
	}
	return -1;
}

bool Gizmo2D::hitRotate(const CanvasMap2D& map, const CanvasRect2D& box,
						const ImVec2& mousePx) const {
	if (!style.showRotate || !boxValid(box) || map.scale <= 0.f) {
		return false;
	}
	const ImVec2 rotS = map.toScreen(rotateKnobContent(map, box, style));
	const float rotStemHitR = uiPx(style.handleRadiusPx + 6.f);
	const float rdx = mousePx.x - rotS.x;
	const float rdy = mousePx.y - rotS.y;
	if (rdx * rdx + rdy * rdy <= rotStemHitR * rotStemHitR) {
		return true;
	}
	glm::vec2 pts[8];
	gizmoBoxHandlePositions(box, pts);
	const ImVec2 center =
		map.toScreen({(box.minX + box.maxX) * 0.5f, (box.minY + box.maxY) * 0.5f});
	const float innerR = uiPx(style.handleRadiusPx + style.scaleHitPadPx + 1.f);
	const float outerR = uiPx(style.rotateCornerOuterPx);
	const float inner2 = innerR * innerR;
	const float outer2 = outerR * outerR;
	for (int i = 0; i < 4; ++i) {
		const ImVec2 sh = map.toScreen(pts[i]);
		const float dx = mousePx.x - sh.x;
		const float dy = mousePx.y - sh.y;
		const float d2 = dx * dx + dy * dy;
		if (d2 < inner2 || d2 > outer2) {
			continue;
		}
		const float vx = sh.x - center.x;
		const float vy = sh.y - center.y;
		const float mx = mousePx.x - center.x;
		const float my = mousePx.y - center.y;
		if (mx * vx + my * vy > vx * vx + vy * vy) {
			return true;
		}
	}
	return false;
}

void Gizmo2D::draw(ImDrawList* dl, const CanvasMap2D& map, const CanvasRect2D& box,
				   bool allowHover) const {
	if (!dl || !boxValid(box) || map.scale <= 0.f) {
		return;
	}
	const CanvasRect2D drawBox = (xform.kind == GizmoDrag2D::Scale) ? xform.liveBox : box;

	if (style.drawBox) {
		const ImVec2 s0 = map.toScreen({drawBox.minX, drawBox.minY});
		const ImVec2 s1 = map.toScreen({drawBox.maxX, drawBox.maxY});
		const ImVec2 rMin(std::min(s0.x, s1.x), std::min(s0.y, s1.y));
		const ImVec2 rMax(std::max(s0.x, s1.x), std::max(s0.y, s1.y));
		dl->AddRect(rMin, rMax, style.boxCol, 0.f, 0, uiPx(style.boxThicknessPx));
	}

	const float handleR = uiPx(style.handleRadiusPx);
	glm::vec2 pts[8];
	gizmoBoxHandlePositions(drawBox, pts);
	for (int i = 0; i < 8; ++i) {
		const ImVec2 s = map.toScreen(pts[i]);
		const ImVec2 a(s.x - handleR, s.y - handleR);
		const ImVec2 b(s.x + handleR, s.y + handleR);
		dl->AddRectFilled(a, b, style.handleFill);
		if (style.handleOutline != 0) {
			dl->AddRect(a, b, style.handleOutline, 0.f, 0, uiPx(1.f));
		}
	}

	if (style.showRotate) {
		const float topY = map.yUp ? drawBox.maxY : drawBox.minY;
		const ImVec2 topS = map.toScreen({drawBox.minX + drawBox.width() * 0.5f, topY});
		const ImVec2 rotS = map.toScreen(rotateKnobContent(map, drawBox, style));
		dl->AddLine(topS, rotS, style.boxCol, uiPx(style.boxThicknessPx));
		dl->AddCircleFilled(rotS, handleR + uiPx(1.5f), style.rotateFill);
		if (style.rotateOutline != 0) {
			dl->AddCircle(rotS, handleR + uiPx(1.5f), style.rotateOutline, 0, uiPx(1.5f));
		}
	}

	if (allowHover && xform.kind == GizmoDrag2D::None) {
		const ImVec2 mp = ImGui::GetIO().MousePos;
		const int h = hitScaleHandle(map, box, mp);
		if (h >= 0) {
			gizmoSetScaleCursor(h, map.yUp);
		} else if (hitRotate(map, box, mp)) {
			ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		}
	}
}

bool Gizmo2D::beginClick(const CanvasMap2D& map, const CanvasRect2D& box, const ImVec2& mousePx,
						 const glm::vec2& mouseContent, bool shift, bool alt, bool ctrlRotate) {
	if (!boxValid(box)) {
		return false;
	}
	xform = {};
	xform.startBox = box;
	xform.liveBox = box;
	xform.proportional = shift;
	xform.aboutCentre = alt;
	startContent = mouseContent;

	const int h = hitScaleHandle(map, box, mousePx);
	const bool wantRotate = style.showRotate && (hitRotate(map, box, mousePx) ||
												 (ctrlRotate && ImGui::GetIO().KeyCtrl && h >= 0));
	if (wantRotate) {
		xform.kind = GizmoDrag2D::Rotate;
		xform.handle = h;
		xform.rotateCenter = {(box.minX + box.maxX) * 0.5f, (box.minY + box.maxY) * 0.5f};
		startRotRad = std::atan2(mouseContent.y - xform.rotateCenter.y,
								 mouseContent.x - xform.rotateCenter.x);
		xform.angleRad = 0.f;
		return true;
	}
	if (h >= 0) {
		xform.kind = GizmoDrag2D::Scale;
		xform.handle = h;
		xform.scaleOrigin = gizmoScaleOrigin(box, h, alt);
		xform.scale = {1.f, 1.f};
		return true;
	}
	return false;
}

void Gizmo2D::beginMove(const CanvasRect2D& box, const glm::vec2& mouseContent) {
	xform = {};
	xform.kind = GizmoDrag2D::Move;
	xform.startBox = box;
	xform.liveBox = box;
	startContent = mouseContent;
}

bool Gizmo2D::drag(const CanvasMap2D& map, const glm::vec2& mouseContent, bool shift, bool alt,
				   BoxXform2D& outXform) {
	if (xform.kind == GizmoDrag2D::None) {
		return false;
	}
	xform.proportional = shift;
	xform.aboutCentre = alt;

	if (xform.kind == GizmoDrag2D::Move) {
		const glm::vec2 d = mouseContent - startContent;
		xform.delta = d;
		xform.liveBox = {xform.startBox.minX + d.x, xform.startBox.minY + d.y,
						 xform.startBox.maxX + d.x, xform.startBox.maxY + d.y};
		outXform = xform;
		ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
		return true;
	}

	if (xform.kind == GizmoDrag2D::Scale) {
		const glm::vec2 d = mouseContent - startContent;
		const float r0 = xform.startBox.minX;
		const float t0 = xform.startBox.minY;
		const float w0 = xform.startBox.width();
		const float h0 = xform.startBox.height();
		float nx = r0;
		float ny = t0;
		float nw = w0;
		float nh = h0;
		const int h = xform.handle;
		const float asp = (std::abs(h0) > 1e-6f) ? (w0 / h0) : 1.f;

		if (alt) {
			float dw = 0.f;
			float dh = 0.f;
			if (h == 0 || h == 3 || h == 7) {
				dw = -d.x;
			} else if (h == 1 || h == 2 || h == 5) {
				dw = d.x;
			}
			if (h == 0 || h == 1 || h == 4) {
				dh = -d.y;
			} else if (h == 2 || h == 3 || h == 6) {
				dh = d.y;
			}
			if (h == 4 || h == 6) {
				dw = 0.f;
			}
			if (h == 5 || h == 7) {
				dh = 0.f;
			}
			if (shift && h >= 0 && h < 4) {
				if (std::abs(dw) >= std::abs(dh)) {
					dh = ((dh < 0.f) ? -1.f : 1.f) * std::abs(dw) / asp;
				} else {
					dw = ((dw < 0.f) ? -1.f : 1.f) * std::abs(dh) * asp;
				}
			}
			nw = w0 + 2.f * dw;
			nh = h0 + 2.f * dh;
			nx = r0 + w0 * 0.5f - nw * 0.5f;
			ny = t0 + h0 * 0.5f - nh * 0.5f;
		} else {
			if (h == 0) {
				nw = w0 - d.x;
				nh = h0 - d.y;
			} else if (h == 1) {
				nw = w0 + d.x;
				nh = h0 - d.y;
			} else if (h == 2) {
				nw = w0 + d.x;
				nh = h0 + d.y;
			} else if (h == 3) {
				nw = w0 - d.x;
				nh = h0 + d.y;
			} else if (h == 4) {
				nh = h0 - d.y;
			} else if (h == 5) {
				nw = w0 + d.x;
			} else if (h == 6) {
				nh = h0 + d.y;
			} else if (h == 7) {
				nw = w0 - d.x;
			}
			if (shift && h >= 0 && h < 4) {
				if (std::abs(nw - w0) >= std::abs(nh - h0)) {
					nh = nw / asp;
				} else {
					nw = nh * asp;
				}
			}
			// Anchor liveBox against the opposite edge/corner even under proportional lock.
			if (h == 0 || h == 3 || h == 7) {
				nx = (r0 + w0) - nw;
			}
			if (h == 0 || h == 1 || h == 4) {
				ny = (t0 + h0) - nh;
			}
		}

		const float minExt = std::max(1e-4f, style.minBoxExtent);
		if (std::abs(nw) < minExt) {
			nw = (nw < 0.f) ? -minExt : minExt;
			if (!alt && (h == 0 || h == 3 || h == 7)) {
				nx = (r0 + w0) - nw;
			} else if (alt) {
				nx = r0 + w0 * 0.5f - nw * 0.5f;
			}
		}
		if (std::abs(nh) < minExt) {
			nh = (nh < 0.f) ? -minExt : minExt;
			if (!alt && (h == 0 || h == 1 || h == 4)) {
				ny = (t0 + h0) - nh;
			} else if (alt) {
				ny = t0 + h0 * 0.5f - nh * 0.5f;
			}
		}

		xform.liveBox = {nx, ny, nx + nw, ny + nh};
		xform.scaleOrigin = gizmoScaleOrigin(xform.startBox, h, alt);
		xform.scale = {(std::abs(w0) > 1e-6f) ? (nw / w0) : 1.f,
					   (std::abs(h0) > 1e-6f) ? (nh / h0) : 1.f};
		outXform = xform;
		gizmoSetScaleCursor(h, map.yUp);
		return true;
	}

	if (xform.kind == GizmoDrag2D::Rotate) {
		const glm::vec2 c = xform.rotateCenter;
		float angle = std::atan2(mouseContent.y - c.y, mouseContent.x - c.x) - startRotRad;
		if (shift) {
			constexpr float kStep = 15.f * kPi / 180.f;
			angle = std::round(angle / kStep) * kStep;
		}
		xform.angleRad = angle;
		outXform = xform;
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		return true;
	}
	return false;
}

bool GizmoNumeric2D::drawFields(CanvasRect2D& box, bool valid,
								const std::function<void(const BoxXform2D&)>& onApply) {
	if (!valid || !onApply) {
		ImGui::BeginDisabled();
		float z = 0.f;
		DragFloatExpr("X", &z);
		DragFloatExpr("Y", &z);
		DragFloatExpr("W", &z);
		DragFloatExpr("H", &z);
		if (showRotate) {
			DragFloatExpr("Rotate", &z);
		}
		ImGui::EndDisabled();
		return false;
	}

	float x = box.minX;
	float y = box.minY;
	float w = box.width();
	float h = box.height();
	const float x0 = x;
	const float y0 = y;
	const float w0 = w;
	const float h0 = h;
	bool changed = false;

	if (DragFloatExpr("X", &x, 0.1f)) {
		changed = true;
	}
	if (DragFloatExpr("Y", &y, 0.1f)) {
		changed = true;
	}
	if (DragFloatExpr("W", &w, 0.1f, 0.05f, 1.0e6f)) {
		changed = true;
	}
	if (DragFloatExpr("H", &h, 0.1f, 0.05f, 1.0e6f)) {
		changed = true;
	}
	float rot = rotateDeg;
	if (showRotate && DragFloatExpr("Rotate", &rot, 0.25f)) {
		changed = true;
	}
	if (!changed) {
		return false;
	}

	const glm::vec2 delta{x - x0, y - y0};
	if (std::abs(delta.x) > 1e-6f || std::abs(delta.y) > 1e-6f) {
		BoxXform2D xf;
		xf.kind = GizmoDrag2D::Move;
		xf.startBox = box;
		xf.liveBox = {x, y, x + w0, y + h0};
		xf.delta = delta;
		onApply(xf);
	}
	const float sx = (std::abs(w0) > 1e-6f) ? (w / w0) : 1.f;
	const float sy = (std::abs(h0) > 1e-6f) ? (h / h0) : 1.f;
	if (std::abs(sx - 1.f) > 1e-6f || std::abs(sy - 1.f) > 1e-6f) {
		BoxXform2D xf;
		xf.kind = GizmoDrag2D::Scale;
		xf.startBox = {x, y, x + w0, y + h0};
		xf.liveBox = {x, y, x + w, y + h};
		xf.scaleOrigin = {x, y};
		xf.scale = {sx, sy};
		onApply(xf);
	}
	const float dRot = rot - rotateDeg;
	if (showRotate && std::abs(dRot) > 1e-4f) {
		BoxXform2D xf;
		xf.kind = GizmoDrag2D::Rotate;
		xf.startBox = {x, y, x + w, y + h};
		xf.liveBox = xf.startBox;
		xf.rotateCenter = {x + w * 0.5f, y + h * 0.5f};
		xf.angleRad = dRot * kPi / 180.f;
		onApply(xf);
	}
	rotateDeg = rot;
	box = {x, y, x + w, y + h};
	return true;
}

} // namespace rigkit
