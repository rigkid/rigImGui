#include "Mui.h"

#include "imgui.h"
#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

#include "UiDpi.h"
#include "imgui_internal.h"

#if __has_include("IconsFontAwesome5.h")
#include "IconsFontAwesome5.h"
#define RAIL_ICON(x) x
#else
#define RAIL_ICON(x) ""
#endif

namespace rigkit {

struct Mui::ToolRailState {
	bool open = true;
	std::string holdId;		///< Rail button currently held toward a flyout.
	double holdSince = 0.0; ///< ImGui time the hold started.
	bool holdFired = false; ///< Flyout already opened for this hold.
	/// Last flyout member chosen per group (group -> tool id); rail click re-arms it.
	std::unordered_map<std::string, std::string> groupChoice;
	struct Accessory {
		std::string id;
		std::function<void(bool horizontal)> draw;
		std::string contextDomain;
	};
	std::vector<Accessory> accessories;
};

void Mui::ToolRailStateDeleter::operator()(ToolRailState* p) const { delete p; }

Mui::ToolRailState& Mui::toolRailState() {
	if (!m_toolRail) {
		m_toolRail.reset(new ToolRailState());
	}
	return *m_toolRail;
}

bool Mui::toolRailVisible() const { return m_toolRail ? m_toolRail->open : true; }

void Mui::setToolRailVisible(bool v) { toolRailState().open = v; }

bool Mui::hasActiveToolRail() const {
	if (!toolRailVisible()) {
		return false;
	}
	const auto& ctx = m_shell->activeContext();
	bool anyTool = false;
	for (const auto& row : m_shell->commands().toolActions()) {
		if (ctx.matchesDomain(row.contextDomain)) {
			anyTool = true;
			break;
		}
	}
	bool anyAcc = false;
	if (m_toolRail) {
		for (const auto& acc : m_toolRail->accessories) {
			if (acc.draw && ctx.matchesDomain(acc.contextDomain)) {
				anyAcc = true;
				break;
			}
		}
	}
	if (!anyTool && !gizmoChrome() && !anyAcc) {
		return false;
	}
	if (m_windowManager) {
		for (const auto& name : m_windowManager->getAllWindowNames()) {
			if (name.rfind("Toolbar", 0) == 0) {
				return false;
			}
		}
	}
	return true;
}

void Mui::dockToolRail(ImGuiID nodeId) {
	if (ImGuiDockNode* node = ImGui::DockBuilderGetNode(nodeId)) {
		node->SetLocalFlags(node->LocalFlags | ImGuiDockNodeFlags_HiddenTabBar);
	}
	ImGui::DockBuilderDockWindow(kToolRailWindowName, nodeId);
}

void Mui::addToolRailAccessory(const std::string& id, std::function<void(bool horizontal)> draw,
							   const std::string& contextDomain) {
	auto& accessories = toolRailState().accessories;
	for (auto& row : accessories) {
		if (row.id == id) {
			row.draw = std::move(draw);
			row.contextDomain = contextDomain;
			return;
		}
	}
	accessories.push_back(ToolRailState::Accessory{id, std::move(draw), contextDomain});
}

void Mui::removeToolRailAccessory(const std::string& id) {
	if (!m_toolRail) {
		return;
	}
	auto& accessories = m_toolRail->accessories;
	accessories.erase(
		std::remove_if(accessories.begin(), accessories.end(),
					   [&](const ToolRailState::Accessory& row) { return row.id == id; }),
		accessories.end());
}

void Mui::renderToolRail() {
	if (!hasActiveToolRail()) {
		return;
	}
	ToolRailState& rail = toolRailState();
	const auto& ctx = m_shell->activeContext();
	std::vector<ToolMenuAction> rows;
	for (const auto& row : m_shell->commands().toolActions()) {
		if (ctx.matchesDomain(row.contextDomain)) {
			rows.push_back(row);
		}
	}
	const ImGuiViewport* vp = ImGui::GetMainViewport();
	ImGui::SetNextWindowSize(uiSize(480.f, 36.f), ImGuiCond_FirstUseEver);
	if (vp) {
		ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + uiPx(8.f), vp->WorkPos.y + uiPx(8.f)),
								ImGuiCond_FirstUseEver);
	}
	// A lone toolbar is a strip, not a document. The dock tab comes back if
	// another window shares the node.
	ImGuiWindowClass toolClass;
	toolClass.DockNodeFlagsOverrideSet = ImGuiDockNodeFlags_AutoHideTabBar;
	ImGui::SetNextWindowClass(&toolClass);
	// Left inset is the live style WindowPadding, so the first icon lands on
	// the same content edge as every other panel. Only the vertical pad is
	// strip-specific, so the rail still hugs its icons.
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
						ImVec2(ImGui::GetStyle().WindowPadding.x, uiPx(3.f)));
	if (!ImGui::Begin(kToolRailWindowName, &rail.open)) {
		ImGui::PopStyleVar();
		ImGui::End();
		return;
	}
	// Icon-only glyphs match the labelled icons (the interface font). Toolbar
	// Icon Size can only raise that glyph. The square is the glyph plus the
	// text button's vertical padding. Extra dock space does not grow it; a
	// thinner strip scales the whole button down. PushFont takes 1x pixels
	// and multiplies by FontScaleDpi, so the glyph size stays unscaled here.
	const float fontBase = (std::max)(1.f, ImGui::GetStyle().FontSizeBase);
	const float glyphDesign = (std::max)(fontBase, std::clamp(m_uiPrefs.toolIconSize, 12.f, 40.f));
	const float glyphMul = glyphDesign / fontBase;
	const float naturalBtn = ImGui::GetFrameHeight() * glyphMul;
	const float labelAcross = (std::max)(uiPx(64.f), naturalBtn + uiPx(20.f));
	if (ImGuiWindow* toolWindow = ImGui::GetCurrentWindow()) {
		ImGuiDockNode* node = toolWindow->DockNode;
		ImGuiDockNode* parent = node ? node->ParentNode : nullptr;
		if (node && parent && parent->SplitAxis == ImGuiAxis_Y && node->Windows.Size == 1 &&
			!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
			const float hug = naturalBtn + ImGui::GetStyle().WindowPadding.y * 2.f + uiPx(4.f);
			if (node->Size.y > hug + uiPx(4.f) && node->Size.y < labelAcross) {
				ImGuiDockNode* other =
					parent->ChildNodes[0] == node ? parent->ChildNodes[1] : parent->ChildNodes[0];
				const float total = other ? node->Size.y + other->Size.y : 0.f;
				if (other && total > hug) {
					node->SizeRef[ImGuiAxis_Y] = hug;
					other->SizeRef[ImGuiAxis_Y] = total - hug;
				}
			}
		}
	}

	// Illustrator-style rail: the live window rect says how to flow. A tall
	// dock (left / right edge) stacks square icon buttons; a wide dock (top /
	// bottom edge) flows them in a row; a roomy rail adds text labels. Grouped
	// tools collapse to their active / remembered member with a corner mark -
	// click arms it, hold or right-click opens the flyout.
	const ImVec2 winSize = ImGui::GetWindowSize();
	const bool horizontal = winSize.x > winSize.y;
	const bool labelled = horizontal ? winSize.y > labelAcross : winSize.x > uiPx(120.f);
	const float room =
		horizontal ? ImGui::GetContentRegionAvail().y : ImGui::GetContentRegionAvail().x;
	const float side = (room > 1.f && room < naturalBtn) ? room : naturalBtn;
	const float fit = (naturalBtn > 1.f) ? side / naturalBtn : 1.f;
	const float pad = ImGui::GetStyle().FramePadding.y * glyphMul * fit;
	const float btn = side;
	if (horizontal) {
		ImGuiDockNode* node = ImGui::GetCurrentWindow()->DockNode;
		if (node && node->IsHiddenTabBar()) {
			// The corner triangle that brings the tab bar back is drawn from
			// the node corner at 0.70 x FontSize (imgui.cpp). The standard
			// WindowPadding above already clears it at normal font sizes, so
			// only push past it when a large font makes it reach the icon.
			const float triangle = ImTrunc(ImGui::GetFontSize() * 0.70f);
			const float lead = (node->Pos.x + triangle) - ImGui::GetCursorScreenPos().x;
			if (lead > 0.f) {
				ImGui::SetCursorPosX(ImGui::GetCursorPosX() + lead);
			}
		}
	}
	if (labelled) {
		// Icon and name share the interface font. Extra dock space does not
		// enlarge the type.
		ImGui::PushFont(nullptr, fontBase);
	} else {
		// Same glyph as the labelled icon, until the strip is thinner than
		// that button. Padding scales with the glyph so the icon is not clipped.
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(pad, pad));
		ImGui::PushFont(nullptr, (std::max)(1.f, glyphDesign * fit));
	}

	// A labelled column only a little wider than the icons still clips the
	// longest name. Grow that dock to the text while the splitter is idle.
	if (labelled && !horizontal && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
		float need = 0.f;
		auto consider = [&](const std::string& text) {
			need = (std::max)(need, uiTextButtonWidth(text.c_str()));
		};
		for (const auto& row : rows) {
			std::string display = row.label;
			if (!row.icon.empty()) {
				display = row.icon + "  " + row.label;
			}
			consider(display);
		}
		const char* lockIcon =
			m_uiPrefs.keepProportion ? RAIL_ICON(ICON_FA_LOCK) : RAIL_ICON(ICON_FA_UNLOCK);
		consider(std::string(lockIcon) + "  Keep proportion");
		ImGuiWindow* toolWindow = ImGui::GetCurrentWindow();
		ImGuiDockNode* node = toolWindow ? toolWindow->DockNode : nullptr;
		ImGuiDockNode* parent = node ? node->ParentNode : nullptr;
		const float avail = ImGui::GetContentRegionAvail().x;
		if (node && parent && parent->SplitAxis == ImGuiAxis_X && need > avail + 1.f) {
			ImGuiDockNode* other =
				parent->ChildNodes[0] == node ? parent->ChildNodes[1] : parent->ChildNodes[0];
			const float want = node->Size.x + (need - avail);
			const float total = other ? node->Size.x + other->Size.x : 0.f;
			if (other && total > want + uiPx(120.f) && want < uiPx(280.f)) {
				node->SizeRef[ImGuiAxis_X] = want;
				other->SizeRef[ImGuiAxis_X] = total - want;
			}
		}
	}

	bool firstInFlow = true;
	auto placeNext = [&](float itemW) {
		if (firstInFlow) {
			firstInFlow = false;
			return;
		}
		if (!horizontal) {
			return; // Buttons stack on their own lines.
		}
		const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
		if (ImGui::GetCursorScreenPos().x + itemW > right) {
			return; // Wrap to the next row.
		}
		ImGui::SameLine();
	};
	auto separate = [&]() {
		if (horizontal) {
			if (!firstInFlow) {
				ImGui::SameLine(0.f, uiPx(10.f));
				firstInFlow = false;
			}
		} else if (!firstInFlow) {
			ImGui::Separator();
		}
	};

	auto toolButton = [&](const ToolMenuAction& row, bool active, bool grouped) {
		std::string display = row.label;
		if (!row.icon.empty()) {
			display = labelled ? (row.icon + "  " + row.label) : row.icon;
		}
		ImVec2 size = ImVec2(btn, btn);
		if (labelled) {
			size = horizontal ? ImVec2(0.f, 0.f) : ImVec2(-1.f, 0.f);
		}
		placeNext(size.x > 0.f ? size.x : uiTextButtonWidth(display.c_str()));
		if (active) {
			ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
		}
		if (labelled && !horizontal) {
			ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.f, 0.5f));
		}
		const bool hit = ImGui::Button(display.c_str(), size);
		if (labelled && !horizontal) {
			ImGui::PopStyleVar();
		}
		if (active) {
			ImGui::PopStyleColor();
		}
		if (grouped) {
			const ImVec2 rmax = ImGui::GetItemRectMax();
			const float s = uiPx(5.f);
			ImGui::GetWindowDrawList()->AddTriangleFilled(ImVec2(rmax.x - s, rmax.y),
														  ImVec2(rmax.x, rmax.y - s), rmax,
														  ImGui::GetColorU32(ImGuiCol_Text, 0.75f));
		}
		if (ImGui::IsItemHovered()) {
			std::string tip = row.label;
			if (!row.shortcut.empty()) {
				tip += " (" + row.shortcut + ")";
			}
			if (grouped) {
				tip += "\nHold or right-click for more tools";
			}
			ImGui::SetTooltip("%s", tip.c_str());
		}
		return hit;
	};

	if (!rows.empty()) {
		std::string prevGroup;
		bool havePrev = false;
		for (size_t i = 0; i < rows.size();) {
			// One flyout cluster = consecutive rows sharing a group name.
			size_t j = i + 1;
			if (!rows[i].group.empty()) {
				while (j < rows.size() && rows[j].group == rows[i].group) {
					++j;
				}
			}
			const bool grouped = (j - i) > 1;
			const std::string& group = rows[i].group;
			if (havePrev && group != prevGroup) {
				separate();
			}
			havePrev = true;
			prevGroup = group;

			// Representative: active member, else the remembered flyout
			// choice, else the first member.
			const ToolMenuAction* rep = &rows[i];
			for (size_t k = i; k < j; ++k) {
				if (rows[k].isActive && rows[k].isActive()) {
					rep = &rows[k];
					break;
				}
			}
			if (grouped && !(rep->isActive && rep->isActive())) {
				const auto choice = rail.groupChoice.find(group);
				if (choice != rail.groupChoice.end()) {
					for (size_t k = i; k < j; ++k) {
						if (rows[k].id == choice->second) {
							rep = &rows[k];
							break;
						}
					}
				}
			}
			bool anyActive = false;
			for (size_t k = i; k < j; ++k) {
				anyActive = anyActive || (rows[k].isActive && rows[k].isActive());
			}

			ImGui::PushID(grouped ? group.c_str() : rows[i].id.c_str());
			const bool hit = toolButton(*rep, anyActive, grouped);
			if (grouped) {
				if (ImGui::IsItemHovered() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
					if (rail.holdId != group) {
						rail.holdId = group;
						rail.holdSince = ImGui::GetTime();
						rail.holdFired = false;
					} else if (!rail.holdFired && ImGui::GetTime() - rail.holdSince > 0.45) {
						ImGui::OpenPopup("##toolFlyout");
						rail.holdFired = true;
					}
				}
				if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
					ImGui::OpenPopup("##toolFlyout");
				}
				if (ImGui::BeginPopup("##toolFlyout")) {
					for (size_t k = i; k < j; ++k) {
						const auto& member = rows[k];
						std::string text = member.label;
						if (!member.icon.empty()) {
							text = member.icon + "  " + member.label;
						}
						const bool active = member.isActive && member.isActive();
						const char* chord =
							member.shortcut.empty() ? nullptr : member.shortcut.c_str();
						if (ImGui::MenuItem(text.c_str(), chord, active)) {
							rail.groupChoice[group] = member.id;
							if (member.action) {
								member.action();
							}
						}
					}
					ImGui::EndPopup();
				}
			}
			if (hit && !rail.holdFired && rep->action) {
				if (grouped) {
					rail.groupChoice[group] = rep->id;
				}
				rep->action();
			}
			ImGui::PopID();
			i = j;
		}
	} else {
		const auto op = m_gizmoOp;
		auto gizmoBtn = [&](const char* label, const char* icon, GizmoOp want, const char* chord) {
			ToolMenuAction row;
			row.label = label;
			row.icon = icon;
			row.shortcut = chord;
			if (toolButton(row, op == want, false)) {
				m_gizmoOp = want;
			}
		};
		gizmoBtn("Select", RAIL_ICON(ICON_FA_MOUSE_POINTER), GizmoOp::Select, "V");
		gizmoBtn("Move", RAIL_ICON(ICON_FA_ARROWS_ALT), GizmoOp::Translate, "W");
		gizmoBtn("Rotate", RAIL_ICON(ICON_FA_SYNC), GizmoOp::Rotate, "E");
		gizmoBtn("Scale", RAIL_ICON(ICON_FA_EXPAND_ARROWS_ALT), GizmoOp::Scale, "R");
	}
	{
		ToolMenuAction row;
		row.label = "Keep proportion";
		row.icon = m_uiPrefs.keepProportion ? RAIL_ICON(ICON_FA_LOCK) : RAIL_ICON(ICON_FA_UNLOCK);
		if (toolButton(row, m_uiPrefs.keepProportion, false)) {
			m_uiPrefs.keepProportion = !m_uiPrefs.keepProportion;
		}
	}
	for (const auto& accessory : rail.accessories) {
		if (!accessory.draw || !ctx.matchesDomain(accessory.contextDomain)) {
			continue;
		}
		placeNext(btn);
		ImGui::PushID(accessory.id.c_str());
		accessory.draw(horizontal);
		ImGui::PopID();
	}
	// Clear the flyout hold only after buttons consumed it this frame, so a
	// hold-open release does not also arm the representative tool.
	if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
		rail.holdId.clear();
		rail.holdFired = false;
	}
	ImGui::PopFont();
	if (!labelled) {
		ImGui::PopStyleVar();
	}
	ImGui::PopStyleVar();
	ImGui::End();
}

} // namespace rigkit
