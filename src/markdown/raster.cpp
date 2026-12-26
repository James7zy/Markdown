#include "markdown/raster.hpp"

#include <algorithm>
#include <array>
#include <string>

namespace markdow::md {
namespace {
using View = std::string_view;
using Size = std::expected<Extent, ResourceError>;
constexpr auto corrupt = std::unexpected(ResourceError::Corrupt);

uint32_t be16(View s, size_t at) {
  return (uint32_t(static_cast<unsigned char>(s[at])) << 8) | static_cast<unsigned char>(s[at + 1]);
}
uint32_t be32(View s, size_t at) { return (be16(s, at) << 16) | be16(s, at + 2); }

constexpr auto crc_table = [] {
  std::array<uint32_t, 256> table{};
  for (uint32_t n = 0; n < 256; ++n) {
    uint32_t c = n;
    for (int k = 0; k < 8; ++k) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0);
    table[n] = c;
  }
  return table;
}();
// A chunk's type and data, against the checksum behind them.
bool intact(View body, uint32_t expected) {
  uint32_t crc = ~0u;
  for (const char c : body) crc = crc >> 8 ^ crc_table[(crc ^ static_cast<unsigned char>(c)) & 255];
  return ~crc == expected;
}

// Decoders differ in what they say to damaged pixels: Windows' own reports success (MKD-85). So damage is
// found here, by the checksums and the head of the compressed data; a file written wrong, with sums that fit, is not.
// Damage in an ancillary chunk leaves the picture whole.
Size png_size(View s) {
  if (s.size() < 33 || !s.starts_with("\x89PNG\r\n\x1a\n") || be32(s, 8) != 13 || s.substr(12, 4) != "IHDR")
    return corrupt;
  Extent size{be32(s, 16), be32(s, 20)};
  if (!size.width || !size.height || !intact(s.substr(12, 17), be32(s, 29))) return corrupt;
  s.remove_prefix(33);
  std::string head;  // of the zlib stream, which any number of chunks share
  while (s.size() >= 12) {
    auto len = be32(s, 0);
    if (len > s.size() - 12) return corrupt;
    auto type = s.substr(4, 4);
    if (type == "IHDR" || type == "acTL") return corrupt;
    if (!(type[0] & 0x20) && !intact(s.substr(4, 4 + size_t(len)), be32(s, 8 + size_t(len)))) return corrupt;
    if (type == "IDAT" && head.size() < 2) head += s.substr(8, std::min<size_t>(len, 2 - head.size()));
    if (type == "IEND") {
      if (len || s.size() != 12 || head.size() < 2 || (head[0] & 15) != 8 || be16(head, 0) % 31) return corrupt;
      return size;
    }
    s.remove_prefix(12 + size_t(len));
  }
  return corrupt;
}

// Byte-stuffed FF and restart markers belong to this scan. Leave the next
// segment marker for the outer parser, including between progressive scans.
bool skip_scan(View& s, bool baseline) {
  bool data = false;
  while (!s.empty()) {
    auto next = s.find('\xff');
    if (next != 0) data = true;
    if (next == View::npos) {
      s = {};
      break;
    }
    s.remove_prefix(next);
    auto tag = s.find_first_not_of('\xff');
    if (tag == View::npos) return false;
    unsigned char marker = s[tag];
    if (marker == 0) {
      // A stuffed FF represents only one-bits. A baseline scan needs at
      // least one Huffman code, which cannot consist solely of ones (T.81 C).
      if (!baseline) data = true;
    } else if (marker < 0xd0 || marker > 0xd7) {
      break;
    }
    s.remove_prefix(tag + 1);
  }
  return data;
}

Size jpeg_size(View s) {
  if (!s.starts_with("\xff\xd8") || !s.ends_with("\xff\xd9") || s.size() < 4) return corrupt;
  s = s.substr(2, s.size() - 4);
  Extent size{};
  bool scanned = false, baseline = false;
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
      baseline = marker == 0xc0;
      size = {be16(segment, 5), be16(segment, 3)};
      if (!size.width || !size.height) return corrupt;
    } else if (marker == 0xda) {
      if (!size.width || length < 8 || length != 6u + 2u * static_cast<unsigned char>(segment[2]) ||
          !skip_scan(s, baseline))
        return corrupt;
      scanned = true;
    } else if (marker != 0xc4 && marker != 0xdb && marker != 0xdd && marker != 0xfe &&
               !(marker >= 0xe0 && marker <= 0xef)) {
      return corrupt;
    }
  }
  if (scanned && s.empty()) return size;
  return corrupt;
}
}  // namespace

Size inspect_raster(Raster type, std::span<const char> bytes) {
  View s(bytes.begin(), bytes.end());
  return type == Raster::Png ? png_size(s) : jpeg_size(s);
}
}  // namespace markdow::md
