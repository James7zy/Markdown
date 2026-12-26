#include "editor/place.hpp"

#include <algorithm>
#include <cstring>
#include <limits>
#include <type_traits>

namespace markdow {

static_assert(std::is_trivially_copyable_v<Place> && sizeof(Place) == 10 * sizeof(uint64_t));  // no padding to store

Place place_of(const Editor& editor, uint64_t top_line, uint32_t top_row, const platform::FileVersion& disk) {
  Place p;
  if (!editor.dirty() && disk.state == platform::FileState::Present)
    p.volume = disk.volume, p.file = disk.file, p.size = disk.size, p.modified = disk.modified;
  p.caret = editor.caret();
  p.line = editor.caret_line();
  p.top_line = top_line;
  p.top_row = top_row;
  return p;
}

ViewTop go_to_place(Editor& editor, const Place& place, const platform::FileVersion& disk) {
  const TextBuffer& b = editor.buffer();
  const uint64_t last = b.line_count() - 1;
  const bool same = disk == platform::FileVersion{platform::FileState::Present, place.volume, place.file, place.size, place.modified};
  editor.set_caret(same ? place.caret : b.line_start(std::min(place.line, last)).value_or(0), false);
  if (!same) return {std::min(place.top_line, last), 0, false};
  return {std::min(place.top_line, last),
          static_cast<uint32_t>(std::min<uint64_t>(place.top_row, std::numeric_limits<uint32_t>::max())), true};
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
