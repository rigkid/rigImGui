#pragma once

namespace rigkit {

/** @brief Which eye / lock button was clicked this frame. */
struct LayerEyeLockEdit {
	bool visibilityToggled = false;
	bool lockToggled = false;
};

/**
 * @brief Ghost eye button for one layer row.
 * @details Flips @p visible when clicked. Transparent chrome, dim glyph when
 * hidden. Does not record undo and does not read a document.
 * @return True when visibility was toggled.
 */
bool drawLayerEye(bool& visible);

/**
 * @brief Ghost lock button for one layer row.
 * @details Flips @p locked when clicked. Transparent chrome, dim glyph when
 * unlocked. Does not record undo and does not read a document.
 * @return True when lock was toggled.
 */
bool drawLayerLock(bool& locked);

/**
 * @brief Eye then lock on one line (SameLine between).
 * @details Thin wrapper for callers that still want the pair together.
 */
LayerEyeLockEdit drawLayerEyeLock(bool& visible, bool& locked);

} // namespace rigkit
