#include <string_view>

#include "app/crash_stamp.hpp"
#include "test.hpp"

using markdow::app::crash_stamp;

TEST(crash_stamp_utc_and_leading_zeroes) {
  auto stamp = crash_stamp(2028, 2, 29, 0, 7, 9, 0x123u);
  CHECK(std::string_view(stamp.data()) == "utc=2028-02-29T00:07:09Z\r\nexception=0x00000123\r\n");
}

TEST(crash_stamp_keeps_all_code_bits) {
  auto stamp = crash_stamp(2026, 12, 31, 23, 59, 58, 0xE042BDA7u);
  CHECK(std::string_view(stamp.data()) == "utc=2026-12-31T23:59:58Z\r\nexception=0xE042BDA7\r\n");
  auto all = crash_stamp(2026, 1, 1, 0, 0, 0, UINT32_MAX);
  CHECK(std::string_view(all.data()).ends_with("exception=0xFFFFFFFF\r\n"));
}
