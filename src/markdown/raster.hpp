#pragma once
#include "markdown/resources.hpp"

namespace markdow::md {
// Inspect framing and declared dimensions before pixel allocation. Decode must verify actual size.
std::expected<Extent, ResourceError> inspect_raster(Raster, std::span<const char>);
}  // namespace markdow::md
