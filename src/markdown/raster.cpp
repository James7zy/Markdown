#include "markdown/raster.hpp"

namespace markdow::md {
namespace {
using View = std::string_view;
using Size = std::expected<Extent, ResourceError>;
constexpr auto corrupt = std::unexpected(ResourceError::Corrupt);

uint32_t be16(View s, size_t at) {
  return (uint32_t(static_cast<unsigned char>(s[at])) << 8) | static_cast<unsigned char>(s[at + 1]);
}
uint32_t be32(View s, size_t at) { return (be16(s, at) << 16) | be16(s, at + 2); }

Size png_size(View s) {
  if (s.size() < 33 || !s.starts_with("\x89PNG\r\n\x1a\n") || be32(s, 8) != 13 || s.substr(12, 4) != "IHDR")
    return corrupt;
  Extent size{be32(s, 16), be32(s, 20)};
  if (!size.width || !size.height) return corrupt;
  s.remove_prefix(33);
  bool data = false;
  while (s.size() >= 12) {
    auto len = be32(s, 0);
    if (len > s.size() - 12) return corrupt;
    auto type = s.substr(4, 4);
    if (type == "IHDR" || type == "acTL") return corrupt;
    if (type == "IDAT" && len) data = true;
    if (type == "IEND") {
      if (len || s.size() != 12 || !data) return corrupt;
      return size;
    }
    s.remove_prefix(12 + size_t(len));
  }
  return corrupt;
}

Size jpeg_size(View s) {
  if (!s.starts_with("\xff\xd8") || !s.ends_with("\xff\xd9") || s.size() < 4) return corrupt;
  s = s.substr(2, s.size() - 4);
  Extent size{};
  // Only examine marker segments before the first scan. Never search inside compressed data.
  while (s.starts_with('\xff')) {
    auto pos = s.find_first_not_of('\xff');
    if (pos == View::npos || s.size() - pos < 3) return corrupt;
    auto marker = static_cast<unsigned char>(s[pos]);
    s.remove_prefix(pos + 1);
    auto length = be16(s, 0);
    if (length < 2 || length > s.size()) return corrupt;
    auto segment = s.substr(0, length);
    s.remove_prefix(length);
    if (marker == 0xc0 || marker == 0xc2) {
      if (size.width || length < 11 || length != 8u + 3u * static_cast<unsigned char>(segment[7]))
        return corrupt;
      size = {be16(segment, 5), be16(segment, 3)};
      if (!size.width || !size.height) return corrupt;
    } else if (marker == 0xda) {
      if (!size.width || length < 8 || length != 6u + 2u * static_cast<unsigned char>(segment[2]) ||
          s.empty())
        return corrupt;
      return size;
    } else if (marker != 0xc4 && marker != 0xdb && marker != 0xdd && marker != 0xfe &&
               !(marker >= 0xe0 && marker <= 0xef)) {
      return corrupt;
    }
  }
  return corrupt;
}
}  // namespace

Size inspect_raster(Raster type, std::span<const char> bytes) {
  View s(bytes.begin(), bytes.end());
  return type == Raster::Png ? png_size(s) : jpeg_size(s);
}
}  // namespace markdow::md
