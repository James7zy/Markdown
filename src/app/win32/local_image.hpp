#pragma once
#include "markdown/resources.hpp"

namespace markdow::win32 {
// Worker thread only. The caller checks the document revision before publishing.
md::ImageResult load_local_image(const md::Document&, size_t index, std::string_view absolute_document,
                                 const std::atomic_bool& stop, md::ImageLimits limits = {});
}  // namespace markdow::win32
