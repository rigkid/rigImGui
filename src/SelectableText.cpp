#include "SelectableText.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cstddef>

namespace rigkit {
namespace {

bool isBreakChar(char c) { return c == '/' || c == '\\' || c == ':' || c == '-' || c == '_'; }

/// Word-wrap @p text to fit within @p maxWidth pixels, breaking long tokens (paths/URLs) as needed.
std::string wrapToWidth(const std::string& text, float maxWidth, int& outLines) {
	outLines = 1;
	if (text.empty()) {
		return {};
	}
	const float limit = std::max(32.f, maxWidth);
	std::string out;
	out.reserve(text.size() + 32);

	size_t pos = 0;
	int lines = 0;
	while (pos <= text.size()) {
		const size_t nl = text.find('\n', pos);
		const size_t paraEnd = (nl == std::string::npos) ? text.size() : nl;
		std::string para = text.substr(pos, paraEnd - pos);
		if (!para.empty() && para.back() == '\r') {
			para.pop_back();
		}

		if (para.empty()) {
			if (lines > 0) {
				out.push_back('\n');
			}
			++lines;
		} else {
			size_t i = 0;
			while (i < para.size()) {
				// Skip leading spaces on wrapped continuation lines only.
				if (i > 0) {
					while (i < para.size() && para[i] == ' ') {
						++i;
					}
					if (i >= para.size()) {
						break;
					}
				}

				size_t end = i;
				size_t lastSpace = std::string::npos;
				size_t lastBreak = std::string::npos;
				while (end < para.size()) {
					const float w = ImGui::CalcTextSize(para.data() + i, para.data() + end + 1).x;
					if (w > limit && end > i) {
						break;
					}
					if (para[end] == ' ') {
						lastSpace = end;
					} else if (isBreakChar(para[end])) {
						lastBreak = end + 1;
					}
					++end;
				}

				if (end < para.size()) {
					if (lastSpace != std::string::npos && lastSpace > i) {
						end = lastSpace;
					} else if (lastBreak != std::string::npos && lastBreak > i) {
						end = lastBreak;
					}
				}

				if (lines > 0) {
					out.push_back('\n');
				}
				out.append(para, i, end - i);
				++lines;
				i = end;
			}
		}

		if (nl == std::string::npos) {
			break;
		}
		pos = nl + 1;
	}

	outLines = std::max(1, lines);
	return out;
}

void drawCopyContextMenu(const std::string& rawText) {
	if (ImGui::BeginPopupContextItem()) {
		if (ImGui::MenuItem("Copy")) {
			ImGui::SetClipboardText(rawText.c_str());
		}
		ImGui::EndPopup();
	}
}

} // namespace

void selectableText(const char* id, const std::string& text, bool disabled, float width) {
	ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.f, 0.f, 0.f, 0.f));
	ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.f, 0.f, 0.f, 0.f));
	ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.f, 0.f, 0.f, 0.f));
	if (disabled) {
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
	}
	ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.f, 0.f));

	ImGui::SetNextItemWidth(width < 0.f ? -FLT_MIN : width);
	std::string buf = text;
	ImGui::InputText(id, buf.data(), buf.size() + 1, ImGuiInputTextFlags_ReadOnly);
	drawCopyContextMenu(text);

	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor(disabled ? 4 : 3);
}

void selectableTextWrapped(const char* id, const std::string& text, bool disabled, float width) {
	const float avail = ImGui::GetContentRegionAvail().x;
	const float targetW = width > 0.f ? width : std::max(32.f, avail);
	int lines = 1;
	std::string wrapped = wrapToWidth(text, targetW - 4.f, lines);
	const float height = static_cast<float>(lines) * ImGui::GetTextLineHeight() + 4.f;

	ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.f, 0.f, 0.f, 0.f));
	ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.f, 0.f, 0.f, 0.f));
	ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.f, 0.f, 0.f, 0.f));
	ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0.f, 0.f, 0.f, 0.f));
	if (disabled) {
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
	}
	ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.f, 0.f));

	ImGui::InputTextMultiline(
		id, wrapped.data(), wrapped.size() + 1, ImVec2(width < 0.f ? -FLT_MIN : targetW, height),
		ImGuiInputTextFlags_ReadOnly | ImGuiInputTextFlags_NoHorizontalScroll);
	drawCopyContextMenu(text);

	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor(disabled ? 5 : 4);
}

} // namespace rigkit
