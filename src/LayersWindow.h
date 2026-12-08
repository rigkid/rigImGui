#pragma once

#include "LayerStack.h"
#include "SlotPanel.h"

#include <functional>
#include <string>

namespace rigkit {

/**
 * @brief Host Layers dock (`panel::kLayers`) backed by `SlotPanel`.
 * @details Registers the generic ECS `CLayer` stack (`"host.layers"`,
 *          `isFallback = true`) using `LayerStack` (`[eye][lock][name]`,
 *          top = front, full-row selection, `+` / `Delete` footer). Domain packs
 *          (`rigVectorUi`, `rigPlotterUi`, `rigPixelPlotterUi`, Relay, ufomat)
 *          register their domain slot on `panel::kLayers` and seamlessly replace
 *          this fallback while their document context is active.
 */
class LayersWindow : public SlotPanel {
  public:
	explicit LayersWindow(const std::string& title = "Layers");

	/// Optional host override for the fallback `+` / `Delete` footer buttons.
	void setOnAddLayer(std::function<void()> fn) { m_onAddLayer = std::move(fn); }
	void setOnDeleteLayer(std::function<void()> fn) { m_onDeleteLayer = std::move(fn); }

  private:
	void renderHostLayers();
	void renderHostLayersFooter();

	LayerStackState m_stackState;
	std::function<void()> m_onAddLayer;
	std::function<void()> m_onDeleteLayer;
};

} // namespace rigkit
