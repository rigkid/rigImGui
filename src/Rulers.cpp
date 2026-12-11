#include "Rulers.h"

#include "ecs/MEcs.h"
#include "CGuide.h"
#include "CSpatialFrame.h"
#include "UiPrefs.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace rigkit {
namespace {

float resolveScale(float uiScale) { return (uiScale > 0.1f) ? uiScale : 1.f; }

bool resolveYUp(const RulerView& view) { return view.frame ? view.frame->screenYUp() : false; }

const char* resolveContentUnit(const RulerView& view) {
	return (view.frame && !view.frame->unit.empty()) ? view.frame->unit.c_str() : "px";
}

float resolveDisplayPpu(const RulerView& view, const RulerStyle& style) {
	if (view.pixPerDisplayUnit > 1e-6f) {
		return view.pixPerDisplayUnit;
	}
	return rulerPixPerContentUnit(style.unit, view.pixPerContentUnit, resolveContentUnit(view),
								  resolveScale(view.uiScale));
}

float niceStep(float raw) {
	if (raw <= 0.f || !std::isfinite(raw)) {
		return 1.f;
	}
	const float exp = std::floor(std::log10(raw));
	const float base = std::pow(10.f, exp);
	const float n = raw / base;
	if (n <= 1.f) {
		return base;
	}
	if (n <= 2.f) {
		return 2.f * base;
	}
	if (n <= 5.f) {
		return 5.f * base;
	}
	return 10.f * base;
}

void formatTick(char* buf, size_t bufSize, float u, float stepUnits, const char* unitLabel,
				bool withSuffix) {
	if (std::abs(u) < 1e-5f) {
		u = 0.f;
	}
	const char* fmt = (stepUnits < 0.1f) ? "%.2f" : ((stepUnits < 1.f) ? "%.1f" : "%.0f");
	if (withSuffix && unitLabel && unitLabel[0] != '\0') {
		char num[24];
		std::snprintf(num, sizeof(num), fmt, static_cast<double>(u));
		std::snprintf(buf, bufSize, "%s%s", num, unitLabel);
	} else {
		std::snprintf(buf, bufSize, fmt, static_cast<double>(u));
	}
}

bool mapGuideToScreen(const RulerView& view, const GuideAdapter& adapter, entt::entity e,
					  bool vertical, float pos, float& outCoord) {
	if (adapter.guideToScreen) {
		return adapter.guideToScreen(e, vertical, pos, outCoord);
	}
	const ImVec2 gOrig = adapter.hasGuideOrigin ? adapter.guideOrigin : view.contentOrigin;
	const float ppu =
		(adapter.pixPerGuideUnit > 1e-6f) ? adapter.pixPerGuideUnit : view.pixPerContentUnit;
	if (ppu <= 1e-6f) {
		return false;
	}
	if (vertical) {
		outCoord = gOrig.x + pos * ppu;
	} else {
		outCoord = resolveYUp(view) ? (gOrig.y - pos * ppu) : (gOrig.y + pos * ppu);
	}
	return true;
}

bool mapScreenToGuide(const RulerView& view, const GuideAdapter& adapter, entt::entity e,
					  bool vertical, ImVec2 mouse, float& outPos) {
	if (adapter.screenToGuide) {
		return adapter.screenToGuide(e, vertical, mouse, outPos);
	}
	const ImVec2 gOrig = adapter.hasGuideOrigin ? adapter.guideOrigin : view.contentOrigin;
	const float ppu = (adapter.pixPerGuideUnit > 1e-6f)
						  ? adapter.pixPerGuideUnit
						  : ((view.pixPerContentUnit > 1e-6f) ? view.pixPerContentUnit : 1.f);
	if (vertical) {
		outPos = (mouse.x - gOrig.x) / ppu;
	} else {
		outPos = resolveYUp(view) ? ((gOrig.y - mouse.y) / ppu) : ((mouse.y - gOrig.y) / ppu);
	}
	return true;
}

bool mapScreenToNewGuide(const RulerView& view, const GuideAdapter& adapter, bool vertical,
						 ImVec2 mouse, float& outPos) {
	if (adapter.screenToNewGuide) {
		return adapter.screenToNewGuide(vertical, mouse, outPos);
	}
	return mapScreenToGuide(view, adapter, entt::null, vertical, mouse, outPos);
}

bool guideInDeleteZone(const RulerView& view, const RulerStyle& style, bool vertical,
					   ImVec2 mouse) {
	const float thick = rulerStripThickness(view.uiScale, style.thickness);
	if (vertical) {
		return mouse.x <= view.origin.x + thick;
	}
	return mouse.y <= view.origin.y + thick;
}

bool pointInCanvas(const RulerView& view, ImVec2 p) {
	return p.x >= view.origin.x && p.x <= view.origin.x + view.size.x && p.y >= view.origin.y &&
		   p.y <= view.origin.y + view.size.y;
}

bool hitRulerStrips(const RulerView& view, const RulerStyle& style, ImVec2 mouse, bool& outOnTop,
					bool& outOnLeft) {
	outOnTop = false;
	outOnLeft = false;
	if (view.size.x < 8.f || view.size.y < 8.f || !pointInCanvas(view, mouse)) {
		return false;
	}
	const float thick = rulerStripThickness(view.uiScale, style.thickness);
	outOnTop = mouse.y <= view.origin.y + thick;
	outOnLeft = mouse.x <= view.origin.x + thick;
	return outOnTop || outOnLeft;
}

void drawDeleteBadge(ImVec2 mouse, float uiScale) {
	ImDrawList* fg = ImGui::GetForegroundDrawList();
	if (!fg) {
		return;
	}
	const float scale = resolveScale(uiScale);
	const char* label = "Release to delete guide";
	const ImVec2 ts = ImGui::CalcTextSize(label);
	const float padX = 6.f * scale;
	const float padY = 4.f * scale;
	const ImVec2 p0(mouse.x + 14.f * scale, mouse.y + 14.f * scale);
	const ImVec2 p1(p0.x + ts.x + padX * 2.f, p0.y + ts.y + padY * 2.f);
	const ImVec4 err = ImGui::GetStyleColorVec4(ImGuiCol_PlotLinesHovered);
	const ImU32 badgeBg =
		ImGui::GetColorU32(ImVec4(err.x * 0.55f, err.y * 0.2f, err.z * 0.2f, 0.92f));
	fg->AddRectFilled(p0, p1, badgeBg, 4.f * scale);
	fg->AddRect(p0, p1, ImGui::GetColorU32(err), 4.f * scale);
	fg->AddText(ImVec2(p0.x + padX, p0.y + padY), ImGui::GetColorU32(ImGuiCol_Text), label);
}

/** @brief Ruler strip colours from the live ImGui theme (Dark / Light / JSON). */
struct RulerThemeColors {
	ImU32 bg = 0;
	ImU32 corner = 0;
	ImU32 border = 0;
	ImU32 minor = 0;
	ImU32 major = 0;
	ImU32 zero = 0;
	ImU32 text = 0;
	ImU32 cursor = 0;
};

RulerThemeColors rulerThemeColors() {
	RulerThemeColors out;
	const ImVec4 menu = ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg);
	const ImVec4 title = ImGui::GetStyleColorVec4(ImGuiCol_TitleBg);
	const ImVec4 border = ImGui::GetStyleColorVec4(ImGuiCol_Border);
	const ImVec4 text = ImGui::GetStyleColorVec4(ImGuiCol_Text);
	const ImVec4 muted = ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
	const ImVec4 accent = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
	out.bg = ImGui::GetColorU32(ImVec4(menu.x, menu.y, menu.z, 0.92f));
	out.corner = ImGui::GetColorU32(ImVec4(title.x, title.y, title.z, 0.95f));
	out.border = ImGui::GetColorU32(border);
	out.minor = ImGui::GetColorU32(ImVec4(muted.x, muted.y, muted.z, 0.65f));
	out.major = ImGui::GetColorU32(ImVec4(text.x, text.y, text.z, 0.85f));
	out.zero = ImGui::GetColorU32(accent);
	out.text = ImGui::GetColorU32(text);
	out.cursor = ImGui::GetColorU32(ImVec4(accent.x, accent.y, accent.z, 0.85f));
	return out;
}

} // namespace

RulerStyle rulerStyleFromPrefs(const UiPrefs& prefs) {
	RulerStyle s;
	s.unit = clampRulerUnit(prefs.rulerUnit);
	s.thickness = std::clamp(prefs.rulerThickness, 12.f, 40.f);
	s.minorTicks = prefs.rulerMinorTicks;
	s.majorPx = std::clamp(prefs.rulerMajorPx, 20.f, 200.f);
	return s;
}

bool findSpatialFrame(MEcs& ecs, ecs::CSpatialFrame& out) {
	auto view = ecs.view<ecs::CSpatialFrame>();
	for (auto e : view) {
		out = view.get<ecs::CSpatialFrame>(e);
		return true;
	}
	return false;
}

float rulerPixPerDisplayUnit(RulerUnit unit, float contentZoomAbs, float dpiScale) {
	const float zoom = (contentZoomAbs > 1e-6f) ? contentZoomAbs : 1.f;
	const float dpi = resolveScale(dpiScale);
	const float ppi = 96.f * dpi;
	switch (unit) {
	case RulerUnit::Mm:
		return zoom * (ppi / 25.4f);
	case RulerUnit::Cm:
		return zoom * (ppi / 2.54f);
	case RulerUnit::In:
		return zoom * ppi;
	case RulerUnit::Px:
	default:
		return zoom;
	}
}

float rulerPixPerWorldCm(RulerUnit unit, float pixelsPerWorldCm, float dpiScale) {
	if (pixelsPerWorldCm <= 1e-6f) {
		return rulerPixPerDisplayUnit(unit, 1.f, dpiScale);
	}
	switch (unit) {
	case RulerUnit::Mm:
		return pixelsPerWorldCm * 0.1f;
	case RulerUnit::Cm:
		return pixelsPerWorldCm;
	case RulerUnit::In:
		return pixelsPerWorldCm * 2.54f;
	case RulerUnit::Px:
	default:
		return resolveScale(dpiScale);
	}
}

float rulerPixPerContentUnit(RulerUnit display, float zoomAbs, const char* contentUnit,
							 float dpiScale) {
	const float zoom = (zoomAbs > 1e-6f) ? zoomAbs : 1.f;
	const char* u = (contentUnit && contentUnit[0]) ? contentUnit : "px";
	if ((u[0] == 'p' || u[0] == 'P') && (u[1] == 'x' || u[1] == 'X' || u[1] == '\0')) {
		return rulerPixPerDisplayUnit(display, zoom, dpiScale);
	}
	// zoomAbs is screen px per 1 content unit. Convert to screen px per 1 display unit.
	float contentPerIn = 1.f;
	if ((u[0] == 'm' || u[0] == 'M') && (u[1] == 'm' || u[1] == 'M')) {
		contentPerIn = 25.4f;
	} else if (u[0] == 'm' || u[0] == 'M') {
		contentPerIn = 0.0254f;
	} else if (u[0] == 'c' || u[0] == 'C') {
		contentPerIn = 2.54f;
	} else if ((u[0] == 'p' || u[0] == 'P') && (u[1] == 't' || u[1] == 'T')) {
		contentPerIn = 72.f;
	} else if (u[0] == 'f' || u[0] == 'F') {
		contentPerIn = 1.f / 12.f;
	}
	const float pxPerIn = zoom * contentPerIn;
	switch (display) {
	case RulerUnit::Mm:
		return pxPerIn / 25.4f;
	case RulerUnit::Cm:
		return pxPerIn / 2.54f;
	case RulerUnit::In:
		return pxPerIn;
	case RulerUnit::Px:
	default:
		return pxPerIn / 96.f;
	}
}

const char* rulerUnitLabel(RulerUnit unit) {
	switch (unit) {
	case RulerUnit::Mm:
		return "mm";
	case RulerUnit::Cm:
		return "cm";
	case RulerUnit::In:
		return "in";
	case RulerUnit::Px:
	default:
		return "px";
	}
}

float rulerStripThickness(float uiScale, float baseThickness) {
	return std::clamp(baseThickness, 12.f, 40.f) * resolveScale(uiScale);
}

bool rulerHitStrip(ImVec2 origin, ImVec2 size, ImVec2 mouse, float uiScale, float baseThickness) {
	if (size.x < 8.f || size.y < 8.f) {
		return false;
	}
	const float thick = rulerStripThickness(uiScale, baseThickness);
	const bool inX = mouse.x >= origin.x && mouse.x <= origin.x + size.x;
	const bool inY = mouse.y >= origin.y && mouse.y <= origin.y + size.y;
	if (!inX || !inY) {
		return false;
	}
	return mouse.y <= origin.y + thick || mouse.x <= origin.x + thick;
}

bool rulerUnitPopup(const char* popupId, int& rulerUnit, const std::function<void()>& extraMenuFn) {
	bool changed = false;
	if (popupId && ImGui::BeginPopup(popupId)) {
		ImGui::TextUnformatted("Ruler units");
		ImGui::Separator();
		for (int i = 0; i < kRulerUnitCount; ++i) {
			const bool selected = (rulerUnit == i);
			if (ImGui::Selectable(kRulerUnitNames[i], selected)) {
				if (rulerUnit != i) {
					rulerUnit = i;
					changed = true;
				}
				ImGui::CloseCurrentPopup();
			}
		}
		if (extraMenuFn) {
			ImGui::Separator();
			extraMenuFn();
		}
		ImGui::EndPopup();
	}
	return changed;
}

entt::entity pickGuide(MEcs& ecs, const RulerView& view, const GuideAdapter& adapter, ImVec2 mouse,
					   float hitPadPx) {
	if (!pointInCanvas(view, mouse)) {
		return entt::null;
	}
	const float tol = std::max(2.f, hitPadPx) * resolveScale(view.uiScale);
	entt::entity best = entt::null;
	float bestDist = tol;

	for (auto e : ecs.view<ecs::CGuide>()) {
		if (adapter.filter && !adapter.filter(e)) {
			continue;
		}
		const auto& g = ecs.getComponent<ecs::CGuide>(e);
		float coord = 0.f;
		if (!mapGuideToScreen(view, adapter, e, g.vertical, g.position, coord)) {
			continue;
		}
		const float dist = g.vertical ? std::abs(mouse.x - coord) : std::abs(mouse.y - coord);
		if (dist <= bestDist) {
			bestDist = dist;
			best = e;
		}
	}
	return best;
}

RulerGuideResult handleRulersAndGuidesInput(MEcs* ecs, const RulerView& view,
											const RulerStyle& style, RulerGuideState& state,
											const GuideAdapter& adapter,
											const RulerGuideInputOptions& opt) {
	RulerGuideResult res;
	const ImVec2 mouse = ImGui::GetIO().MousePos;

	if (ecs && state.selected != entt::null && !ecs->hasComponent<ecs::CGuide>(state.selected)) {
		state.selected = entt::null;
	}
	if (ecs && state.dragging && !state.creating &&
		(state.entity == entt::null || !ecs->hasComponent<ecs::CGuide>(state.entity))) {
		state.dragging = false;
		state.entity = entt::null;
	}

	bool onTop = false;
	bool onLeft = false;
	if (opt.showRulers) {
		res.overRuler = hitRulerStrips(view, style, mouse, onTop, onLeft);
	}

	// RMB context popup on ruler strips.
	bool openPopup = false;
	if (opt.showRulers && opt.allowInput && opt.popupId && res.overRuler && !state.dragging &&
		ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
		openPopup = true;
		res.consumedClick = true;
	}
	if (opt.popupId && (opt.rulerUnit || opt.extraMenuFn)) {
		if (opt.overlayPopupHost) {
			char hostId[96];
			std::snprintf(hostId, sizeof(hostId), "##RigRulerPopupHost_%s", opt.popupId);
			ImGui::SetNextWindowPos(view.origin);
			ImGui::SetNextWindowSize(ImVec2(1.f, 1.f));
			const ImGuiWindowFlags flags =
				ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
				ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove |
				ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
				ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoFocusOnAppearing |
				ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoDocking;
			ImGui::Begin(hostId, nullptr, flags);
			if (openPopup) {
				ImGui::OpenPopup(opt.popupId);
			}
			if (opt.rulerUnit) {
				res.unitChanged = rulerUnitPopup(opt.popupId, *opt.rulerUnit, opt.extraMenuFn);
			} else if (ImGui::BeginPopup(opt.popupId)) {
				opt.extraMenuFn();
				ImGui::EndPopup();
			}
			ImGui::End();
		} else {
			if (openPopup) {
				ImGui::OpenPopup(opt.popupId);
			}
			if (opt.rulerUnit) {
				res.unitChanged = rulerUnitPopup(opt.popupId, *opt.rulerUnit, opt.extraMenuFn);
			} else if (ImGui::BeginPopup(opt.popupId)) {
				opt.extraMenuFn();
				ImGui::EndPopup();
			}
		}
	}

	// Continue active drag even if pointer moves over panels or outside canvas.
	if (state.dragging && ecs) {
		state.lastMouse = mouse;
		res.activeDrag = true;
		ImGui::SetMouseCursor(state.vertical ? ImGuiMouseCursor_ResizeEW
											 : ImGuiMouseCursor_ResizeNS);

		if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
			if (!state.creating && state.entity != entt::null &&
				ecs->hasComponent<ecs::CGuide>(state.entity)) {
				ecs->getComponent<ecs::CGuide>(state.entity).position = state.beforePos;
			}
			const bool wasCreating = state.creating;
			state.dragging = false;
			state.creating = false;
			state.entity = entt::null;
			res.activeDrag = false;
			if (adapter.onStatus) {
				adapter.onStatus(wasCreating ? "Guide cancelled" : "Guide move cancelled");
			}
			return res;
		}

		const bool inDelete =
			opt.showRulers && guideInDeleteZone(view, style, state.vertical, mouse);
		if (state.creating) {
			float pos = state.livePos;
			if (mapScreenToNewGuide(view, adapter, state.vertical, mouse, pos)) {
				state.livePos = pos;
			}
			if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
				const bool vertical = state.vertical;
				const float finalPos = state.livePos;
				state.dragging = false;
				state.creating = false;
				res.activeDrag = false;
				if (inDelete) {
					if (adapter.onStatus) {
						adapter.onStatus("Guide discarded");
					}
				} else {
					entt::entity created = entt::null;
					if (adapter.onCreate) {
						created = adapter.onCreate(vertical, finalPos, mouse);
					} else {
						created = ecs->createEntity(vertical ? "guide-v" : "guide-h");
						ecs::CGuide g;
						g.position = finalPos;
						g.vertical = vertical;
						g.color = glm::vec4(0.3f, 0.7f, 1.f, 0.85f);
						ecs->addComponent<ecs::CGuide>(created, g);
					}
					if (created != entt::null) {
						state.selected = created;
						if (adapter.onSelect) {
							adapter.onSelect(created);
						}
						if (adapter.onStatus) {
							adapter.onStatus("Guide placed");
						}
					}
				}
			}
		} else {
			float pos = state.livePos;
			if (mapScreenToGuide(view, adapter, state.entity, state.vertical, mouse, pos)) {
				state.livePos = pos;
				if (ecs->hasComponent<ecs::CGuide>(state.entity)) {
					ecs->getComponent<ecs::CGuide>(state.entity).position = pos;
				}
			}
			if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
				const entt::entity e = state.entity;
				const float beforePos = state.beforePos;
				const float afterPos = state.livePos;
				state.dragging = false;
				state.entity = entt::null;
				res.activeDrag = false;
				if (inDelete) {
					if (ecs->hasComponent<ecs::CGuide>(e)) {
						ecs->getComponent<ecs::CGuide>(e).position = beforePos;
					}
					if (state.selected == e) {
						state.selected = entt::null;
					}
					if (adapter.onDelete) {
						adapter.onDelete(e, beforePos);
					} else if (ecs->hasComponent<ecs::CGuide>(e)) {
						ecs->destroyEntity(e);
					}
					if (adapter.onStatus) {
						adapter.onStatus("Guide deleted");
					}
				} else if (std::abs(afterPos - beforePos) > 1e-6f) {
					if (adapter.onMoveCommit) {
						adapter.onMoveCommit(e, beforePos, afterPos);
					}
				}
			}
		}
		return res;
	}

	if (!ecs || !opt.allowInput) {
		return res;
	}

	// Start creating a guide by dragging out from top (horizontal) or left (vertical) ruler.
	if (opt.showRulers && opt.showGuides && opt.allowCreate && res.overRuler &&
		ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
		bool vertical = true;
		if (onTop && !onLeft) {
			vertical = false;
		} else if (onLeft && !onTop) {
			vertical = true;
		} else {
			vertical = std::abs(mouse.x - view.origin.x) < std::abs(mouse.y - view.origin.y);
		}
		state.dragging = true;
		state.creating = true;
		state.vertical = vertical;
		state.entity = entt::null;
		state.lastMouse = mouse;
		state.livePos = 0.f;
		mapScreenToNewGuide(view, adapter, vertical, mouse, state.livePos);
		state.beforePos = state.livePos;
		res.activeDrag = true;
		res.consumedClick = true;
		ImGui::SetMouseCursor(vertical ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
		return res;
	}

	// Hover cursor and click-to-move for existing guides on canvas.
	if (opt.showGuides && opt.allowPickAndMove && !res.overRuler && pointInCanvas(view, mouse)) {
		const entt::entity hit = pickGuide(*ecs, view, adapter, mouse, opt.hitPadPx);
		if (hit != entt::null) {
			const auto& g = ecs->getComponent<ecs::CGuide>(hit);
			ImGui::SetMouseCursor(g.vertical ? ImGuiMouseCursor_ResizeEW
											 : ImGuiMouseCursor_ResizeNS);
			if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
				state.dragging = true;
				state.creating = false;
				state.vertical = g.vertical;
				state.entity = hit;
				state.selected = hit;
				state.beforePos = g.position;
				state.livePos = g.position;
				state.lastMouse = mouse;
				res.activeDrag = true;
				res.consumedClick = true;
				if (adapter.onSelect) {
					adapter.onSelect(hit);
				}
			}
		}
	}

	return res;
}

void drawGuides(ImDrawList* dl, MEcs* ecs, const RulerView& view, const RulerStyle& style,
				const RulerGuideState& state, const GuideAdapter& adapter, bool showGuides) {
	if (!dl || !showGuides || view.size.x < 8.f || view.size.y < 8.f) {
		return;
	}
	const ImVec2 clipMin = view.origin;
	const ImVec2 clipMax(view.origin.x + view.size.x, view.origin.y + view.size.y);
	dl->PushClipRect(clipMin, clipMax, true);

	const bool deletingExisting = state.dragging && !state.creating &&
								  guideInDeleteZone(view, style, state.vertical, state.lastMouse);

	const ImU32 accentCol = ImGui::GetColorU32(ImGuiCol_CheckMark);
	const ImVec4 err = ImGui::GetStyleColorVec4(ImGuiCol_PlotLinesHovered);
	const ImU32 deleteCol = ImGui::GetColorU32(ImVec4(err.x, err.y * 0.4f, err.z * 0.4f, 0.9f));
	if (ecs) {
		for (auto e : ecs->view<ecs::CGuide>()) {
			if (adapter.filter && !adapter.filter(e)) {
				continue;
			}
			const auto& g = ecs->getComponent<ecs::CGuide>(e);
			float coord = 0.f;
			if (!mapGuideToScreen(view, adapter, e, g.vertical, g.position, coord)) {
				continue;
			}
			const bool isMoving = state.dragging && !state.creating && e == state.entity;
			const bool isSelected = (e == state.selected) || isMoving;
			ImU32 col = 0;
			float width = 1.f;
			if (isMoving && deletingExisting) {
				col = deleteCol;
				width = 2.f;
			} else if (isSelected) {
				col = accentCol;
				width = 2.f;
			} else {
				const float a = (g.color.a > 0.05f) ? g.color.a : 0.85f;
				col = ImGui::ColorConvertFloat4ToU32(ImVec4(g.color.r, g.color.g, g.color.b, a));
				width = 1.f;
			}

			if (g.vertical) {
				if (coord >= clipMin.x && coord <= clipMax.x) {
					dl->AddLine(ImVec2(coord, clipMin.y), ImVec2(coord, clipMax.y), col, width);
				}
			} else {
				if (coord >= clipMin.y && coord <= clipMax.y) {
					dl->AddLine(ImVec2(clipMin.x, coord), ImVec2(clipMax.x, coord), col, width);
				}
			}
		}
	}

	if (state.dragging && state.creating) {
		const bool inDelete = guideInDeleteZone(view, style, state.vertical, state.lastMouse);
		const ImVec4 accent = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
		const ImU32 col =
			inDelete ? ImGui::GetColorU32(ImVec4(accent.x, accent.y, accent.z, 0.45f)) : accentCol;
		const float width = inDelete ? 1.f : 1.5f;
		if (state.vertical) {
			const float x = state.lastMouse.x;
			if (x >= clipMin.x && x <= clipMax.x) {
				dl->AddLine(ImVec2(x, clipMin.y), ImVec2(x, clipMax.y), col, width);
			}
		} else {
			const float y = state.lastMouse.y;
			if (y >= clipMin.y && y <= clipMax.y) {
				dl->AddLine(ImVec2(clipMin.x, y), ImVec2(clipMax.x, y), col, width);
			}
		}
	}

	dl->PopClipRect();

	if (deletingExisting) {
		drawDeleteBadge(state.lastMouse, view.uiScale);
	}
}

void drawRulers(ImDrawList* dl, const RulerView& view, const RulerStyle& style, ImVec2 mouse) {
	if (!dl || view.size.x < 8.f || view.size.y < 8.f) {
		return;
	}
	const float ppu = resolveDisplayPpu(view, style);
	if (ppu <= 1e-6f || !std::isfinite(ppu)) {
		return;
	}

	const float scale = resolveScale(view.uiScale);
	const float thick = rulerStripThickness(scale, style.thickness);
	const bool yUp = resolveYUp(view);
	const char* unitLabel =
		(view.unitLabel && view.unitLabel[0]) ? view.unitLabel : rulerUnitLabel(style.unit);

	const ImVec2 origin = view.origin;
	const float xMin = origin.x + thick;
	const float xMax = origin.x + view.size.x;
	const float yMin = origin.y + thick;
	const float yMax = origin.y + view.size.y;

	const RulerThemeColors cols = rulerThemeColors();
	const ImU32 bgCol = cols.bg;
	const ImU32 cornerCol = cols.corner;
	const ImU32 borderCol = cols.border;
	const ImU32 minorCol = cols.minor;
	const ImU32 majorCol = cols.major;
	const ImU32 zeroCol = cols.zero;
	const ImU32 textCol = cols.text;

	// Strip backgrounds + corner box + crisp inner border.
	dl->AddRectFilled(ImVec2(xMin, origin.y), ImVec2(xMax, yMin), bgCol);
	dl->AddRectFilled(ImVec2(origin.x, yMin), ImVec2(xMin, yMax), bgCol);
	dl->AddRectFilled(origin, ImVec2(xMin, yMin), cornerCol);
	dl->AddLine(ImVec2(origin.x, yMin), ImVec2(xMax, yMin), borderCol, 1.f);
	dl->AddLine(ImVec2(xMin, origin.y), ImVec2(xMin, yMax), borderCol, 1.f);

	const float targetPx = std::clamp(style.majorPx, 20.f, 200.f) * scale;
	const float stepUnits = niceStep(targetPx / ppu);
	const float minorStep =
		(style.minorTicks && stepUnits * 0.2f * ppu >= 4.f) ? (stepUnits * 0.2f) : 0.f;
	const float minorLen = 3.f * scale;
	const float majorLen = 6.f * scale;
	const float zeroLen = 10.f * scale;

	char label[40];
	constexpr int kMaxMajor = 512;
	constexpr int kMaxMinor = 2560;

	// Horizontal (top) strip.
	if (xMax > xMin) {
		dl->PushClipRect(ImVec2(xMin, origin.y), ImVec2(xMax, yMin), true);
		const float uMinX = (xMin - view.contentOrigin.x) / ppu;
		const float uMaxX = (xMax - view.contentOrigin.x) / ppu;

		if (minorStep > 0.f) {
			const float uStart = std::floor(uMinX / minorStep) * minorStep;
			int drawn = 0;
			for (float u = uStart; u <= uMaxX + minorStep * 0.5f && drawn < kMaxMinor;
				 u += minorStep, ++drawn) {
				const float x = view.contentOrigin.x + u * ppu;
				if (x < xMin || x > xMax) {
					continue;
				}
				dl->AddLine(ImVec2(x, yMin - minorLen), ImVec2(x, yMin), minorCol, 1.f);
			}
		}

		const float uStart = std::floor(uMinX / stepUnits) * stepUnits;
		int drawn = 0;
		for (float u = uStart; u <= uMaxX + stepUnits * 0.5f && drawn < kMaxMajor;
			 u += stepUnits, ++drawn) {
			const float x = view.contentOrigin.x + u * ppu;
			if (x < xMin || x > xMax) {
				continue;
			}
			const bool isZero = std::abs(u) < stepUnits * 1e-3f;
			dl->AddLine(ImVec2(x, yMin - (isZero ? zeroLen : majorLen)), ImVec2(x, yMin),
						isZero ? zeroCol : majorCol, isZero ? 2.f : 1.f);
			formatTick(label, sizeof(label), u, stepUnits, unitLabel, isZero);
			dl->AddText(ImVec2(x + 2.f * scale, origin.y + 2.f * scale), isZero ? zeroCol : textCol,
						label);
		}
		dl->PopClipRect();
	}

	// Vertical (left) strip.
	if (yMax > yMin) {
		dl->PushClipRect(ImVec2(origin.x, yMin), ImVec2(xMin, yMax), true);
		const float uMinY =
			yUp ? ((view.contentOrigin.y - yMax) / ppu) : ((yMin - view.contentOrigin.y) / ppu);
		const float uMaxY =
			yUp ? ((view.contentOrigin.y - yMin) / ppu) : ((yMax - view.contentOrigin.y) / ppu);

		if (minorStep > 0.f) {
			const float uStart = std::floor(uMinY / minorStep) * minorStep;
			int drawn = 0;
			for (float u = uStart; u <= uMaxY + minorStep * 0.5f && drawn < kMaxMinor;
				 u += minorStep, ++drawn) {
				const float y =
					yUp ? (view.contentOrigin.y - u * ppu) : (view.contentOrigin.y + u * ppu);
				if (y < yMin || y > yMax) {
					continue;
				}
				dl->AddLine(ImVec2(xMin - minorLen, y), ImVec2(xMin, y), minorCol, 1.f);
			}
		}

		const float uStart = std::floor(uMinY / stepUnits) * stepUnits;
		int drawn = 0;
		for (float u = uStart; u <= uMaxY + stepUnits * 0.5f && drawn < kMaxMajor;
			 u += stepUnits, ++drawn) {
			const float y =
				yUp ? (view.contentOrigin.y - u * ppu) : (view.contentOrigin.y + u * ppu);
			if (y < yMin || y > yMax) {
				continue;
			}
			const bool isZero = std::abs(u) < stepUnits * 1e-3f;
			dl->AddLine(ImVec2(xMin - (isZero ? zeroLen : majorLen), y), ImVec2(xMin, y),
						isZero ? zeroCol : majorCol, isZero ? 2.f : 1.f);
			formatTick(label, sizeof(label), u, stepUnits, unitLabel, false);
			dl->AddText(ImVec2(origin.x + 2.f * scale, y + 2.f * scale), isZero ? zeroCol : textCol,
						label);
		}
		dl->PopClipRect();
	}

	// Optional origin crosshair inside the canvas area (theme accent).
	if (style.originCrosshair && view.contentOrigin.x >= xMin && view.contentOrigin.x <= xMax &&
		view.contentOrigin.y >= yMin && view.contentOrigin.y <= yMax) {
		const float cs = 8.f * scale;
		const ImU32 crossCol = cols.cursor;
		dl->AddLine(ImVec2(view.contentOrigin.x - cs, view.contentOrigin.y),
					ImVec2(view.contentOrigin.x + cs, view.contentOrigin.y), crossCol, 1.5f);
		dl->AddLine(ImVec2(view.contentOrigin.x, view.contentOrigin.y - cs),
					ImVec2(view.contentOrigin.x, view.contentOrigin.y + cs), crossCol, 1.5f);
	}

	// Cursor position indicators on both strips.
	if (pointInCanvas(view, mouse)) {
		const ImU32 curCol = cols.cursor;
		if (mouse.x >= xMin) {
			dl->AddLine(ImVec2(mouse.x, origin.y), ImVec2(mouse.x, yMin), curCol, 1.f);
		}
		if (mouse.y >= yMin) {
			dl->AddLine(ImVec2(origin.x, mouse.y), ImVec2(xMin, mouse.y), curCol, 1.f);
		}
	}
}

bool hasGuides(MEcs& ecs, const GuideAdapter& adapter) {
	for (auto e : ecs.view<ecs::CGuide>()) {
		if (!adapter.filter || adapter.filter(e)) {
			return true;
		}
	}
	return false;
}

int clearGuides(MEcs& ecs, const GuideAdapter& adapter) {
	std::vector<entt::entity> toRemove;
	for (auto e : ecs.view<ecs::CGuide>()) {
		if (adapter.filter && !adapter.filter(e)) {
			continue;
		}
		toRemove.push_back(e);
	}
	for (auto e : toRemove) {
		const float pos =
			ecs.hasComponent<ecs::CGuide>(e) ? ecs.getComponent<ecs::CGuide>(e).position : 0.f;
		if (adapter.onDelete) {
			adapter.onDelete(e, pos);
		} else if (ecs.hasComponent<ecs::CGuide>(e)) {
			ecs.destroyEntity(e);
		}
	}
	return static_cast<int>(toRemove.size());
}

bool deleteSelectedGuide(MEcs& ecs, RulerGuideState& state, const GuideAdapter& adapter) {
	if (state.selected == entt::null || !ecs.hasComponent<ecs::CGuide>(state.selected)) {
		state.selected = entt::null;
		return false;
	}
	const entt::entity e = state.selected;
	const float pos = ecs.getComponent<ecs::CGuide>(e).position;
	state.selected = entt::null;
	if (state.entity == e) {
		state.dragging = false;
		state.entity = entt::null;
	}
	if (adapter.onDelete) {
		adapter.onDelete(e, pos);
	} else {
		ecs.destroyEntity(e);
	}
	return true;
}

} // namespace rigkit
