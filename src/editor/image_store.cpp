#include "editor/image_store.hpp"

namespace markdow {

std::expected<std::string, StoreFailure> store_image(std::string_view, std::string_view, std::span<const char>) {
  return std::unexpected(StoreFailure{StoreError::Format, {}});
}

std::string image_link(std::string_view, std::string_view) { return {}; }

}  // namespace markdow
