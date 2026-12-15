#pragma once
#include <array>
#include <cstdint>

namespace markdow::app {
// Fixed-size ASCII. The exception handler cannot depend on the allocator or locale.
inline auto crash_stamp(unsigned year, unsigned month, unsigned day, unsigned hour, unsigned minute,
                        unsigned second, uint32_t code) noexcept {
  auto out = std::to_array("utc=0000-00-00T00:00:00Z\r\nexception=0x00000000\r\n");
  const auto digits = [&](unsigned pos, unsigned width, uint32_t value, unsigned base = 10) {
    while (width) {
      out[pos + --width] = "0123456789ABCDEF"[value % base];
      value /= base;
    }
  };
  digits(4, 4, year);
  digits(9, 2, month);
  digits(12, 2, day);
  digits(15, 2, hour);
  digits(18, 2, minute);
  digits(21, 2, second);
  digits(out.size() - 11, 8, code, 16);  // Eight digits followed by CR, LF and NUL.
  return out;
}
}  // namespace markdow::app
