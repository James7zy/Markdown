#include "markdown/resources.hpp"

namespace markdow::md {
LinkResult resolve_link(const Document&, size_t, LinkAction, bool) {
  return std::unexpected(ResourceError::InvalidTarget);
}
ImageResult load_image(const Document&, size_t, ImageAdapter*, const std::atomic_bool&, ImageLimits) {
  return std::unexpected(ResourceError::InvalidTarget);
}
}  // namespace markdow::md
