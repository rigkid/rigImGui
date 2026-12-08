#include "SlotPanel.h"

#include "StackListChrome.h"
#include "rigGui.h"

#include <imgui.h>
#include <algorithm>

namespace rigkit {

SlotPanel::SlotPanel(const std::string& title, ImGuiWindowFlags flags) : ImGuiPanel(title, flags) {
	setCategory("Tools");
}

void SlotPanel::registerSlot(PanelSlot slot) {
	if (slot.id.empty()) {
		return;
	}
	for (auto& existing : m_slots) {
		if (existing.id == slot.id) {
			existing = std::move(slot);
			return;
		}
	}
	m_slots.push_back(std::move(slot));
}

void SlotPanel::unregisterSlot(const std::string& id) {
	m_slots.erase(std::remove_if(m_slots.begin(), m_slots.end(),
								 [&](const PanelSlot& s) { return s.id == id; }),
				  m_slots.end());
	if (m_activeSlotId == id) {
		m_activeSlotId.clear();
	}
	m_lastDrawnSlot = nullptr;
}

bool SlotPanel::empty() const { return m_slots.empty(); }

void SlotPanel::setEmptyText(std::string text) { m_emptyText = std::move(text); }

const PanelSlot* SlotPanel::activeAvailableSlot(std::vector<const PanelSlot*>& outVisible) const {
	outVisible.clear();
	outVisible.reserve(m_slots.size());

	gui::ActiveContext ctx;
	if (auto* engine = getEngine()) {
		if (auto* shell = guiShell(*engine)) {
			ctx = shell->activeContext();
		}
	}

	bool hasNonFallback = false;
	for (const auto& s : m_slots) {
		if (!s.draw) {
			continue;
		}
		if (!ctx.matchesDomain(s.contextDomain)) {
			continue;
		}
		if (s.isAvailable && !s.isAvailable()) {
			continue;
		}
		if (!s.isFallback) {
			hasNonFallback = true;
		}
		outVisible.push_back(&s);
	}
	if (hasNonFallback) {
		outVisible.erase(std::remove_if(outVisible.begin(), outVisible.end(),
										[](const PanelSlot* s) { return s->isFallback; }),
						 outVisible.end());
	}
	std::stable_sort(outVisible.begin(), outVisible.end(),
					 [](const PanelSlot* a, const PanelSlot* b) { return a->order < b->order; });
	if (outVisible.empty()) {
		return nullptr;
	}
	if (!m_activeSlotId.empty()) {
		for (const PanelSlot* s : outVisible) {
			if (s->id == m_activeSlotId) {
				return s;
			}
		}
	}
	return outVisible.front();
}

float SlotPanel::headerHeight() const {
	const PanelSlot* active = activeAvailableSlot(m_visibleScratch);
	if (!active || !active->drawHeader) {
		return 0.f;
	}
	if (active->headerHeight) {
		return active->headerHeight();
	}
	return ImGui::GetFrameHeightWithSpacing();
}

void SlotPanel::renderHeader() {
	const PanelSlot* active = activeAvailableSlot(m_visibleScratch);
	if (active && active->drawHeader) {
		active->drawHeader();
	}
}

float SlotPanel::footerHeight() const {
	const PanelSlot* active = activeAvailableSlot(m_visibleScratch);
	return (active && active->drawFooter) ? stackFooterHeight() : 0.f;
}

void SlotPanel::renderContents() {
	const PanelSlot* active = activeAvailableSlot(m_visibleScratch);
	m_lastDrawnSlot = nullptr;

	if (m_visibleScratch.empty()) {
		ImGui::TextDisabled("%s", m_emptyText.c_str());
		return;
	}

	if (m_visibleScratch.size() == 1) {
		m_activeSlotId = m_visibleScratch.front()->id;
		m_lastDrawnSlot = m_visibleScratch.front();
		m_visibleScratch.front()->draw();
		return;
	}

	if (ImGui::BeginTabBar("##SlotPanel_tabs", ImGuiTabBarFlags_FittingPolicyScroll)) {
		for (const PanelSlot* slot : m_visibleScratch) {
			const std::string tabLabel =
				(slot->label.empty() ? slot->id : slot->label) + "###slot_" + slot->id;
			if (ImGui::BeginTabItem(tabLabel.c_str())) {
				m_activeSlotId = slot->id;
				m_lastDrawnSlot = slot;
				slot->draw();
				ImGui::EndTabItem();
			}
		}
		ImGui::EndTabBar();
	} else if (active) {
		m_lastDrawnSlot = active;
		active->draw();
	}
}

void SlotPanel::renderFooter() {
	if (m_lastDrawnSlot && m_lastDrawnSlot->drawFooter) {
		m_lastDrawnSlot->drawFooter();
	}
}

} // namespace rigkit
