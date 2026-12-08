#pragma once

#include <imgui.h>
#include <string>

// Forward declaration
namespace rigkit {
class RigKitEngine;
}

namespace rigkit {

class ImGuiPanel {
  public:
	ImGuiPanel(const std::string& title, ImGuiWindowFlags flags = 0);
	virtual ~ImGuiPanel() = default;

	// Engine access - allows windows to access managers through normal RigKit
	// patterns
	void setEngine(RigKitEngine* engine);
	RigKitEngine* getEngine() const;

	// Window management - in immediate mode, these are controlled by ECS
	bool isVisible() const;
	void setVisible(bool visible);

	// Window properties
	void setTitle(const std::string& title);
	std::string getTitle() const;

	// Additional ImGui-specific methods
	bool isOpen() const;
	bool isFocused() const;

	// Category management (for organization)
	std::string getCategory() const;
	void setCategory(const std::string& category);

	/** @brief False hides internal/delegated panels from View > Windows and Window Manager. */
	virtual bool isListedInWindowMenu() const { return m_listedInWindowMenu; }
	void setListedInWindowMenu(bool listed) { m_listedInWindowMenu = listed; }

	// Rendering
	virtual void render();

	void handleInput();

  protected:
	// Derived classes only implement the window's UI here
	virtual void renderContents() = 0;

	/**
	 * @brief Optional strip glued to this window's top edge.
	 * @details Empty default. Override with headerHeight() > 0; ImGuiPanel then
	 *          pins the header above the scrolling body child so top controls
	 *          (opacity, blend mode, search/filter) never scroll away.
	 */
	virtual void renderHeader() {}

	/** @brief Reserved header height in pixels. 0 = no pinned header (default). */
	virtual float headerHeight() const { return 0.f; }

	/**
	 * @brief Optional strip glued to this window's bottom edge.
	 * @details Empty default. Override with footerHeight() > 0; ImGuiPanel then
	 *          reserves that strip so contents cannot scroll it away.
	 */
	virtual void renderFooter() {}

	/** @brief Reserved footer height in pixels. 0 = no footer (default). */
	virtual float footerHeight() const { return 0.f; }
	std::string m_title;
	bool m_isOpen = true;
	bool m_isVisible = true;
	bool m_focusOnShow = false;
	bool m_listedInWindowMenu = true;
	const ImGuiWindowFlags m_windowFlags;
	std::string m_category = "General";
	RigKitEngine* m_engine = nullptr;
};

} // namespace rigkit
