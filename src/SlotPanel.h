#pragma once

#include <functional>
#include <string>
#include <vector>

#include "ImGuiPanel.h"

namespace rigkit {

/**
 * @brief One registered drawer inside a shared host `SlotPanel`.
 * @details Packs contribute content (e.g. Pixel brushes, Vector brushes) to a
 *          canonical basic window (`panel::kBrushes`, `panel::kLibrary`, ...)
 *          instead of creating colliding windows.
 */
struct PanelSlot {
	std::string id;				///< Stable entry id (e.g. "pixel.brushes"); re-register replaces.
	std::string label;			///< Tab label shown when 2+ slots are available in this window.
	std::function<void()> draw; ///< Body draw callback.
	std::function<void()> drawFooter;  ///< Optional pinned bottom strip (uses stackFooterHeight()).
	std::function<bool()> isAvailable; ///< Optional gate; slot is skipped when this returns false.
	int order = 0;					   ///< Sort order (lower first; ties keep registration order).
};

/**
 * @brief Basic host dock panel that hosts pack-registered `PanelSlot` drawers.
 * @details Renders a single available slot directly with no extra tab bar.
 *          When two or more slots are available, renders a tab bar automatically
 *          so multiple packs share one canonical window without colliding.
 */
class SlotPanel : public ImGuiPanel {
  public:
	explicit SlotPanel(const std::string& title, ImGuiWindowFlags flags = 0);

	/** @brief Add or replace a slot by `slot.id`. */
	void registerSlot(PanelSlot slot);
	/** @brief Remove a previously registered slot by id. */
	void unregisterSlot(const std::string& id);
	/** @brief True when no slots are registered. */
	bool empty() const;
	/** @brief Optional muted text shown when no slot is available. */
	void setEmptyText(std::string text);

  protected:
	void renderContents() override;
	void renderFooter() override;
	float footerHeight() const override;

  private:
	const PanelSlot* activeAvailableSlot(std::vector<const PanelSlot*>& outVisible) const;

	std::vector<PanelSlot> m_slots;
	mutable std::vector<const PanelSlot*> m_visibleScratch;
	std::string m_activeSlotId;
	std::string m_emptyText = "No tools registered for this window.";
	const PanelSlot* m_lastDrawnSlot = nullptr;
};

} // namespace rigkit
