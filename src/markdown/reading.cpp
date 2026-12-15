#include "markdown/reading.hpp"

namespace markdow::md {
std::expected<Reading, Error> make_reading(const ByteSource&, const std::atomic_bool&, uint32_t) {
  return std::unexpected(Error::ReadFailed);
}
}  // namespace markdow::md
