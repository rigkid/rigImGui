#pragma once

#include <string>

namespace rigkit {

/**
 * @brief Single-line read-only text that supports drag-selection, Ctrl+C, and right-click Copy.
 * @details Uses a borderless transparent read-only `ImGui::InputText` so paths, error codes, and
 * IDs can be highlighted without looking like an editable field. @p id must be unique in the
 * current ImGui ID stack (e.g. `"##models_dir"`). Does not wrap long lines (see
 * `selectableTextWrapped`).
 */
void selectableText(const char* id, const std::string& text, bool disabled = false,
					float width = -1.f);

/**
 * @brief Word-wrapped read-only text that supports drag-selection, Ctrl+C, and right-click Copy.
 * @details Wraps @p text to the available width into a borderless transparent read-only
 * `ImGui::InputTextMultiline`, so long error messages, paths, and transcript lines stay inside
 * the panel and remain highlightable. Right-click > Copy puts the original unwrapped string on
 * the clipboard. @p id must be unique in the current ImGui ID stack.
 */
void selectableTextWrapped(const char* id, const std::string& text, bool disabled = false,
						   float width = -1.f);

} // namespace rigkit
