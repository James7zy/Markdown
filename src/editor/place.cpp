#include "editor/place.hpp"

#include <algorithm>
#include <cstring>
#include <limits>
#include <type_traits>

namespace markdow {

static_assert(std::is_trivially_copyable_v<Place> && sizeof(Place) == 15 * sizeof(uint64_t));  // no padding to store

Spot spot_of(const Editor& editor, uint64_t top_line, uint32_t top_row) {
  return {editor.caret(), editor.caret_line(), top_line, top_row};
}

Place place_of(const Editor& editor, uint64_t top_line, uint32_t top_row, const platform::FileVersion& disk) {
  Place p;
  if (!editor.dirty() && disk.state == platform::FileState::Present)
    p.volume = disk.volume, p.file = disk.file, p.size = disk.size, p.modified = disk.modified;
  p.source = spot_of(editor, top_line, top_row);
  return p;
}

bool same_content(const Place& place, const platform::FileVersion& disk) {
  return disk == platform::FileVersion{platform::FileState::Present, place.volume, place.file, place.size, place.modified};
}

ViewTop go_to_spot(Editor& editor, const Spot& spot, bool same) {
  const TextBuffer& b = editor.buffer();
  const uint64_t last = b.line_count() - 1;
  editor.set_caret(same ? spot.caret : b.line_start(std::min(spot.line, last)).value_or(0), false);
  if (!same) return {std::min(spot.top_line, last), 0, false};
  return {std::min(spot.top_line, last),
          static_cast<uint32_t>(std::min<uint64_t>(spot.top_row, std::numeric_limits<uint32_t>::max())), true};
}

std::string encode_place(const Place& place) {
  std::string bytes(sizeof place, '\0');
  std::memcpy(bytes.data(), &place, sizeof place);
  return bytes;
}

std::optional<Place> decode_place(std::string_view bytes) {
  Place place;
  if (bytes.size() != sizeof place) return std::nullopt;
  std::memcpy(&place, bytes.data(), sizeof place);
  if (place.version != Place{}.version) return std::nullopt;
  return place;
}

}  // namespace markdow
