#pragma once

#include "ImGuiPanel.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// Forward declarations
namespace rigkit {
class MEcs;
class RigKitEngine;
} // namespace rigkit

namespace rigkit {

class MWindow {
  public:
	MWindow() = default;
	~MWindow() = default;

	// Engine access
	void setEngine(RigKitEngine* engine) { m_engine = engine; }
	RigKitEngine* getEngine() const { return m_engine; }

	// Window management
	template <typename T, typename... Args> std::shared_ptr<T> createWindow(Args&&... args) {
		auto window = std::make_shared<T>(std::forward<Args>(args)...);
		window->setEngine(m_engine); // Set engine access
		m_windowMap[window->getTitle()] = window;
		return window;
	}

	// Get specific typed window (including ImGuiPanel for base interface)
	template <typename T> std::shared_ptr<T> getWindow(const std::string& title) {
		auto it = m_windowMap.find(title);
		if (it != m_windowMap.end()) {
			return std::dynamic_pointer_cast<T>(it->second);
		}
		return nullptr;
	}

	void showWindow(const std::string& title);
	void hideWindow(const std::string& title);
	void setWindowVisible(const std::string& title, bool visible);
	void toggleWindow(const std::string& title);
	void showAllWindows();
	void hideAllWindows();
	void renderAllWindows();
	void removeWindow(const std::string& title);
	/**
	 * @brief Move a window to a new title key (display rename with stable ### id).
	 * @details No-op when @p oldTitle is missing or equals @p newTitle.
	 */
	void retitleWindow(const std::string& oldTitle, const std::string& newTitle);
	void clear();
	size_t getWindowCount() const;
	std::vector<std::string> getAllWindowNames() const;
	bool getWindowVisibility(const std::string& title);

	/**
	 * @brief True for document windows.
	 * @details Matches category "Documents", `###*.doc.*`, or `###vector.artboard`.
	 */
	static bool isDocumentWindow(const std::string& title, const ImGuiPanel* panel = nullptr);

  private:
	std::unordered_map<std::string, std::shared_ptr<ImGuiPanel>> m_windowMap;
	RigKitEngine* m_engine = nullptr;
};

} // namespace rigkit
