#pragma once

namespace rigkit {
namespace panel {

/**
 * @brief Canonical ImGui window titles / IDs for shared RigKit host panels.
 * @details Host-owned basic windows follow `Title###host.<role>` so display
 *          labels can change without breaking saved layouts or colliding across
 *          packs. Open document tabs follow `Title###doc.<id>`. Domain-only
 *          panels follow `Title###<pack>.<panel>`.
 *
 *          Register pack content into shared basic windows with
 *          `Mui::registerPanelSlot(panel::kBrushes, ...)`. Does not pull
 *          Dear ImGui or `Mui.h`.
 */

/// Shared host tool rail (`Mui::renderToolRail`).
inline constexpr const char* kToolbar = "Toolbar###host.toolbar";

/// Basic studio slot windows (created on demand by `Mui::registerPanelSlot`).
inline constexpr const char* kBrushes = "Brushes###host.brushes";
inline constexpr const char* kBrushSettings = "Brush Settings###host.brush_settings";
inline constexpr const char* kColor = "Color###host.color";
inline constexpr const char* kLibrary = "Library###host.library";
inline constexpr const char* kTools = "Tools###host.tools";

/// Built-in host panels (`Mui::addHostPanel`). Bare titles kept for saved workspaces.
inline constexpr const char* kProperties = "Properties";
inline constexpr const char* kLayers = "Layers";
inline constexpr const char* kScene = "Scene";
inline constexpr const char* kEntities = "Entities";
inline constexpr const char* kLog = "Log";
inline constexpr const char* kWindows = "Windows";

/// Canonical ID prefix for open document tabs (`Title###doc.<id>`).
inline constexpr const char* kDocIdPrefix = "###doc.";

} // namespace panel
} // namespace rigkit
