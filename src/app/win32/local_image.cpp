#include "app/win32/local_image.hpp"
namespace markdow::win32 {
md::ImageResult load_local_image(const md::Document&, size_t, std::string_view, const std::atomic_bool&,
                                 md::ImageLimits) {
  return std::unexpected(md::ResourceError::Unavailable);
}
}  // namespace markdow::win32
