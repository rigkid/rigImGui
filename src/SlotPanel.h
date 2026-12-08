#pragma once

#include <functional>
#include <string>
#include <vector>

#include "ImGuiPanel.h"

namespace rigkit {

/**
 * @brief One registered drawer inside a shared host `SlotPanel`.
 * @details Packs contribute content (e.g. Vector layers, Pixel layers, Brushes)
 *          to a canonical studio window (`panel::kLayers`, `panel::kProperties`,
 *          `panel::kColor`, `panel::kBrushes`, ...) instead of creating colliding
 *          windows. Slots may tag `contextDomain` to follow `rigGui::ActiveContext`
 *          automatically, and host fallback drawers set `isFallback = true` so
 *          they yield whenever a domain slot is available.
 */
struct PanelSlot {
	std::string id;				///< Stable entry id (e.g. "pixel.layers"); re-register replaces.
	std::string label;			///< Tab label shown when 2+ slots are available in this window.
	std::function<void()> draw; ///< Body draw callback.
	std::function<void()> drawHeader; ///< Optional pinned top strip.
	std::function<float()>
		headerHeight; ///< Optional header height (default frame height if drawHeader set).
	std::function<void()> drawFooter;  ///< Optional pinned bottom strip (uses stackFooterHeight()).
	std::function<bool()> isAvailable; ///< Optional gate; slot is skipped when this returns false.
	std::string contextDomain; ///< Empty = global; non-empty = matches GuiShell active domain.
	int order = 0;			   ///< Sort order (lower first; ties keep registration order).
	bool isFallback = false;   ///< Hidden automatically whenever any non-fallback slot matches.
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
	void renderHeader() override;
	float headerHeight() const override;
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
