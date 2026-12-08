#include "LayerStack.h"

#include "LayerEyeLock.h"
#include "StackListChrome.h"
#include "UiDpi.h"

#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#if __has_include("IconsFontAwesome5.h")
#include "IconsFontAwesome5.h"
#define LS_ICON(x) x
#else
#define LS_ICON(x) ""
#endif

namespace rigkit {
namespace {

void drawCheckerboard(ImDrawList* dl, ImVec2 p0, ImVec2 p1, float step) {
	const float s = std::max(3.f, step);
	const ImU32 c0 = IM_COL32(72, 72, 76, 255);
	const ImU32 c1 = IM_COL32(52, 52, 56, 255);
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

bool drawControlledFold(bool expanded) {
	const float h = ImGui::GetFrameHeight();
	const float w = std::max(uiPx(14.f), h * 0.68f);
	const ImVec2 pos = ImGui::GetCursorScreenPos();
	const bool clicked = ImGui::InvisibleButton("##fold", ImVec2(w, h));
	const bool hovered = ImGui::IsItemHovered();
	const bool held = ImGui::IsItemActive();

	ImDrawList* dl = ImGui::GetWindowDrawList();
	const ImVec4 text = ImGui::GetStyleColorVec4(ImGuiCol_Text);
	const ImVec4 muted = ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
	if (hovered || held) {
		const ImU32 bg = ImGui::GetColorU32(ImVec4(text.x, text.y, text.z, held ? 0.16f : 0.08f));
		dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), bg, ImGui::GetStyle().FrameRounding);
	}
	const float cx = std::floor(pos.x + w * 0.5f);
	const float cy = std::floor(pos.y + h * 0.5f);
	const float r = std::max(3.f, ImGui::GetFontSize() * 0.22f);
	const ImU32 triCol = ImGui::GetColorU32((expanded || hovered) ? text : muted);
	if (expanded) {
		dl->AddTriangleFilled(ImVec2(cx - r, cy - r * 0.55f), ImVec2(cx + r, cy - r * 0.55f),
							  ImVec2(cx, cy + r * 0.75f), triCol);
	} else {
		dl->AddTriangleFilled(ImVec2(cx - r * 0.55f, cy - r), ImVec2(cx + r * 0.75f, cy),
							  ImVec2(cx - r * 0.55f, cy + r), triCol);
	}
	return clicked;
}

} // namespace

void LayerStackState::beginRename(uint64_t id, const std::string& currentName) {
	renamingId = id;
	hasRenaming = true;
	focusRename = true;
	std::snprintf(renameBuf, sizeof(renameBuf), "%s", currentName.c_str());
}

void LayerStackState::cancelRename() {
	hasRenaming = false;
	focusRename = false;
	renamingId = 0;
}

float layerStackHeaderHeight(const gui::LayerHeaderOpts& opts, float extraRowsHeight) {
	if (!opts.anyEnabled() && extraRowsHeight <= 0.f) {
		return 0.f;
	}
	const float lineH = ImGui::GetFrameHeightWithSpacing();
	int rows = 0;
	if (opts.showBlendMode || opts.showOpacity) {
		++rows;
	}
	if (opts.showFillOpacity) {
		++rows;
	}
	return static_cast<float>(rows) * lineH + extraRowsHeight + uiPx(4.f);
}

void drawLayerStackHeader(const gui::LayerHeaderOpts& opts,
						  const std::function<void()>& extraDraw) {
	if (!opts.anyEnabled() && !extraDraw) {
		return;
	}
	ImGui::BeginDisabled(opts.disabled);
	const float avail = ImGui::GetContentRegionAvail().x;
	const float sp = ImGui::GetStyle().ItemSpacing.x;

	if (opts.showBlendMode || opts.showOpacity) {
		if (opts.showBlendMode && opts.showOpacity) {
			const float blendW = std::max(uiPx(72.f), (avail - sp) * 0.54f);
			const float opW = std::max(uiPx(54.f), avail - sp - blendW);
			ImGui::SetNextItemWidth(blendW);
			int mode = opts.blendModeIndex;
			const int count = static_cast<int>(opts.blendModeNames.size());
			if (count > 0 && ImGui::Combo("##ls_blend", &mode, opts.blendModeNames.data(), count)) {
				if (opts.onBlendModeChanged) {
					opts.onBlendModeChanged(mode);
				}
			}
			ImGui::SameLine(0.f, sp);
			ImGui::SetNextItemWidth(opW);
			float pct = std::clamp(opts.opacity, 0.f, 1.f) * 100.f;
			char fmt[64];
			std::snprintf(fmt, sizeof(fmt), "%s: %%.0f%%%%",
						  opts.opacityLabel ? opts.opacityLabel : "Opacity");
			if (ImGui::DragFloat("##ls_opacity", &pct, 0.5f, 0.f, 100.f, fmt)) {
				if (opts.onOpacityChanged) {
					opts.onOpacityChanged(std::clamp(pct / 100.f, 0.f, 1.f));
				}
			}
			if (ImGui::IsItemActivated() && opts.onOpacityActivated) {
				opts.onOpacityActivated();
			}
			if (ImGui::IsItemDeactivatedAfterEdit() && opts.onOpacityDeactivated) {
				opts.onOpacityDeactivated();
			}
		} else if (opts.showBlendMode) {
			ImGui::SetNextItemWidth(avail);
			int mode = opts.blendModeIndex;
			const int count = static_cast<int>(opts.blendModeNames.size());
			if (count > 0 && ImGui::Combo("##ls_blend", &mode, opts.blendModeNames.data(), count)) {
				if (opts.onBlendModeChanged) {
					opts.onBlendModeChanged(mode);
				}
			}
		} else if (opts.showOpacity) {
			ImGui::SetNextItemWidth(avail);
			float pct = std::clamp(opts.opacity, 0.f, 1.f) * 100.f;
			char fmt[64];
			std::snprintf(fmt, sizeof(fmt), "%s: %%.0f%%%%",
						  opts.opacityLabel ? opts.opacityLabel : "Opacity");
			if (ImGui::DragFloat("##ls_opacity", &pct, 0.5f, 0.f, 100.f, fmt)) {
				if (opts.onOpacityChanged) {
					opts.onOpacityChanged(std::clamp(pct / 100.f, 0.f, 1.f));
				}
			}
			if (ImGui::IsItemActivated() && opts.onOpacityActivated) {
				opts.onOpacityActivated();
			}
			if (ImGui::IsItemDeactivatedAfterEdit() && opts.onOpacityDeactivated) {
				opts.onOpacityDeactivated();
			}
		}
	}

	if (opts.showFillOpacity) {
		ImGui::SetNextItemWidth(avail);
		float fillPct = std::clamp(opts.fillOpacity, 0.f, 1.f) * 100.f;
		if (ImGui::DragFloat("##ls_fill", &fillPct, 0.5f, 0.f, 100.f, "Fill: %.0f%%")) {
			if (opts.onFillOpacityChanged) {
				opts.onFillOpacityChanged(std::clamp(fillPct / 100.f, 0.f, 1.f));
			}
		}
		if (ImGui::IsItemActivated() && opts.onFillOpacityActivated) {
			opts.onFillOpacityActivated();
		}
		if (ImGui::IsItemDeactivatedAfterEdit() && opts.onFillOpacityDeactivated) {
			opts.onFillOpacityDeactivated();
		}
	}

	if (extraDraw) {
		extraDraw();
	}
	ImGui::EndDisabled();
	ImGui::Separator();
}

void drawLayerStackBody(const char* listId, const std::vector<gui::LayerRowDesc>& rows,
						const gui::LayerStackCallbacks& cb, LayerStackState& state,
						const LayerStackStyle& style) {
	if (!beginStackList(listId ? listId : "layerStack")) {
		endStackList();
		return;
	}

	if (rows.empty()) {
		ImGui::TextDisabled("%s", style.emptyText ? style.emptyText : "No layers");
		endStackList();
		return;
	}

	const float scaledThumb = style.thumbSide > 0.f ? uiPx(style.thumbSide) : 0.f;
	const float rowH = stackRowHeight(scaledThumb);
	const float frameH = ImGui::GetFrameHeight();
	const float rowPadY = uiPx(2.f);
	const float fullRowH = rowH + rowPadY * 2.f;
	const float gap = uiPx(4.f);
	const float tightGap = uiPx(2.f);

	struct PendingDrop {
		bool valid = false;
		uint64_t draggedId = 0;
		uint64_t targetId = 0;
		gui::LayerDropZone zone = gui::LayerDropZone::None;
	} pendingDrop;

	ImDrawList* dl = ImGui::GetWindowDrawList();
	const float winMinX = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMin().x;
	const float winMaxX = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;

	for (size_t i = 0; i < rows.size(); ++i) {
		const gui::LayerRowDesc& row = rows[i];
		ImGui::PushID(static_cast<int>(i));
		ImGui::PushID(static_cast<int>(row.id & 0xffffffffu));

		const float rowStartY = ImGui::GetCursorPosY();
		const ImVec2 rowScreenPos = ImGui::GetCursorScreenPos();
		const ImVec2 rowMin(winMinX, rowScreenPos.y);
		const ImVec2 rowMax(winMaxX, rowScreenPos.y + fullRowH);
		const float innerY = rowStartY + rowPadY;

		// Split draw list into background (ch 0) and foreground widgets (ch 1)
		// so the full-row selection/hover highlight paints cleanly behind [eye], [lock], and
		// opt-ins.
		dl->ChannelsSplit(2);
		dl->ChannelsSetCurrent(1);

		const ImVec2 mouse = ImGui::GetIO().MousePos;
		const bool rowHovered =
			ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
			mouse.x >= rowMin.x && mouse.x <= rowMax.x && mouse.y >= rowMin.y &&
			mouse.y <= rowMax.y;

		// 1. Baseline left controls: [Eye] [Lock]
		if (row.showEye) {
			ImGui::SetCursorPosY(innerY + (rowH - frameH) * 0.5f);
			ImGui::BeginDisabled(row.eyeDisabled);
			bool vis = row.visible;
			if (drawLayerEye(vis) && cb.onToggleVisible) {
				cb.onToggleVisible(row.id, vis);
			}
			ImGui::EndDisabled();
			ImGui::SameLine(0.f, tightGap);
		}
		if (row.showLock) {
			ImGui::SetCursorPosY(innerY + (rowH - frameH) * 0.5f);
			ImGui::BeginDisabled(row.lockDisabled);
			bool lck = row.locked;
			if (drawLayerLock(lck) && cb.onToggleLock) {
				cb.onToggleLock(row.id, lck);
			}
			ImGui::EndDisabled();
			ImGui::SameLine(0.f, gap);
		}

		// 2. Opt-in tree indentation & clip arrow
		if (row.depth > 0) {
			stackRowIndent(row.depth, style.depthIndentPx, 0.f);
		}
		if (row.clipped) {
			ImGui::SetCursorPosY(innerY + (rowH - frameH) * 0.5f);
			ImGui::TextDisabled(LS_ICON(ICON_FA_LEVEL_DOWN_ALT)[0] ? LS_ICON(ICON_FA_LEVEL_DOWN_ALT)
																   : "->");
			ImGui::SameLine(0.f, tightGap);
		}

		// 3. Opt-in fold triangle
		if (row.hasChildren) {
			ImGui::SetCursorPosY(innerY + (rowH - frameH) * 0.5f);
			if (drawControlledFold(row.expanded) && cb.onToggleExpand) {
				cb.onToggleExpand(row.id, !row.expanded);
			}
			ImGui::SameLine(0.f, tightGap);
		}

		// 4. Opt-in color chip
		if (row.hasColorChip) {
			const float chipSide = std::min(uiPx(12.f), frameH * 0.65f);
			ImGui::SetCursorPosY(innerY + (rowH - chipSide) * 0.5f);
			if (row.colorEditable) {
				float c[4] = {row.colorRgba[0], row.colorRgba[1], row.colorRgba[2],
							  row.colorRgba[3]};
				ImGui::SetCursorPosY(innerY + (rowH - frameH) * 0.5f);
				if (ImGui::ColorEdit4("##ls_col", c,
									  ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel |
										  ImGuiColorEditFlags_AlphaPreviewHalf)) {
					if (cb.onColorChanged) {
						cb.onColorChanged(row.id, {c[0], c[1], c[2], c[3]});
					}
				}
			} else {
				const ImVec2 cp0 = ImGui::GetCursorScreenPos();
				ImGui::Dummy(ImVec2(chipSide, chipSide));
				const ImU32 fillU32 = ImGui::ColorConvertFloat4ToU32(
					ImVec4(row.colorRgba[0], row.colorRgba[1], row.colorRgba[2], row.colorRgba[3]));
				dl->AddRectFilled(cp0, ImVec2(cp0.x + chipSide, cp0.y + chipSide), fillU32,
								  uiPx(2.f));
				dl->AddRect(cp0, ImVec2(cp0.x + chipSide, cp0.y + chipSide),
							ImGui::GetColorU32(ImGuiCol_Border), uiPx(2.f));
			}
			ImGui::SameLine(0.f, gap);
		}

		// 5. Opt-in thumbnail (or group folder icon)
		if (scaledThumb > 0.f && (row.thumbHandle != 0 || row.isGroup)) {
			ImGui::SetCursorPosY(innerY + (rowH - scaledThumb) * 0.5f);
			const ImVec2 tp0 = ImGui::GetCursorScreenPos();
			const ImVec2 tp1(tp0.x + scaledThumb, tp0.y + scaledThumb);
			if (row.thumbHandle != 0) {
				if (row.thumbChecker) {
					drawCheckerboard(dl, tp0, tp1, uiPx(4.f));
				}
				const ImVec2 uv0(0.f, row.thumbFlipY ? 1.f : 0.f);
				const ImVec2 uv1(1.f, row.thumbFlipY ? 0.f : 1.f);
				ImGui::Image(static_cast<ImTextureID>(static_cast<uintptr_t>(row.thumbHandle)),
							 ImVec2(scaledThumb, scaledThumb), uv0, uv1);
				dl->AddRect(tp0, tp1,
							ImGui::GetColorU32(row.selected && !row.maskSelected
												   ? ImGuiCol_CheckMark
												   : ImGuiCol_Border));
				if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && cb.onSelect) {
					const auto& io = ImGui::GetIO();
					cb.onSelect(row.id, io.KeyCtrl, io.KeyShift);
				}
			} else if (row.isGroup) {
				const char* glyph =
					row.expanded
						? (LS_ICON(ICON_FA_FOLDER_OPEN)[0] ? LS_ICON(ICON_FA_FOLDER_OPEN) : "[G]")
						: (LS_ICON(ICON_FA_FOLDER)[0] ? LS_ICON(ICON_FA_FOLDER) : "[G]");
				ImGui::SetCursorPosY(innerY + (rowH - frameH) * 0.5f);
				ImGui::TextUnformatted(glyph);
			}
			ImGui::SameLine(0.f, gap);
		} else if (row.isGroup) {
			ImGui::SetCursorPosY(innerY + (rowH - frameH) * 0.5f);
			const char* glyph =
				row.expanded
					? (LS_ICON(ICON_FA_FOLDER_OPEN)[0] ? LS_ICON(ICON_FA_FOLDER_OPEN) : "[G]")
					: (LS_ICON(ICON_FA_FOLDER)[0] ? LS_ICON(ICON_FA_FOLDER) : "[G]");
			ImGui::TextUnformatted(glyph);
			ImGui::SameLine(0.f, tightGap);
		}

		// 6. Opt-in mask slot
		if (row.hasMask) {
			const float maskSide = scaledThumb > 0.f ? scaledThumb : std::min(frameH, uiPx(18.f));
			if (cb.onToggleMaskLinked) {
				ImGui::SetCursorPosY(innerY + (rowH - frameH) * 0.5f);
				const char* linkGlyph =
					row.maskLinked ? (LS_ICON(ICON_FA_LINK)[0] ? LS_ICON(ICON_FA_LINK) : "L")
								   : (LS_ICON(ICON_FA_UNLINK)[0] ? LS_ICON(ICON_FA_UNLINK) : "-");
				ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
				if (ImGui::SmallButton(linkGlyph)) {
					cb.onToggleMaskLinked(row.id);
				}
				ImGui::PopStyleColor();
				ImGui::SameLine(0.f, tightGap);
			}
			ImGui::SetCursorPosY(innerY + (rowH - maskSide) * 0.5f);
			const ImVec2 mp0 = ImGui::GetCursorScreenPos();
			const ImVec2 mp1(mp0.x + maskSide, mp0.y + maskSide);
			if (row.maskHandle != 0) {
				ImGui::Image(static_cast<ImTextureID>(static_cast<uintptr_t>(row.maskHandle)),
							 ImVec2(maskSide, maskSide));
			} else {
				ImGui::Dummy(ImVec2(maskSide, maskSide));
				dl->AddRectFilled(mp0, mp1, IM_COL32(220, 220, 220, 200));
			}
			dl->AddRect(mp0, mp1,
						ImGui::GetColorU32(row.maskSelected ? ImGuiCol_CheckMark : ImGuiCol_Border),
						0.f, 0, row.maskSelected ? 2.f : 1.f);
			if (row.maskDisabled) {
				dl->AddLine(mp0, mp1, IM_COL32(220, 60, 60, 240), 1.5f);
				dl->AddLine(ImVec2(mp0.x, mp1.y), ImVec2(mp1.x, mp0.y), IM_COL32(220, 60, 60, 240),
							1.5f);
			}
			if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
				if (ImGui::GetIO().KeyShift && cb.onToggleMaskDisabled) {
					cb.onToggleMaskDisabled(row.id);
				} else if (cb.onSelectMask) {
					cb.onSelectMask(row.id);
				}
			}
			ImGui::SameLine(0.f, gap);
		}

		// 7. Reserve width for optional right-aligned badge
		float badgeReserve = 0.f;
		if (!row.badge.empty()) {
			badgeReserve = ImGui::CalcTextSize(row.badge.c_str()).x + gap * 2.f;
		}

		// 8. Name (or opt-in inline rename InputText)
		const float availX = std::max(uiPx(48.f), ImGui::GetContentRegionAvail().x - badgeReserve);
		const bool isRenaming = state.hasRenaming && state.renamingId == row.id;

		if (isRenaming) {
			ImGui::SetCursorPosY(innerY + (rowH - frameH) * 0.5f);
			ImGui::SetNextItemWidth(availX);
			if (state.focusRename) {
				ImGui::SetKeyboardFocusHere();
				state.focusRename = false;
			}
			const bool enter = ImGui::InputText(
				"##ls_rename", state.renameBuf, sizeof(state.renameBuf),
				ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
			const bool esc = ImGui::IsKeyPressed(ImGuiKey_Escape);
			const bool deactivated = ImGui::IsItemDeactivated();
			if (esc) {
				state.cancelRename();
			} else if (enter || deactivated) {
				const std::string committed(state.renameBuf);
				state.cancelRename();
				if (cb.onRename && !committed.empty() && committed != row.name) {
					cb.onRename(row.id, committed);
				}
			}
		} else {
			ImGui::SetCursorPosY(innerY);
			const std::string display = row.name.empty() ? std::string("(layer)") : row.name;
			char labelBuf[320];
			std::snprintf(labelBuf, sizeof(labelBuf), "%s###ls_name", display.c_str());

			if (row.dimmed) {
				ImGui::PushStyleColor(ImGuiCol_Text,
									  ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
			}
			// Transparent selectable: full-row background is painted on channel 0 across the entire
			// row.
			ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0, 0, 0, 0));
			ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0, 0, 0, 0));
			ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0, 0, 0, 0));
			const bool hit = drawStackNameSelect(labelBuf, row.selected, availX, rowH,
												 ImGuiSelectableFlags_AllowDoubleClick);
			ImGui::PopStyleColor(3);
			if (row.dimmed) {
				ImGui::PopStyleColor();
			}

			if (hit) {
				if (row.allowRename && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
					state.beginRename(row.id, row.name);
				} else if (cb.onSelect) {
					const auto& io = ImGui::GetIO();
					cb.onSelect(row.id, io.KeyCtrl, io.KeyShift);
				}
			}
			if (!row.tooltip.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
				ImGui::SetTooltip("%s", row.tooltip.c_str());
			}
			if (cb.onContextMenu && ImGui::BeginPopupContextItem("##ls_ctx")) {
				cb.onContextMenu(row.id);
				ImGui::EndPopup();
			}

			// Opt-in drag-drop reorder on the row
			if (row.allowDrag && ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
				const uint64_t payloadId = row.id;
				ImGui::SetDragDropPayload(style.payloadTag, &payloadId, sizeof(payloadId));
				ImGui::TextUnformatted(display.c_str());
				ImGui::EndDragDropSource();
			}
			if ((row.allowDropBefore || row.allowDropAfter || row.allowDropInto) &&
				ImGui::BeginDragDropTarget()) {
				const float my = ImGui::GetIO().MousePos.y;
				const float third = fullRowH / 3.f;
				gui::LayerDropZone zone = gui::LayerDropZone::After;
				if (row.allowDropInto && my >= rowMin.y + third && my <= rowMax.y - third) {
					zone = gui::LayerDropZone::Into;
				} else if (my < rowMin.y + fullRowH * 0.5f && row.allowDropBefore) {
					zone = gui::LayerDropZone::Before;
				} else if (row.allowDropAfter) {
					zone = gui::LayerDropZone::After;
				} else if (row.allowDropBefore) {
					zone = gui::LayerDropZone::Before;
				}
				const ImU32 kDropCol = IM_COL32(0, 190, 255, 255);
				if (zone == gui::LayerDropZone::Into) {
					dl->AddRect(ImVec2(rowMin.x + 1.f, rowMin.y), ImVec2(rowMax.x - 1.f, rowMax.y),
								kDropCol, uiPx(2.f), 0, 2.f);
				} else {
					const float ly = (zone == gui::LayerDropZone::Before) ? rowMin.y : rowMax.y;
					dl->AddLine(ImVec2(rowMin.x, ly), ImVec2(rowMax.x, ly), kDropCol, 2.f);
				}
				if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload(
						style.payloadTag, ImGuiDragDropFlags_AcceptNoDrawDefaultRect)) {
					if (pl->DataSize == sizeof(uint64_t)) {
						pendingDrop.valid = true;
						pendingDrop.draggedId = *static_cast<const uint64_t*>(pl->Data);
						pendingDrop.targetId = row.id;
						pendingDrop.zone = zone;
					}
				}
				ImGui::EndDragDropTarget();
			}
		}

		// 9. Opt-in trailing widget & right-aligned badge
		if (cb.onRowTrailing) {
			ImGui::SameLine(0.f, tightGap);
			ImGui::SetCursorPosY(innerY + (rowH - frameH) * 0.5f);
			cb.onRowTrailing(row.id);
		}
		if (!row.badge.empty()) {
			ImGui::SameLine(0.f, gap);
			const float badgeW = ImGui::CalcTextSize(row.badge.c_str()).x;
			const float targetX = ImGui::GetWindowContentRegionMax().x - badgeW - uiPx(4.f);
			if (targetX > ImGui::GetCursorPosX()) {
				ImGui::SetCursorPosX(targetX);
			}
			ImGui::SetCursorPosY(innerY + (rowH - ImGui::GetTextLineHeight()) * 0.5f);
			ImGui::TextDisabled("%s", row.badge.c_str());
		}

		// Paint full-row background behind the entire row span on channel 0.
		dl->ChannelsSetCurrent(0);
		if (row.selected) {
			ImVec4 col = ImGui::GetStyleColorVec4(ImGuiCol_Header);
			if (rowHovered) {
				col = ImGui::GetStyleColorVec4(ImGuiCol_HeaderHovered);
			}
			dl->AddRectFilled(rowMin, rowMax, ImGui::GetColorU32(col), uiPx(3.f));
		} else if (rowHovered) {
			ImVec4 col = ImGui::GetStyleColorVec4(ImGuiCol_HeaderHovered);
			col.w *= 0.45f;
			dl->AddRectFilled(rowMin, rowMax, ImGui::GetColorU32(col), uiPx(3.f));
		}
		dl->ChannelsMerge();

		ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), rowStartY + fullRowH));
		ImGui::Dummy(ImVec2(0.f, 0.f));
		ImGui::PopID();
		ImGui::PopID();
	}

	endStackList();

	if (pendingDrop.valid && cb.onDrop && pendingDrop.draggedId != pendingDrop.targetId) {
		cb.onDrop(pendingDrop.draggedId, pendingDrop.targetId, pendingDrop.zone);
	}
}

void drawLayerStackFooter(const gui::LayerFooterOpts& opts,
						  const std::function<void()>& extraButtons) {
	ImGui::Separator();
	bool drewAny = false;
	if (opts.showAdd) {
		ImGui::BeginDisabled(!opts.canAdd);
		if (drawStackFooterIcon("ls_add", LS_ICON(ICON_FA_PLUS), "+") && opts.onAdd) {
			opts.onAdd();
		}
		ImGui::EndDisabled();
		if (opts.addTooltip && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
			ImGui::SetTooltip("%s", opts.addTooltip);
		}
		drewAny = true;
	}

	if (extraButtons) {
		if (drewAny) {
			ImGui::SameLine(0.f, uiPx(2.f));
		}
		extraButtons();
		drewAny = true;
	}

	if (opts.showDelete) {
		const float delW = ImGui::GetFrameHeight();
		const float rightX = ImGui::GetWindowContentRegionMax().x - delW;
		if (drewAny) {
			ImGui::SameLine(0.f, uiPx(2.f));
			if (rightX > ImGui::GetCursorPosX()) {
				ImGui::SetCursorPosX(rightX);
			}
		}
		ImGui::BeginDisabled(!opts.canDelete);
		if (drawStackFooterIcon("ls_del", LS_ICON(ICON_FA_TRASH_ALT), "Del") && opts.onDelete) {
			opts.onDelete();
		}
		ImGui::EndDisabled();
		if (opts.deleteTooltip && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
			ImGui::SetTooltip("%s", opts.deleteTooltip);
		}
	}
}

} // namespace rigkit
