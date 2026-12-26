#pragma once
// Where the user was in a file (MKD-80): what is stored for it, and what that means for the file as it is now.
#include <optional>
#include <string>
#include <string_view>

#include "editor/editor.hpp"
#include "platform/platform.hpp"

namespace markdow {

struct Spot {  // in the source, or in the text of the reading view
  uint64_t caret = 0, line = 0;
  uint64_t top_line = 0, top_row = 0;
  bool operator==(const Spot&) const = default;
};

struct Place {
  uint64_t version = 2;
  uint64_t used = 0;  // when, in units of the caller: the smallest is forgotten first
  uint64_t volume = 0, file = 0, size = 0, modified = 0;  // the content it was in; all 0: none that is on disk
  Spot source;
  uint64_t in_reading = 0;  // 1: the reading view was shown
  Spot reading;
  bool operator==(const Place&) const = default;
};

struct ViewTop {
  uint64_t line = 0;
  uint32_t row = 0;   // of a wrapped line; the view limits it to those there are
  bool same = false;  // the content is what it was; else there may be little text left below that line
};

Spot spot_of(const Editor& editor, uint64_t top_line, uint32_t top_row);
// disk: the version that the document was read from or saved as. In the source; the caller adds the reading view.
Place place_of(const Editor& editor, uint64_t top_line, uint32_t top_row, const platform::FileVersion& disk);
bool same_content(const Place& place, const platform::FileVersion& disk);
// Moves the caret, and says where the view was. In other content only the lines count, up to the last one there is.
ViewTop go_to_spot(Editor& editor, const Spot& spot, bool same);

std::string encode_place(const Place& place);
std::optional<Place> decode_place(std::string_view bytes);  // none: damaged, or of another version

}  // namespace markdow
