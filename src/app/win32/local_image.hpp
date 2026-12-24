#pragma once
#include <windows.h>

#include "markdown/resources.hpp"

namespace markdow::win32 {
// Worker thread only. The caller checks the document revision before publishing.
md::ImageResult load_local_image(const md::Document&, size_t index, std::string_view absolute_document,
                                 const std::atomic_bool& stop, md::ImageLimits limits = {});

// The picture on the open clipboard as the bytes of a PNG: its "PNG" format as it is, else its bitmap without alpha.
// Unavailable: there is none. Limit: larger than the reading mode shows. Any thread with COM.
std::expected<std::string, md::ResourceError> clipboard_png();
std::expected<std::string, md::ResourceError> encode_png(HBITMAP bitmap);
// The decoder of the reading mode, for a PNG that inspect_raster() measured. Any thread.
bool decode_picture(std::span<const char> png, md::Extent size, std::span<uint32_t> out);
}  // namespace markdow::win32
