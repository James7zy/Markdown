#include "markdown/raster.hpp"
namespace markdow::md {
std::expected<Extent, ResourceError> inspect_raster(Raster, std::span<const char>) {
  return std::unexpected(ResourceError::Corrupt);
}
}  // namespace markdow::md
