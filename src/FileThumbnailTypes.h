#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace rigkit {

/** @brief CPU RGBA for a file-browser Icons tile. Packs fill this off-thread. */
struct FileThumbnailPixels {
	int w = 0;
	int h = 0;
	std::vector<std::uint8_t> rgba;
};

/**
 * @brief Decode one file to a thumbnail raster (long edge <= maxEdge).
 * @details UTF-8 path. Called on a worker thread. Return false to skip.
 */
using FileThumbnailDecoder =
	std::function<bool(const std::string& path, int maxEdge, FileThumbnailPixels& out)>;

} // namespace rigkit
