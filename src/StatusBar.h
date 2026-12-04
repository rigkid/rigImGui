#pragma once

#include <functional>
#include <string>
#include <vector>

namespace rigkit {

/**
 * @brief Semantic tone for a status-bar slot; Mui maps each tone to theme-safe colours.
 */
enum class StatusTone {
	Normal,
	Muted,
	Success,
	Warning,
	Error,
};

/**
 * @brief One structured item on the host status bar (drawn single-line by Mui).
 * @details Apps supply data and click handlers, never raw ImGui calls. Mui owns
 * strip height, single-line flattening, right-side layout, clipping, and colours
 * so no slot can wrap, scroll, or overflow the status bar.
 */
struct StatusSlot {
	std::string id;
	std::function<std::string()> text;	  ///< Dynamic label; empty hides the slot.
	float width = 0.f;					  ///< 0 = auto from text; > 0 = fixed width.
	std::function<StatusTone()> tone;	  ///< Optional semantic tone (default Normal).
	std::function<std::string()> tooltip; ///< Optional hover tooltip (may be multiline).
	std::function<void()> onClick;		  ///< When set, Mui draws a compact status button.
	std::function<bool()> enabled;		  ///< Optional button enable predicate (default true).
};

class StatusBar {
  public:
	void clear();
	void setSlot(StatusSlot slot);
	void removeSlot(const std::string& id);
	const std::vector<StatusSlot>& slots() const { return m_slots; }

	void setLeft(std::string text) { m_left = std::move(text); }
	const std::string& left() const { return m_left; }

  private:
	std::vector<StatusSlot> m_slots;
	std::string m_left;
};

} // namespace rigkit
