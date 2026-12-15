#pragma once
#include <array>
#include <cstdint>

namespace markdow::app {
inline auto crash_stamp(unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, uint32_t) noexcept {
  return std::to_array("utc=0000-00-00T00:00:00Z\r\nexception=0x00000000\r\n");
}
}  // namespace markdow::app
