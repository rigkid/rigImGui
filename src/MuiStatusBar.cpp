#include "Mui.h"

#include "imgui.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "core/RigKitEngine.h"
#include "UiDpi.h"

namespace rigkit {
namespace {

constexpr const char* kEditModeStatus = "Edit Mode";

// ImGui marches an indeterminate bar only when the negative fraction itself changes.
float progressBarFraction(float stored) { return stored < 0.f ? -ImGui::GetTime() : stored; }

bool isLightImGuiTheme() {
	const ImVec4 bg = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
	return (0.299f * bg.x + 0.587f * bg.y + 0.114f * bg.z) > 0.5f;
}

/**
 * @brief Collapse newlines and tabs so status-bar text is always strictly one line.
 */
std::string flattenStatusLine(const std::string& raw, bool& wasMultiline) {
	wasMultiline = false;
	std::string out;
	out.reserve(raw.size());
	bool pendingBreak = false;
	bool sawContent = false;
	for (char c : raw) {
		if (c == '\r' || c == '\n') {
			if (sawContent) {
				pendingBreak = true;
			}
			continue;
		}
		if (c == '\t') {
			c = ' ';
		}
		if (pendingBreak) {
			if (c == ' ') {
				continue;
			}
			while (!out.empty() && out.back() == ' ') {
				out.pop_back();
			}
			out += " - ";
			pendingBreak = false;
			wasMultiline = true;
		}
		if (!sawContent && c == ' ') {
			continue;
		}
		sawContent = true;
		out.push_back(c);
	}
	while (!out.empty() && out.back() == ' ') {
		out.pop_back();
	}
	return out;
}

/**
 * @brief Fit single-line text into @p maxW pixels, truncating with "..." if needed.
 */
std::string fitStatusText(const std::string& line, float maxW, bool& clipped) {
	clipped = false;
	if (line.empty()) {
		return {};
	}
	if (maxW <= 0.f) {
		clipped = true;
		return {};
	}
	if (ImGui::CalcTextSize(line.c_str()).x <= maxW) {
		return line;
	}
	clipped = true;
	constexpr const char* kEllipsis = "...";
	const float ellW = ImGui::CalcTextSize(kEllipsis).x;
	if (maxW <= ellW) {
		return {};
	}
	const float budget = maxW - ellW;
	size_t lo = 0;
	size_t hi = line.size();
	while (lo < hi) {
		size_t mid = lo + (hi - lo + 1) / 2;
		while (mid > lo && (static_cast<unsigned char>(line[mid]) & 0xC0u) == 0x80u) {
			--mid;
		}
		if (mid == lo) {
			break;
		}
		if (ImGui::CalcTextSize(line.c_str(), line.c_str() + mid).x <= budget) {
			lo = mid;
		} else {
			hi = mid - 1;
		}
	}
	while (lo > 0 && (static_cast<unsigned char>(line[lo]) & 0xC0u) == 0x80u) {
		--lo;
	}
	while (lo > 0 && line[lo - 1] == ' ') {
		--lo;
	}
	if (lo == 0) {
		return {};
	}
	return line.substr(0, lo) + kEllipsis;
}

ImVec4 statusTextColor(StatusTone tone, bool light) {
	switch (tone) {
	case StatusTone::Muted:
		return ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
	case StatusTone::Success:
		return light ? ImVec4(0.12f, 0.48f, 0.20f, 1.f) : ImVec4(0.38f, 0.85f, 0.46f, 1.f);
	case StatusTone::Warning:
		return light ? ImVec4(0.76f, 0.42f, 0.04f, 1.f) : ImVec4(0.95f, 0.65f, 0.20f, 1.f);
	case StatusTone::Error:
		return light ? ImVec4(0.74f, 0.16f, 0.14f, 1.f) : ImVec4(0.95f, 0.36f, 0.32f, 1.f);
	case StatusTone::Normal:
	default:
		return ImGui::GetStyleColorVec4(ImGuiCol_Text);
	}
}

bool statusButtonPalette(StatusTone tone, ImVec4& normal, ImVec4& hovered, ImVec4& active) {
	switch (tone) {
	case StatusTone::Success:
		normal = ImVec4(0.22f, 0.55f, 0.28f, 1.f);
		hovered = ImVec4(0.28f, 0.66f, 0.34f, 1.f);
		active = ImVec4(0.16f, 0.42f, 0.20f, 1.f);
		return true;
	case StatusTone::Warning:
		normal = ImVec4(0.76f, 0.46f, 0.10f, 1.f);
		hovered = ImVec4(0.86f, 0.54f, 0.16f, 1.f);
		active = ImVec4(0.62f, 0.36f, 0.07f, 1.f);
		return true;
	case StatusTone::Error:
		normal = ImVec4(0.72f, 0.22f, 0.18f, 1.f);
		hovered = ImVec4(0.85f, 0.30f, 0.24f, 1.f);
		active = ImVec4(0.58f, 0.16f, 0.12f, 1.f);
		return true;
	case StatusTone::Normal:
	case StatusTone::Muted:
	default:
		return false;
	}
}

void drawStatusTooltip(const std::string& text) {
	if (text.empty()) {
		return;
	}
	ImGui::BeginTooltip();
	const float wrapW = std::min(uiPx(480.f), ImGui::GetMainViewport()->WorkSize.x * 0.6f);
	ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + wrapW);
	ImGui::TextUnformatted(text.c_str());
	ImGui::PopTextWrapPos();
	ImGui::EndTooltip();
}

} // namespace

void Mui::ensureDefaultStatusSlots() {
	if (m_defaultStatusReady) {
		return;
	}
	m_defaultStatusReady = true;
	syncFpsChromeFromPrefs();
}

std::string Mui::fpsStatusText() const {
	const int fps = m_engine ? m_engine->getCurrentFrameRate() : 0;
	if (fps <= 0) {
		return "FPS --";
	}
	char buf[32];
	std::snprintf(buf, sizeof(buf), "FPS %d", fps);
	return buf;
}

void Mui::syncFpsChromeFromPrefs() {
	// Status-bar FPS is drawn left-aligned in renderStatusBar (menu indent).
	m_statusBar.removeSlot("fps");
}

void Mui::drawProgressInStatusBar(float& cursorX, float maxX, float textY, float ctrlY,
								  float ctrlH) {
	if (!m_progress.useStatusBar()) {
		return;
	}
	const Progress::Snapshot snap = m_progress.snapshot();
	if (!snap.visible) {
		return;
	}

	const float gap = uiPx(10.f);
	if (cursorX + uiPx(80.f) >= maxX) {
		return;
	}

	bool ignored = false;
	const std::string title = flattenStatusLine(snap.title, ignored);
	const std::string label = flattenStatusLine(snap.label, ignored);

	if (!title.empty()) {
		const float titleMax = std::max(0.f, maxX - cursorX - uiPx(90.f));
		bool clipped = false;
		const std::string shown = fitStatusText(title, titleMax, clipped);
		if (!shown.empty()) {
			ImGui::SetCursorPos(ImVec2(cursorX, textY));
			ImGui::TextUnformatted(shown.c_str());
			cursorX += ImGui::CalcTextSize(shown.c_str()).x + gap;
		}
	}

	const bool showCancel = snap.cancelable && snap.active;
	const float cancelPadX = uiPx(8.f);
	const float cancelW =
		showCancel ? (ImGui::CalcTextSize("Cancel").x + cancelPadX * 2.f + gap) : 0.f;
	const float availAfterTitle = std::max(0.f, maxX - cursorX - cancelW);
	if (availAfterTitle < uiPx(48.f)) {
		return;
	}

	const float barW = std::min(availAfterTitle, std::max(uiPx(120.f), availAfterTitle * 0.45f));
	ImGui::SetCursorPos(ImVec2(cursorX, ctrlY));
	ImGui::ProgressBar(progressBarFraction(snap.progress), ImVec2(barW, ctrlH), "");
	cursorX += barW + gap;

	if (!label.empty() && cursorX < maxX - cancelW) {
		bool clipped = false;
		const std::string shown = fitStatusText(label, maxX - cancelW - cursorX, clipped);
		if (!shown.empty()) {
			ImGui::SetCursorPos(ImVec2(cursorX, textY));
			ImGui::TextUnformatted(shown.c_str());
			if ((clipped || ignored) && ImGui::IsItemHovered()) {
				drawStatusTooltip(snap.label);
			}
			cursorX += ImGui::CalcTextSize(shown.c_str()).x + gap;
		}
	}

	if (showCancel && cursorX < maxX) {
		const float w =
			std::min(ImGui::CalcTextSize("Cancel").x + cancelPadX * 2.f, maxX - cursorX);
		ImGui::SetCursorPos(ImVec2(cursorX, ctrlY));
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(cancelPadX, 0.f));
		if (ImGui::Button("Cancel##rigProgressStatus", ImVec2(w, ctrlH))) {
			m_progress.requestCancel();
		}
		ImGui::PopStyleVar();
		cursorX += w + gap;
	}
}

void Mui::renderProgressFloating() {
	if (m_progress.useStatusBar()) {
		return;
	}
	const Progress::Snapshot snap = m_progress.snapshot();
	if (!snap.visible) {
		return;
	}

	ImGuiViewport* vp = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f),
							ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	// Fixed width so shorter step labels do not shrink the window each tick.
	ImGui::SetNextWindowSize(ImVec2(420.f, 0.f), ImGuiCond_Appearing);
	ImGui::SetNextWindowSizeConstraints(ImVec2(420.f, 0.f), ImVec2(420.f, FLT_MAX));

	const ImGuiWindowFlags flags = ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoCollapse |
								   ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_AlwaysAutoResize;
	bool open = true;
	if (!ImGui::Begin("Progress###rigProgressFloat", &open, flags)) {
		ImGui::End();
		return;
	}
	if (!open) {
		m_progress.hide();
		ImGui::End();
		return;
	}

	ImGui::TextUnformatted(snap.title.c_str());
	ImGui::ProgressBar(progressBarFraction(snap.progress), ImVec2(-1.f, 0.f));
	ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 400.f);
	ImGui::TextWrapped("%s", snap.label.c_str());
	ImGui::PopTextWrapPos();

	if (snap.cancelable && snap.active) {
		if (ImGui::Button("Cancel##rigProgressFloat", ImVec2(-1.f, 0.f))) {
			m_progress.requestCancel();
		}
	}
	ImGui::End();
}

void Mui::renderStatusBar() {
	if (!statusBarVisible()) {
		return;
	}
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	const float h = (m_statusBarHeight > 0.f) ? m_statusBarHeight : ImGui::GetFrameHeight();
	ImVec2 pos = viewport->WorkPos;
	pos.y += viewport->WorkSize.y - h;
	ImGuiWindowClass wc;
	wc.ParentViewportId = viewport->ID;
	ImGui::SetNextWindowClass(&wc);
	ImGui::SetNextWindowViewport(viewport->ID);
	ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
	ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x, h), ImGuiCond_Always);
	ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
							 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
							 ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing |
							 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

	const ImGuiStyle& style = ImGui::GetStyle();
	const float padX = chromeBarPadX();
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(padX, 0.f));
	if (ImGui::Begin("##rigImGuiStatusBar", nullptr, flags)) {
		// Same stroke as BeginMainMenuBar bottom edge (ImGuiCol_Border / FrameBorderSize).
		{
			const ImVec2 p = ImGui::GetWindowPos();
			const float borderSz = (style.FrameBorderSize > 0.f) ? style.FrameBorderSize : 1.f;
			ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y),
												ImVec2(p.x + ImGui::GetWindowWidth(), p.y),
												ImGui::GetColorU32(ImGuiCol_Border), borderSz);
		}

		const bool lightTheme = isLightImGuiTheme();
		const float lineH = ImGui::GetTextLineHeight();
		const float textY = std::floor(std::max(1.f, (h - lineH) * 0.5f));
		const float ctrlH = std::max(lineH + 2.f, h - 4.f);
		const float ctrlY = std::floor(std::max(1.f, (h - ctrlH) * 0.5f));
		const float btnPadX = uiPx(8.f);
		const float slotGap = style.ItemSpacing.x;
		const float sectionGap = uiPx(12.f);
		const float contentLeft = padX;
		const float contentRight = ImGui::GetWindowContentRegionMax().x;
		const float totalAvail = std::max(0.f, contentRight - contentLeft);

		// Resolve right-side structured slots once for this frame.
		struct ResolvedSlot {
			const StatusSlot* src = nullptr;
			std::string raw;
			std::string single;
			bool wasMultiline = false;
			StatusTone tone = StatusTone::Normal;
			bool isButton = false;
			bool enabled = true;
			bool fixedWidth = false;
			float width = 0.f;
		};
		std::vector<ResolvedSlot> resolved;
		resolved.reserve(m_statusBar.slots().size());
		for (const auto& slot : m_statusBar.slots()) {
			ResolvedSlot r;
			r.src = &slot;
			r.raw = slot.text ? slot.text() : std::string{};
			r.single = flattenStatusLine(r.raw, r.wasMultiline);
			if (r.single.empty()) {
				continue;
			}
			r.tone = slot.tone ? slot.tone() : StatusTone::Normal;
			r.isButton = static_cast<bool>(slot.onClick);
			r.enabled = (!r.isButton || !slot.enabled) ? true : slot.enabled();
			r.fixedWidth = slot.width > 0.f;
			const float naturalW =
				ImGui::CalcTextSize(r.single.c_str()).x + (r.isButton ? btnPadX * 2.f : 0.f);
			r.width = r.fixedWidth ? slot.width : naturalW;
			resolved.push_back(std::move(r));
		}

		const std::string fpsText = (fpsDisplayMode() == 0) ? fpsStatusText() : std::string{};
		const bool showProgress = m_progress.useStatusBar() && m_progress.snapshot().visible;
		float leftReserve = 0.f;
		if (!fpsText.empty()) {
			leftReserve += ImGui::CalcTextSize(fpsText.c_str()).x;
		}
		if (editMode()) {
			if (leftReserve > 0.f) {
				leftReserve += sectionGap;
			}
			leftReserve += ImGui::CalcTextSize(kEditModeStatus).x;
		}
		if (showProgress) {
			leftReserve += (leftReserve > 0.f ? sectionGap : 0.f) + uiPx(180.f);
		} else if (!m_statusBar.left().empty()) {
			leftReserve += (leftReserve > 0.f ? sectionGap : 0.f) + uiPx(96.f);
		}

		auto sumRight = [&]() {
			float total = 0.f;
			for (size_t i = 0; i < resolved.size(); ++i) {
				total += resolved[i].width;
				if (i + 1 < resolved.size()) {
					total += slotGap;
				}
			}
			return total;
		};

		// Keep action buttons and left chrome readable on narrow viewports by shrinking
		// flexible text slots first, then fixed text slots if still over budget.
		const float rightBudget =
			std::max(0.f, totalAvail - (leftReserve > 0.f ? leftReserve + sectionGap : 0.f));
		float rightTotal = sumRight();
		if (rightTotal > rightBudget && !resolved.empty()) {
			float excess = rightTotal - rightBudget;
			auto shrinkPass = [&](bool fixedTextPass) {
				float flexSum = 0.f;
				const float minSlotW = uiPx(40.f);
				for (const auto& r : resolved) {
					if (!r.isButton && r.fixedWidth == fixedTextPass && r.width > minSlotW) {
						flexSum += r.width - minSlotW;
					}
				}
				if (flexSum <= 0.f || excess <= 0.f) {
					return;
				}
				const float take = std::min(excess, flexSum);
				for (auto& r : resolved) {
					if (!r.isButton && r.fixedWidth == fixedTextPass && r.width > minSlotW) {
						const float avail = r.width - minSlotW;
						r.width -= take * (avail / flexSum);
					}
				}
				excess -= take;
			};
			shrinkPass(false);
			shrinkPass(true);
			rightTotal = sumRight();
		}

		const float rightStartX = std::max(contentLeft, contentRight - rightTotal);
		const float leftMaxX =
			(rightTotal > 0.f) ? std::max(contentLeft, rightStartX - sectionGap) : contentRight;

		// Left side: FPS, Edit Mode, single-line status text, inline progress bar.
		float cursorX = contentLeft;
		auto advanceLeft = [&](float w) { cursorX += w + sectionGap; };

		if (!fpsText.empty() && cursorX < leftMaxX) {
			bool clipped = false;
			const std::string shown = fitStatusText(fpsText, leftMaxX - cursorX, clipped);
			if (!shown.empty()) {
				ImGui::SetCursorPos(ImVec2(cursorX, textY));
				ImGui::TextUnformatted(shown.c_str());
				advanceLeft(ImGui::CalcTextSize(shown.c_str()).x);
			}
		}
		if (editMode() && cursorX < leftMaxX) {
			bool clipped = false;
			const std::string shown = fitStatusText(kEditModeStatus, leftMaxX - cursorX, clipped);
			if (!shown.empty()) {
				ImGui::SetCursorPos(ImVec2(cursorX, textY));
				ImGui::TextUnformatted(shown.c_str());
				advanceLeft(ImGui::CalcTextSize(shown.c_str()).x);
			}
		}
		if (!m_statusBar.left().empty() && cursorX < leftMaxX) {
			bool wasMultiline = false;
			const std::string single = flattenStatusLine(m_statusBar.left(), wasMultiline);
			const float textMax =
				showProgress ? std::max(0.f, (leftMaxX - cursorX) * 0.45f) : (leftMaxX - cursorX);
			bool clipped = false;
			const std::string shown = fitStatusText(single, textMax, clipped);
			if (!shown.empty()) {
				ImGui::SetCursorPos(ImVec2(cursorX, textY));
				ImGui::TextUnformatted(shown.c_str());
				if ((clipped || wasMultiline) && ImGui::IsItemHovered()) {
					drawStatusTooltip(m_statusBar.left());
				}
				advanceLeft(ImGui::CalcTextSize(shown.c_str()).x);
			}
		}
		if (showProgress && cursorX < leftMaxX) {
			drawProgressInStatusBar(cursorX, leftMaxX, textY, ctrlY, ctrlH);
		}

		// Right side: structured single-line slots owned and styled by Mui.
		float slotX = rightStartX;
		for (const auto& r : resolved) {
			if (slotX >= contentRight) {
				break;
			}
			const float drawW = std::min(r.width, contentRight - slotX);
			if (drawW <= 1.f) {
				slotX += r.width + slotGap;
				continue;
			}
			ImGui::PushID(r.src->id.c_str());
			if (r.isButton) {
				ImGui::SetCursorPos(ImVec2(slotX, ctrlY));
				ImGui::BeginDisabled(!r.enabled);
				ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(btnPadX, 0.f));
				ImVec4 cNorm, cHov, cAct;
				const bool tinted = statusButtonPalette(r.tone, cNorm, cHov, cAct);
				if (tinted) {
					ImGui::PushStyleColor(ImGuiCol_Button, cNorm);
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, cHov);
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, cAct);
					ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f, 1.f, 1.f, 1.f));
				}
				bool clipped = false;
				const std::string label =
					fitStatusText(r.single, std::max(0.f, drawW - btnPadX * 2.f), clipped);
				const std::string& shown = label.empty() ? r.single : label;
				if (ImGui::Button(shown.c_str(), ImVec2(drawW, ctrlH))) {
					r.src->onClick();
				}
				if (tinted) {
					ImGui::PopStyleColor(4);
				}
				ImGui::PopStyleVar();
				ImGui::EndDisabled();
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
					std::string tip = r.src->tooltip ? r.src->tooltip() : std::string{};
					if ((clipped || r.wasMultiline) && tip.empty()) {
						tip = r.raw;
					}
					drawStatusTooltip(tip);
				}
			} else {
				bool clipped = false;
				const std::string shown = fitStatusText(r.single, drawW, clipped);
				if (!shown.empty()) {
					ImGui::SetCursorPos(ImVec2(slotX, textY));
					const ImVec4 col = statusTextColor(r.tone, lightTheme);
					ImGui::PushStyleColor(ImGuiCol_Text, col);
					ImGui::TextUnformatted(shown.c_str());
					ImGui::PopStyleColor();
					if (ImGui::IsItemHovered()) {
						std::string tip = r.src->tooltip ? r.src->tooltip() : std::string{};
						if (clipped || r.wasMultiline) {
							if (tip.empty()) {
								tip = r.raw;
							} else if (tip != r.raw) {
								tip = r.raw + "\n\n" + tip;
							}
						}
						drawStatusTooltip(tip);
					}
				}
			}
			ImGui::PopID();
			slotX += r.width + slotGap;
		}
	}
	ImGui::End();
	ImGui::PopStyleVar(3);
}

} // namespace rigkit
