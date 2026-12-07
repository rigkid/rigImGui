#include "MWindow.h"
#include "PanelIds.h"

#include <spdlog/spdlog.h>

namespace rigkit {

void MWindow::showWindow(const std::string& title) {
	if (auto window = getWindow<ImGuiPanel>(title)) {
		window->setVisible(true);
	}
}

void MWindow::hideWindow(const std::string& title) {
	if (auto window = getWindow<ImGuiPanel>(title)) {
		window->setVisible(false);
	}
}

void MWindow::setWindowVisible(const std::string& title, bool visible) {
	if (auto window = getWindow<ImGuiPanel>(title)) {
		window->setVisible(visible);
	}
}

void MWindow::toggleWindow(const std::string& title) {
	if (auto window = getWindow<ImGuiPanel>(title)) {
		window->setVisible(!window->isVisible());
	}
}

void MWindow::showAllWindows() {
	for (auto& pair : m_windowMap) {
		pair.second->setVisible(true);
	}
}

void MWindow::hideAllWindows() {
	for (auto& pair : m_windowMap) {
		pair.second->setVisible(false);
	}
}

void MWindow::renderAllWindows() {
	// Snapshot shared_ptrs so dynamic tabs/panels can add, remove, or retitle
	// windows during render without invalidating the map iterator.
	std::vector<std::shared_ptr<ImGuiPanel>> snapshot;
	snapshot.reserve(m_windowMap.size());
	for (auto& pair : m_windowMap) {
		snapshot.push_back(pair.second);
	}
	for (auto& panel : snapshot) {
		if (panel) {
			panel->render();
		}
	}
}

void MWindow::removeWindow(const std::string& title) { m_windowMap.erase(title); }

void MWindow::retitleWindow(const std::string& oldTitle, const std::string& newTitle) {
	if (oldTitle.empty() || newTitle.empty() || oldTitle == newTitle) {
		return;
	}
	auto it = m_windowMap.find(oldTitle);
	if (it == m_windowMap.end()) {
		return;
	}
	auto window = it->second;
	m_windowMap.erase(it);
	window->setTitle(newTitle);
	m_windowMap[newTitle] = std::move(window);
}

void MWindow::clear() { m_windowMap.clear(); }

size_t MWindow::getWindowCount() const { return m_windowMap.size(); }

bool MWindow::getWindowVisibility(const std::string& title) {
	if (auto window = getWindow<ImGuiPanel>(title)) {
		return window->isVisible();
	}
	return false;
}

std::vector<std::string> MWindow::getAllWindowNames() const {
	std::vector<std::string> names;
	for (const auto& pair : m_windowMap) {
		names.push_back(pair.first);
	}
	return names;
}

bool MWindow::isDocumentWindow(const std::string& title, const ImGuiPanel* panel) {
	if (panel && panel->getCategory() == "Documents") {
		return true;
	}
	return title.find(panel::kDocIdPrefix) != std::string::npos ||
		   title.find("###pixel.doc.") != std::string::npos ||
		   title.find("###relay.doc.") != std::string::npos ||
		   title.find("###vector.doc.") != std::string::npos ||
		   title.find("###vector.artboard") != std::string::npos;
}

} // namespace rigkit
